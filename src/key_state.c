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
 * - Modifiers: one shows once confirmed as held: pressed for MOD_CONFIRM_MS,
 *   or another, non-modifier keycode pressed meanwhile. The second is the
 *   hold-tap's interrupt: it decides before it lets the captured key through,
 *   so the keycode order tells; the first stands for its timer. A lone
 *   modifier thus shows MOD_CONFIRM_MS late. A mod-tap depends on when its
 *   options have ZMK press the modifier (behavior_hold_tap.c):
 *   - By default at the hold decision, so a tap never shows. Held alone it
 *     shows MOD_CONFIRM_MS after the decision, and at once when another key
 *     decides the hold (that key's keycode follows it).
 *   - hold-while-undecided: at key down, and released again when the key turns
 *     out a tap. A tap shows only when it stayed undecided for MOD_CONFIRM_MS,
 *     which takes a longer tapping term than that.
 *   - hold-while-undecided-linger with it: the tap's own keycode goes down
 *     before the modifier comes up, and confirms it, so every tap shows.
 * - Latch: a confirmed modifier shows for MOD_LATCH_MS from its confirmation
 *   even when released sooner, because a set_data before the next advertising
 *   event replaces the one before it (status_broadcaster.c): a short
 *   Shift+letter would otherwise never go on air.
 */

#include <string.h>

#include "key_state.h"

/* A modifier keycode held this long is a hold: ZMK's default tapping term,
 * fixed here, never read from the keymap. */
#define MOD_CONFIRM_MS 200
/* One advertising interval, the controller's random delay (up to 10 ms) and
 * a margin, so that a confirmed modifier goes on air at least once. */
#define MOD_LATCH_MS 250

bool key_state_press(struct key_state *keys, uint32_t position, int64_t timestamp) {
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
    keys->mods.confirmed |= mods;
    keys->mods.latched = keys->mods.confirmed;
    keys->mods.latch_until = (uint32_t)now + MOD_LATCH_MS;
    keys->confirmations++;
}

struct key_state_due key_state_confirm(struct key_state *keys, int64_t now) {
    struct key_state_due due = {.refresh_ms = -1, .confirm_ms = -1};
    uint8_t over = 0;

    for (unsigned int i = 0; i < KEY_STATE_MOD_COUNT; i++) {
        if (keys->pending & (1u << i)) {
            const int64_t left = keys->pressed_at[i] + MOD_CONFIRM_MS - now;

            if (left <= 0) {
                over |= 1u << i;
            } else if (due.confirm_ms < 0 || left < due.confirm_ms) {
                due.confirm_ms = left;
            }
        }
    }
    if (over) {
        confirm(keys, over, now);
        due.refresh_ms = 0;
    }
    return due;
}

struct key_state_due key_state_keycode(struct key_state *keys, uint8_t mods, bool pressed,
                                       int64_t timestamp, int64_t now) {
    struct key_state_due due = {.refresh_ms = -1, .confirm_ms = -1};

    if (mods == 0) {
        if (pressed && keys->pending) {
            confirm(keys, keys->pending, now);
            due.refresh_ms = 0;
        }
    } else if (pressed) {
        for (unsigned int i = 0; i < KEY_STATE_MOD_COUNT; i++) {
            if (mods & (1u << i)) {
                keys->pressed_at[i] = timestamp;
            }
        }
        keys->pending |= mods;
        due.confirm_ms = MOD_CONFIRM_MS;
    } else {
        keys->pending &= ~mods;
        if (keys->mods.confirmed & mods) {
            keys->mods.confirmed &= ~mods;
            /* The release shows when the latch is over, now if it is. */
            const int32_t latched_ms = (int32_t)(keys->mods.latch_until - (uint32_t)now);

            due.refresh_ms = latched_ms > 0 ? latched_ms : 0;
        }
    }
    return due;
}

uint8_t key_state_modifiers(const struct key_state_mods *mods, uint32_t now) {
    const bool latched = (int32_t)(mods->latch_until - now) > 0;

    return mods->confirmed | (latched ? mods->latched : 0);
}
