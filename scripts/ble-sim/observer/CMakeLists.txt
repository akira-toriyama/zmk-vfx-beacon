# Copyright (c) 2026 akira-toriyama
# SPDX-License-Identifier: MIT

cmake_minimum_required(VERSION 3.20)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(beacon_observer)

set(module_src ${CMAKE_CURRENT_SOURCE_DIR}/../../../src)
target_sources(app PRIVATE main.c ${module_src}/status_observer.c)
target_include_directories(app PRIVATE ${module_src})
# This app does not read the module's Kconfig. The channel is the central's, from
# test/nrf52_bsim.conf; the log level is the module's default, INF.
target_compile_definitions(app PRIVATE
  CONFIG_BEACON_CHANNEL=7
  CONFIG_BEACON_LOG_LEVEL=3
  CONFIG_BEACON_LOG_INF=1
)
