#!/usr/bin/env bash
#
# Build this repository's firmware in Docker (zmkfirmware/zmk-build-arm:stable,
# the image ZMK's own CI uses) and copy the images to ./firmware/. The script
# itself runs on the host, which needs bash, rsync, shasum and flock (on macOS its
# own lockf) besides Docker.
#
#   ./scripts/build.sh                    # every target in build.yaml
#   ./scripts/build.sh prospector         # one shield; its board comes from build.yaml
#   ./scripts/build.sh <board>:<shield>   # a pair that build.yaml does not list
#   ./scripts/build.sh --logging
#   ./scripts/build.sh --reset
#   ./scripts/build.sh --sprite <gif> --sprite-name <text>
#   ./scripts/build.sh --sprite-conf <dir>/sprite.conf
#   ./scripts/build.sh prospector --kconfig CONFIG_LV_USE_SYSMON=y \
#     --kconfig CONFIG_LV_USE_PERF_MONITOR=y --tag perf
#   ./scripts/build.sh --update           # west update first
#   ./scripts/build.sh --clean            # delete what it made in the workspace and exit
#
# --logging, --reset, --sprite and --sprite-conf build the prospector shield
# only: without a target the run takes build.yaml's prospector, and a run that
# names another target stops (corne_left and reviung41, the broadcaster's
# checks: their nice!nano has no CDC ACM node for the log, and the sprite and
# its room are the status screen's, which only the prospector shield turns on).
# --kconfig, --tag and --update with no target build every image.
#
# Options (local builds only: CI's build.yaml images and the release take none):
#   --logging         USB CDC logging: CONFIG_ZMK_USB_LOGGING=y, a 4 KiB CDC ring
#                     buffer that holds the boot log until the host opens the
#                     port (ZMK's 1 KiB default keeps about 1 KB of it), and ZMK
#                     at INFO level (CONFIG_ZMK_LOGGING_MINIMAL=y). For ZMK's
#                     DEBUG add --kconfig CONFIG_ZMK_LOGGING_MINIMAL=n. This
#                     module's own lines have a level of their own, INFO by
#                     default: --kconfig CONFIG_BEACON_LOG_LEVEL_WRN=y leaves
#                     only its warnings and errors.
#   --reset           erase the sprite room, where the device keeps the pack it
#                     received last, at every boot
#                     (CONFIG_BEACON_SPRITE_ROOM_RESET_ON_START=y, whose help
#                     says what for). Flash the image, let it boot once, then
#                     flash the usual one again.
#   --sprite <gif>    embed a GIF sprite, the front view only
#                     (CONFIG_BEACON_SPRITE_GIF); the prospector shield only.
#                     Sprite GIFs are personal files: copied into the workspace
#                     only, never into a repository, CI or a release, and never
#                     printed by path.
#   --sprite-name <text>
#                     the sprite's name above the HP bar (CONFIG_BEACON_SPRITE_NAME,
#                     needs --sprite): 15 bytes of UTF-8 at most, printable ASCII
#                     or katakana (tools/sprite_pack.py says which characters),
#                     without a double quote, a backslash or "??". It names the
#                     GIF's subject, so only whether it is ASCII or katakana
#                     is printed, never its length.
#   --sprite-conf <file>
#                     --sprite and --sprite-name, both read from the sprite.conf
#                     that tools/sprite_fetch.py writes; not with either.
#   --kconfig CONFIG_NAME=VALUE
#                     one more Kconfig line, merged after the sprite, logging and
#                     reset lines. Repeatable; the images carry -kconfig. A line
#                     that does not take stops the run.
#                     CONFIG_BEACON_SPRITE_RECEIVE=n builds without the
#                     receiver. CONFIG_BEACON_SPRITE_GIF and
#                     CONFIG_BEACON_SPRITE_NAME go only through the options
#                     above, and no line that turns the status screen off
#                     (CONFIG_ZMK_DISPLAY=n, CONFIG_BEACON_SCREEN=n, CONFIG_BT=n,
#                     CONFIG_ZMK_DISPLAY_STATUS_SCREEN_BUILT_IN=y) combines with
#                     a sprite.
#   --tag <name>      appended to the build directory and the image name.
#   --update          west update before building: moves zmk@main and its modules.
#   --clean           delete the workspace's five directories (below) and exit;
#                     anything else in $ZMK_WS stays.
#
# Images: firmware/<shield>[-sprite][-logging][-kconfig][_RESET][-<tag>].uf2
# (git-ignored), copied once every target of the run has built and has every
# setting its confs give it (scripts/zmk-west.sh, which runs the west commands
# here and in CI, checks them). No message
# prints an argument that could be the GIF's path or the sprite's name. The run
# ends with one line per image (sha256, FLASH and RAM use) and the revisions it
# built from.
#
# Exit 0 once every image is built and copied (--clean: the workspace deleted);
# 2 for bad usage (an unknown option or argument, a shield build.yaml does not
# list, options that do not combine, a ZMK_WS that cannot be the workspace); 1
# when a host tool is missing, Docker is not running, another run uses the
# workspace, build.yaml yields no target or has an item without a plain board
# and shield, the GIF cannot be copied, a setting did not take, or --clean
# cannot delete the workspace; a failed build or copy exits with that command's
# status.
#
# Keep the output of a sprite build and its build.log out of anything public.
# The GIF's size, CMake's "Sprite:" line (canvas, bits a pixel, colours,
# pictures, frames, bytes) and the image's FLASH use can name a GIF of a public
# collection to someone who has it, and the name's alphabet says whether its
# katakana name fit.
#
# Turns: one local build at a time on this host, zmk-vfx-lantern's build.sh and
# akira-toriyama/canon's build-zmk.sh included and whatever their ZMK_WS
# (~/.cache/zmk-docker-build.lock). A run that finds another one building says
# which on stderr, waits for it to end and then reads its inputs anew.
#
# Workspace under $ZMK_WS, an absolute path outside this repository (default
# ~/.cache/zmk-vfx-beacon), one for every checkout (.lock: a run stops at once
# while a --clean uses it), kept between runs so that west update runs once per
# config/west.yml:
#   ws/       west topdir: ws/config (a copy of this repository's config/),
#             .west/ (.west/beacon-updated: the config/west.yml of the last
#             west update that ended well), zmk/, zephyr/, modules/, and
#             build/<image name>/ with build.log, zephyr/.config,
#             zephyr/zephyr.dts and zephyr/zmk.map
#   module/   this repository's working tree without what its .gitignore files
#             name, the Zephyr module root
#   sprite/   this run's GIF as sprite.gif and its Kconfig fragment sprite.conf
#   kconfig/  this run's logging.conf (--logging), reset.conf (--reset) and
#             extra.conf (--kconfig)
#   output/   the images of the last run, emptied at its start
# The topdir stays outside the module root on purpose (config/west.yml).
#
# Environment: ZMK_WS (the workspace), ZMK_IMAGE (the build image).
set -euo pipefail

