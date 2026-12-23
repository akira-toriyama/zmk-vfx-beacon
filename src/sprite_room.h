/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * The sprite room (CONFIG_BEACON_SPRITE_RECEIVE, sprite_room.c): the flash
 * partition labelled sprite_partition, which holds the pack received last.
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#include <zephyr/storage/flash_map.h>

#define SPRITE_ROOM_SIZE FIXED_PARTITION_SIZE(sprite_partition)
#define SPRITE_ROOM_PAGE 4096

/* The room's first byte. Memory-mapped flash: readable from any thread,
 * unchanged until an erase or a write below. */
static inline const uint8_t *beacon_sprite_room(void) {
    return (const uint8_t *)(CONFIG_FLASH_BASE_ADDRESS + FIXED_PARTITION_OFFSET(sprite_partition));
}

/* The pack in the room when it is whole (sprite_pack_valid()), else NULL;
 * *avail the room's readable length. */
const uint8_t *beacon_sprite_room_pack(size_t *avail);

/* Erases the pages of the room's first len bytes and returns after the last
 * one: 0, or the flash driver's error (negative), which leaves the pages after
 * the failed one as they were. Nothing may read the room meanwhile. */
int beacon_sprite_room_erase(size_t len);

/* Writes len bytes of data, a multiple of 4 as `at` is, to erased flash from
 * the room's byte `at` on: 0, or the flash driver's error (negative), at which
 * it stops. */
int beacon_sprite_room_write(size_t at, const uint8_t *data, size_t len);
