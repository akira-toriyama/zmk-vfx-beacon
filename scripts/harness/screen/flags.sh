#!/usr/bin/env bash
#
# flags.sh DIR: compile LVGL into DIR, and print the arguments with which run.sh
# compiles the harness against it, one a line.
#
# The LVGL is the one that the firmware has: LVGL_DIR when it is set, else the
# copy in the workspace of scripts/build.sh, else a fresh one, at the commit that
# ZMK main names in app/west.yml (config/west.yml: the module tracks ZMK main).
#
# Environment: CC (default cc), LVGL_DIR (an LVGL checkout), ZMK_WS (the
# workspace of scripts/build.sh).
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT="${1:?flags.sh: the directory to compile into}"
WORKSPACE="${ZMK_WS:-$HOME/.cache/zmk-vfx-beacon}/ws/modules/lib/gui/lvgl"

# Sources only, by a partial clone: the whole repository is mostly pictures.
fetch() {
  local dir=$1 revision
  revision="$(curl -fsS --retry 3 https://raw.githubusercontent.com/zmkfirmware/zmk/main/app/west.yml |
    awk '$1 == "-" { name = $3 } name == "lvgl" && $1 == "revision:" { print $2 }')"
  if [ -z "$revision" ]; then
    echo "flags.sh: ZMK's app/west.yml names no revision of lvgl" >&2
    return 1
  fi
  git init --quiet "$dir"
  git -C "$dir" remote add origin https://github.com/zmkfirmware/lvgl
  git -C "$dir" sparse-checkout set src
  git -C "$dir" fetch --quiet --depth 1 --filter=blob:none origin "$revision"
  git -C "$dir" -c advice.detachedHead=false checkout --quiet FETCH_HEAD
}

if [ -n "${LVGL_DIR:-}" ]; then
  lvgl="$(cd "$LVGL_DIR" && pwd)"
elif [ -f "$WORKSPACE/lvgl.h" ]; then
  lvgl="$WORKSPACE"
else
  lvgl="$OUT/lvgl"
  fetch "$lvgl"
fi
echo "LVGL $(git -C "$lvgl" rev-parse HEAD) in $lvgl" >&2

# LVGL is not under test: no sanitizer and no warnings.
mkdir "$OUT/objects"
cd "$OUT/objects"
find "$lvgl/src" -name '*.c' -print0 |
  xargs -0 -n 16 -P "$(getconf _NPROCESSORS_ONLN)" \
    "${CC:-cc}" -std=c99 -O1 -w -include "$HERE/autoconf.h" -c
ar rc "$OUT/liblvgl.a" ./*.o

printf '%s\n' -include "$HERE/autoconf.h" -isystem "$lvgl" "$OUT/liblvgl.a" -lm
