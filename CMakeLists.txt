# Copyright (c) 2026 akira-toriyama
# SPDX-License-Identifier: MIT
#
# The status screen is BEACON_SCREEN's, which another display device than the
# prospector shield can turn on too, so its sources are added here: Zephyr reads
# a shield's own CMakeLists.txt only in a build of that shield. Every BEACON_
# symbol in the block is off without BEACON_SCREEN.

if(CONFIG_BEACON_SCREEN)
  target_sources(app PRIVATE src/status_observer.c src/prospector_screen.c src/hp_bar.c)
  target_sources_ifdef(CONFIG_BEACON_BACKLIGHT app PRIVATE src/backlight.c)
  # The name row's katakana font (generated: tools/pkmn_font.py).
  target_sources_ifdef(CONFIG_BEACON_HP_BAR_NAME_ROW app PRIVATE src/font_pkmn.c)
  target_sources_ifdef(CONFIG_BEACON_SCREEN_OFF app PRIVATE src/screen_off.c)
  target_sources_ifdef(CONFIG_BEACON_SPRITE app PRIVATE src/sprite.c src/sprite_clock.c src/sprite_pack.c src/inflate.c)
  target_sources_ifdef(CONFIG_BEACON_SPRITE_RECEIVE app PRIVATE src/ble_receiver.c src/sprite_room.c)
endif()

target_sources_ifdef(CONFIG_BEACON_BOOTLOADER_ON_1200_BAUD app PRIVATE src/bootloader_on_1200_baud.c)
target_sources_ifdef(CONFIG_BEACON_SCREEN_DUMP app PRIVATE src/screen_dump.c)
target_sources_ifdef(CONFIG_BEACON_STATUS_BROADCAST app PRIVATE src/status_broadcaster.c src/key_state.c)

# What a sprite pack must leave of the LVGL pool, for the screen's widgets and
# timers and the draw tasks, whose allocations nothing checks. On hardware the
# pool peaks 3,852 bytes above the sprite's block. An HP bar at 5 or less adds
# at most 0.8 KB, the layer through which LVGL draws so short a bar (measured on
# a 64-bit host). The build holds an embedded GIF to the reserve below, and
# src/sprite.c every pack that it opens.
if(CONFIG_BEACON_SPRITE)
  set(sprite_reserve_bytes 8192)
  target_compile_definitions(app PRIVATE BEACON_SPRITE_POOL_RESERVE=${sprite_reserve_bytes})
endif()

# The sprite GIF named by CONFIG_BEACON_SPRITE_GIF is converted at configure
# time into a sprite pack (tools/sprite_pack.py, docs/sprite-pack.md) and
# embedded from the build tree only (never next to the sources: the file is
# personal and stays out of git). The converter prints the size of the pack's
# canvas (the box that the GIF's pictures ink together, its transparent margin
# cut off), from which the LVGL pool check computes what the player keeps for
# the whole run: a packed canvas and the decoded picture 0 (stride x height
# bytes each). The size goes to the sources as BEACON_SPRITE_CANVAS_W/_H, and
# prospector_screen.c asserts that it fits the sprite box it lays out. The name
# goes into the pack too, as the converter checks it (15 bytes of UTF-8 in one
# of the HP bar's two alphabets; its message names no character of it, and says
# which of the two inputs is wrong); no message here echoes the path or the
# name. A build without a GIF (CI's images of build.yaml, the release) has no
# embedded pack: with CONFIG_BEACON_SPRITE_RECEIVE the player then waits for a
# received one, which it holds to the same box and reserve (src/sprite.c).
if(CONFIG_BEACON_SPRITE_EMBEDDED)
  set(sprite_gif "${CONFIG_BEACON_SPRITE_GIF}")
  set(sprite_pack_py "${CMAKE_CURRENT_SOURCE_DIR}/tools/sprite_pack.py")
  set(sprite_bin "${CMAKE_CURRENT_BINARY_DIR}/beacon_sprite.spk")

  if(NOT IS_ABSOLUTE "${sprite_gif}")
    message(FATAL_ERROR "CONFIG_BEACON_SPRITE_GIF must be an absolute path")
  endif()
  if(NOT EXISTS "${sprite_gif}")
    message(FATAL_ERROR "CONFIG_BEACON_SPRITE_GIF: no such file")
  endif()
  # execute_process registers no dependency: a changed GIF or converter must re-run it.
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
               "${sprite_gif}" "${sprite_pack_py}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/gifpics.py")
  execute_process(COMMAND ${PYTHON_EXECUTABLE} "${sprite_pack_py}" pack --name "${CONFIG_BEACON_SPRITE_NAME}"
                          -o "${sprite_bin}" "${sprite_gif}"
                  RESULT_VARIABLE sprite_rc OUTPUT_VARIABLE sprite_out ERROR_VARIABLE sprite_err)
  if(NOT sprite_rc EQUAL 0)
    message(FATAL_ERROR "CONFIG_BEACON_SPRITE_GIF and CONFIG_BEACON_SPRITE_NAME do not convert to a sprite pack: ${sprite_err}")
  endif()
  string(REGEX MATCH
         "animation 0: ([0-9]+)x([0-9]+) bpp ([0-9]+) colours ([0-9]+) pictures ([0-9]+) frames ([0-9]+) bytes ([0-9]+)"
         sprite_line "${sprite_out}")
  if(sprite_line STREQUAL "")
    message(FATAL_ERROR "CONFIG_BEACON_SPRITE_GIF: the converter printed no size: ${sprite_out}")
  endif()
  set(sprite_w ${CMAKE_MATCH_1})
  set(sprite_h ${CMAKE_MATCH_2})
  set(sprite_bpp ${CMAKE_MATCH_3})
  target_compile_definitions(app PRIVATE BEACON_SPRITE_CANVAS_W=${sprite_w} BEACON_SPRITE_CANVAS_H=${sprite_h})

  if(sprite_bpp EQUAL 4)
    math(EXPR sprite_stride "(${sprite_w} + 1) / 2")
  else()
    set(sprite_stride ${sprite_w})
  endif()
  math(EXPR sprite_need "2 * ${sprite_stride} * ${sprite_h} + ${sprite_reserve_bytes}")
  if(sprite_need GREATER CONFIG_LV_Z_MEM_POOL_SIZE)
    math(EXPR sprite_pool_fit "(${sprite_need} + 4095) / 4096 * 4096")
    message(FATAL_ERROR
            "CONFIG_BEACON_SPRITE_GIF: a ${sprite_w}x${sprite_h} sprite at ${sprite_bpp} bits a pixel needs about "
            "${sprite_need} bytes of the LVGL pool (canvas, dictionary, screen reserve), CONFIG_LV_Z_MEM_POOL_SIZE is "
            "${CONFIG_LV_Z_MEM_POOL_SIZE}; CONFIG_LV_Z_MEM_POOL_SIZE=${sprite_pool_fit} would fit, if RAM allows")
  endif()
  message(STATUS "Sprite: ${sprite_line}; about ${sprite_need} of ${CONFIG_LV_Z_MEM_POOL_SIZE} pool bytes")

  set(sprite_inc "${CMAKE_CURRENT_BINARY_DIR}/beacon_sprite_pack.inc")
  generate_inc_file_for_target(app "${sprite_bin}" "${sprite_inc}")
  target_include_directories(app PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
endif()
