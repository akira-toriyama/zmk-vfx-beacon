/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * The Prospector Dongle without its screen: the module's own
 * status_observer.c, and one "observed" line for each change of what the
 * screen would read. test/events.patterns keeps those lines, and
 * run-ble-test.sh compares them with test/snapshot.log.
 *
 * One line per field, with no time in it: whether a press and the modifier
 * confirmed after it share a payload depends on the advertising phase, and
 * neither the lines nor their order may.
 */

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "status_observer.h"

/* Five payloads (BEACON_PAYLOAD_INTERVAL_MS): one lost to another
 * transmission is not a set that left the air. */
#define SILENCE_MS 1000
/* Shorter than the time between two payloads, so no payload is missed. */
#define POLL_MS 20

int main(void) {
    struct beacon_status was = {0};
    bool silent = false;

    while (true) {
        struct beacon_status now;
        beacon_status_get(&now);

        if (now.received && !was.received) {
            printk("observed the first payload\n");
        }
        if (now.left != was.left || now.right != was.right) {
            printk("observed battery %u/%u\n", now.left, now.right);
        }
        if (now.keystrokes != was.keystrokes) {
            printk("observed keystrokes %u\n", now.keystrokes);
        }
        if (now.modifiers != was.modifiers) {
            printk("observed modifiers %02x\n", now.modifiers);
        }

        const bool late = now.received && k_uptime_get() - now.last_ms > SILENCE_MS;
        if (late != silent) {
            printk("observed %s\n", late ? "no payload for a second" : "payloads again");
            silent = late;
        }

        was = now;
        k_msleep(POLL_MS);
    }
    return 0;
}
