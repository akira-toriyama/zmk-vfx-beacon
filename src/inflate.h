/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * Raw deflate (RFC 1951) into a buffer of a known size. Plain C, no Zephyr.
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

/* Inflates one raw deflate stream into exactly out_len bytes. dict (dict_len
 * bytes) stands before the output for back references, NULL for none.
 * 0 on success, negative on malformed data or a stream of another length. */
int beacon_inflate(const uint8_t *in, size_t in_len, uint8_t *out, size_t out_len,
                   const uint8_t *dict, size_t dict_len);
