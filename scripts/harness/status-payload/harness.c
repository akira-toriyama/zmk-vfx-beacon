/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * Which manufacturer data the observer takes for its keyboard's status payload:
 * beacon_payload_is_ours() of src/status_payload.h, given the layout in literal
 * bytes. A change of the layout therefore fails here until it is made in this
 * file too, with a new version.
 *
 * Every candidate is a heap block of its own length, so that AddressSanitizer
 * stops a read past the end of a short one.
 *
 * Exit 0 when every answer was right, 1 otherwise, with the wrong ones listed.
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "status_payload.h"

#define VERSION_AT 4
#define CHANNEL_AT 5

/* Version 3 on channel 7: batteries 80 and 65, 12 key presses, left Shift. */
#define CHANNEL 7
static const uint8_t payload[] = {0xff, 0xff, 0x56, 0x42, 3, CHANNEL, 80, 65, 12, 0x02};

/* The filter reads none of these, so a field that moves is noticed only here. */
_Static_assert(BEACON_PAYLOAD_OFFSET_LEFT == 6 && BEACON_PAYLOAD_OFFSET_RIGHT == 7 &&
                   BEACON_PAYLOAD_OFFSET_KEYSTROKES == 8 && BEACON_PAYLOAD_OFFSET_MODIFIERS == 9,
               "a field of the payload moved: that is a new version");

static int checks;
static int failures;

static void check(bool want, const uint8_t *data, size_t len, uint8_t channel, const char *what,
                  ...) {
    uint8_t *block = malloc(len > 0 ? len : 1);
    if (block == NULL) {
        abort();
    }
    memcpy(block, data, len);
    const bool got = beacon_payload_is_ours(block, len, channel);
    free(block);

    checks++;
    if (got == want) {
        return;
    }
    failures++;
    va_list args;
    va_start(args, what);
    printf("FAIL %s: ", got ? "taken" : "dropped");
    vprintf(what, args);
    printf("\n");
    va_end(args);
}

/* The payload with one byte replaced. */
static void check_byte(bool want, size_t at, uint8_t value, uint8_t channel, const char *what) {
    uint8_t changed[sizeof(payload)];
    memcpy(changed, payload, sizeof(changed));
    changed[at] = value;
    check(want, changed, sizeof(changed), channel, "%s, byte %zu = %u, observer's channel %u",
          what, at, value, channel);
}

int main(void) {
    check(true, payload, sizeof(payload), CHANNEL, "the payload itself");

    /* 0, the default, included: it neither hears every channel nor is heard on
     * every one. */
    static const uint8_t observers[] = {0, 1, CHANNEL, 255};
    for (size_t i = 0; i < sizeof(observers); i++) {
        for (int sent = 0; sent <= 255; sent++) {
            check_byte(sent == observers[i], CHANNEL_AT, (uint8_t)sent, observers[i],
                       "another channel");
        }
    }

    for (int version = 0; version <= 255; version++) {
        check_byte(version == 3, VERSION_AT, (uint8_t)version, CHANNEL, "another version");
    }

    /* Shorter ones cut off at the end, longer ones filled up with zeros. */
    uint8_t longer[31] = {0};
    memcpy(longer, payload, sizeof(payload));
    for (size_t len = 0; len <= sizeof(longer); len++) {
        check(len == sizeof(payload), longer, len, CHANNEL, "%zu bytes", len);
    }

    for (size_t at = 0; at < VERSION_AT; at++) {
        check_byte(false, at, (uint8_t)~payload[at], CHANNEL, "another prefix");
    }

    /* What a keyboard says of itself decides nothing. */
    for (size_t at = CHANNEL_AT + 1; at < sizeof(payload); at++) {
        check_byte(true, at, 0, CHANNEL, "another state");
        check_byte(true, at, 255, CHANNEL, "another state");
    }

    /* Version 2 had no channel: its left battery is where the channel is now. */
    static const uint8_t version_2[] = {0xff, 0xff, 0x56, 0x42, 2, CHANNEL, 65, 12, 0x02};
    check(false, version_2, sizeof(version_2), CHANNEL, "a version 2 payload");

    printf("%d payloads, %d taken or dropped wrongly\n", checks, failures);
    return failures > 0 ? 1 : 0;
}
