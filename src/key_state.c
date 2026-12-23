/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * key_state.h.
 *
 * - Presses: ZMK raises some presses again, with the position and the
 *   timestamp they had (status_broadcaster.c, "Keystrokes"). New presses come
 *   in the order of their timestamps. So a press older than the newest one
 *   counted is one raised again, however many came between, and so is a press
 *   in the newest one's millisecond at a position already counted in it. Two
 *   presses of one key in the same millisecond (a link stall delivering press,
 *   release, press together) count once.
 * - Modifiers: one shows once confirmed as held: its keycode down for
 *   MOD_CONFIRM_MS, or another, non-modifier keycode pressed meanwhile. The
 *   second is the hold-tap's interrupt: it decides before it lets the captured
 *   key through, so the keycode order tells; the first stands for its timer. A
 *   lone modifier thus shows MOD_CONFIRM_MS late. A mod-tap depends on when its
 *   options have ZMK press the modifier (behavior_hold_tap.c):
 *   - By default at the hold decision, so a tap never shows. Held alone it
 *     shows MOD_CONFIRM_MS after the decision, and at once when another key
 *     decides the hold (that key's keycode follows it).
 *   - hold-while-undecided: at key down, and released again when the key turns
 *     out a tap. A tap shows only when it stayed undecided for MOD_CONFIRM_MS,
 *     which takes a longer tapping term than that.
 *   - hold-while-undecided-linger with it: the tap's own keycode goes down
 *     before the modifier comes up, and confirms it, so every tap shows.
 * - Lazy sticky key (behavior_sticky_key.c): ZMK presses its modifier while it
 *   handles the next letter's keycode, so the modifier comes here after the
 *   keycode that it is for, and can be released with the letter or at once. It
 *   is confirmed as it comes. Two things tell it from a modifier whose key is
 *   pressed after a letter's: it has the letter's timestamp, and no key press
 *   came between. The timestamp alone does not, because a split's link can
 *   deliver two presses in one millisecond. Two such presses that a hold-tap
 *   held back are not told apart: the modifier then shows at once.
 * - Two keys on one modifier: it is held from the first one's keycode until the
 *   last one's release. ZMK counts the same way for the host (hid.c).
 * - Latch: a confirmed modifier shows for MOD_LATCH_MS from its confirmation
 *   even when released sooner, because a set_data before the next advertising
 *   event replaces the one before it (status_broadcaster.c): a short
 *   Shift+letter would otherwise go on air once or never. Each modifier has a
 *   latch of its own, and only its next confirmation moves the end.
 */

#include <string.h>

#include "key_state.h"
#include "status_payload.h"

/* A modifier keycode held this long is a hold: ZMK's default tapping term,
 * fixed here, never read from the keymap. */
#define MOD_CONFIRM_MS 200
/* Two advertising events, each up to one interval and the controller's random
 * delay (up to 10 ms) after the one before, and a margin: a payload that the
 * observer misses then does not lose the modifier. */
#define MOD_LATCH_MS (2 * (BEACON_PAYLOAD_INTERVAL_MS + 10) + 30)

bool key_state_press(struct key_state *keys, uint32_t position, int64_t timestamp) {
    keys->letter = 0;
    if (timestamp < keys->newest_press) {
        return false;
    }
    if (timestamp > keys->newest_press) {
        keys->newest_press = timestamp;
        memset(keys->newest_positions, 0, KEY_STATE_POSITION_BYTES(keys->position_count));
    }
    if (position >= keys->position_count) {
        return true;
    }

    uint8_t *byte = &keys->newest_positions[position / 8];
    const uint8_t bit = (uint8_t)(1u << (position % 8));

    if (*byte & bit) {
        return false;
    }
    *byte |= bit;
    return true;
}

static void confirm(struct key_state *keys, uint8_t mods, int64_t now) {
    keys->pending &= ~mods;
    keys->confirmed |= mods;
    for (unsigned int i = 0; i < KEY_STATE_MOD_COUNT; i++) {
        if (mods & (1u << i)) {
            keys->latched_until[i] = now + MOD_LATCH_MS;
        }
    }
    keys->confirmations++;
}

struct key_state_due key_state_timer(struct key_state *keys, int64_t now) {
    const uint8_t before = keys->modifiers;
    int64_t next = INT64_MAX;
    uint8_t over = 0;

    for (unsigned int i = 0; i < KEY_STATE_MOD_COUNT; i++) {
        if (keys->pending & (1u << i)) {
            const int64_t term = keys->held_since[i] + MOD_CONFIRM_MS;

            if (term <= now) {
                over |= 1u << i;
            } else if (term < next) {
                next = term;
            }
        }
    }
    if (over) {
        confirm(keys, over, now);
    }

    /* A latch matters once its modifier is released, which comes here again. */
    keys->modifiers = keys->confirmed;
    for (unsigned int i = 0; i < KEY_STATE_MOD_COUNT; i++) {
        const int64_t latch = keys->latched_until[i];

        if (!(keys->confirmed & (1u << i)) && latch > now) {
            keys->modifiers |= 1u << i;
            if (latch < next) {
                next = latch;
            }
        }
    }
    return (struct key_state_due){
        .refresh = keys->modifiers != before,
        .timer_ms = next < INT64_MAX ? next - now : -1,
    };
}

struct key_state_due key_state_keycode(struct key_state *keys, uint8_t mods, bool pressed,
                                       int64_t timestamp, int64_t now) {
    if (mods == 0 && pressed) {
        keys->letter = timestamp;
        if (keys->pending) {
            confirm(keys, keys->pending, now);
        }
    }
    for (unsigned int i = 0; i < KEY_STATE_MOD_COUNT; i++) {
        const uint8_t bit = (uint8_t)(1u << i);

        if (!(mods & bit)) {
            continue;
        }
        if (pressed) {
            if (keys->holds[i]++ == 0) {
                keys->held_since[i] = now;
                keys->pending |= bit;
            }
        } else if (keys->holds[i] > 0 && --keys->holds[i] == 0) {
            keys->pending &= ~bit;
            keys->confirmed &= ~bit;
        }
    }
    if (pressed && timestamp == keys->letter && (mods & keys->pending)) {
        confirm(keys, mods & keys->pending, now);
    }
    return key_state_timer(keys, now);
}
