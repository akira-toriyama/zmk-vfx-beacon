/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * The sprite pack as tools/sprite_pack.py writes it: its docstring is the byte
 * layout and the rules a pack is opened by, docs/sprite-pack.md the reasons.
 * sprite_pack.py reads a pack by the same rules, and scripts/harness/sprite-pack
 * compares the two on the host: change them together. Plain C, no Zephyr.
 *
 * A file holds one or two animations (front, back). An animation is a
 * palette, the distinct pictures it ever shows, and the order it shows them
 * in. A picture is a raw deflate stream of a band of canvas rows, packed 4 or
 * 8 bits a pixel (value 0 transparent, 1..colours the palette); picture 0 is
 * the whole canvas and the preset dictionary of every other picture, so any
 * picture decodes in one step from the file and that one buffer.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SPRITE_PACK_MAGIC "SPK1"
#define SPRITE_PACK_HEADER 32
#define SPRITE_PACK_NAME_LEN 15
/* The front and the back; the player counts them in a uint8_t. */
#define SPRITE_PACK_MAX_ANIMATIONS 2
/* A frame's shortest delay, in 10 ms, and the shortest the converter writes
 * (browsers play 0 and 1 as 100 ms). With 0 the next frame is due at once: the
 * player would step CATCHUP_MAX frames at every tick (sprite_clock.c). */
#define SPRITE_PACK_DELAY_MIN 2

struct sprite_pack_anim {
    const uint8_t *file;
    uint16_t width;
    uint16_t height;
    uint8_t bpp;
    uint8_t colours;
    uint16_t pictures;
    uint16_t frames;
    uint16_t stride;
    const uint8_t *palette; /* colours x RGB */
    const uint8_t *picture_table;
    const uint8_t *frame_table;
};

struct sprite_pack_picture {
    uint32_t offset; /* of its stream, from the start of the file */
    uint16_t length;
    uint8_t first_row;
    uint8_t rows;
};

/* The file's animation count and total length when its header is sound and
 * fits in avail bytes, else 0 animations. */
int sprite_pack_count(const uint8_t *file, size_t avail, uint32_t *total);

/* True when file holds a whole, intact pack: a sound header whose total
 * length fits in avail bytes and whose CRC-32 matches; *total its length.
 * Bit by bit over the file: about 0.75 ms a KB on the nRF52840. */
bool sprite_pack_valid(const uint8_t *file, size_t avail, uint32_t *total);

/* The file's name and, in *len, its length: the bytes before the field's first
 * NUL, SPRITE_PACK_NAME_LEN at most. Go by *len: a file may hold no NUL there.
 * The bytes are as the file has them, checked by nothing here: they may be no
 * UTF-8, or text the HP bar has no font for. */
const char *sprite_pack_name(const uint8_t *file, size_t *len);

/* True when every offset, table and stream of animation `index` lies inside
 * the file's total length and its values keep the rules. Decodes nothing: a
 * stream can still turn out malformed. */
bool sprite_pack_open(const uint8_t *file, int index, struct sprite_pack_anim *out);

void sprite_pack_picture(const struct sprite_pack_anim *a, uint16_t index,
                         struct sprite_pack_picture *out);
/* Frame `index`: its picture and delay in 10 ms. */
void sprite_pack_frame(const struct sprite_pack_anim *a, uint16_t index, uint16_t *picture,
                       uint16_t *delay);

/* Decodes picture `index` into canvas (stride x height bytes), the rows
 * outside its band cleared; dict is the decoded picture 0 (NULL while
 * decoding picture 0 itself). 0 on success. */
int sprite_pack_decode(const struct sprite_pack_anim *a, uint16_t index, uint8_t *canvas,
                       const uint8_t *dict);

/* CRC-32 (IEEE, as zlib) of the bytes the header's field covers: [16, total). */
uint32_t sprite_pack_crc(const uint8_t *file, uint32_t total);
