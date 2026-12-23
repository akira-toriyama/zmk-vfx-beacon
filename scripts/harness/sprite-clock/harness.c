/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * Animations played through src/sprite_clock.c while keys are pressed, and
 * what comes of them: each picture that the sprite changes to, with its time,
 * and the counts of the log line (presses, key steps, frames dropped). In
 * every sequence each frame that a press queued is stepped, dropped or queued
 * still.
 *
 * It stands in for sprite.c with a clock of its own: a tick every 10 ms, a
 * canvas that holds one picture, and a display that takes render_ms to draw
 * it. An event of a millisecond comes before the tick of the same one.
 *
 * Exit 0 when every sequence gives its pictures and counts, 1 with both
 * otherwise.
 */

#include <stdio.h>
#include <string.h>

#include "sprite_clock.h"

#define TICK_MS 10
#define RENDER_MS 40
#define UPTIME 100000 /* at 0 ms */
#define EARLIER 5     /* key presses before the sequence */
#define PER_PRESS 8   /* frames that a key press queues */

struct frame {
    uint16_t picture;
    uint16_t delay; /* in 10 ms: 3 of them show for 40 ms at 75 % */
};

struct shown {
    int at;
    uint8_t side;
    uint16_t frame;
};

struct counts {
    uint32_t presses;
    uint32_t stepped;
    uint32_t dropped;
};

static struct {
    const char *name;
    struct sprite_pack_anim anim[2];
    uint8_t table[2][400 * 4];
    uint8_t sides;
    uint8_t side;
    struct sprite_clock clock;
    struct beacon_status status;
    int64_t uptime; /* at 0 ms */
    uint32_t start; /* lv_tick at 0 ms */
    int now;        /* in ms, as every time here */
    int tick_at;
    int render_ms;
    int drawn_at; /* when the display has drawn the canvas */
    uint16_t canvas;
    bool dark;
    struct counts counts;
    struct shown shown[64];
    size_t shows;
} sim;
static int sequences;
static int failures;

static uint16_t picture_of(uint16_t frame) {
    uint16_t picture, delay;

    sprite_pack_frame(&sim.anim[sim.side], frame, &picture, &delay);
    return picture;
}

static void draw(uint16_t picture) {
    sim.canvas = picture;
    sim.drawn_at = sim.now + sim.render_ms;
    if (sim.shows < sizeof(sim.shown) / sizeof(sim.shown[0])) {
        sim.shown[sim.shows++] = (struct shown){sim.now, sim.side, sim.clock.frame};
    }
}

static void tick(void) {
    const int64_t uptime = sim.uptime + sim.now;
    const uint8_t side = sprite_clock_side(&sim.status, sim.sides, uptime);

    if (side != sim.side) {
        sim.side = side;
        sim.counts.dropped += sprite_clock_start(&sim.clock, sim.start + (uint32_t)sim.now);
        draw(picture_of(0));
        return;
    }

    const struct sprite_clock_now at = {
        .tick_ms = sim.start + (uint32_t)sim.now,
        .uptime_ms = uptime,
        .status = &sim.status,
        .canvas = sim.canvas,
        .render_pending = sim.now < sim.drawn_at,
        .dark = sim.dark,
    };
    const struct sprite_clock_moves moves = sprite_clock_tick(&sim.clock, &sim.anim[side], &at);

    sim.counts.presses += moves.presses;
    sim.counts.stepped += moves.stepped;
    sim.counts.dropped += moves.dropped;
    if (moves.show && picture_of(sim.clock.frame) != sim.canvas) {
        draw(picture_of(sim.clock.frame));
    }
}

/* Lets the time pass, up to the events of the millisecond `at`. */
static void until(int at) {
    while (sim.tick_at < at) {
        sim.now = sim.tick_at;
        tick();
        sim.tick_at += TICK_MS;
    }
    sim.now = at;
}

static void add_side(const struct frame *frames, size_t n) {
    uint8_t *e = sim.table[sim.sides];

    sim.anim[sim.sides] = (struct sprite_pack_anim){.frames = (uint16_t)n, .frame_table = e};
    for (size_t i = 0; i < n; i++, e += 4) {
        e[0] = frames[i].picture & 0xff;
        e[1] = frames[i].picture >> 8;
        e[2] = frames[i].delay & 0xff;
        e[3] = frames[i].delay >> 8;
    }
    sim.sides++;
}

