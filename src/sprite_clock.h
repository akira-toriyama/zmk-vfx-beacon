/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * Which frame of an animation is due: by the tempo while nobody types, by the
 * key presses otherwise. Plain C, no Zephyr: the caller (sprite.c) passes the
 * time, runs the timer, decodes the frame's picture and draws it.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "sprite_pack.h"
#include "status_observer.h"

/* Tempo while nobody types, in percent of the GIF's own: chosen by eye on the
 * panel. */
#define SPRITE_CLOCK_SPEED_PCT 75

struct sprite_clock {
    uint16_t frame;
    /* When the frame became due, in the sub-millisecond unit of sprite_clock.c. */
    uint32_t frame_at;
    /* The observer's count of key presses up to which this clock has seen them.
     * The caller sets it once, so that earlier presses queue nothing. */
    uint32_t keys_seen;
    /* The frames that key presses queued and no tick has stepped yet. */
    uint32_t frames_due;
};

struct sprite_clock_now {
    uint32_t tick_ms;  /* lv_tick_get() */
    int64_t uptime_ms; /* k_uptime_get(), the clock of status */
    const struct beacon_status *status;
    uint16_t canvas;     /* the picture on the canvas */
    bool render_pending; /* the display has not drawn it yet */
    bool dark;           /* the screen is off */
};

/* What a tick did. Over any ticks and sprite_clock_start()s, presses times
 * FRAMES_PER_PRESS (sprite_clock.c) is stepped plus dropped plus what
 * frames_due grew by. */
struct sprite_clock_moves {
    bool show;        /* bring the picture of clock->frame to the canvas; never while dark */
    uint32_t presses; /* new key presses */
    uint32_t stepped; /* queued frames stepped */
    uint32_t dropped; /* queued frames that will not be */
};

/* The animation to play, of a pack of `sides`: 1, the back, while a modifier
 * is held on the keyboard, else 0. */
uint8_t sprite_clock_side(const struct beacon_status *status, uint8_t sides, int64_t uptime_ms);

/* From the first frame of an animation, which is due now, with an empty queue.
 * Returns the frames that were still queued, which are dropped. */
uint32_t sprite_clock_start(struct sprite_clock *clock, uint32_t tick_ms);

/* Moves the clock on in the animation it was started for. */
struct sprite_clock_moves sprite_clock_tick(struct sprite_clock *clock,
                                            const struct sprite_pack_anim *anim,
                                            const struct sprite_clock_now *now);
