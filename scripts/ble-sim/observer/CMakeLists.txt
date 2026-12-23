# Copyright (c) 2026 akira-toriyama
# SPDX-License-Identifier: MIT

cmake_minimum_required(VERSION 3.20)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(beacon_observer)

set(module_src ${CMAKE_CURRENT_SOURCE_DIR}/../../../src)
target_sources(app PRIVATE main.c ${module_src}/status_observer.c)
target_include_directories(app PRIVATE ${module_src})
