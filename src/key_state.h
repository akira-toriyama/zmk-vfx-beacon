/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * What the status payload (status_payload.h) says of the keys: which presses
 * count, and which modifiers show. Plain C, no Zephyr: the caller
 * (status_broadcaster.c) passes the time and runs the timers. Every time is in
 * ms of uptime, the clock of the events' timestamps. Nothing here locks:
 * key_state_press() must not overlap itself, nor the calls for the modifiers
 * each other. The two share no field.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#define KEY_STATE_MOD_COUNT 8
/* The bitmap of `positions` key positions. */
#define KEY_STATE_POSITION_BYTES(positions) (((positions) + 7) / 8)

/* What key_state_modifiers() reads, apart from the rest so that the caller can
 * copy it to another thread. A set of modifiers is a HID modifier byte (bit 0
 * LCTRL .. bit 7 RGUI) here and below. */
struct key_state_mods {
    uint8_t confirmed;    /* confirmed and still held */
    uint8_t latched;      /* held at the last confirmation */
    uint32_t latch_until; /* when their latch is over, the time's low 32 bits */
};

/* All zero at boot, but for what the caller sets. */
struct key_state {
    struct key_state_mods mods;
    /* Pressed and not yet confirmed, and when each was pressed. */
    uint8_t pending;
    int64_t pressed_at[KEY_STATE_MOD_COUNT];
    uint32_t confirmations; /* since boot, for the log */
    /* The newest press counted, and the positions counted in its millisecond. */
    int64_t newest_press;
    uint8_t *newest_positions; /* the caller's KEY_STATE_POSITION_BYTES(position_count) */
    uint32_t position_count;   /* the caller's: the keymap's length */
};

/* What the caller does after an event: a delay in ms each, -1 for nothing. */
struct key_state_due {
    /* Copy the modifiers and refresh the payload. */
    int64_t refresh_ms;
    /* Call key_state_confirm(), unless a call is already due: that one comes
     * no later than this one and returns the next. */
    int64_t confirm_ms;
};

/* A key press. True when it counts, false for one raised again. A position past
 * position_count always counts. */
bool key_state_press(struct key_state *keys, uint32_t position, int64_t timestamp);

/* A keycode pressed or released: mods are the modifiers it holds, 0 for any
 * other keycode. */
struct key_state_due key_state_keycode(struct key_state *keys, uint8_t mods, bool pressed,
                                       int64_t timestamp, int64_t now);

/* Confirms the pending modifiers whose term is over. */
struct key_state_due key_state_confirm(struct key_state *keys, int64_t now);

/* The payload's modifier byte. now is the time's low 32 bits. */
uint8_t key_state_modifiers(const struct key_state_mods *mods, uint32_t now);
