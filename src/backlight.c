/*
 * Copyright (c) 2024 carrefinho
 * Copyright (c) 2025 Prospector ZMK Module Contributors
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * The PWM backlight (backlight.h). It is lit before LVGL and ZMK's display
 * start (SYS_INIT APPLICATION 50; LVGL's glue is APPLICATION 90 and ZMK's
 * display starts from main()), so a screen that never draws still lights up
 * instead of looking dead. The panel driver itself is earlier (POST_KERNEL)
 * and leaves the panel blanked until ZMK unblanks it. Derived from
 * prospector-zmk-module v2.2.3
 * boards/shields/prospector_scanner/src/backlight_init.c; the brightness comes
 * from Kconfig instead of a constant. The backlight is the LED that the
 * devicetree's chosen beacon,backlight names, never an LED by its number: a
 * shield's pwm-leds node can merge into its board's, whose LEDs come first.
 */

#include <zephyr/device.h>
#include <zephyr/drivers/led.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "backlight.h"

LOG_MODULE_REGISTER(beacon_backlight, CONFIG_BEACON_LOG_LEVEL);

#define BACKLIGHT_NODE DT_CHOSEN(beacon_backlight)

BUILD_ASSERT(DT_NODE_HAS_COMPAT_STATUS(DT_PARENT(BACKLIGHT_NODE), pwm_leds, okay),
             "the chosen beacon,backlight is not an LED of an okay pwm-leds node");

static const struct device *const leds = DEVICE_DT_GET(DT_PARENT(BACKLIGHT_NODE));

int beacon_backlight_set(uint8_t percent) {
    return led_set_brightness(leds, DT_NODE_CHILD_IDX(BACKLIGHT_NODE), percent);
}

static int backlight_init(void) {
    if (!device_is_ready(leds)) {
        LOG_ERR("backlight not ready");
        return -ENODEV;
    }

    int ret = beacon_backlight_set(CONFIG_BEACON_BACKLIGHT_BRIGHTNESS);
    if (ret < 0) {
        LOG_ERR("backlight brightness: %d", ret);
        return ret;
    }

    return 0;
}

SYS_INIT(backlight_init, APPLICATION, 50);
