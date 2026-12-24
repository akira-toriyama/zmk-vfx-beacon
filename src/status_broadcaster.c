// measurement only: a comment
/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * Status broadcaster for the device that runs a keyboard's keymap (a keyboard
 * that is not a split, or a split's central: a dongle or a central half): the
 * payload of status_payload.h on a second advertising set next to ZMK's own
 * connectable one. Legacy PDU, non-connectable, non-scannable
 * (ADV_NONCONN_IND) with the payload in its AD, so the Prospector Dongle's
 * observer receives it with a passive scan. The controller sends its payload
 * every BEACON_PAYLOAD_INTERVAL_MS; the tick looks as often, and at once after
 * a key press, whether it changed, and hands the controller only a new one. The
 * AD is the manufacturer data alone, with no Flags: a broadcaster is not
 * discoverable, and the Flags type is required only of a connectable
 * advertisement (Core Specification Supplement, Part A, 1.3).
 *
 * - CONFIG_BT_EXT_ADV: the host then shares one pool of
 *   CONFIG_BT_EXT_ADV_MAX_ADV_SET sets between ZMK's legacy bt_le_adv_start()
 *   and bt_le_ext_adv_create(): one each, the default that Kconfig gives the
 *   pool, and one more for each set that another module creates. The legacy
 *   API keeps working (the host translates it to the extended HCI commands)
 *   but for one call of ZMK's, the next point.
 * - ZMK's advertising after a connection: a connection ends ZMK's set, and
 *   ZMK's connected callback (app/src/ble.c) starts it again when the host
 *   that connected is not the selected profile's. Under CONFIG_BT_EXT_ADV the
 *   host still holds the ended set during that callback
 *   (bt_hci_le_adv_set_terminated(), adv.c), so bt_le_adv_start() returns
 *   -EALREADY, ZMK logs "Advertising failed to start" and does not try again
 *   before a disconnect, a pairing or a change of profile: the selected
 *   profile's host could not find the keyboard. restart_zmk_adv() has ZMK
 *   look at its advertising once more after the callback. ZMK's log line
 *   stays.
 * - Creation time: the set is created from a settings commit handler at
 *   commit priority 1, which runs on the main thread inside ZMK's
 *   settings_load() (app/src/main.c) after every priority-0 commit: 'bt' has
 *   set BT_DEV_READY and the identity (before it, create returns -EAGAIN) and
 *   ZMK's 'ble' has made its first bt_le_adv_start(). The handler only kicks
 *   the work queue below. It is registered after bt_enable() (ZMK: APPLICATION
 *   50), whose settings_init() drops earlier dynamic handlers. Without
 *   CONFIG_SETTINGS nothing commits, and without CONFIG_ZMK_BLE nothing calls
 *   bt_enable(), hence the Kconfig dependencies.
 * - Creation under k_sched_lock(): the host's adv_new() (zephyr
 *   subsys/bluetooth/host/adv.c) takes the first free set of the pool without a
 *   lock, and ZMK's bt_le_adv_start() calls it again whenever its own set has
 *   ended (after a disconnect, a change of profile, restart_zmk_adv()). With
 *   the scheduler locked no thread runs between that test and the claim; while
 *   the create waits for the controller the others run. The other way round,
 *   this thread's priority is too low to interrupt ZMK's call.
 * - Own work queue, at the lowest application priority: while somebody types,
 *   the tick sends a synchronous HCI command (bt_le_ext_adv_set_data()) with
 *   every key press. On the system work queue, where ZMK processes the key
 *   events, the host would send it in place and wait there for the controller
 *   (hci_core.c, bt_hci_cmd_send_sync()). A few such calls a connection may run
 *   there: ZMK's own advertising (app/src/ble.c), the observer's scan
 *   (status_observer.c) and the receiver's advertising (ble_receiver.c) do.
 * - Address: a per-set non-resolvable private address, generated at start
 *   and never rotated (no BT_PRIVACY). The observer does not look at it.
 * - On any failure the set is deleted and recreated 500 ms later, so a retry
 *   never updates a set that never advertised. Once up, only set_data runs.
 *   An update that arrives before the previous one went on air replaces it
 *   (CONFIG_BT_CTLR_ADV_DATA_BUF_MAX=1); that is expected.
 * - Batteries: two bytes, left and right (status_payload.h). The device's own
 *   level goes into the one BEACON_OWN_BATTERY names (OWN_BYTE), from
 *   zmk_battery_state_changed, which ZMK raises from its low-priority work
 *   queue at the first sample after boot and at every later one that changes
 *   the level (sampling pauses while the device is idle). A split central's
 *   peripherals fill the other bytes in slot order, slot 0 first
 *   (peripheral_byte()), from zmk_peripheral_battery_state_changed, which ZMK
 *   raises only with CONFIG_ZMK_SPLIT_BLE_CENTRAL_BATTERY_LEVEL_FETCHING: a
 *   read after every (re)connect, each Battery Level notification of the
 *   half, and 0 on disconnect. ZMK defines both events only with
 *   CONFIG_ZMK_BATTERY_REPORTING (its battery_state_changed.c), so without
 *   it the listener takes neither and every byte stays 0. The payload goes
 *   out from the first start, with 0 for a level not reported yet (the
 *   observer shows "--" for 0). The fetching is not asserted: the key presses
 *   and the modifiers work without it, and a central that takes a Bluetooth
 *   host may leave it off for zmk#3522, the option's unchecked write at the
 *   host's disconnect (README).
 * - Keystrokes: every key press counts once, either half's on a split, at
 *   the press (zmk_position_state_changed, which a split central raises for
 *   its halves' keys as for its own), and kicks the tick, so the new count is
 *   on air at the next advertising event, at most one interval (plus the
 *   controller's random delay of up to 10 ms) after the press instead of up
 *   to two. This listener is linked before ZMK's own (a module's sources
 *   precede app/ in zmk.map), so it sees a press before a hold-tap or a combo
 *   captures or consumes it. combo.c release_pressed_keys() raises the second
 *   and later captured presses again from the first listener
 *   (ZMK_EVENT_RAISE), as many as the keymap's largest combo has keys, and
 *   again when it had captured them again. key_state_press() tells them by
 *   their timestamps: ZMK stamps a press once, as it raises it on the system
 *   work queue (physical_layouts.c for the device's own keys, split/central.c
 *   for a half's), and a press raised again keeps its stamp. A press during
 *   the tick's own set_data queues one more run (a running work item may be
 *   resubmitted, zephyr kernel/work.c submit_to_queue_locked()). Until the set
 *   advertises the kick is skipped: the set is created from the commit (above),
 *   and a failed start retries at RETRY_MS, not at typing rate.
 * - Modifiers: the modifier keys of zmk_keycode_state_changed (a modifier
 *   key, a mod-tap's hold, a sticky key, and the explicit LS(LCTRL) kind;
 *   not the implicit modifiers of LS(A)) go into the payload once confirmed
 *   as held, for a minimum time each (key_state.c). The tick is kicked when
 *   the payload's modifiers change: at a confirmation, at a release and at the
 *   end of a released one's minimum time, which modifiers_work times.
 *   key_state.c counts the keycodes that hold a modifier, which works because
 *   this listener gets each of ZMK's keycode events once: a sticky key and a
 *   hold-tap raise one again from their own place in the list, behind it.
 * - Threads: ZMK raises the events of keys on the system work queue, and some
 *   on Zephyr's input thread, which that queue interrupts: the keycodes of a
 *   behavior that an input processor invokes (zmk,input-processor-behaviors),
 *   and the presses that a combo raises again after a hold-tap invoked there
 *   held them back (both read from ZMK's code). keys_lock covers the state of
 *   the keys from the event to the timer that follows from it. The tick runs on
 *   its own queue and reads atomics.
 */

#include <errno.h>
#include <stdint.h>
#include <string.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gap.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/spinlock.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

#include <zmk/ble.h>
#include <zmk/event_manager.h>
#include <zmk/events/battery_state_changed.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/hid.h>
#include <zmk/keys.h>
#include <zmk/matrix.h>

#include "key_state.h"
#include "status_payload.h"

LOG_MODULE_REGISTER(beacon_broadcaster, CONFIG_BEACON_LOG_LEVEL);

BUILD_ASSERT(CONFIG_BT_EXT_ADV_MAX_ADV_SET >= 2,
             "CONFIG_BT_EXT_ADV_MAX_ADV_SET must be at least 2: ZMK's own advertising "
             "takes one set and the broadcaster another");

#define RETRY_MS 500
#define LOG_PERIOD_MS 60000
/* From a connection to ZMK's second start, and between tries. The first try
 * was enough at every connection simulated (scripts/ble-sim). */
#define ZMK_ADV_RESTART_MS 100
#define STACK_SIZE 1536
/* The payload's battery bytes: [0] the left, [1] the right (header). */
#define BATTERY_BYTES 2
#if IS_ENABLED(CONFIG_BEACON_OWN_BATTERY_LEFT)
#define OWN_BYTE 0
#elif IS_ENABLED(CONFIG_BEACON_OWN_BATTERY_RIGHT)
#define OWN_BYTE 1
#endif

static uint8_t payload[BEACON_PAYLOAD_LEN] = {
    BEACON_PAYLOAD_PREFIX_INIT,
    [BEACON_PAYLOAD_OFFSET_VERSION] = BEACON_PAYLOAD_VERSION,
    [BEACON_PAYLOAD_OFFSET_CHANNEL] = CONFIG_BEACON_CHANNEL,
};
static const struct bt_data ad[] = {
    BT_DATA(BT_DATA_MANUFACTURER_DATA, payload, sizeof(payload)),
};
/* The payload that the controller has. */
static uint8_t sent[BEACON_PAYLOAD_LEN];

static const struct bt_le_adv_param adv_param =
    BT_LE_ADV_PARAM_INIT(BT_LE_ADV_OPT_NONE, BT_GAP_MS_TO_ADV_INTERVAL(BEACON_PAYLOAD_INTERVAL_MS),
                         BT_GAP_MS_TO_ADV_INTERVAL(BEACON_PAYLOAD_INTERVAL_MS), NULL);

static K_THREAD_STACK_DEFINE(bcast_stack, STACK_SIZE);
static struct k_work_q bcast_q;

static struct bt_le_ext_adv *adv;

/* Written by the listener on the threads that raise ZMK's battery events,
 * read on bcast_q. */
static atomic_t battery[BATTERY_BYTES];
/* Key presses since boot; the payload carries the low byte. */
static atomic_t keystrokes;
/* Set once the set advertises: from then on a press may kick the tick. */
static atomic_t advertising;

static uint8_t newest_positions[KEY_STATE_POSITION_BYTES(ZMK_KEYMAP_LEN)];
/* Which presses count and which modifiers show, under keys_lock (header,
 * "Threads"). */
static struct key_state keys = {
    .newest_positions = newest_positions,
    .position_count = ZMK_KEYMAP_LEN,
};
/* The newest keycode pressed that is no modifier, as a HID usage, until such a
 * keycode is released: 0 then. */
static uint32_t letter;
static struct k_spinlock keys_lock;
/* keys.modifiers for the tick, which runs on bcast_q. */
static atomic_t modifiers;

/* For the minute line: the updates since the last one, the start failures since
 * boot. */
static atomic_t updates_ok;
static atomic_t updates_err;
static atomic_t start_failures;

static void fill_payload(void) {
    payload[BEACON_PAYLOAD_OFFSET_LEFT] = (uint8_t)atomic_get(&battery[0]);
    payload[BEACON_PAYLOAD_OFFSET_RIGHT] = (uint8_t)atomic_get(&battery[1]);
    payload[BEACON_PAYLOAD_OFFSET_KEYSTROKES] = (uint8_t)atomic_get(&keystrokes);
    payload[BEACON_PAYLOAD_OFFSET_MODIFIERS] = (uint8_t)atomic_get(&modifiers);
}

static int send_payload(void) {
    int err = bt_le_ext_adv_set_data(adv, ad, ARRAY_SIZE(ad), NULL, 0);
    if (!err) {
        memcpy(sent, payload, sizeof(sent));
    }
    return err;
}

static int start_set(void) {
    if (!bt_is_ready()) {
        return -EAGAIN;
    }

    k_sched_lock();
    int err = bt_le_ext_adv_create(&adv_param, NULL, &adv);
    k_sched_unlock();
    if (err) {
        LOG_ERR("create failed (%d)", err);
        adv = NULL;
        atomic_inc(&start_failures);
        return err;
    }

    fill_payload();
    err = send_payload();
    if (!err) {
        err = bt_le_ext_adv_start(adv, BT_LE_EXT_ADV_START_DEFAULT);
    }
    if (err) {
        LOG_ERR("first set_data/start failed (%d)", err);
        int del = bt_le_ext_adv_delete(adv);
        if (del) {
            LOG_ERR("delete failed (%d)", del);
        }
        adv = NULL;
        atomic_inc(&start_failures);
        return err;
    }

    atomic_set(&advertising, 1);
    LOG_INF("advertising every %d ms", BEACON_PAYLOAD_INTERVAL_MS);
    return 0;
}

static void tick(struct k_work *work);

static K_WORK_DELAYABLE_DEFINE(tick_work, tick);

static void tick(struct k_work *work) {
    ARG_UNUSED(work);

    if (adv == NULL) {
        if (start_set() != 0) {
            k_work_reschedule_for_queue(&bcast_q, &tick_work, K_MSEC(RETRY_MS));
            return;
        }
    } else {
        fill_payload();
        if (memcmp(payload, sent, sizeof(sent)) != 0) {
            atomic_inc(send_payload() ? &updates_err : &updates_ok);
        }
    }

    k_work_reschedule_for_queue(&bcast_q, &tick_work, K_MSEC(BEACON_PAYLOAD_INTERVAL_MS));
}

static void log_stats(struct k_work *work);

static K_WORK_DELAYABLE_DEFINE(stats_work, log_stats);

static void log_stats(struct k_work *work) {
    ARG_UNUSED(work);
    /* Not inside LOG_INF(): when a runtime filter leaves the line out, its
     * arguments are not evaluated. */
    const long ok = (long)atomic_set(&updates_ok, 0);
    const long failed = (long)atomic_set(&updates_err, 0);

    LOG_INF("%s, %ld updates ok, %ld failed in %d s; so far %ld start failures, %lu keystrokes, "
            "%lu modifiers confirmed; battery %u/%u",
            adv != NULL ? "advertising" : "not advertising", ok, failed, LOG_PERIOD_MS / 1000,
            (long)atomic_get(&start_failures), (unsigned long)atomic_get(&keystrokes),
            (unsigned long)keys.confirmations, (unsigned int)atomic_get(&battery[0]),
            (unsigned int)atomic_get(&battery[1]));
    k_work_schedule(&stats_work, K_MSEC(LOG_PERIOD_MS));
}

static void restart_zmk_adv(struct k_work *work);

/* On the system work queue, where ZMK itself updates its advertising after a
 * disconnect: its ble.c has no lock. */
static K_WORK_DELAYABLE_DEFINE(zmk_adv_work, restart_zmk_adv);

static void restart_zmk_adv(struct k_work *work) {
    ARG_UNUSED(work);

    /* The public call that ends in ZMK's update_advertising(): the name is the
     * one the device has, so nothing else changes. */
    if (zmk_ble_set_device_name((char *)bt_get_name()) == -EALREADY) {
        /* The host still holds the ended set. */
        k_work_schedule(&zmk_adv_work, K_MSEC(ZMK_ADV_RESTART_MS));
    }
}

static void host_connected(struct bt_conn *conn, uint8_t err) {
    struct bt_conn_info info;

    ARG_UNUSED(err);
    /* A split central's halves connect in the other role. */
    if (bt_conn_get_info(conn, &info) == 0 && info.role == BT_CONN_ROLE_PERIPHERAL) {
        k_work_reschedule(&zmk_adv_work, K_MSEC(ZMK_ADV_RESTART_MS));
    }
}

BT_CONN_CB_DEFINE(beacon_broadcaster_conn_cb) = {
    .connected = host_connected,
};

static int on_commit(void) {
    k_work_reschedule_for_queue(&bcast_q, &tick_work, K_NO_WAIT);
    return 0;
}

static int on_set(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg) {
    ARG_UNUSED(name);
    ARG_UNUSED(len);
    ARG_UNUSED(read_cb);
    ARG_UNUSED(cb_arg);
    return 0;
}

static struct settings_handler commit_handler = {
    .name = "beacon",
    .h_set = on_set,
    .h_commit = on_commit,
};

static int status_broadcaster_init(void) {
    k_work_queue_init(&bcast_q);
    k_work_queue_start(&bcast_q, bcast_stack, K_THREAD_STACK_SIZEOF(bcast_stack),
                       K_LOWEST_APPLICATION_THREAD_PRIO, NULL);
    k_thread_name_set(&bcast_q.thread, "beacon_bcast");
    if (IS_ENABLED(CONFIG_BEACON_LOG_INF)) {
        k_work_schedule(&stats_work, K_MSEC(LOG_PERIOD_MS));
    }
    return settings_register_with_cprio(&commit_handler, 1);
}

/* After ZMK's bt_enable() at APPLICATION 50. */
SYS_INIT(status_broadcaster_init, APPLICATION, 90);

static void kick(void) {
    if (atomic_get(&advertising)) {
        k_work_reschedule_for_queue(&bcast_q, &tick_work, K_NO_WAIT);
    }
}

static void modifiers_due(struct k_work *work);

static K_WORK_DELAYABLE_DEFINE(modifiers_work, modifiers_due);

/* With keys_lock held. */
static void follow_up(struct key_state_due due) {
    if (due.refresh) {
        atomic_set(&modifiers, keys.modifiers);
        kick();
    }
    if (due.timer_ms >= 0) {
        k_work_reschedule(&modifiers_work, K_MSEC(due.timer_ms));
    }
}

static void modifiers_due(struct k_work *work) {
    ARG_UNUSED(work);

    k_spinlock_key_t key = k_spin_lock(&keys_lock);
    follow_up(key_state_timer(&keys, k_uptime_get()));
    k_spin_unlock(&keys_lock, key);
}

/* The modifier bits a keycode event holds or releases: a modifier key's own
 * (its usage id, LEFTCONTROL..RIGHT_GUI, maps to bit 0..7, which hid.c does the
 * same way; the event's explicit_modifiers carry only the LS(x)-style ones). */
static uint8_t event_mods(const struct zmk_keycode_state_changed *ev) {
    uint8_t mods = ev->explicit_modifiers;

    if (is_mod(ev->usage_page, ev->keycode)) {
        mods |= BIT(ev->keycode - HID_USAGE_KEY_KEYBOARD_LEFTCONTROL);
    }
    return mods;
}

/* With keys_lock held. ZMK is still handling the letter's keycode while the HID
 * report does not have it: the sticky keys' listener, which presses a lazy one's
 * modifier, comes before hid_listener.c, which fills the report. The events
 * alone do not tell. A tap-dance that the next key's press decides presses its
 * letter with that press's timestamp, just before that key's own keycode.
 * The report misleads in two cases (read from ZMK's code). It has a letter that
 * another key already holds, so that letter's lazy modifier waits its 0.2 s. It
 * can lack a letter still held (no free slot, or cleared as the output changes),
 * so a modifier pressed then shows at once. */
static struct key_state_due keycode_changed(const struct zmk_keycode_state_changed *ev) {
    const uint8_t mods = event_mods(ev);
    const bool for_letter = mods != 0 && ev->state && letter != 0 && !zmk_hid_is_pressed(letter);

    if (mods == 0) {
        letter = ev->state ? ZMK_HID_USAGE(ev->usage_page, ev->keycode) : 0;
    }
    return key_state_keycode(&keys, mods, ev->state, for_letter, k_uptime_get());
}

#if IS_ENABLED(CONFIG_ZMK_BATTERY_REPORTING)
/* The byte a peripheral's slot fills, -1 for none: the bytes the device's own
 * level leaves, in slot order (header). */
static int peripheral_byte(uint8_t source) {
#ifdef OWN_BYTE
    return source == 0 ? 1 - OWN_BYTE : -1;
#else
    return source < BATTERY_BYTES ? source : -1;
#endif
}
#endif

static bool press_counts(const struct zmk_position_state_changed *pos) {
    k_spinlock_key_t key = k_spin_lock(&keys_lock);
    const bool counts = key_state_press(&keys, pos->position, pos->timestamp);
    k_spin_unlock(&keys_lock, key);
    return counts;
}

static int event_listener(const zmk_event_t *eh) {
    const struct zmk_keycode_state_changed *kc = as_zmk_keycode_state_changed(eh);
    if (kc != NULL) {
        k_spinlock_key_t key = k_spin_lock(&keys_lock);
        follow_up(keycode_changed(kc));
        k_spin_unlock(&keys_lock, key);
        return ZMK_EV_EVENT_BUBBLE;
    }

#if IS_ENABLED(CONFIG_ZMK_BATTERY_REPORTING)
#ifdef OWN_BYTE
    const struct zmk_battery_state_changed *own = as_zmk_battery_state_changed(eh);
    if (own != NULL) {
        atomic_set(&battery[OWN_BYTE], own->state_of_charge);
        return ZMK_EV_EVENT_BUBBLE;
    }
#endif

    const struct zmk_peripheral_battery_state_changed *bat =
        as_zmk_peripheral_battery_state_changed(eh);
    if (bat != NULL) {
        const int byte = peripheral_byte(bat->source);

        if (byte >= 0) {
            atomic_set(&battery[byte], bat->state_of_charge);
        }
        return ZMK_EV_EVENT_BUBBLE;
    }
#endif

    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);
    if (pos != NULL && pos->state && press_counts(pos)) {
        atomic_inc(&keystrokes);
        kick();
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(beacon_broadcaster, event_listener);
#if IS_ENABLED(CONFIG_ZMK_BATTERY_REPORTING)
#ifdef OWN_BYTE
ZMK_SUBSCRIPTION(beacon_broadcaster, zmk_battery_state_changed);
#endif
ZMK_SUBSCRIPTION(beacon_broadcaster, zmk_peripheral_battery_state_changed);
#endif
ZMK_SUBSCRIPTION(beacon_broadcaster, zmk_position_state_changed);
ZMK_SUBSCRIPTION(beacon_broadcaster, zmk_keycode_state_changed);
