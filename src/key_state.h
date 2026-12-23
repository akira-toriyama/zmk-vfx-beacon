/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * What the status payload (status_payload.h) says of the keys: which presses
 * count, and which modifiers show. Plain C, no Zephyr: the caller
 * (status_broadcaster.c) passes the time and runs the timer. Every time is in
 * ms of uptime, the clock of the events' timestamps. Nothing here locks: no two
 * calls may overlap.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#define KEY_STATE_MOD_COUNT 8
/* The bitmap of `positions` key positions. */
#define KEY_STATE_POSITION_BYTES(positions) (((positions) + 7) / 8)

/* All zero at boot, but for what the caller sets. A set of modifiers is a HID
 * modifier byte (bit 0 LCTRL .. bit 7 RGUI) here and below. */
struct key_state {
    uint8_t modifiers; /* the payload's: confirmed and held, or latched */
    uint8_t confirmed; /* confirmed and still held */
    uint8_t pending;   /* held and not yet confirmed */
    /* For each modifier: the keycodes that hold it, when the first of them
     * came, and when its latch is over. */
    uint32_t holds[KEY_STATE_MOD_COUNT];
    int64_t held_since[KEY_STATE_MOD_COUNT];
    int64_t latched_until[KEY_STATE_MOD_COUNT];
    uint32_t confirmations; /* since boot, for the log */
    /* The timestamp of the newest non-modifier keycode pressed, and 0, which no
     * event has, once a key press came after it. */
    int64_t letter;
    /* The newest press counted, and the positions counted in its millisecond. */
    int64_t newest_press;
    uint8_t *newest_positions; /* the caller's KEY_STATE_POSITION_BYTES(position_count) */
    uint32_t position_count;   /* the caller's: the keymap's length */
};

/* What the caller does after a call for the modifiers. */
struct key_state_due {
    bool refresh; /* keys->modifiers changed: refresh the payload */
    /* Call key_state_timer() in this many ms, instead of when it was due
     * before. At least 1, or -1 when no call is needed. */
    int64_t timer_ms;
};

/* A key press. True when it counts, false for one raised again. A position past
 * position_count always counts. */
bool key_state_press(struct key_state *keys, uint32_t position, int64_t timestamp);

/* A keycode pressed or released: mods are the modifiers it holds, 0 for any
 * other keycode. timestamp is the event's: it tells which keycodes come of one
 * key press. now is when the keycode arrives, and the terms run from it, because
 * a hold-tap's hold has the timestamp of its key's press. */
struct key_state_due key_state_keycode(struct key_state *keys, uint8_t mods, bool pressed,
                                       int64_t timestamp, int64_t now);

/* Confirms the pending modifiers whose term is over, and drops the released
 * ones whose latch is. */
struct key_state_due key_state_timer(struct key_state *keys, int64_t now);
