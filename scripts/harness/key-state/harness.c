/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * Typed sequences given to src/key_state.c, and the payloads that come of
 * them: the modifiers and the count of key presses, each time they change.
 *
 * It stands in for status_broadcaster.c with a clock of its own: the timer of
 * the modifiers, and the tick, which refreshes the payload every
 * BEACON_PAYLOAD_INTERVAL_MS or when asked. When both are due in the same
 * millisecond the tick comes second, as its thread has the lower priority.
 *
 * Exit 0 when every sequence gives its payloads, 1 with both lists otherwise,
 * or as soon as the timer is due again at once, which would never end.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "key_state.h"
#include "status_payload.h"

#define LCTRL 0x01
#define LSHIFT 0x02
#define LALT 0x04
#define LETTER 0 /* any keycode that is no modifier */
#define POSITIONS 30

struct payload {
    int at;
    uint8_t mods;
    uint8_t presses;
};

static struct {
    const char *name;
    struct key_state keys;
    uint8_t mods;  /* the tick's copy */
    int64_t start; /* the uptime at 0 ms */
    int now;       /* in ms, as every time here */
    int timer_at;  /* -1: not scheduled */
    int tick_at;
    uint8_t presses;
    struct payload last;
    struct payload shown[32]; /* every payload that differs from the last */
    size_t count;
} sim;
static uint8_t newest_positions[KEY_STATE_POSITION_BYTES(POSITIONS)];
static int sequences;
static int failures;

static int64_t uptime(int at) {
    return sim.start + at;
}

static void follow_up(struct key_state_due due) {
    if (due.refresh) {
        sim.mods = sim.keys.modifiers;
        sim.tick_at = sim.now;
    }
    if (due.timer_ms == 0) {
        printf("FAIL %s\n  the timer is due again at once, at %d ms\n", sim.name, sim.now);
        exit(1);
    }
    if (due.timer_ms > 0) {
        sim.timer_at = sim.now + (int)due.timer_ms;
    }
}

static void tick(void) {
    const struct payload p = {sim.now, sim.mods, sim.presses};

    if ((p.mods != sim.last.mods || p.presses != sim.last.presses) &&
        sim.count < sizeof(sim.shown) / sizeof(sim.shown[0])) {
        sim.shown[sim.count++] = p;
    }
    sim.last = p;
    sim.tick_at = sim.now + BEACON_PAYLOAD_INTERVAL_MS;
}

/* Lets the time pass, up to the events of the millisecond `at`. */
static void until(int at) {
    while (sim.tick_at < at || (sim.timer_at >= 0 && sim.timer_at < at)) {
        if (sim.timer_at >= 0 && sim.timer_at <= sim.tick_at) {
            sim.now = sim.timer_at;
            sim.timer_at = -1;
            follow_up(key_state_timer(&sim.keys, uptime(sim.now)));
        } else {
            sim.now = sim.tick_at;
            tick();
        }
    }
    sim.now = at;
}

/* A sequence starts at boot, unless sim.start is set after this. */
static void begin(const char *name) {
    memset(&sim, 0, sizeof(sim));
    memset(newest_positions, 0, sizeof(newest_positions));
    sim.keys.newest_positions = newest_positions;
    sim.keys.position_count = POSITIONS;
    sim.name = name;
    sim.timer_at = -1;
}

/* A key press that ZMK raises at `at`, stamped `stamp`. */
static void raise_press(int at, uint32_t position, int stamp) {
    until(at);
    if (key_state_press(&sim.keys, position, uptime(stamp))) {
        sim.presses++;
        sim.tick_at = at;
    }
}

static void press(int at, uint32_t position) {
    raise_press(at, position, at);
}

/* A keycode pressed that ZMK raises at `at`, stamped `stamp`. */
static void raise_down(int at, uint8_t mods, int stamp) {
    until(at);
    follow_up(key_state_keycode(&sim.keys, mods, true, uptime(stamp), uptime(at)));
}

static void down(int at, uint8_t mods) {
    raise_down(at, mods, at);
}

static void up(int at, uint8_t mods) {
    until(at);
    follow_up(key_state_keycode(&sim.keys, mods, false, uptime(at), uptime(at)));
}

static void print_payloads(const char *what, const struct payload *p, size_t n) {
    printf("  %s:", what);
    for (size_t i = 0; i < n; i++) {
        printf(" [%d ms: modifiers %02x, %u presses]", p[i].at, p[i].mods, p[i].presses);
    }
    printf("\n");
}