/* A sequence starts at 0 ms with frame 0 drawn; the first tick is the one of
 * 10 ms. Its animations come after this, the front first. */
static void begin(const char *name) {
    memset(&sim, 0, sizeof(sim));
    sim.name = name;
    sim.uptime = UPTIME;
    sim.render_ms = RENDER_MS;
    sim.tick_at = TICK_MS;
    sim.status.keystrokes = EARLIER;
    sim.clock.keys_seen = EARLIER;
}

/* The lv_tick at 0 ms. */
static void starts_at(uint32_t start) {
    sim.start = start;
    sprite_clock_start(&sim.clock, start);
}

#define ANIMATION(...)                                                                             \
    do {                                                                                           \
        static const struct frame frames[] = {__VA_ARGS__};                                        \
        add_side(frames, sizeof(frames) / sizeof(frames[0]));                                      \
    } while (0)

/* n frames, each a picture of its own. */
static void add_distinct(uint16_t n, uint16_t delay) {
    struct frame frames[400];

    for (uint16_t i = 0; i < n; i++) {
        frames[i] = (struct frame){i, delay};
    }
    add_side(frames, n);
}

/* A payload with `presses` more key presses, `late` ms before `at`. */
static void press_late(int at, uint32_t presses, int late) {
    until(at);
    sim.status.keystrokes += presses;
    sim.status.key_ms = sim.uptime + at - late;
}

static void press(int at, uint32_t presses) {
    press_late(at, presses, 0);
}

/* A payload with these modifiers held, the last one unless another comes. */
static void hold(int at, uint8_t modifiers) {
    until(at);
    sim.status.modifiers = modifiers;
    sim.status.last_ms = sim.uptime + at;
}

static void set_dark(int at, bool dark) {
    until(at);
    sim.dark = dark;
}

/* The device does nothing for a while, a flash erase or a long render. */
static void stall(int at, int ms) {
    until(at);
    sim.tick_at = at + ms;
}

static void print_result(const char *what, const struct counts *c, const struct shown *s,
                         size_t n) {
    printf("  %s: %u presses, %u key steps, %u dropped;", what, (unsigned int)c->presses,
           (unsigned int)c->stepped, (unsigned int)c->dropped);
    for (size_t i = 0; i < n; i++) {
        printf(" {%d, %u, %u}", s[i].at, s[i].side, s[i].frame);
    }
    printf("\n");
}

/* Ends the sequence with the tick of the millisecond `end`. */
static void check(int end, struct counts counts, const struct shown *want, size_t n) {
    bool same;

    until(end + 1);
    same = sim.shows == n && sim.counts.presses == counts.presses &&
           sim.counts.stepped == counts.stepped && sim.counts.dropped == counts.dropped &&
           counts.presses * PER_PRESS == counts.stepped + counts.dropped + sim.clock.frames_due;
    for (size_t i = 0; same && i < n; i++) {
        same = sim.shown[i].at == want[i].at && sim.shown[i].side == want[i].side &&
               sim.shown[i].frame == want[i].frame;
    }
    sequences++;
    if (!same) {
        failures++;
        printf("FAIL %s\n", sim.name);
        print_result("want", &counts, want, n);
        print_result("got", &sim.counts, sim.shown, sim.shows);
    }
}

/* The counts, and each picture as {time, side, frame}. */
#define SHOWS(end, presses, stepped, dropped, ...)                                                 \
    do {                                                                                           \
        static const struct shown want[] = {__VA_ARGS__};                                          \
        check(end, (struct counts){presses, stepped, dropped}, want,                               \
              sizeof(want) / sizeof(want[0]));                                                     \
    } while (0)

