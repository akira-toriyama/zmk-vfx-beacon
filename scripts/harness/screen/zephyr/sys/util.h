/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * What src/ takes of zephyr/sys/util.h, for this computer.
 */

#pragma once

#include <assert.h>
#include <stdint.h>

/* As Zephyr's: 1 for a CONFIG_ symbol defined as 1, else 0, also in an #if. */
#define _XXXX1 _YYYY,
#define IS_ENABLED(config) _IS_ENABLED1(config)
#define _IS_ENABLED1(config) _IS_ENABLED2(_XXXX##config)
#define _IS_ENABLED2(one_or_two) _IS_ENABLED3(one_or_two 1, 0)
#define _IS_ENABLED3(ignored, value, ...) value

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define ARRAY_SIZE(array) (sizeof(array) / sizeof((array)[0]))
#define ARG_UNUSED(x) (void)(x)
#define BUILD_ASSERT(condition, message) _Static_assert(condition, message)
