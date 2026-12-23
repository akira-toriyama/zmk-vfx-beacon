/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * sprite_clock.h.
 *
 * - Tempo: a frame shows for its delay (10 ms units; the converter already
 *   raised 0 and 1 to 10, as browsers do) at SPRITE_CLOCK_SPEED_PCT, counted
 *   in 1/SUB_PER_MS ms so that a fraction of a millisecond is not lost on
 *   every frame. A tick steps the frames due, CATCHUP_MAX at most (the
 *   backlog beyond is dropped).
 * - Key presses (status_observer.h keystrokes and key_ms): while the last
 *   press arrived less than KEY_GRACE_MS ago the tempo stops, and each press
 *   queues FRAMES_PER_PRESS frames that change the picture, FRAMES_QUEUE_MAX
 *   in all. The queue steps only once the display has drawn the last one: a
 *   frame stepped before that is never seen. A step is one frame while the
 *   queue holds a press's worth or less, so a lone press shows its frames one
 *   by one, and enough to drain the queue in DRAIN_RENDERS renders beyond
 *   that, so the sprite runs faster and skips frames as presses pile up. When
 *   the grace expires the frames still queued are dropped and the tempo
 *   resumes from the shown frame. They are dropped too when an animation
 *   starts.
 * - Screen off: the tempo stands still and resumes from the shown frame; a
 *   press queues its frames without stepping.
 */

#include "sprite_clock.h"
#include "status_payload.h"

/* Frames a tick advances at most: moving costs no decode, so this only
 * bounds the loop after a long stall. */
#define CATCHUP_MAX 256
/* The tempo resumes this long after the last key press arrived, the frames
 * still queued dropped: a pick of its own (the user's) that equals
 * BEACON_PAYLOAD_INTERVAL_MS (status_payload.h), so the queue never outlives
 * the presses of one payload and the sprite never stands still between the
 * last step and the tempo. */
#define KEY_GRACE_MS 200
/* Frames a key press queues: the user's pick. */
#define FRAMES_PER_PRESS 8
/* Frames queued at most, four presses' worth; a burst beyond loses the rest. */
#define FRAMES_QUEUE_MAX (4 * FRAMES_PER_PRESS)
/* A queue above one press's worth drains in about this many renders (a render
 * took 27-51 ms with the pack, hardware 2026-10-06). */
#define DRAIN_RENDERS 6
/* The pack's delay unit. */
#define DELAY_UNIT_MS 10
#define SUB_PER_MS 100
/* A modifier reported by a payload older than this no longer counts: five
 * intervals, so a few lost payloads do not flip the sprite. */
#define MOD_STALE_MS (5 * BEACON_PAYLOAD_INTERVAL_MS)

/* How long a frame shows: for the longest delay below 2^31, though its product
 * before the division does not fit 32 bits. */
static uint32_t interval_sub(const struct sprite_pack_anim *anim, uint16_t frame) {
    uint16_t picture, delay;

    sprite_pack_frame(anim, frame, &picture, &delay);
    return (uint32_t)((uint64_t)delay * DELAY_UNIT_MS * SUB_PER_MS * 100 / SPRITE_CLOCK_SPEED_PCT);
}

static void advance(struct sprite_clock *clock, const struct sprite_pack_anim *anim) {
    clock->frame = (clock->frame + 1) % anim->frames;
}

/* The tempo up to now. False when the frame is still the one due. */
static bool play(struct sprite_clock *clock, const struct sprite_pack_anim *anim,
                 uint32_t now_sub) {
    unsigned int n = 0;

    for (;;) {
        const uint32_t interval = interval_sub(anim, clock->frame);

        if ((int32_t)(now_sub - clock->frame_at) < (int32_t)interval) {
            break;
        }
        if (n == CATCHUP_MAX) {
            clock->frame_at = now_sub;
            break;
        }
        clock->frame_at += interval;
        advance(clock, anim);
        n++;
    }
    return n > 0;
}

/* One visible frame: the next whose picture is not `from`, within one pass (an
 * animation of one picture stops there). Returns its picture. */
static uint16_t step_frame(struct sprite_clock *clock, const struct sprite_pack_anim *anim,
                           uint16_t from) {
    uint16_t picture = from, delay;

    for (uint16_t i = 0; i < anim->frames && picture == from; i++) {
        advance(clock, anim);
        sprite_pack_frame(anim, clock->frame, &picture, &delay);
    }
    return picture;
}

/* A step of the queue, in frames: 0 when it is empty. The first moves on from
 * the canvas's picture, each further one from the picture before it. It may
 * end on the canvas's picture again: nothing is drawn then, and the next tick
 * steps on. */
static uint32_t step_queue(struct sprite_clock *clock, const struct sprite_pack_anim *anim,
                           uint16_t canvas) {
    uint32_t n = clock->frames_due > 0 ? 1 : 0;
    uint16_t picture = canvas;

    if (clock->frames_due > FRAMES_PER_PRESS) {
        n = (clock->frames_due + DRAIN_RENDERS - 1) / DRAIN_RENDERS;
    }
    for (uint32_t i = 0; i < n; i++) {
        picture = step_frame(clock, anim, picture);
    }
    clock->frames_due -= n;
    return n;
}

/* A payload older than MOD_STALE_MS counts as no modifier, so a keyboard that
 * went away leaves the front. */
uint8_t sprite_clock_side(const struct beacon_status *status, uint8_t sides, int64_t uptime_ms) {
    return sides > 1 && status->modifiers != 0 && uptime_ms - status->last_ms < MOD_STALE_MS ? 1
                                                                                              : 0;
}

uint32_t sprite_clock_start(struct sprite_clock *clock, uint32_t tick_ms) {
    const uint32_t dropped = clock->frames_due;

    clock->frame = 0;
    clock->frame_at = tick_ms * SUB_PER_MS;
    clock->frames_due = 0;
    return dropped;
}

struct sprite_clock_moves sprite_clock_tick(struct sprite_clock *clock,
                                            const struct sprite_pack_anim *anim,
                                            const struct sprite_clock_now *now) {
    const struct beacon_status *status = now->status;
    const uint32_t now_sub = now->tick_ms * SUB_PER_MS;
    /* key_ms is 0 until the first press arrives. */
    const bool typing = status->key_ms != 0 && now->uptime_ms - status->key_ms < KEY_GRACE_MS;
    struct sprite_clock_moves moves = {.presses = status->keystrokes - clock->keys_seen};
    const uint32_t owed = clock->frames_due + moves.presses * FRAMES_PER_PRESS;

    clock->keys_seen = status->keystrokes;
    /* Once the grace expired nothing is queued: neither what is left nor the
     * presses that arrived and went stale between two ticks. */
    clock->frames_due = !typing ? 0 : owed < FRAMES_QUEUE_MAX ? owed : FRAMES_QUEUE_MAX;
    moves.dropped = owed - clock->frames_due;
    if (typing || now->dark) {
        clock->frame_at = now_sub;
    }
    if (!typing) {
        /* While dark only a delay of 0 is over, which sprite_pack.py never
         * writes: the frame moves on, the canvas stays. */
        moves.show = play(clock, anim, now_sub) && !now->dark;
    } else if (!now->render_pending && !now->dark) {
        moves.stepped = step_queue(clock, anim, now->canvas);
        moves.show = moves.stepped > 0;
    }
    return moves;
}