static void tempo(void) {
    struct frame frames[301];

    begin("tempo: 100 ms a frame at 75 %");
    add_distinct(3, 10);
    SHOWS(1000, 0, 0, 0, {140, 0, 1}, {270, 0, 2}, {400, 0, 0}, {540, 0, 1}, {670, 0, 2},
          {800, 0, 0}, {940, 0, 1});

    begin("tempo: the same while lv_tick wraps");
    add_distinct(3, 10);
    starts_at(UINT32_MAX - 299);
    SHOWS(1000, 0, 0, 0, {140, 0, 1}, {270, 0, 2}, {400, 0, 0}, {540, 0, 1}, {670, 0, 2},
          {800, 0, 0}, {940, 0, 1});

    begin("tempo: the same while the clock's own unit wraps, every 12 hours");
    add_distinct(3, 10);
    starts_at(UINT32_MAX / 100 - 299);
    SHOWS(1000, 0, 0, 0, {140, 0, 1}, {270, 0, 2}, {400, 0, 0}, {540, 0, 1}, {670, 0, 2},
          {800, 0, 0}, {940, 0, 1});

    begin("tempo: 300 frames take 40 s, the third of a millisecond of each kept");
    for (uint16_t i = 0; i < 301; i++) {
        frames[i] = (struct frame){i == 300, 10};
    }
    add_side(frames, 301);
    SHOWS(41000, 0, 0, 0, {40000, 0, 300}, {40140, 0, 0});

    begin("tempo: from boot on, before any key press");
    add_distinct(12, 3);
    sim.uptime = 0;
    SHOWS(130, 0, 0, 0, {40, 0, 1}, {80, 0, 2}, {120, 0, 3});

    begin("tempo: a delay for each frame, and a picture that two frames show");
    ANIMATION({0, 3}, {1, 6}, {1, 3}, {2, 30});
    SHOWS(1000, 0, 0, 0, {40, 0, 1}, {160, 0, 3}, {560, 0, 0}, {600, 0, 1}, {720, 0, 3});

    begin("tempo: the longest delay");
    ANIMATION({0, 65535}, {1, 3});
    stall(10, 873700);
    SHOWS(873900, 0, 0, 0, {873800, 0, 1}, {873840, 0, 0});

    begin("tempo: a stall shorter than 256 frames, no picture between and no time lost");
    add_distinct(400, 3);
    stall(100, 10000);
    SHOWS(10160, 0, 0, 0, {40, 0, 1}, {80, 0, 2}, {10100, 0, 252}, {10120, 0, 253},
          {10160, 0, 254});

    begin("tempo: a stall longer than 256 frames goes on from there");
    add_distinct(400, 3);
    stall(100, 15010);
    SHOWS(15190, 0, 0, 0, {40, 0, 1}, {80, 0, 2}, {15110, 0, 258}, {15150, 0, 259},
          {15190, 0, 260});
}

static void presses(void) {
    begin("a press: eight frames, one for each render, then the tempo from the last");
    add_distinct(12, 10);
    sim.render_ms = 20;
    press(100, 1);
    SHOWS(500, 1, 8, 0, {100, 0, 1}, {120, 0, 2}, {140, 0, 3}, {160, 0, 4}, {180, 0, 5},
          {200, 0, 6}, {220, 0, 7}, {240, 0, 8}, {430, 0, 9});

    begin("a press: what the renders leave of the eight after 200 ms is dropped");
    add_distinct(12, 10);
    press(100, 1);
    SHOWS(500, 1, 5, 3, {100, 0, 1}, {140, 0, 2}, {180, 0, 3}, {220, 0, 4}, {260, 0, 5},
          {430, 0, 6});

    begin("a press: frames that repeat the picture are no step");
    ANIMATION({0, 10}, {0, 10}, {1, 10}, {1, 10}, {1, 10}, {2, 10});
    press(100, 1);
    SHOWS(300, 1, 5, 3, {100, 0, 2}, {140, 0, 5}, {180, 0, 0}, {220, 0, 2}, {260, 0, 5});

    begin("a press on an animation of one picture");
    ANIMATION({0, 10}, {0, 10}, {0, 10});
    press(100, 1);
    check(400, (struct counts){1, 8, 0}, NULL, 0);

    begin("two presses in two payloads: the queue and the 200 ms go on");
    add_distinct(20, 10);
    press(100, 1);
    press(240, 1);
    SHOWS(560, 2, 11, 5, {100, 0, 1}, {140, 0, 2}, {180, 0, 3}, {220, 0, 4}, {260, 0, 6},
          {300, 0, 8}, {340, 0, 9}, {380, 0, 10}, {420, 0, 11});

    begin("four presses in one payload: larger steps, until eight frames are left");
    add_distinct(100, 10);
    sim.render_ms = 10;
    press(100, 4);
    SHOWS(260, 4, 32, 0, {100, 0, 6}, {110, 0, 11}, {120, 0, 15}, {130, 0, 18}, {140, 0, 21},
          {150, 0, 23}, {160, 0, 25}, {170, 0, 26}, {180, 0, 27}, {190, 0, 28}, {200, 0, 29},
          {210, 0, 30}, {220, 0, 31}, {230, 0, 32});

    begin("six presses in one payload: 32 frames queued, 16 dropped at once");
    add_distinct(100, 10);
    press(100, 6);
    SHOWS(110, 6, 6, 16, {100, 0, 6});

    begin("a press that was 200 ms old when its payload arrived: the tempo goes on");
    add_distinct(12, 10);
    press_late(200, 1, 200);
    SHOWS(300, 1, 0, 8, {140, 0, 1}, {270, 0, 2});

    begin("two presses in one payload: three frames of a step are three pictures");
    ANIMATION({0, 10}, {1, 10}, {1, 10}, {1, 10}, {2, 10}, {3, 10});
    press(100, 2);
    SHOWS(300, 2, 10, 6, {100, 0, 5}, {140, 0, 4}, {180, 0, 0}, {220, 0, 1}, {260, 0, 4});

    begin("two presses in one payload: a step that ends on the shown picture draws nothing");
    ANIMATION({0, 10}, {1, 10}, {2, 10});
    press(100, 2);
    SHOWS(300, 2, 12, 4, {120, 0, 2}, {160, 0, 0}, {200, 0, 1}, {240, 0, 2}, {280, 0, 0});
}