/* Nothing typed for `ms`: once no timer runs, only the clock has to move. */
static void idle(int64_t ms) {
    until(sim.now + 1000);
    sim.start += ms;
}

/* Ends the sequence, a second after its last event. */
static void check(const struct payload *want, size_t n) {
    bool same;

    until(sim.now + 1000);
    same = sim.count == n;
    for (size_t i = 0; same && i < n; i++) {
        same = sim.shown[i].at == want[i].at && sim.shown[i].mods == want[i].mods &&
               sim.shown[i].presses == want[i].presses;
    }
    sequences++;
    if (!same) {
        failures++;
        printf("FAIL %s\n", sim.name);
        print_payloads("want", want, n);
        print_payloads("got", sim.shown, sim.count);
    }
}

#define SHOWS(...)                                                                                 \
    do {                                                                                           \
        static const struct payload want[] = {__VA_ARGS__};                                        \
        check(want, sizeof(want) / sizeof(want[0]));                                               \
    } while (0)

static void presses(void) {
    begin("two keys of a combo that did not come: the second is raised again");
    press(1000, 10);
    press(1010, 11);
    raise_press(1050, 11, 1010);
    SHOWS({1000, 0, 1}, {1010, 0, 2});

    begin("twelve keys of a larger combo that did not come, raised again in every pass but the first");
    for (int i = 0; i < 12; i++) {
        press(1000 + i, 10 + (uint32_t)i);
    }
    for (int pass = 1; pass < 12; pass++) {
        for (int i = pass; i < 12; i++) {
            raise_press(1050 + pass, 10 + (uint32_t)i, 1000 + i);
        }
    }
    SHOWS({1000, 0, 1}, {1001, 0, 2}, {1002, 0, 3}, {1003, 0, 4}, {1004, 0, 5}, {1005, 0, 6},
          {1006, 0, 7}, {1007, 0, 8}, {1008, 0, 9}, {1009, 0, 10}, {1010, 0, 11}, {1011, 0, 12});

    begin("a press that a hold-tap and a combo held back: raised again after eight newer ones");
    for (int i = 0; i < 9; i++) {
        press(1000 + 10 * i, 10 + (uint32_t)i);
    }
    raise_press(1100, 10, 1000);
    SHOWS({1000, 0, 1}, {1010, 0, 2}, {1020, 0, 3}, {1030, 0, 4}, {1040, 0, 5}, {1050, 0, 6},
          {1060, 0, 7}, {1070, 0, 8}, {1080, 0, 9});

    begin("two keys in the same millisecond, both raised again, and one pressed once more");
    press(1500, 11);
    press(1500, 12);
    raise_press(1550, 11, 1500);
    raise_press(1550, 12, 1500);
    press(1600, 11);
    SHOWS({1500, 0, 2}, {1600, 0, 3});

    begin("the keymap's last position, and one past it");
    press(1000, POSITIONS - 1);
    press(1010, POSITIONS + 100);
    SHOWS({1000, 0, 1}, {1010, 0, 2});

    begin("one key pressed twice, and two keys in the same millisecond");
    press(1000, 10);
    press(1080, 10);
    press(1500, 11);
    press(1500, 12);
    SHOWS({1000, 0, 1}, {1080, 0, 2}, {1500, 0, 4});
}

