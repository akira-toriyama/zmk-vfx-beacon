/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * Sprite packs read as the Prospector Dongle reads them, for check.py to
 * compare with tools/sprite_pack.py.
 *
 *   sprite-pack <pack>...
 *
 * Prints for each pack `pack <its place among the arguments, from 0>`, what
 * was read, and a last line `accept` or `refuse: <why>`. What was read:
 *
 *   name <hex>              the bytes the HP bar is given
 *   animation <w> <h>
 *   palette <hex>           R G B of every colour
 *   picture <hex>           a byte a pixel, 0 transparent
 *   frame <picture> <delay in 10 ms>
 *
 * A pack is accepted when it passes the receiver's check (src/ble_receiver.c),
 * every animation opens and every picture decodes. The player (src/sprite.c)
 * decodes a picture when its frame comes and removes the sprite when that
 * fails; its limits of the screen and the LVGL pool are not the pack's and are
 * left out. Exit 0 when every pack was read, 2 on a file or memory error.
 */

#include <stdio.h>
#include <stdlib.h>

#include "sprite_pack.h"

/* A block of exactly size bytes, so that AddressSanitizer sees one byte too
 * far. */
static uint8_t *block(size_t size) {
    uint8_t *p = malloc(size > 0 ? size : 1);

    if (p == NULL) {
        fprintf(stderr, "sprite-pack: no memory for %zu bytes\n", size);
        exit(2);
    }
    return p;
}

static uint8_t *load(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    long size;

    if (f == NULL || fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 0 ||
        fseek(f, 0, SEEK_SET) != 0) {
        fprintf(stderr, "sprite-pack: cannot read %s\n", path);
        exit(2);
    }
    uint8_t *data = block((size_t)size);

    *len = fread(data, 1, (size_t)size, f);
    if (*len != (size_t)size) {
        fprintf(stderr, "sprite-pack: cannot read %s\n", path);
        exit(2);
    }
    fclose(f);
    return data;
}

static void print_hex(const char *what, const uint8_t *p, size_t n) {
    printf("%s ", what);
    for (size_t i = 0; i < n; i++) {
        printf("%02x", p[i]);
    }
    printf("\n");
}

/* The canvas's pixels, each read as blit() (src/sprite.c) reads it. */
static void print_picture(const struct sprite_pack_anim *a, const uint8_t *canvas) {
    printf("picture ");
    for (int y = 0; y < a->height; y++) {
        const uint8_t *row = canvas + (size_t)y * a->stride;

        for (int x = 0; x < a->width; x++) {
            printf("%02x", a->bpp == 4 ? (row[x >> 1] >> ((~x & 1) << 2)) & 0x0f : row[x]);
        }
    }
    printf("\n");
}

/* False, with the refusal printed, when a picture does not decode. */
static bool print_animation(const struct sprite_pack_anim *a, int index) {
    const size_t size = (size_t)a->stride * a->height;
    uint8_t *dict = block(size);
    uint8_t *canvas = block(size);
    int err = 0;

    printf("animation %u %u\n", a->width, a->height);
    print_hex("palette", a->palette, (size_t)3 * a->colours);
    for (int i = 0; i < a->pictures && err == 0; i++) {
        uint8_t *to = i == 0 ? dict : canvas;

        err = sprite_pack_decode(a, (uint16_t)i, to, i == 0 ? NULL : dict);
        if (err == 0) {
            print_picture(a, to);
        } else {
            printf("refuse: animation %d picture %d does not decode (%d)\n", index, i, err);
        }
    }
    for (int i = 0; i < a->frames && err == 0; i++) {
        uint16_t picture, delay;

        sprite_pack_frame(a, (uint16_t)i, &picture, &delay);
        printf("frame %u %u\n", picture, delay);
    }
    free(canvas);
    free(dict);
    return err == 0;
}

static void read_pack(const uint8_t *file, size_t len) {
    uint32_t total;
    size_t name_len;

    if (!sprite_pack_valid(file, len, &total) || total != len) {
        printf("refuse: the receiver's check\n");
        return;
    }
    const char *name = sprite_pack_name(file, &name_len);

    print_hex("name", (const uint8_t *)name, name_len);
    const int n = sprite_pack_count(file, len, &total);

    for (int i = 0; i < n; i++) {
        struct sprite_pack_anim a;

        if (!sprite_pack_open(file, i, &a)) {
            printf("refuse: animation %d does not open\n", i);
            return;
        }
        if (!print_animation(&a, i)) {
            return;
        }
    }
    printf("accept\n");
}

int main(int argc, char **argv) {
    /* Line by line, so that a sanitizer's abort leaves the pack's number. */
    setvbuf(stdout, NULL, _IOLBF, 1 << 16);
    for (int i = 1; i < argc; i++) {
        size_t len;
        uint8_t *file = load(argv[i], &len);

        printf("pack %d\n", i - 1);
        read_pack(file, len);
        free(file);
    }
    return 0;
}
