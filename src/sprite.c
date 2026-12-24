/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * The status screen's sprite: a sprite pack (sprite_pack.h; the GIF named by
 * CONFIG_BEACON_SPRITE_GIF is converted at build time, CMakeLists.txt, and the
 * receiver brings others into the sprite room, ble_receiver.c), decoded
 * picture by picture into a packed canvas and drawn by blit() straight into
 * the display buffer, scaled by nearest neighbour to the largest size of its
 * proportions that fits its box. An own player and an own draw rather than
 * lv_gif and lv_image: the widget invalidates on every frame even when nothing
 * changed, has no tempo control, and its software transform cost about 70 of
 * the 105 ms a render took; and an own format rather than the GIF
 * (docs/sprite-pack.md): no decode to move between frames, the repeated
 * pictures stored once, and at most 2 bytes a pixel of the pool (about 1 at
 * 4 bits a pixel) instead of 5 plus a 16 KiB LZW cache.
 *
 * - The pack is memory that stays readable and unchanged while shown: the
 *   embedded array, or the room's flash until the receiver erases it (it
 *   freezes the sprite first). At creation the room's pack comes first when
 *   it is whole, then the embedded one; a received pack replaces either.
 *   After a failed transfer, or in place of a received pack that does not
 *   open or that breaks while it plays, the embedded one plays, or nothing.
 *   The pool holds one block for the animation with the largest canvas in
 *   the file: that canvas (stride x height bytes, 4 or 8 bits a pixel) and
 *   the decoded picture 0, the dictionary every other picture inflates
 *   against. The front animation plays while no modifier is held on the
 *   keyboard and the back one, when the file has it, while one is
 *   (status_observer.h modifiers: only those the keyboard confirmed as held;
 *   sprite_clock_side()). A switch decodes the other animation's dictionary
 *   and starts it from its first frame, the frames still queued dropped. Both
 *   are drawn at one scale, the largest at which both fit the box
 *   (set_scale()), so a switch changes the drawing's size, not its pixels'.
 *   The pack's name goes to the HP bar (hp_bar.h).
 * - The sprite's object and timer exist while a pack is open: a build
 *   without an embedded pack shows nothing until one is received.
 * - Every frame names a picture, so the player never decodes to move: every
 *   TICK_MS the clock (sprite_clock.c) moves the frame index, by the tempo or
 *   by the key presses, and the player decodes once, the frame that is due
 *   now, when its picture is not the canvas's. The sprite's object is
 *   invalidated once when the picture changed. LV_EVENT_RENDER_READY clears
 *   render_pending, on which the presses' frames wait.
 * - Screen off (screen_off.h): while the screen is dark the tempo and the key
 *   presses decode nothing (sprite_clock.c). A switch to the other side and a
 *   new pack still decode, so the dark screen holds what it shows once lit,
 *   and a screen dump draws it.
 * - Drawing: blit() runs on LV_EVENT_DRAW_MAIN of a plain, transparent object
 *   and writes RGB565 into the layer's buffer for the clip area. It relies on
 *   the screen's fill having landed there, which takes three conditions: no
 *   LVGL OS (asserted), the sprite is the screen's first child, and the screen
 *   renders through no layer. The layer's format follows the panel's pixel
 *   format (Zephyr's lvgl_display.c), which the build cannot check: it asserts
 *   LV_COLOR_DEPTH_16, and blit() draws nothing into a layer that is not
 *   RGB565. A pixel's value indexes lut (RGB565, built from the palette); 0 is
 *   skipped and shows the screen's black.
 * - Frozen (beacon_sprite_freeze(), the receiver about to erase the room):
 *   the canvas stays as it is and nothing is decoded until the next
 *   beacon_sprite_show().
 * - Display work queue only (LV_USE_OS=0): creation, the timer, the draw
 *   event, show and freeze.
 * - Opening a pack decodes what its first frame needs. A later picture that
 *   does not inflate (tools/sprite_pack.py makes no such pack) ends the pack
 *   when it comes up (drop_pack()); the rest of the screen stays. The room's
 *   pack is still whole by its CRC-32, so every boot plays it again up to that
 *   picture, until a transfer replaces it.
 */

#include <stdint.h>
#include <string.h>

#include <lvgl.h>
#include <lvgl_mem.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include "hp_bar.h"
#if IS_ENABLED(CONFIG_BEACON_SCREEN_OFF)
#include "screen_off.h"
#endif
#include "sprite.h"
#include "sprite_clock.h"
#include "sprite_pack.h"
#if IS_ENABLED(CONFIG_BEACON_SPRITE_RECEIVE)
#include "sprite_room.h"
#endif
#include "status_observer.h"

LOG_MODULE_REGISTER(beacon_sprite, CONFIG_BEACON_LOG_LEVEL);

BUILD_ASSERT(LV_USE_OS == LV_OS_NONE,
             "blit() writes into the layer buffer directly; with an OS the fill of the screen could "
             "land later (sprite.c)");
BUILD_ASSERT(IS_ENABLED(CONFIG_LV_COLOR_DEPTH_16),
             "the sprite is drawn as RGB565 only: set CONFIG_LV_COLOR_DEPTH_16=y (sprite.c)");
/* open_file() checks a pack against CONFIG_LV_Z_MEM_POOL_SIZE. On the C
 * library's heap that is the size of no pool: a shield's default stays in it,
 * and a conf line's value does not. */
BUILD_ASSERT(IS_ENABLED(CONFIG_LV_Z_MEM_POOL_SYS_HEAP),
             "the sprite player checks its canvas against the size of the LVGL pool: set "
             "CONFIG_LV_Z_MEM_POOL_SYS_HEAP=y (sprite.c)");

#define TICK_MS 10
#define LOG_PERIOD_MS 60000

#if IS_ENABLED(CONFIG_BEACON_SPRITE_EMBEDDED)
static const uint8_t sprite_embedded[] = {
#include <beacon_sprite_pack.inc>
};
#endif

static struct {
    /* The pack being played, NULL while none is open, and its length. */
    const uint8_t *file;
    uint32_t total;
    struct sprite_pack_anim anim;
    uint8_t side;
    uint8_t sides;
    /* The scale every animation of the file is drawn at, as a fraction
     * (set_scale()); at least 1, as the box holds each canvas at 1x. */
    int32_t scale_num;
    int32_t scale_den;
    /* One pool block: the canvas, then the dictionary, `buffer` bytes each. */
    uint8_t *canvas;
    uint8_t *dict;
    size_t buffer;
    uint16_t lut[256];
    struct sprite_clock clock;
    /* The picture in the canvas, and the picture last invalidated for. */
    uint16_t picture;
    uint16_t shown;
    lv_obj_t *screen;
    lv_area_t box;
    /* Both exist while a pack is open. */
    lv_obj_t *obj;
    lv_timer_t *timer;
    bool render_pending;
    bool frozen;
    uint32_t decoded;
    uint32_t decode_us;
    uint32_t decode_max_us;
    uint32_t presses;
    uint32_t stepped;
    uint32_t dropped;
    uint32_t invalidated;
    uint32_t switches;
    uint32_t logged_at;
    uint32_t render_start;
    uint32_t renders;
    uint32_t render_us;
} sprite;

static uint32_t cycles_to_us(uint32_t cycles) { return k_cyc_to_us_floor32(cycles); }

/* Picture `index` into the canvas (picture 0 is the dictionary: a copy). */
static bool load_picture(uint16_t index) {
    if (index == sprite.picture) {
        return true;
    }
    const uint32_t start = k_cycle_get_32();
    int err = 0;

    if (index == 0) {
        memcpy(sprite.canvas, sprite.dict, (size_t)sprite.anim.stride * sprite.anim.height);
    } else {
        err = sprite_pack_decode(&sprite.anim, index, sprite.canvas, sprite.dict);
    }
    const uint32_t us = cycles_to_us(k_cycle_get_32() - start);

    sprite.decoded++;
    sprite.decode_us += us;
    sprite.decode_max_us = MAX(sprite.decode_max_us, us);
    if (err != 0) {
        LOG_ERR("picture %u does not inflate (%d)", index, err);
        return false;
    }
    sprite.picture = index;
    return true;
}

static uint16_t frame_picture(uint16_t frame) {
    uint16_t picture, delay;

    sprite_pack_frame(&sprite.anim, frame, &picture, &delay);
    return picture;
}

static void free_buffers(void) {
    if (sprite.canvas != NULL) {
        lv_free(sprite.canvas);
        sprite.canvas = NULL;
        sprite.dict = NULL;
        sprite.buffer = 0;
    }
}

static void detach(void) {
    if (sprite.timer != NULL) {
        lv_timer_delete(sprite.timer);
        sprite.timer = NULL;
    }
    if (sprite.obj != NULL) {
        lv_obj_delete(sprite.obj);
        sprite.obj = NULL;
    }
    free_buffers();
    sprite.file = NULL;
    sprite.frozen = false;
    beacon_hp_bar_set_name("", 0);
    LOG_INF("sprite: none");
}

static bool show(const uint8_t *data, size_t avail);

/* The open pack turned out malformed: what show() falls back to plays, unless
 * that is the very pack, which would fail again at the same picture. */
static void drop_pack(const char *why) {
    LOG_ERR("sprite: pack dropped, %s", why);
#if IS_ENABLED(CONFIG_BEACON_SPRITE_EMBEDDED)
    if (sprite.file == sprite_embedded) {
        detach();
        return;
    }
#endif
    show(NULL, 0);
}

static void log_stats(void) {
    struct sys_memory_stats heap;

    lvgl_heap_stats(&heap);
    LOG_INF("sprite %u decoded (%u us avg, %u us max), %u presses for %u key steps and %u frames "
            "dropped, %u invalidated, %u renders of %u ms in %d s, speed %u%%, side %u after "
            "%u switches, lvgl pool %u allocated, %u max, of %d",
            sprite.decoded, sprite.decoded ? sprite.decode_us / sprite.decoded : 0,
            sprite.decode_max_us, sprite.presses, sprite.stepped, sprite.dropped,
            sprite.invalidated, sprite.renders,
            sprite.renders ? sprite.render_us / sprite.renders / 1000 : 0, LOG_PERIOD_MS / 1000,
            SPRITE_CLOCK_SPEED_PCT, sprite.side, sprite.switches,
            (unsigned int)heap.allocated_bytes, (unsigned int)heap.max_allocated_bytes,
            CONFIG_LV_Z_MEM_POOL_SIZE);
    sprite.decoded = 0;
    sprite.decode_us = 0;
    sprite.decode_max_us = 0;
    sprite.presses = 0;
    sprite.stepped = 0;
    sprite.dropped = 0;
    sprite.invalidated = 0;
    sprite.switches = 0;
    sprite.renders = 0;
    sprite.render_us = 0;
}

static bool set_side(uint8_t side);
static void fit(void);
static void retime(void);

static bool screen_dark(void) {
#if IS_ENABLED(CONFIG_BEACON_SCREEN_OFF)
    return beacon_screen_is_off();
#else
    return false;
#endif
}

static void tick(lv_timer_t *timer) {
    ARG_UNUSED(timer);
    const uint32_t now = lv_tick_get();
    struct beacon_status status;

    if (IS_ENABLED(CONFIG_BEACON_LOG_INF) && now - sprite.logged_at >= LOG_PERIOD_MS) {
        sprite.logged_at = now;
        log_stats();
    }
    if (sprite.frozen) {
        return;
    }

    beacon_status_get(&status);
    const int64_t uptime = k_uptime_get();
    const uint8_t side = sprite_clock_side(&status, sprite.sides, uptime);

    if (side != sprite.side) {
        if (!set_side(side)) {
            drop_pack("a picture of its other side does not inflate");
            return;
        }
        sprite.switches++;
        fit();
        retime();
        return;
    }

    const struct sprite_clock_now at = {
        .tick_ms = now,
        .uptime_ms = uptime,
        .status = &status,
        .canvas = sprite.picture,
        .render_pending = sprite.render_pending,
        .dark = screen_dark(),
    };
    const struct sprite_clock_moves moves = sprite_clock_tick(&sprite.clock, &sprite.anim, &at);

    sprite.presses += moves.presses;
    sprite.stepped += moves.stepped;
    sprite.dropped += moves.dropped;
    if (moves.show) {
        if (!load_picture(frame_picture(sprite.clock.frame))) {
            drop_pack("a picture does not inflate");
            return;
        }
        if (sprite.picture != sprite.shown) {
            sprite.shown = sprite.picture;
            sprite.invalidated++;
            sprite.render_pending = true;
            lv_obj_invalidate(sprite.obj);
        }
    }
}

/* The canvas, nearest neighbour, into the layer's RGB565 buffer: destination
 * column x reads source column (x - x1) * src_w / obj_w, stepped as a DDA
 * (src_w <= obj_w, so at most one source column per destination pixel). */
static void blit(lv_event_t *e) {
    lv_layer_t *layer = lv_event_get_layer(e);
    const lv_draw_buf_t *buf = layer->draw_buf;
    lv_area_t coords;
    lv_obj_get_coords(lv_event_get_target(e), &coords);

    const int32_t x1 = MAX(coords.x1, layer->_clip_area.x1);
    const int32_t y1 = MAX(coords.y1, layer->_clip_area.y1);
    const int32_t x2 = MIN(coords.x2, layer->_clip_area.x2);
    const int32_t y2 = MIN(coords.y2, layer->_clip_area.y2);
    if (x1 > x2 || y1 > y2) {
        return;
    }
    if (layer->color_format != LV_COLOR_FORMAT_RGB565) {
        static bool said;
        if (!said) {
            said = true;
            LOG_ERR("sprite: layer format %d is not RGB565, nothing drawn", layer->color_format);
        }
        return;
    }

    const struct sprite_pack_anim *a = &sprite.anim;
    const uint16_t *lut = sprite.lut;
    const int32_t src_w = a->width;
    const int32_t obj_w = lv_area_get_width(&coords);
    const int32_t obj_h = lv_area_get_height(&coords);
    const int32_t x_off = x1 - coords.x1;
    const int32_t sx0 = x_off * src_w / obj_w;
    const int32_t err0 = x_off * src_w - sx0 * obj_w;

    for (int32_t y = y1; y <= y2; y++) {
        const int32_t sy = (y - coords.y1) * a->height / obj_h;
        const uint8_t *srow = sprite.canvas + (size_t)sy * a->stride;
        uint16_t *dst = (uint16_t *)(buf->data + (size_t)(y - layer->buf_area.y1) * buf->header.stride) +
                        (x1 - layer->buf_area.x1);
        int32_t sx = sx0;
        int32_t err = err0;

        if (a->bpp == 4) {
            for (int32_t x = x1; x <= x2; x++, dst++) {
                const uint8_t v = (srow[sx >> 1] >> ((~sx & 1) << 2)) & 0x0f;
                if (v) {
                    *dst = lut[v];
                }
                err += src_w;
                if (err >= obj_w) {
                    err -= obj_w;
                    sx++;
                }
            }
        } else {
            for (int32_t x = x1; x <= x2; x++, dst++) {
                const uint8_t v = srow[sx];
                if (v) {
                    *dst = lut[v];
                }
                err += src_w;
                if (err >= obj_w) {
                    err -= obj_w;
                    sx++;
                }
            }
        }
    }
}

/* Every refresh renders all invalid areas, the sprite's included, so a
 * RENDER_READY means the last invalidated canvas is on the panel. */
static void render_ready(lv_event_t *e) {
    ARG_UNUSED(e);
    sprite.render_pending = false;
}

static void count_render(lv_event_t *e) {
    const uint32_t now = k_cycle_get_32();

    if (lv_event_get_code(e) == LV_EVENT_RENDER_START) {
        sprite.render_start = now;
    } else {
        sprite.renders++;
        sprite.render_us += cycles_to_us(now - sprite.render_start);
    }
}

/* Animation `side` of the open file into the block: palette, dictionary and
 * the first frame's picture. */
static bool set_side(uint8_t side) {
    struct sprite_pack_anim *a = &sprite.anim;

    if (!sprite_pack_open(sprite.file, side, a)) {
        return false;
    }
    sprite.side = side;
    memset(sprite.lut, 0, sizeof(sprite.lut));
    for (unsigned int i = 0; i < a->colours; i++) {
        const uint8_t *rgb = a->palette + 3 * i;
        sprite.lut[i + 1] = (uint16_t)((rgb[0] & 0xf8) << 8 | (rgb[1] & 0xfc) << 3 | rgb[2] >> 3);
    }
    if (sprite_pack_decode(a, 0, sprite.dict, NULL) != 0) {
        return false;
    }
    sprite.picture = UINT16_MAX;
    sprite.shown = UINT16_MAX;
    return load_picture(frame_picture(0));
}

/* Opens file as sprite.file with its animation `side` decoded. NULL when it
 * opened, else why not. Every animation in the file must fit sprite.box at 1x,
 * as blit() never scales down, and the block must leave the pool its reserve,
 * the rule of CMakeLists.txt for an embedded GIF. A file that these checks
 * refuse leaves the previous pack open. After them the previous pack's block
 * goes first, as the pool may not hold two, and a failure leaves no pack. */
static const char *open_file(const uint8_t *file, size_t avail, uint8_t side) {
    uint32_t total;
    const int sides = sprite_pack_count(file, avail, &total);
    size_t buffer = 0;
    size_t name_len;

    if (sides <= 0 || side >= sides) {
        return "not a pack";
    }
    const char *name = sprite_pack_name(file, &name_len);
    for (int i = 0; i < sides; i++) {
        struct sprite_pack_anim a;

        if (!sprite_pack_open(file, i, &a)) {
            return "its tables break the layout";
        }
        if (a.width > lv_area_get_width(&sprite.box) ||
            a.height > lv_area_get_height(&sprite.box)) {
            return "its canvas is larger than the box";
        }
        buffer = MAX(buffer, (size_t)a.stride * a.height);
    }
    if (2 * buffer + BEACON_SPRITE_POOL_RESERVE > CONFIG_LV_Z_MEM_POOL_SIZE) {
        return "its canvas is too large for the lvgl pool";
    }
    free_buffers();
    sprite.file = NULL;
    sprite.canvas = lv_malloc(2 * buffer);
    if (sprite.canvas == NULL) {
        return "the lvgl pool has no free block for it";
    }
    sprite.dict = sprite.canvas + buffer;
    sprite.buffer = buffer;
    sprite.file = file;
    sprite.total = total;
    sprite.sides = (uint8_t)sides;
    if (!set_side(side)) {
        free_buffers();
        sprite.file = NULL;
        return "its first picture does not inflate";
    }
    const struct sprite_pack_anim *a = &sprite.anim;

    LOG_INF("sprite %ux%u, %u bpp, %u colours, %u pictures, %u frames, side %u of %u, "
            "%u bytes of the lvgl pool for canvas and dictionary",
            a->width, a->height, a->bpp, a->colours, a->pictures, a->frames, side, sprite.sides,
            (unsigned int)(2 * sprite.buffer));
    beacon_hp_bar_set_name(name, name_len);
    return NULL;
}

/* The largest scale at which animation a fits the box, as a fraction. */
static void box_scale(const struct sprite_pack_anim *a, int32_t *num, int32_t *den) {
    const int32_t box_w = lv_area_get_width(&sprite.box);
    const int32_t box_h = lv_area_get_height(&sprite.box);

    if ((int64_t)box_w * a->height <= (int64_t)box_h * a->width) {
        *num = box_w;
        *den = a->width;
    } else {
        *num = box_h;
        *den = a->height;
    }
}

/* The smallest box_scale() over the file's animations: the largest scale at
 * which every one of them fits the box. The box holds each canvas at 1x
 * (open_file()), so the scale is at least 1. */
static void set_scale(void) {
    sprite.scale_num = 1;
    sprite.scale_den = 1;
    for (uint8_t i = 0; i < sprite.sides; i++) {
        struct sprite_pack_anim a;
        int32_t num, den;

        if (!sprite_pack_open(sprite.file, i, &a)) {
            return;
        }
        box_scale(&a, &num, &den);
        if (i == 0 || (int64_t)num * sprite.scale_den < (int64_t)sprite.scale_num * den) {
            sprite.scale_num = num;
            sprite.scale_den = den;
        }
    }
}

/* The animation at the file's scale, centred, on the box's bottom edge. w
 * and h are at least the canvas's, which blit() relies on. */
static void fit(void) {
    const struct sprite_pack_anim *a = &sprite.anim;
    const int32_t box_w = lv_area_get_width(&sprite.box);
    const int32_t box_h = lv_area_get_height(&sprite.box);
    const int32_t w = (int32_t)((int64_t)a->width * sprite.scale_num / sprite.scale_den);
    const int32_t h = (int32_t)((int64_t)a->height * sprite.scale_num / sprite.scale_den);

    lv_obj_set_size(sprite.obj, w, h);
    lv_obj_set_pos(sprite.obj, sprite.box.x1 + (box_w - w) / 2, sprite.box.y1 + box_h - h);
}

/* The sprite's object and timer, once. The object is a plain one that draws
 * nothing of its own; blit() paints its area. The first child, whatever the
 * screen held before: blit()'s second condition (header). */
static void attach(void) {
    if (sprite.obj != NULL) {
        return;
    }
    lv_obj_t *obj = lv_obj_create(sprite.screen);
    lv_obj_move_to_index(obj, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_outline_width(obj, 0, 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    sprite.obj = obj;
    lv_obj_add_event_cb(obj, blit, LV_EVENT_DRAW_MAIN, NULL);

    struct beacon_status status;
    beacon_status_get(&status);
    sprite.clock.keys_seen = status.keystrokes;
    sprite.logged_at = lv_tick_get();
    sprite.timer = lv_timer_create(tick, TICK_MS, NULL);
}

/* The open animation from its first frame, the one set_side() left in the
 * canvas, the tempo from now. */
static void retime(void) {
    sprite.dropped += sprite_clock_start(&sprite.clock, lv_tick_get());
    sprite.shown = sprite.picture;
    sprite.render_pending = true;
    lv_obj_invalidate(sprite.obj);
}

/* The open pack from its first frame, on the screen. */
static void restart(void) {
    attach();
    set_scale();
    fit();
    sprite.frozen = false;
    retime();

    const int32_t h = lv_obj_get_style_height(sprite.obj, 0);
    LOG_INF("sprite as %dx%d (%d.%02dx) from a %u byte pack",
            (int)lv_obj_get_style_width(sprite.obj, 0), (int)h, (int)(h / sprite.anim.height),
            (int)(h * 100 / sprite.anim.height % 100), (unsigned int)sprite.total);
}

/* Opens and shows data; on failure, the embedded pack if there is one, else
 * nothing. True when data is what shows. */
static bool show(const uint8_t *data, size_t avail) {
    if (data != NULL) {
        const char *why = open_file(data, avail, 0);

        if (why == NULL) {
            restart();
            return true;
        }
        LOG_ERR("sprite: pack refused, %s (%u bytes readable)", why, (unsigned int)avail);
    }
#if IS_ENABLED(CONFIG_BEACON_SPRITE_EMBEDDED)
    const char *why = open_file(sprite_embedded, sizeof(sprite_embedded), 0);

    if (why == NULL) {
        restart();
        return false;
    }
    LOG_ERR("sprite: the embedded pack does not open, %s (%u bytes)", why,
            (unsigned int)sizeof(sprite_embedded));
#endif
    detach();
    return false;
}

void beacon_sprite_create(lv_obj_t *screen, const lv_area_t *box) {
    const uint8_t *data = NULL;
    size_t avail = 0;

    sprite.screen = screen;
    sprite.box = *box;
    lv_display_t *disp = lv_obj_get_display(screen);
    lv_display_add_event_cb(disp, render_ready, LV_EVENT_RENDER_READY, NULL);
    if (IS_ENABLED(CONFIG_BEACON_LOG_INF)) {
        lv_display_add_event_cb(disp, count_render, LV_EVENT_RENDER_START, NULL);
        lv_display_add_event_cb(disp, count_render, LV_EVENT_RENDER_READY, NULL);
    }
#if IS_ENABLED(CONFIG_BEACON_SPRITE_RECEIVE)
    data = beacon_sprite_room_pack(&avail);
    LOG_INF("sprite room: %s", data != NULL ? "a whole pack" : "no pack");
#endif
    show(data, avail);
}

bool beacon_sprite_show(const uint8_t *data, size_t avail) { return show(data, avail); }

void beacon_sprite_freeze(void) { sprite.frozen = true; }

const uint8_t *beacon_sprite_pack(void) { return sprite.file; }
