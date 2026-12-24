/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * The sprite room (sprite_room.h), erased and written through the nRF flash
 * driver and read in place.
 *
 * - While Bluetooth is up the driver takes its slots between radio events
 *   (SOC_FLASH_NRF_RADIO_SYNC_TICKER), and a page erase halts the CPU:
 *   SOC_FLASH_NRF_PARTIAL_ERASE cuts it into 3 ms slices, without which an
 *   erase of more than about 46 pages (about 86 ms each) outlasts the 4 s
 *   supervision timeout of the receiver's link (ble_receiver.c).
 * - CONFIG_BEACON_SPRITE_ROOM_RESET_ON_START erases the whole room at every
 *   boot, before Bluetooth comes up (status_observer.c, SYS_INIT APPLICATION
 *   50), so no link can drop, and before ZMK's display starts (main()), so the
 *   player finds no pack, one that stops the device included. The backlight
 *   and USB come up after it.
 */

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include "sprite_pack.h"
#include "sprite_room.h"

BUILD_ASSERT(IS_ENABLED(CONFIG_SOC_FLASH_NRF_PARTIAL_ERASE),
             "the room's erase must run in slices, or a long erase drops the connection (sprite_room.c)");

#define ROOM_MEM DT_MEM_FROM_FIXED_PARTITION(DT_NODELABEL(sprite_partition))
#define ROOM_OFFSET FIXED_PARTITION_OFFSET(sprite_partition)
/* A call that ends inside one of the driver's radio-synced slots: 64 words take
 * about 3 ms of its 7.5, after 1.7 for the radio to stop. The driver slices a
 * longer write itself, but times each slice's 7.5 ms from the slice's own
 * start, so the slice runs past the end of its slot. */
#define FLASH_WRITE_SIZE 256

BUILD_ASSERT(ROOM_OFFSET % SPRITE_ROOM_PAGE == 0 && SPRITE_ROOM_SIZE % SPRITE_ROOM_PAGE == 0,
             "the sprite room is erased by the page (sprite_room.c)");
/* beacon_sprite_room() reads at CONFIG_FLASH_BASE_ADDRESS, where only the
 * chosen zephyr,flash is mapped. The partition's memory node:
 * DT_MTD_FROM_FIXED_PARTITION() is the flash controller. An external chip's
 * partition has none, and DT_SAME_NODE() does not compile on an invalid node. */
BUILD_ASSERT(COND_CODE_1(DT_NODE_EXISTS(ROOM_MEM),
                         (DT_SAME_NODE(ROOM_MEM, DT_CHOSEN(zephyr_flash))), (0)),
             "sprite_partition must lie in the SoC's own flash: the player reads it in place (sprite_room.c)");

static const struct device *const flash = FIXED_PARTITION_DEVICE(sprite_partition);

const uint8_t *beacon_sprite_room_pack(size_t *avail) {
    uint32_t total;

    *avail = SPRITE_ROOM_SIZE;
    return sprite_pack_valid(beacon_sprite_room(), SPRITE_ROOM_SIZE, &total) ? beacon_sprite_room()
                                                                            : NULL;
}

int beacon_sprite_room_erase(size_t len) {
    return flash_erase(flash, ROOM_OFFSET, ROUND_UP(len, SPRITE_ROOM_PAGE));
}

/* Stops at the first error: a write that timed out has already held the
 * caller's thread, the BT RX queue, for the driver's half minute. */
int beacon_sprite_room_write(size_t at, const uint8_t *data, size_t len) {
    int err = 0;

    for (size_t off = 0; off < len && err == 0; off += FLASH_WRITE_SIZE) {
        err = flash_write(flash, ROOM_OFFSET + at + off, data + off,
                          MIN(FLASH_WRITE_SIZE, len - off));
    }
    return err;
}

#if IS_ENABLED(CONFIG_BEACON_SPRITE_ROOM_RESET_ON_START)
LOG_MODULE_REGISTER(beacon_sprite_room, CONFIG_BEACON_LOG_LEVEL);

/* The first page goes first, and with it the pack's header: after an error the
 * old pack plays only when nothing was erased. */
static int reset_on_start(void) {
    const uint32_t start = k_uptime_get_32();
    const int err = beacon_sprite_room_erase(SPRITE_ROOM_SIZE);

    if (err != 0) {
        LOG_ERR("sprite room: the erase at boot failed (%d)", err);
    } else {
        LOG_INF("sprite room: %u pages erased at boot in %u ms",
                (unsigned int)(SPRITE_ROOM_SIZE / SPRITE_ROOM_PAGE), k_uptime_get_32() - start);
    }
    return 0;
}

SYS_INIT(reset_on_start, APPLICATION, 49);
#endif