ARGV=("$@")
# A relative --sprite or --sprite-conf path is the caller's.
CALLER_DIR="$PWD"
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO"

WS="${ZMK_WS:-$HOME/.cache/zmk-vfx-beacon}"
IMAGE="${ZMK_IMAGE:-zmkfirmware/zmk-build-arm:stable}"
TOP="$WS/ws"
MOD="$WS/module"
# The workspace's directories in the order --clean deletes them: ws/, the slow
# one, while module/ is still there, so that check_ws knows an interrupted one.
WS_DIRS=(sprite kconfig output ws module)
CLEAN=0
FORCE_UPDATE=0
LOGGING=0
RESET=0
SPRITE=""
SPRITE_NAME=""
SPRITE_CONF=""
TAG=""
KCONFIG=()
SHIELDS=()

# Under CONFIG_ZMK_USB_LOGGING ZMK defaults to a 1 KiB CDC ring, which keeps
# about 1 KB of the boot log until a host opens the port, and ZMK at DEBUG
# (zmk app/Kconfig); 4 KiB keeps all of it. The ring is allocated twice (RX and
# TX, Zephyr cdc_acm.c): 6 KiB more RAM.
LOGGING_CONF=(
  CONFIG_ZMK_USB_LOGGING=y
  CONFIG_USB_CDC_ACM_RINGBUF_SIZE=4096
  CONFIG_ZMK_LOGGING_MINIMAL=y
)
RESET_CONF=CONFIG_BEACON_SPRITE_ROOM_RESET_ON_START=y

