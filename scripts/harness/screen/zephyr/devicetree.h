/*
 * Copyright (c) 2026 akira-toriyama
 *
 * SPDX-License-Identifier: MIT
 *
 * The chosen display's size, that of boards/shields/prospector/prospector.overlay.
 */

#pragma once

#define DT_CHOSEN(chosen) chosen
#define DT_PROP(node, property) PANEL_##property
#define PANEL_width 280
#define PANEL_height 240
