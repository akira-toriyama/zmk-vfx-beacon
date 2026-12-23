/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * sprite_pack.h. inflate.c decodes the pictures' streams.
 */

#include <stdbool.h>
#include <string.h>

#include "inflate.h"
#include "sprite_pack.h"

static uint32_t le16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }

int sprite_pack_count(const uint8_t *file, size_t avail, uint32_t *total) {
    if (avail < SPRITE_PACK_HEADER || memcmp(file, SPRITE_PACK_MAGIC, 4) != 0) {
        return 0;
    }
    uint32_t n = le16(file + 4);
    uint32_t len = le32(file + 8);
    if (n == 0 || n > SPRITE_PACK_MAX_ANIMATIONS || len > avail ||
        len < SPRITE_PACK_HEADER + 4 * n) {
        return 0;
    }
    *total = len;
    return (int)n;
}

bool sprite_pack_valid(const uint8_t *file, size_t avail, uint32_t *total) {
    return sprite_pack_count(file, avail, total) > 0 &&
           sprite_pack_crc(file, *total) == le32(file + 12);
}

const char *sprite_pack_name(const uint8_t *file, size_t *len) {
    const char *name = (const char *)file + 16;
    size_t n = 0;

    while (n < SPRITE_PACK_NAME_LEN && name[n] != '\0') {
        n++;
    }
    *len = n;
    return name;
}

bool sprite_pack_open(const uint8_t *file, int index, struct sprite_pack_anim *a) {
    uint32_t total;
    int n = sprite_pack_count(file, SIZE_MAX, &total);

    if (index < 0 || index >= n) {
        return false;
    }
    uint32_t base = le32(file + SPRITE_PACK_HEADER + 4 * index);
    /* Written so that no sum can wrap: total is at least the header. */
    if (base % 4 != 0 || base > total - 16) {
        return false;
    }
    const uint8_t *h = file + base;
    a->file = file;
    a->width = le16(h);
    a->height = le16(h + 2);
    a->bpp = h[4];
    a->colours = h[5];
    a->pictures = le16(h + 6);
    a->frames = le16(h + 8);
    a->stride = le16(h + 10);
    if (a->width == 0 || a->height == 0 || a->height > 255 || a->pictures == 0 || a->frames == 0 ||
        a->colours == 0 || !((a->bpp == 4 && a->colours <= 15) || a->bpp == 8) ||
        a->stride != (a->bpp == 4 ? (a->width + 1) / 2 : a->width)) {
        return false;
    }
    /* Offsets from base. One becomes a pointer only once it is known to lie in
     * the file: in C a pointer beyond it is undefined even when nothing reads it. */
    const uint32_t picture_table = 16 + (3u * a->colours + 3) / 4 * 4;
    const uint32_t frame_table = picture_table + 8u * a->pictures;
    const uint32_t end = frame_table + 4u * a->frames;
    if (end > total - base) {
        return false;
    }
    a->palette = h + 16;
    a->picture_table = h + picture_table;
    a->frame_table = h + frame_table;
    for (uint16_t i = 0; i < a->pictures; i++) {
        struct sprite_pack_picture p;
        sprite_pack_picture(a, i, &p);
        if (p.offset < base + end || p.offset > total || p.length > total - p.offset ||
            p.first_row + p.rows > a->height ||
            (i == 0 && (p.first_row != 0 || p.rows != a->height))) {
            return false;
        }
    }
    for (uint16_t i = 0; i < a->frames; i++) {
        uint16_t picture, delay;
        sprite_pack_frame(a, i, &picture, &delay);
        if (picture >= a->pictures || delay < SPRITE_PACK_DELAY_MIN) {
            return false;
        }
    }
    return true;
}

void sprite_pack_picture(const struct sprite_pack_anim *a, uint16_t index,
                         struct sprite_pack_picture *out) {
    const uint8_t *e = a->picture_table + 8 * index;

    out->offset = le32(e);
    out->length = le16(e + 4);
    out->first_row = e[6];
    out->rows = e[7];
}

void sprite_pack_frame(const struct sprite_pack_anim *a, uint16_t index, uint16_t *picture,
                       uint16_t *delay) {
    const uint8_t *e = a->frame_table + 4 * index;

    *picture = le16(e);
    *delay = le16(e + 2);
}

int sprite_pack_decode(const struct sprite_pack_anim *a, uint16_t index, uint8_t *canvas,
                       const uint8_t *dict) {
    struct sprite_pack_picture p;
    const size_t stride = a->stride;

    if (index >= a->pictures) {
        return -20;
    }
    sprite_pack_picture(a, index, &p);
    /* Checked at open, read again here: the file may be flash erased since
     * (0xff rows would run past the canvas). */
    if (p.first_row + p.rows > a->height) {
        return -21;
    }
    memset(canvas, 0, p.first_row * stride);
    memset(canvas + (p.first_row + p.rows) * stride, 0, (a->height - p.first_row - p.rows) * stride);
    return beacon_inflate(a->file + p.offset, p.length, canvas + p.first_row * stride,
                          p.rows * stride, dict, stride * a->height);
}

uint32_t sprite_pack_crc(const uint8_t *file, uint32_t total) {
    uint32_t crc = 0xffffffffu;

    for (uint32_t i = 16; i < total; i++) {
        crc ^= file[i];
        for (int k = 0; k < 8; k++) {
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1)));
        }
    }
    return ~crc;
}
