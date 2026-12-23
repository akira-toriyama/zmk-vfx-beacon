/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * A fuel gauge whose state of charge is its devicetree node's `level`, for
 * ZMK's battery reporting on the simulated boards, which have no battery.
 */

#define DT_DRV_COMPAT beacon_sim_battery

#include <errno.h>

#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>

struct sim_battery_config {
    int32_t level;
};

static int sim_battery_fetch(const struct device *dev, enum sensor_channel chan) {
    ARG_UNUSED(dev);
    return chan == SENSOR_CHAN_GAUGE_STATE_OF_CHARGE || chan == SENSOR_CHAN_ALL ? 0 : -ENOTSUP;
}

static int sim_battery_get(const struct device *dev, enum sensor_channel chan,
                           struct sensor_value *val) {
    const struct sim_battery_config *cfg = dev->config;

    if (chan != SENSOR_CHAN_GAUGE_STATE_OF_CHARGE) {
        return -ENOTSUP;
    }
    val->val1 = cfg->level;
    val->val2 = 0;
    return 0;
}

static DEVICE_API(sensor, sim_battery_api) = {
    .sample_fetch = sim_battery_fetch,
    .channel_get = sim_battery_get,
};

#define SIM_BATTERY(n)                                                                             \
    static const struct sim_battery_config config_##n = {.level = DT_INST_PROP(n, level)};         \
    SENSOR_DEVICE_DT_INST_DEFINE(n, NULL, NULL, NULL, &config_##n, POST_KERNEL,                    \
                                 CONFIG_SENSOR_INIT_PRIORITY, &sim_battery_api);

DT_INST_FOREACH_STATUS_OKAY(SIM_BATTERY)