static void modifiers(void) {
    begin("tap: a mod-tap with hold-while-undecided, released within the term");
    press(1000, 10);
    down(1000, LCTRL);
    up(1199, LCTRL);
    down(1199, LETTER);
    up(1199, LETTER);
    SHOWS({1000, 0, 1});

    begin("hold: a modifier held alone");
    press(1000, 10);
    down(1000, LCTRL);
    up(2000, LCTRL);
    SHOWS({1000, 0, 1}, {1200, LCTRL, 1}, {2000, 0, 1});

    begin("hold: a letter typed meanwhile confirms the modifier, one typed later changes nothing");
    press(1000, 10);
    down(1000, LCTRL);
    press(1050, 11);
    down(1050, LETTER);
    up(1100, LETTER);
    press(1900, 11);
    down(1900, LETTER);
    up(1950, LCTRL);
    up(1960, LETTER);
    SHOWS({1000, 0, 1}, {1050, LCTRL, 2}, {1900, LCTRL, 3}, {1950, 0, 3});

    begin("hold: a letter released meanwhile confirms nothing");
    press(1000, 10);
    down(1000, LETTER);
    press(1040, 11);
    down(1040, LSHIFT);
    up(1060, LETTER);
    up(1100, LSHIFT);
    SHOWS({1000, 0, 1}, {1040, 0, 2});

    begin("latch: a short Shift+letter");
    press(1000, 10);
    down(1000, LSHIFT);
    press(1030, 11);
    down(1030, LETTER);
    up(1060, LETTER);
    up(1070, LSHIFT);
    SHOWS({1000, 0, 1}, {1030, LSHIFT, 2}, {1480, 0, 2});

    begin("latch: a short Shift+letter, and the next letter at once");
    press(1000, 10);
    down(1000, LSHIFT);
    press(1030, 11);
    down(1030, LETTER);
    up(1060, LETTER);
    up(1070, LSHIFT);
    press(1080, 12);
    down(1080, LETTER);
    SHOWS({1000, 0, 1}, {1030, LSHIFT, 2}, {1080, LSHIFT, 3}, {1480, 0, 3});

    begin("latch: the same while the low 32 bits of the uptime wrap");
    sim.start = (INT64_C(1) << 32) - 1100;
    press(1000, 10);
    down(1000, LSHIFT);
    press(1030, 11);
    down(1030, LETTER);
    up(1070, LSHIFT);
    press(1080, 12);
    down(1080, LETTER);
    SHOWS({1000, 0, 1}, {1030, LSHIFT, 2}, {1080, LSHIFT, 3}, {1480, 0, 3});

    begin("latch: a short Shift+letter, and a letter that does not put off the latch's end");
    press(1000, 10);
    down(1000, LSHIFT);
    press(1030, 11);
    down(1030, LETTER);
    up(1070, LSHIFT);
    press(1350, 12);
    down(1350, LETTER);
    SHOWS({1000, 0, 1}, {1030, LSHIFT, 2}, {1350, LSHIFT, 3}, {1480, 0, 3});

    begin("latch: a short Shift+letter, and a short Ctrl+letter before its latch is over");
    press(1000, 10);
    down(1000, LSHIFT);
    press(1030, 11);
    down(1030, LETTER);
    up(1070, LSHIFT);
    press(1100, 12);
    down(1100, LCTRL);
    press(1130, 13);
    down(1130, LETTER);
    up(1160, LCTRL);
    SHOWS({1000, 0, 1}, {1030, LSHIFT, 2}, {1100, LSHIFT, 3}, {1130, LSHIFT | LCTRL, 4},
          {1480, LCTRL, 4}, {1580, 0, 4});

    begin("latch: a short Shift+letter, and the next letter 2^31 ms later");
    press(1000, 10);
    down(1000, LSHIFT);
    press(1030, 11);
    down(1030, LETTER);
    up(1070, LSHIFT);
    idle(INT64_C(1) << 31);
    press(2100, 12);
    down(2100, LETTER);
    SHOWS({1000, 0, 1}, {1030, LSHIFT, 2}, {1480, 0, 2}, {2100, 0, 3});

    begin("hold-tap: decided by its timer, its modifier comes a term late");
    press(1000, 10);
    raise_down(1200, LCTRL, 1000);
    up(2000, LCTRL);
    SHOWS({1000, 0, 1}, {1400, LCTRL, 1}, {2000, 0, 1});

    begin("hold-tap: decided by a letter, whose keycode comes after the modifier");
    press(1000, 10);
    press(1050, 11);
    raise_down(1100, LCTRL, 1000);
    raise_down(1100, LETTER, 1050);
    up(1100, LETTER);
    up(1600, LCTRL);
    SHOWS({1000, 0, 1}, {1050, 0, 2}, {1100, LCTRL, 2}, {1600, 0, 2});

    begin("hold-tap: decided by its timer while another modifier's term runs");
    press(950, 10);
    down(1000, LCTRL);
    raise_down(1150, LALT, 950);
    up(1700, LCTRL);
    up(1800, LALT);
    SHOWS({950, 0, 1}, {1200, LCTRL, 1}, {1350, LCTRL | LALT, 1}, {1700, LALT, 1}, {1800, 0, 1});

    begin("lazy sticky key: tapped, its modifier comes after the next letter's keycode");
    press(1000, 10);
    press(1300, 11);
    down(1300, LETTER);
    down(1300, LSHIFT);
    up(1400, LETTER);
    up(1400, LSHIFT);
    SHOWS({1000, 0, 1}, {1300, LSHIFT, 2}, {1750, 0, 2});

    begin("lazy sticky key: with quick-release, its modifier is also released before the letter is");
    press(1000, 10);
    press(1300, 11);
    down(1300, LETTER);
    down(1300, LSHIFT);
    up(1300, LSHIFT);
    up(1400, LETTER);
    SHOWS({1000, 0, 1}, {1300, LSHIFT, 2}, {1750, 0, 2});

    begin("lazy sticky key: two of them before one letter");
    press(1000, 10);
    press(1100, 11);
    press(1300, 12);
    down(1300, LETTER);
    down(1300, LSHIFT);
    down(1300, LCTRL);
    up(1400, LETTER);
    up(1400, LSHIFT);
    up(1400, LCTRL);
    SHOWS({1000, 0, 1}, {1100, 0, 2}, {1300, LSHIFT | LCTRL, 3}, {1750, 0, 3});

    begin("lazy sticky key: its modifier comes in the millisecond after the letter's keycode");
    press(1000, 10);
    press(1300, 11);
    down(1300, LETTER);
    raise_down(1301, LSHIFT, 1300);
    up(1400, LETTER);
    up(1400, LSHIFT);
    SHOWS({1000, 0, 1}, {1300, 0, 2}, {1301, LSHIFT, 2}, {1751, 0, 2});

    begin("hold-tap: pressed in a letter's millisecond, decided by its timer");
    press(1000, 10);
    down(1000, LETTER);
    press(1000, 11);
    raise_down(1200, LCTRL, 1000);
    up(2000, LCTRL);
    SHOWS({1000, 0, 2}, {1400, LCTRL, 2}, {2000, 0, 2});

    begin("hold-tap: decided by its timer after an encoder's keycode, which has no key press");
    press(1000, 10);
    down(1100, LETTER);
    up(1105, LETTER);
    raise_down(1200, LCTRL, 1000);
    up(2000, LCTRL);
    SHOWS({1000, 0, 1}, {1400, LCTRL, 1}, {2000, 0, 1});

    begin("roll: a modifier's key pressed 1 ms after a letter's, tapped");
    press(1000, 10);
    down(1000, LETTER);
    press(1001, 11);
    down(1001, LSHIFT);
    up(1100, LETTER);
    up(1150, LSHIFT);
    SHOWS({1000, 0, 1}, {1001, 0, 2});

    begin("roll: a modifier's key pressed 1 ms after a letter's, held");
    press(1000, 10);
    down(1000, LETTER);
    press(1001, 11);
    down(1001, LSHIFT);
    up(1100, LETTER);
    up(2000, LSHIFT);
    SHOWS({1000, 0, 1}, {1001, 0, 2}, {1201, LSHIFT, 2}, {2000, 0, 2});

    begin("roll: both presses in one millisecond, as a split's link delivers them");
    press(1000, 10);
    down(1000, LETTER);
    press(1000, 11);
    down(1000, LSHIFT);
    up(1100, LETTER);
    up(1150, LSHIFT);
    SHOWS({1000, 0, 2});

    begin("two modifiers, each after its own term");
    down(1000, LCTRL);
    down(1150, LALT);
    up(1700, LCTRL);
    up(1800, LALT);
    SHOWS({1200, LCTRL, 0}, {1350, LCTRL | LALT, 0}, {1700, LALT, 0}, {1800, 0, 0});

    begin("two modifiers held, pressed while the timer of a tapped one runs");
    down(1000, LSHIFT);
    down(1060, LCTRL);
    up(1080, LSHIFT);
    down(1120, LALT);
    up(1900, LCTRL);
    up(2000, LALT);
    SHOWS({1260, LCTRL, 0}, {1320, LCTRL | LALT, 0}, {1900, LALT, 0}, {2000, 0, 0});

    begin("two keys of one modifier: it shows until the second is released");
    down(1000, LSHIFT);
    down(1500, LSHIFT);
    up(1800, LSHIFT);
    up(2400, LSHIFT);
    SHOWS({1200, LSHIFT, 0}, {2400, 0, 0});

    begin("two keys of one modifier: its term is the first one's, also when that is released in it");
    down(1000, LSHIFT);
    down(1100, LSHIFT);
    up(1150, LSHIFT);
    up(1800, LSHIFT);
    SHOWS({1200, LSHIFT, 0}, {1800, 0, 0});

    begin("one keycode of two modifiers");
    down(1000, LCTRL | LSHIFT);
    up(2000, LCTRL | LSHIFT);
    SHOWS({1200, LCTRL | LSHIFT, 0}, {2000, 0, 0});
}

int main(void) {
    presses();
    modifiers();
    printf("%d sequences, %d with other payloads than expected\n", sequences, failures);
    return failures > 0;
}
