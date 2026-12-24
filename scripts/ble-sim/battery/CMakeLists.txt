# Copyright (c) 2026 akira-toriyama
# SPDX-License-Identifier: MIT

if(CONFIG_BEACON_SIM_BATTERY)
  zephyr_library()
  zephyr_library_sources(sim_battery.c)
endif()
