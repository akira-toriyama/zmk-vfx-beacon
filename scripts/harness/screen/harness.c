/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * The status screen of src/prospector_screen.c and src/hp_bar.c, drawn by the
 * LVGL that the firmware has, as docs/screen.svg shows it: a left half at 80 %,
 * a right one at 60 % and the made-up name SPRITE. check.py compares the two.
 *
 * Not drawn is what needs the device or a sprite:
 *   src/sprite.c      It inflates a sprite pack with Zephyr's zlib and writes
 *                     into the display buffer from a draw event, and the
 *                     repository holds no sprite to give it. A stand-in below
 *                     names the row and reports the sprite box, where the
 *                     drawing has a dashed frame.
 *   the panel         Its colours, byte order, orientation, rounded corners,
 *                     tearing and backlight: src/screen_dump.c reads the
 *                     device's own picture, and only an eye sees the panel.
 *
 * Writes to stdout a line "sprite box X Y W H", then the 280x240 pixels as
 * RGB565, two bytes each, the high one first.
 */

#include <stdio.h>
#include <string.h>

#include <lvgl.h>
#include <zephyr/devicetree.h>
#include <zephyr/kernel.h>
#include <zmk/display/status_screen.h>

#include "hp_bar.h"
#include "sprite.h"
#include "status_observer.h"

#define W PANEL_width
#define H PANEL_height
/* CONFIG_LV_Z_VDB_SIZE=30: the device draws bands of 30 % of the screen. */
#define BAND_ROWS (H * 30 / 100)
/* Longer than the refresh period of prospector_screen.c. */
#define STEP_MS 1000

static uint32_t now_ms;
static uint16_t band[W * BAND_ROWS];
static uint8_t panel[W * H * 2];
static lv_area_t sprite_box;

static uint32_t tick(void) {
    return now_ms;
}

int64_t k_uptime_get(void) {
    return now_ms;
}

void beacon_status_get(struct beacon_status *out) {
    *out = (struct beacon_status){.received = true, .left = 80, .right = 60, .last_ms = now_ms};
}

void beacon_sprite_create(lv_obj_t *screen, const lv_area_t *box) {
    static const char name[] = "SPRITE";

    (void)screen;
    sprite_box = *box;
    beacon_hp_bar_set_name(name, strlen(name));
}

static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) {
    const uint16_t *from = (const uint16_t *)pixels;

    for (int32_t y = area->y1; y <= area->y2; y++) {
        for (int32_t x = area->x1; x <= area->x2; x++, from++) {
            panel[2 * (y * W + x)] = *from >> 8;
            panel[2 * (y * W + x) + 1] = *from & 0xFF;
        }
    }
    lv_display_flush_ready(display);
}

int main(void) {
    lv_init();
    lv_tick_set_cb(tick);

    lv_display_t *display = lv_display_create(W, H);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(display, flush);
    lv_display_set_buffers(display, band, NULL, sizeof(band), LV_DISPLAY_RENDER_MODE_PARTIAL);

    lv_screen_load(zmk_display_status_screen());
    now_ms += STEP_MS;
    lv_timer_handler();
    lv_refr_now(display);

    printf("sprite box %d %d %d %d\n", (int)sprite_box.x1, (int)sprite_box.y1,
           (int)lv_area_get_width(&sprite_box), (int)lv_area_get_height(&sprite_box));
    return fwrite(panel, sizeof(panel), 1, stdout) == 1 && fflush(stdout) == 0 ? 0 : 1;
}