die() {
  local rc=$1
  shift
  echo "build.sh: $*" >&2
  exit "$rc"
}

# Whether directory $1 is $2 or lies below it. -ef compares the directories
# themselves, so a symbolic link or another spelling of a path hides nothing.
within() {
  local dir
  dir="$(cd "$1" 2>/dev/null && pwd -P)" || return 1
  until [ "$dir" -ef "$2" ]; do
    if [ "$dir" = / ]; then return 1; fi
    dir="$(dirname "$dir")"
  done
}

ws_has_dirs() {
  local d
  for d in "${WS_DIRS[@]}"; do
    if [ -e "$WS/$d" ]; then return 0; fi
  done
  return 1
}

# A run and --clean both delete in $WS, and ZMK_WS may name any directory. A
# relative one would be read from the repository root (the cd above), and a
# workspace in the repository would be copied into its own module/ and put
# west's clones in the module root.
check_ws() {
  local dir="$WS" d
  case "$WS" in /*) ;; *) die 2 "ZMK_WS takes an absolute path" ;; esac
  case "$WS/" in */./* | */../*) die 2 "ZMK_WS takes a path without . or .. in it" ;; esac
  while [ ! -d "$dir" ]; do dir="$(dirname "$dir")"; done
  if within "$dir" "$REPO"; then die 2 "ZMK_WS lies inside this repository: the workspace stays outside it"; fi
  for d in "${WS_DIRS[@]}"; do
    if within "$REPO" "$WS/$d"; then die 2 "this repository lies inside the workspace's $d/, which a run rewrites: set another ZMK_WS"; fi
  done
  if ws_has_dirs && { [ ! -d "$WS/ws" ] || [ ! -d "$WS/module" ]; }; then
    die 2 "$WS holds one of ${WS_DIRS[*]} but not both ws and module: no workspace of this script, which deletes those. Move them away or set another ZMK_WS"
  fi
}

# One run at a time on the workspace, whichever checkout it is started from: a
# second run would put its own tree into the first one's images. The lock is on
# the descriptor, so it is held while this script or its docker client is alive.
lock_workspace() {
  local rc=0
  if ! mkdir -p "$WS" 2>/dev/null || ! exec 9>>"$WS/.lock"; then die 1 "cannot write $WS"; fi
  if command -v lockf >/dev/null; then
    lockf -s -t 0 9 || rc=$?
    if [ "$rc" -eq 75 ]; then die 1 "another build.sh uses $WS"; fi
  else
    flock -n 9 || rc=$?
    if [ "$rc" -eq 1 ]; then die 1 "another build.sh uses $WS"; fi
  fi
  [ "$rc" -eq 0 ] || die 1 "cannot lock $WS/.lock"
}

clean_workspace() {
  local d
  if ! ws_has_dirs; then
    echo "no workspace at $WS"
    return
  fi
  lock_workspace
  echo "removing ${WS_DIRS[*]} in the workspace $WS"
  # On Linux the container's files belong to root, and only a container (or
  # sudo) can delete them. The first directory that stays ends the loop, so that
  # module/ goes last here too. --init as in the build below: Ctrl-C stops the
  # container, which would else go on deleting after the lock is gone.
  for d in "${WS_DIRS[@]}"; do
    if ! rm -rf "${WS:?}/$d" 2>/dev/null; then
      docker run --rm --init -v "$WS:/workspace" -w /workspace "$IMAGE" rm -rf "${WS_DIRS[@]}" ||
        die 1 "cannot delete ${WS_DIRS[*]} in $WS (on Linux root owns the container's files: use sudo)"
      break
    fi
  done
  # .lock stays: a run that has opened a deleted one locks it beside the next
  # run, which makes and locks its own.
}

# One local build at a time on this host: zmk-vfx-lantern's build.sh and
# build-zmk.sh of akira-toriyama/canon, a keyboard configuration that uses both
# modules, lock the same file, so its path changes in the three together. The
# lock is on the descriptor: a killed run gives up its turn by itself, once its
# docker client has ended too. A host where the file cannot be locked builds
# without turns.
TURN="${HOME:-}/.cache/zmk-docker-build.lock"
take_turn() {
  local rc ahead shown="" waited=0
  if [ -n "${ZMK_BUILD_HAS_TURN:-}" ]; then
    unset ZMK_BUILD_HAS_TURN
    return
  fi
  if ! mkdir -p "${TURN%/*}" 2>/dev/null || ! { exec 8>>"$TURN"; } 2>/dev/null; then
    echo "build.sh: cannot write $TURN: not waiting for other builds" >&2
    return
  fi
  while :; do
    rc=0
    if command -v lockf >/dev/null; then lockf -s -t 2 8 || rc=$?; else flock -E 75 -w 2 8 || rc=$?; fi
    [ "$rc" -eq 75 ] || break
    waited=1
    # Read each time: the turn can go to another run that waits.
    ahead="$(cat "$TURN")"
    if [ "$ahead" != "$shown" ]; then echo "build.sh: waiting for the build of $ahead" >&2; fi
    shown="$ahead"
  done
  if [ "$rc" -ne 0 ]; then
    echo "build.sh: cannot lock $TURN: not waiting for other builds" >&2
    return
  fi
  echo "$REPO (pid $$, since $(date +%H:%M:%S))" >"$TURN"
  # build.yaml and the arguments' files were read before the wait: start over,
  # with the lock on the descriptor.
  if [ "$waited" -eq 1 ]; then
    cd "$CALLER_DIR"
    ZMK_BUILD_HAS_TURN=1 exec "$REPO/scripts/build.sh" ${ARGV[@]+"${ARGV[@]}"}
  fi
}

while [ $# -gt 0 ]; do
  arg="$1"
  shift
  case "$arg" in
    --clean) CLEAN=1 ;;
    --update) FORCE_UPDATE=1 ;;
    --logging) LOGGING=1 ;;
    --reset) RESET=1 ;;
    --sprite | --sprite-name | --sprite-conf | --kconfig | --tag)
      if [ $# -eq 0 ] || [ -z "$1" ]; then die 2 "$arg needs a value"; fi
      case "$arg" in
        --sprite) SPRITE="$1" ;;
        --sprite-name) SPRITE_NAME="$1" ;;
        --sprite-conf) SPRITE_CONF="$1" ;;
        --kconfig) KCONFIG+=("$1") ;;
        --tag) TAG="$1" ;;
      esac
      shift
      ;;
    -h | --help)
      awk 'NR>1 && /^#/{sub(/^# ?/,""); print; next} NR>1{exit}' "${BASH_SOURCE[0]}"
      exit 0
      ;;
    # A value glued to an option, or a stray argument, can be the GIF's path
    # or the sprite's name: never printed.
    -*) die 2 "an unknown option (not printed: an option's value is the next argument; see --help)" ;;
    *:*)
      case "$arg" in
        :* | *: | *[!A-Za-z0-9_/:-]* | *:*:* | *:*/*) die 2 "a <board>:<shield> argument needs both parts, letters, digits, '_' and '-', with '/' in the board only (not printed)" ;;
      esac
      SHIELDS+=("$arg")
      ;;
    *[!A-Za-z0-9_-]*) die 2 "an argument that is no shield name (not printed; a GIF goes after --sprite, a sprite.conf after --sprite-conf)" ;;
    *) SHIELDS+=("$arg") ;;
  esac
