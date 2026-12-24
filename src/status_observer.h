/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * Keyboard state received by status_observer.c. Safe to read from any thread;
 * the screen reads it on ZMK's display work queue.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

struct beacon_status {
    /* False until the first valid status payload arrives. */
    bool received;
    /* The payload's left and right battery in percent (status_payload.h);
     * 0 = no reading: a half not reported since it connected or gone, the
     * central's own level not sampled yet, or a byte nothing fills (a
     * dongle's own, a keyboard that is not a split's right one). */
    uint8_t left;
    uint8_t right;
    /* k_uptime_get() of the last valid payload. */
    int64_t last_ms;
    /* Key presses on the keyboard since the first payload, accumulated from
     * the payload's 8-bit counter (status_payload.h) as the difference between
     * consecutive payloads, so a lost payload drops no press. Not counted: the
     * presses of a gap, payloads more than KEYS_GAP_MS apart
     * (status_observer.c), and a difference above KEYS_DELTA_MAX, the counter
     * starting over. */
    uint32_t keystrokes;
    /* k_uptime_get() of the last payload that raised keystrokes. */
    int64_t key_ms;
    /* Modifiers held on the keyboard, as the HID modifier byte; those the
     * keyboard confirmed as held (status_payload.h). As of last_ms. */
    uint8_t modifiers;
};

void beacon_status_get(struct beacon_status *out);

/* Stops the scan (true) or starts it again (false), on the system work queue:
 * the sprite receiver pauses it for a connection (ble_receiver.c). While
 * paused the status goes stale: nothing else feeds it, and the presses made
 * meanwhile are not counted (keystrokes). */
void beacon_observer_scan_pause(bool pause);
