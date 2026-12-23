/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * key_state.h.
 *
 * - Presses: a press that ZMK raises again (status_broadcaster.c,
 *   "Keystrokes") keeps its position and its timestamp, so the last
 *   KEY_STATE_SEEN_PRESSES counted are remembered by the two.
 * - Modifiers: one shows once confirmed as held: pressed for MOD_CONFIRM_MS,
 *   or another, non-modifier keycode pressed meanwhile. The second is the
 *   hold-tap's interrupt: it decides before it lets the captured key through,
 *   so the keycode order tells; the first stands for its timer:
 *   MOD_CONFIRM_MS is ZMK's default tapping term and canon's thumbs' (canon
 *   config/imprint.keymap: hold-preferred mod-taps with hold-while-undecided,
 *   which press the modifier at key down and release it again when the key
 *   turns out a tap), never read from the keymap. A tap on such a thumb thus
 *   never shows, and a lone modifier shows MOD_CONFIRM_MS late; a mod-tap
 *   without hold-while-undecided presses its modifier only at the hold
 *   decision, so held alone it shows MOD_CONFIRM_MS after that, and at once
 *   when another key decides the hold (that key's keycode follows it).
 * - Latch: a confirmed modifier shows for MOD_LATCH_MS from its confirmation
 *   even when released sooner, because a set_data before the next advertising
 *   event replaces the one before it (status_broadcaster.c): a short
 *   Shift+letter would otherwise never go on air.
 */

#include "key_state.h"

/* A modifier keycode held this long is a hold: ZMK's default tapping term,
 * fixed here, never read from the keymap. */
#define MOD_CONFIRM_MS 200
/* One advertising interval, the controller's random delay (up to 10 ms) and
 * a margin, so that a confirmed modifier goes on air at least once. */
#define MOD_LATCH_MS 250

/* Combos capture a few presses at most, even with an undecided hold-tap
 * holding some back first (canon: 2-key combos). The timestamp is a
 * millisecond: two presses of one key in the same millisecond (a link stall
 * delivering press, release, press together) count once. */
bool key_state_press(struct key_state *keys, uint32_t position, int64_t timestamp) {
    for (unsigned int i = 0; i < KEY_STATE_SEEN_PRESSES; i++) {
        if (keys->seen[i].timestamp == timestamp && keys->seen[i].position == position) {
            return false;
        }
    }
    keys->seen[keys->seen_next].position = position;
    keys->seen[keys->seen_next].timestamp = timestamp;
    keys->seen_next = (keys->seen_next + 1) % KEY_STATE_SEEN_PRESSES;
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
