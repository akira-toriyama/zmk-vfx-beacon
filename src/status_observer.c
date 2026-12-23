/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * BLE observer for the keyboard's status advertisement (status_payload.h),
 * which status_broadcaster.c sends from the keyboard. This file owns
 * the Bluetooth bring-up: CONFIG_ZMK_BLE=n compiles out ZMK's bt_enable()
 * callers (ble.c, and split/bluetooth/peripheral.c through ZMK_SPLIT_BLE) and
 * with them ZMK's connectable advertisement; the scan is passive and
 * transmits nothing. The sprite receiver (ble_receiver.c) advertises on its
 * own and pauses the scan while a central is connected.
 *
 * Every byte of the payload is read: the prefix, the version, both halves'
 * batteries (0 = no reading), the keystroke counter and the modifiers.
 *
 * - Passive scan: the broadcaster sends the payload in the AD of a
 *   non-connectable, non-scannable ADV_NONCONN_IND (status_broadcaster.c),
 *   so there is no scan response to ask for.
 * - No duplicate filter: every BT_LE_SCAN_* helper sets FILTER_DUPLICATE, and
 *   the controller then reports each address and PDU type once, so later
 *   payload changes would never arrive. The parameters are spelled out here.
 * - The scan callback runs on the cooperative BT RX work queue, whose stack
 *   (BT_RX_STACK_SIZE) is small: parse, copy under the spinlock, return. No
 *   logging and no LVGL there.
 * - The scan starts and stops on the system work queue: a few synchronous HCI
 *   commands a connection, as ZMK's own advertising sends them there. The
 *   broadcaster has a queue of its own for one with every key press
 *   (status_broadcaster.c).
 * - Version filter: a payload counts only with this build's version byte at
 *   this build's length, so across a layout change the screen shows "no data"
 *   rather than wrong numbers.
 * - Any keyboard that sends this payload is accepted (the payload names no
 *   keyboard): one keyboard in range is assumed.
 */

#include <string.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/gap.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net_buf.h>
#include <zephyr/spinlock.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

#include "status_observer.h"
#include "status_payload.h"

LOG_MODULE_REGISTER(beacon_observer, LOG_LEVEL_INF);

/* Zephyr runs one scan at a time (bt_le_scan_start()), and a split central scans
 * for its halves: whichever of the two starts second gets -EALREADY and hears
 * nothing. CONFIG_ZMK_SPLIT_BLE depends on CONFIG_ZMK_BLE. An assert, not a
 * Kconfig dependency: that would only warn, and link ZMK's blank status screen. */
BUILD_ASSERT(!IS_ENABLED(CONFIG_ZMK_BLE),
             "CONFIG_BEACON_SCREEN needs CONFIG_ZMK_BLE=n: it is for a display, not a keyboard");

#define SCAN_RETRY_MS 1000
#define LOG_PERIOD_MS 60000
/* Payloads further apart than this have a gap between them, not a lost one or
 * two: the receiver's scan pause (ble_receiver.c), or a keyboard out of range or
 * rebooting. The counter wraps at 256 and does not say when a gap's presses
 * came, so the first payload after a gap only sets the new reference, as the
 * very first one does. Five intervals, as sprite_clock.c's MOD_STALE_MS. */
#define KEYS_GAP_MS (5 * BEACON_PAYLOAD_INTERVAL_MS)
/* Between payloads no further apart, a larger difference is a counter starting
 * over (a quick reboot, or a second keyboard in range), not typing: that many
 * presses do not fit. Such a payload only sets the new reference too. */
#define KEYS_DELTA_MAX 32

static const uint8_t payload_prefix[] = {BEACON_PAYLOAD_PREFIX_INIT};

static const struct bt_le_scan_param scan_param = {
    .type = BT_LE_SCAN_TYPE_PASSIVE,
    .options = BT_LE_SCAN_OPT_NONE,
    .interval = BT_GAP_SCAN_FAST_WINDOW,
    .window = BT_GAP_SCAN_FAST_WINDOW,
};

static struct k_spinlock status_lock;
static struct beacon_status status;
/* Under status_lock: the counter byte of the last payload, and the counter
 * restarts dropped so far (a difference above KEYS_DELTA_MAX without a gap)
 * with the last one's difference, for the minute line. */
static uint8_t last_keys;
static uint32_t key_restarts;
static uint8_t key_restart_jump;

/* Valid payloads since the last stats line (logging builds only). */
static atomic_t payload_count;
/* The receiver's request to keep the scan off (beacon_observer_scan_pause). */
static atomic_t scan_paused;

void beacon_status_get(struct beacon_status *out) {
    k_spinlock_key_t key = k_spin_lock(&status_lock);
    *out = status;
    k_spin_unlock(&status_lock, key);
}

static void log_change(struct k_work *work) {
    ARG_UNUSED(work);
    struct beacon_status now;
    beacon_status_get(&now);
    LOG_INF("battery left %u right %u", now.left, now.right);
}

static K_WORK_DEFINE(log_change_work, log_change);