static void screen_off(void) {
    begin("dark: the tempo stands still and goes on from the shown frame");
    add_distinct(12, 10);
    set_dark(200, true);
    set_dark(1000, false);
    SHOWS(1300, 0, 0, 0, {140, 0, 1}, {1130, 0, 2}, {1260, 0, 3});

    begin("dark: a delay of 0, which the converter never writes, 256 frames a tick");
    ANIMATION({0, 0}, {1, 0}, {2, 0});
    set_dark(5, true);
    set_dark(35, false);
    SHOWS(50, 0, 0, 0, {40, 0, 1}, {50, 0, 2});

    begin("dark: a press is queued, and steps when the light is back in time");
    add_distinct(12, 10);
    set_dark(50, true);
    press(100, 1);
    set_dark(200, false);
    SHOWS(300, 1, 3, 5, {200, 0, 1}, {240, 0, 2}, {280, 0, 3});

    begin("dark: a press is dropped when it is not");
    add_distinct(12, 10);
    set_dark(50, true);
    press(100, 1);
    set_dark(300, false);
    SHOWS(500, 1, 0, 8, {430, 0, 1});
}

static void side(void) {
    begin("a modifier: the back from its first frame, then the front from its first");
    add_distinct(12, 10);
    add_distinct(4, 6);
    hold(300, 0x02);
    hold(500, 0);
    SHOWS(700, 0, 0, 0, {140, 0, 1}, {270, 0, 2}, {300, 1, 0}, {380, 1, 1}, {460, 1, 2},
          {500, 0, 0}, {640, 0, 1});

    begin("a modifier: the payloads stop, and a second later the front is back");
    add_distinct(12, 100);
    add_distinct(4, 100);
    hold(300, 0x80);
    SHOWS(1400, 0, 0, 0, {300, 1, 0}, {1300, 0, 0});

    begin("a modifier: no back in the pack");
    add_distinct(12, 20);
    hold(100, 0x02);
    SHOWS(300, 0, 0, 0, {270, 0, 1});

    begin("a modifier: it empties the queue, and the press that came with it steps after it");
    add_distinct(12, 10);
    add_distinct(20, 10);
    press(100, 1);
    press(150, 1);
    hold(150, 0x02);
    SHOWS(400, 2, 6, 10, {100, 0, 1}, {140, 0, 2}, {150, 1, 0}, {190, 1, 1}, {230, 1, 2},
          {270, 1, 3}, {310, 1, 4});
}

int main(void) {
    tempo();
    presses();
    screen_off();
    side();
    printf("%d sequences, %d with other pictures or counts than expected\n", sequences, failures);
    return failures > 0;
}