done

check_ws
if [ "$CLEAN" -eq 1 ]; then
  clean_workspace
  exit 0
fi

# The value of a quoted CONFIG_ line of the fragment, Kconfig's rule: the last.
_sprite_conf_value() {
  LC_ALL=C sed -n "s/^$1=\"\(.*\)\"\$/\1/p" "$SPRITE_CONF" | tail -n 1
}

# What the messages call the two values: never the path nor the name, since a
# GIF's file name names its subject.
GIF_FROM="--sprite"
NAME_FROM="--sprite-name"
if [ -n "$SPRITE_CONF" ]; then
  if [ -n "$SPRITE" ] || [ -n "$SPRITE_NAME" ]; then die 2 "--sprite-conf brings the GIF and the name: not with --sprite or --sprite-name"; fi
  case "$SPRITE_CONF" in /*) ;; *) SPRITE_CONF="$CALLER_DIR/$SPRITE_CONF" ;; esac
  if [ ! -f "$SPRITE_CONF" ] || [ ! -r "$SPRITE_CONF" ]; then die 2 "--sprite-conf: no readable file at that path"; fi
  GIF_FROM="--sprite-conf, CONFIG_BEACON_SPRITE_GIF"
  NAME_FROM="--sprite-conf, CONFIG_BEACON_SPRITE_NAME"
  SPRITE="$(_sprite_conf_value CONFIG_BEACON_SPRITE_GIF)"
  SPRITE_NAME="$(_sprite_conf_value CONFIG_BEACON_SPRITE_NAME)"
  if [ -z "$SPRITE" ]; then die 2 "$GIF_FROM: no such line with a quoted path in that file"; fi
fi
if [ -n "$SPRITE" ]; then
  case "$SPRITE" in /*) ;; *) SPRITE="$CALLER_DIR/$SPRITE" ;; esac
  if [ ! -f "$SPRITE" ] || [ ! -r "$SPRITE" ]; then die 2 "$GIF_FROM: no readable GIF at that path"; fi
fi
if [ -n "$SPRITE_NAME" ] && [ -z "$SPRITE" ]; then die 2 "--sprite-name needs --sprite"; fi
# What Kconfig takes unescaped, the C preprocessor leaves alone (a trigraph
# "??x" would change in autoconf.h) and a pack holds (15 bytes); which
# characters the HP bar's fonts draw is the converter's check, in the build
# (Kconfig help). grep reads lines, so a newline is checked apart; in the C
# locale [[:cntrl:]] is the control bytes and DEL, UTF-8's bytes pass.
case "$SPRITE_NAME" in *$'\n'*) die 2 "$NAME_FROM: one line" ;; esac
if printf '%s' "$SPRITE_NAME" | LC_ALL=C grep -Eq '[[:cntrl:]]|["\\]|\?\?'; then
  die 2 "$NAME_FROM: no control character, double quote, backslash or \"??\""
fi
SPRITE_NAME_BYTES="$(printf '%s' "$SPRITE_NAME" | LC_ALL=C wc -c | tr -d ' ')"
if [ "$SPRITE_NAME_BYTES" -gt 15 ]; then die 2 "$NAME_FROM: 15 bytes of UTF-8 at most"; fi
# An argument without the form can be the GIF's path or the sprite's name: no
# message prints it, and one names a symbol only after the form's check.
for kv in ${KCONFIG[@]+"${KCONFIG[@]}"}; do
  case "$kv" in
    *$'\n'*) die 2 "--kconfig takes one line" ;;
    CONFIG_?*=?*) ;;
    *) die 2 "--kconfig takes CONFIG_NAME=VALUE (not printed; a GIF goes after --sprite, a name after --sprite-name)" ;;
  esac
  sym="${kv%%=*}"
  case "$sym" in *[!A-Za-z0-9_]*) die 2 "--kconfig: the part before '=' is no Kconfig symbol (not printed)" ;; esac
  case "$kv" in
    # The run prints each --kconfig line, and must never print these two values.
    CONFIG_BEACON_SPRITE_GIF=* | CONFIG_BEACON_SPRITE_NAME=*)
      die 2 "--kconfig: $sym goes only through --sprite, --sprite-name or --sprite-conf"
      ;;
    # The sprite needs the status screen (BEACON_SCREEN), which needs ZMK's
    # display, its custom status screen and Bluetooth. Each line here turns one
    # off (of a bool's value Kconfig reads the first character), and the sprite
    # would drop out with a mere Kconfig warning. ..._STATUS_SCREEN_CUSTOM=n does
    # not: the shield conf's =y stays the choice's selection.
    CONFIG_ZMK_DISPLAY=n* | CONFIG_ZMK_DISPLAY_STATUS_SCREEN_BUILT_IN=y* | CONFIG_BEACON_SCREEN=n* | CONFIG_BT=n*)
      if [ -n "$SPRITE" ]; then die 2 "--kconfig: $sym with this value turns the status screen off, and the sprite with it"; fi
      ;;
  esac
done
case "$TAG" in *[!A-Za-z0-9._-]*) die 2 "--tag takes letters, digits, '.', '_' and '-'" ;; esac

# "board<TAB>shield" per build.yaml item. Assigned here, not read from a process
# substitution, which would hide that it failed.
PAIRS="$(./scripts/zmk-west.sh pairs)" || exit 1

PROSPECTOR_ONLY=0
if [ -n "$SPRITE" ] || [ "$LOGGING" -eq 1 ] || [ "$RESET" -eq 1 ]; then PROSPECTOR_ONLY=1; fi

TARGETS=()
if [ ${#SHIELDS[@]} -eq 0 ]; then
  while IFS= read -r line; do
    if [ "$PROSPECTOR_ONLY" -eq 1 ] && [ "${line##*	}" != prospector ]; then continue; fi
    TARGETS+=("$line")
  done <<<"$PAIRS"
else
  for arg in "${SHIELDS[@]}"; do
    if [[ "$arg" == *:* ]]; then
      TARGETS+=("${arg%%:*}	${arg##*:}")
      continue
    fi
    board=""
    while IFS="$(printf '\t')" read -r b s; do
      if [ "$s" = "$arg" ]; then board="$b"; break; fi
    done <<<"$PAIRS"
    # Not printed: a forgotten --sprite-name leaves the name here.
    [ -n "$board" ] || die 2 "a shield argument is not in build.yaml (not printed; pass <board>:<shield> to build it anyway)"
    TARGETS+=("$board	$arg")
  done
fi
[ ${#TARGETS[@]} -gt 0 ] || die 1 "no build targets (check build.yaml)"
if [ "$PROSPECTOR_ONLY" -eq 1 ]; then
  for row in "${TARGETS[@]}"; do
    [ "${row##*	}" = prospector ] || die 2 "a sprite, --logging and --reset build the prospector shield only, and this run has another target"
  done
fi

# The one place that names the images: <shield>$SUFFIX is the build directory
# and the image, in the container and here. Kconfig fragments merge in list
# order after the shield conf and config/<shield>.conf, and -DCONFIG_* would
# merge after every fragment: --logging is a fragment so that --kconfig can
# still override it, and --reset is one like it. Container paths: $WS is
# /workspace there.
SUFFIX=""
FRAGMENTS=()
if [ -n "$SPRITE" ]; then
  SUFFIX="$SUFFIX-sprite"
  FRAGMENTS+=(/workspace/sprite/sprite.conf)
fi
if [ "$LOGGING" -eq 1 ]; then
  SUFFIX="$SUFFIX-logging"
  FRAGMENTS+=(/workspace/kconfig/logging.conf)
fi
if [ "$RESET" -eq 1 ]; then FRAGMENTS+=(/workspace/kconfig/reset.conf); fi
if [ ${#KCONFIG[@]} -gt 0 ]; then
  SUFFIX="$SUFFIX-kconfig"
  FRAGMENTS+=(/workspace/kconfig/extra.conf)
fi
if [ "$RESET" -eq 1 ]; then SUFFIX="${SUFFIX}_RESET"; fi
if [ -n "$TAG" ]; then SUFFIX="$SUFFIX-$TAG"; fi

for tool in docker rsync shasum; do
  command -v "$tool" >/dev/null 2>&1 || die 1 "$tool is not installed (this script runs it on the host)"
done
if ! docker info >/dev/null 2>&1; then
  die 1 "the Docker daemon is not running (on macOS: open -a Docker)"
fi

take_turn
lock_workspace

# Taken with the snapshot below, not after the build: a commit or an edit
# during a long build must not name a tree the image was not built from.
beacon_rev="$(git -C "$REPO" describe --always --dirty 2>/dev/null || true)"
mkdir -p "$TOP/config" "$MOD"
# `/.git` without a trailing slash: in a git worktree .git is a file. What the
# .gitignore files name is no module source (the images, the sprite sender's
# .build/ and app, a GIF left in the clone); --delete-excluded also drops the
# copies of it that --delete alone keeps. config/ comes from the copy, which has
# been through that filter.
rsync -a --delete --delete-excluded --exclude '/.git' --filter ':- .gitignore' "$REPO"/ "$MOD"/
rsync -a --delete "$MOD"/config/ "$TOP"/config/

# The per-run inputs, written below only for the options of this run. The
# container sees only the workspace, so the GIF goes in under a fixed name, and
# its path and name reach the build in a Kconfig fragment, never as
# -DCONFIG_...: west prints the whole cmake command line when the configure
# step fails, and the name names the subject. Kconfig strings keep their quotes.
rm -rf "$WS/sprite" "$WS/kconfig"
if [ -n "$SPRITE" ]; then
  mkdir -p "$WS/sprite"
  cp "$SPRITE" "$WS/sprite/sprite.gif" 2>/dev/null || die 1 "$GIF_FROM: cannot copy the GIF into the workspace"
  {
    echo 'CONFIG_BEACON_SPRITE_GIF="/workspace/sprite/sprite.gif"'
    if [ -n "$SPRITE_NAME" ]; then echo "CONFIG_BEACON_SPRITE_NAME=\"$SPRITE_NAME\""; fi
  } >"$WS/sprite/sprite.conf"
fi
if [ "$LOGGING" -eq 1 ]; then
  mkdir -p "$WS/kconfig"
  printf '%s\n' "${LOGGING_CONF[@]}" >"$WS/kconfig/logging.conf"
fi
if [ "$RESET" -eq 1 ]; then
  mkdir -p "$WS/kconfig"
  printf '%s\n' "$RESET_CONF" >"$WS/kconfig/reset.conf"
fi
if [ ${#KCONFIG[@]} -gt 0 ]; then
  mkdir -p "$WS/kconfig"
  printf '%s\n' "${KCONFIG[@]}" >"$WS/kconfig/extra.conf"
fi

NEED_UPDATE=0
if [ "$FORCE_UPDATE" -eq 1 ] || ! cmp -s "$TOP/config/west.yml" "$TOP/.west/beacon-updated"; then
  NEED_UPDATE=1
fi

TARGET_LIST=""
for row in "${TARGETS[@]}"; do TARGET_LIST+="${row%%	*}:${row##*	} "; done

echo "workspace   : $WS"
echo "image       : $IMAGE"
echo "west update : $([ "$NEED_UPDATE" -eq 1 ] && echo yes || echo 'no (cached; --update forces it)')"
if [ "$LOGGING" -eq 1 ]; then echo "logging     : ${LOGGING_CONF[*]}"; fi
if [ "$RESET" -eq 1 ]; then echo "reset       : $RESET_CONF"; fi
# Neither the GIF's path, nor the name or its length: each names the subject
# (a rare length matched against the public list of names). Of the name, the
# alphabet: one not ASCII is katakana, or the converter stops the build. The
# alphabet and the GIF's size still tell something of the GIF (the header).
if [ -n "$SPRITE" ]; then echo "sprite      : a $(wc -c <"$SPRITE" | tr -d ' ') byte GIF"; fi
if [ -n "$SPRITE_NAME" ]; then
  if printf '%s' "$SPRITE_NAME" | LC_ALL=C grep -q '[^ -~]'; then echo "sprite name : katakana"; else echo "sprite name : ASCII"; fi
fi
if [ ${#KCONFIG[@]} -gt 0 ]; then echo "kconfig     : ${KCONFIG[*]}"; fi
echo "targets     :"
for row in "${TARGETS[@]}"; do echo "  ${row%%	*} / ${row##*	} -> firmware/${row##*	}$SUFFIX.uf2"; done

# --init and the process group: without them bash, as process 1, ignores Ctrl-C,
# and a third one ends the docker client (and the lock) but not the container.
# No __pycache__ from the converter of a sprite build: on Linux the container's
# root would own it in module/, and the next run's rsync could not delete it.
docker run --rm \
  --init -e TINI_KILL_PROCESS_GROUP=1 \
  -e PYTHONDONTWRITEBYTECODE=1 \
  -v "$WS:/workspace" \
  -w /workspace/ws \
  -e ZEPHYR_BASE=/workspace/ws/zephyr \
  -e NEED_UPDATE="$NEED_UPDATE" \
  -e TARGETS="$TARGET_LIST" \
  -e SUFFIX="$SUFFIX" \
  -e FRAGMENTS="${FRAGMENTS[*]-}" \
  "$IMAGE" bash -c '
set -euo pipefail
ZMK_WEST=/workspace/module/scripts/zmk-west.sh
if [ "$NEED_UPDATE" -eq 1 ]; then "$ZMK_WEST" update; fi
rm -rf /workspace/output
mkdir -p /workspace/output
# TARGETS and FRAGMENTS split at blanks, which no value of theirs holds.
# FRAGMENTS, not EXTRA_CONF_FILE, by name: Zephyr also reads that one from the
# environment (zephyr_get()).
for t in $TARGETS; do
  BOARD="${t%%:*}"; SH="${t##*:}"
  "$ZMK_WEST" build "$BOARD" "$SH" "$SUFFIX" $FRAGMENTS
  cp "build/$SH$SUFFIX/zephyr/zmk.uf2" "/workspace/output/$SH$SUFFIX.uf2"
done
'

mkdir -p "$REPO/firmware"
for row in "${TARGETS[@]}"; do
  name="${row##*	}$SUFFIX"
  cp "$WS/output/$name.uf2" "$REPO/firmware/$name.uf2"
done

# FLASH and RAM from the linker's memory table in build.log; left out rather
# than failing the run when the table is missing.
echo
echo "images:"
for row in "${TARGETS[@]}"; do
  name="${row##*	}$SUFFIX"
  sha="$(shasum -a 256 "$REPO/firmware/$name.uf2" | cut -c1-12)"
  mem="$(awk '
    $1 == "FLASH:" { f = "FLASH " $2 " " $3 " / " $4 " " $5 " " $6 }
    $1 == "RAM:"   { r = "RAM " $2 " " $3 " / " $4 " " $5 " " $6 }
    END { print f (f != "" && r != "" ? "  " : "") r }
  ' "$TOP/build/$name/build.log" 2>/dev/null || true)"
  echo "  firmware/$name.uf2  $sha  $mem"
done
zmk_rev="$(git -C "$TOP/zmk" log -1 --format='%h %cs' 2>/dev/null || true)"
echo "revisions: zmk ${zmk_rev:-?}, zmk-vfx-beacon ${beacon_rev:-?}"
