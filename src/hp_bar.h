/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * The status screen's battery readings: one HP bar in a box along the bottom
 * (hp_bar.c). The box's height is a compile-time constant so that the sprite
 * box above it is known at build time. Display work queue only: LVGL is not
 * thread-safe here (LV_USE_OS=0).
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <lvgl.h>
#include <zephyr/sys/util.h>

#include "font_pkmn.h"
#include "status_observer.h"

/* The name row exists with an embedded sprite that has a name, or with the
 * receiver, whose packs name themselves (Kconfig BEACON_HP_BAR_NAME_ROW); the
 * text comes from the pack being played (sprite.c, beacon_hp_bar_set_name). */
#define BEACON_HP_BAR_NAME_ROW IS_ENABLED(CONFIG_BEACON_HP_BAR_NAME_ROW)

/* The box's distance from the panel's side and bottom edges: the panel's
 * corners are rounded, and a box 2 px from the edge lost its own corners. */
#define BEACON_HP_BAR_MARGIN_PX 12
/* One row ("HP" and the bar), or the name's row above it: the border, the
 * name line BEACON_HP_BAR_NAME_Y px inside it (the katakana font's, its top
 * BEACON_FONT_PKMN_ABOVE_CELL px the dakuten rows; an ASCII name's unscii
 * cell sits level with the katakana cell), BEACON_HP_BAR_NAME_GAP_PX, the HP
 * row's 16 px cell at BEACON_HP_BAR_ROW_Y, 2 px, the border. hp_bar.c places
 * the rows. */
#define BEACON_HP_BAR_NAME_Y 5
#define BEACON_HP_BAR_NAME_GAP_PX 6
#define BEACON_HP_BAR_ROW_Y                                                                        \
    (BEACON_HP_BAR_NAME_ROW                                                                        \
         ? BEACON_HP_BAR_NAME_Y + BEACON_FONT_PKMN_LINE_H + BEACON_HP_BAR_NAME_GAP_PX               \
         : 6)
#define BEACON_HP_BAR_BOX_H (2 + BEACON_HP_BAR_ROW_Y + 16 + 2 + 2)
/* The first panel row the box covers. */
#define BEACON_HP_BAR_TOP(screen_h) ((screen_h) - BEACON_HP_BAR_MARGIN_PX - BEACON_HP_BAR_BOX_H)

/* Creates the box in parent, showing no reading. Call once. */
void beacon_hp_bar_create(lv_obj_t *parent, int32_t screen_w);

/* Shows the observer's state; fresh is whether a payload arrived recently
 * enough to trust it. Returns whether anything shown changed. */
bool beacon_hp_bar_show(const struct beacon_status *now, bool fresh);

/* The name row's text: the first SPRITE_PACK_NAME_LEN bytes of name (len bytes
 * of UTF-8, not NUL-terminated; sprite_pack_name() never returns more),
 * copied, in unscii 16 when all of it is printable ASCII and in the katakana
 * font when all of it is katakana; any other text, like 0 bytes, clears it.
 * Nothing without the row. */
void beacon_hp_bar_set_name(const char *name, size_t len);