static void log_stats(struct k_work *work);

static K_WORK_DELAYABLE_DEFINE(stats_work, log_stats);

static void log_stats(struct k_work *work) {
    ARG_UNUSED(work);
    k_spinlock_key_t key = k_spin_lock(&status_lock);
    const uint32_t keystrokes = status.keystrokes;
    const uint32_t restarts = key_restarts;
    const uint8_t jump = key_restart_jump;
    k_spin_unlock(&status_lock, key);

    LOG_INF("%ld status payloads in %d s; so far %u keystrokes, %u counter restarts (last jump %u)",
            (long)atomic_set(&payload_count, 0), LOG_PERIOD_MS / 1000, keystrokes, restarts,
            jump);
    k_work_schedule(&stats_work, K_MSEC(LOG_PERIOD_MS));
}

static bool find_payload(struct bt_data *data, void *user_data) {
    const uint8_t **payload = user_data;

    if (data->type != BT_DATA_MANUFACTURER_DATA || data->data_len != BEACON_PAYLOAD_LEN ||
        memcmp(data->data, payload_prefix, sizeof(payload_prefix)) != 0 ||
        data->data[BEACON_PAYLOAD_OFFSET_VERSION] != BEACON_PAYLOAD_VERSION) {
        return true;
    }

    *payload = data->data;
    return false;
}

static void scan_cb(const bt_addr_le_t *addr, int8_t rssi, uint8_t adv_type,
                    struct net_buf_simple *buf) {
    ARG_UNUSED(addr);
    ARG_UNUSED(rssi);
    ARG_UNUSED(adv_type);

    const uint8_t *payload = NULL;
    bt_data_parse(buf, find_payload, &payload);
    if (payload == NULL) {
        return;
    }

    /* payload points into buf, valid only during this callback. */
    const uint8_t left = payload[BEACON_PAYLOAD_OFFSET_LEFT];
    const uint8_t right = payload[BEACON_PAYLOAD_OFFSET_RIGHT];
    const uint8_t keys = payload[BEACON_PAYLOAD_OFFSET_KEYSTROKES];
    const uint8_t modifiers = payload[BEACON_PAYLOAD_OFFSET_MODIFIERS];
    const int64_t now_ms = k_uptime_get();

    k_spinlock_key_t key = k_spin_lock(&status_lock);
    const bool changed = !status.received || status.left != left || status.right != right;
    /* status.last_ms is still the payload's before this one. Modulo 256, as the
     * keyboard counts. */
    const bool counted = status.received && now_ms - status.last_ms <= KEYS_GAP_MS;
    const uint8_t delta = counted ? (uint8_t)(keys - last_keys) : 0;
    if (delta > KEYS_DELTA_MAX) {
        key_restarts++;
        key_restart_jump = delta;
    } else if (delta != 0) {
        status.keystrokes += delta;
        status.key_ms = now_ms;
    }
    last_keys = keys;
    status.received = true;
    status.left = left;
    status.right = right;
    status.modifiers = modifiers;
    status.last_ms = now_ms;
    k_spin_unlock(&status_lock, key);

    if (IS_ENABLED(CONFIG_LOG)) {
        atomic_inc(&payload_count);
        if (changed) {
            k_work_submit(&log_change_work);
        }
    }
}

static void start_scan(struct k_work *work);

static K_WORK_DELAYABLE_DEFINE(start_scan_work, start_scan);

static void start_scan(struct k_work *work) {
    ARG_UNUSED(work);

    if (atomic_get(&scan_paused)) {
        /* Not inside LOG_INF(): without CONFIG_LOG its arguments are not evaluated. */
        int stop_err = bt_le_scan_stop();
        LOG_INF("scan paused (%d)", stop_err);
        ARG_UNUSED(stop_err);
        return;
    }

    int err = bt_le_scan_start(&scan_param, scan_cb);
    if (err == 0 || err == -EALREADY) {
        LOG_INF("scanning");
        return;
    }

    LOG_ERR("scan start failed (%d), retrying in %d ms", err, SCAN_RETRY_MS);
    k_work_schedule(&start_scan_work, K_MSEC(SCAN_RETRY_MS));
}

void beacon_observer_scan_pause(bool pause) {
    atomic_set(&scan_paused, pause);
    k_work_reschedule(&start_scan_work, K_NO_WAIT);
}

static int status_observer_init(void) {
    /* Synchronous: without BT_SETTINGS the stack is ready on return.
     * -EALREADY: another module enabled Bluetooth first; scan anyway. */
    int err = bt_enable(NULL);
    if (err < 0 && err != -EALREADY) {
        LOG_ERR("bt_enable failed: %d", err);
        return err;
    }

    k_work_schedule(&start_scan_work, K_NO_WAIT);
    if (IS_ENABLED(CONFIG_LOG)) {
        k_work_schedule(&stats_work, K_MSEC(LOG_PERIOD_MS));
    }
    return 0;
}

SYS_INIT(status_observer_init, APPLICATION, 50);
