#!/usr/bin/env bash
#
# The west commands of this repository's firmware builds, for scripts/build.sh
# and the workflows zmk-build.yml, build.yml and prospector-sprite.yml.
#
#   zmk-west.sh pairs                         board<TAB>shield per build.yaml item
#   zmk-west.sh update [west update args]     west init if needed, west update
#   zmk-west.sh build <board> <shield> <suffix> [<fragment>...]
#                                             west build into build/<shield><suffix>,
#                                             its output also in build.log there,
#                                             then the check that every setting took
#   zmk-west.sh -h | --help                   this header
#
# update and build run in zmkfirmware/zmk-build-arm, from the west topdir: a
# directory outside this repository that holds the build's config/
# (config/west.yml says why). The repository of this script is the build's
# Zephyr module. A <fragment> is the absolute path of a Kconfig fragment, merged
# after config/<shield>.conf in the order given. pairs needs only awk.
#
# Exit 0 when done, 1 when build.yaml has an item that pairs does not read or a
# setting did not take, 2 for bad usage; else the status of the command that
# failed.
set -euo pipefail

MODULE="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

print_header() {
  awk 'NR>1 && /^#/{sub(/^# ?/,""); print; next} NR>1{exit}' "${BASH_SOURCE[0]}"
}

usage() {
  print_header >&2
  exit 2
}

# Every item, or none and exit 1: the callers name directories and artifacts
# after the shield and split the rows at blanks, and an item left out would be
# an image that nobody builds.
cmd_pairs() {
  awk '
    function item() {
      if (start == 0) return
      if (b !~ "^[A-Za-z0-9_/@.-]+$" || s !~ "^[A-Za-z0-9_-]+$") {
        print "error: build.yaml:" start ": an item needs one board: and one shield:, each on a line of its own, unquoted and with nothing after it" > "/dev/stderr"
        bad = 1
      }
      rows = rows b "\t" s "\n"
    }
    /^[[:space:]]*#/ { next }
    /^[[:space:]]*-([[:space:]]|$)/ { item(); start = NR; b = ""; s = "" }
    /^[[:space:]]*(-[[:space:]]*)?board:[[:space:]]/  { t = $0; sub(/.*board:[[:space:]]*/,  "", t); b = (b == "" ? t : b " " t) }
    /^[[:space:]]*(-[[:space:]]*)?shield:[[:space:]]/ { t = $0; sub(/.*shield:[[:space:]]*/, "", t); s = (s == "" ? t : s " " t) }
    END {
      item()
      if (start == 0) {
        print "error: build.yaml has no item" > "/dev/stderr"
        bad = 1
      }
      if (bad) exit 1
      printf "%s", rows
    }
  ' "$MODULE/build.yaml"
}

# The trees can belong to another uid than the container's user (a bind mount,
# the runner's checkout), and git refuses those.
trust_workspace() {
  if ! git config --global --get-all safe.directory 2>/dev/null | grep -qxF '*'; then
    git config --global --add safe.directory '*'
  fi
}

# .west/beacon-updated is the manifest of the last update that ended well.
# build.sh reads it: the clones alone do not tell, as west fetches zmk first and
# the rest after it.
cmd_update() {
  trust_workspace
  echo "=== west init/update"
  rm -f .west/beacon-updated
  [ -d .west ] || west init -l config
  west update "$@"
  cp config/west.yml .west/beacon-updated
}

# Zephyr only warns about a conf line that does not take, and Kconfig says
# nothing about a configdefault whose dependencies are unmet: the build would
# stay green on an image without the setting. So .config must have, of each
# symbol, the last value that config/<shield>.conf and the fragments give it,
# and in a build without fragments also what the shield's own Kconfig.defconfig
# and conf give: a fragment may turn off what the shield turns on.
#
# A message names the symbol and never a value: the fragment of a sprite holds
# the GIF's path and the sprite's name.
check_settings() {
  local config=$1 shield=$2 lost name file level="error: "
  shift 2
  local own="$MODULE/boards/shields/$shield" files=()
  if [ $# -eq 0 ] && [ -f "$own/Kconfig.defconfig" ]; then files+=(kind=defconfig "$own/Kconfig.defconfig"); fi
  files+=(kind=conf)
  if [ $# -eq 0 ] && [ -f "$own/$shield.conf" ]; then files+=("$own/$shield.conf"); fi
  if [ -f "config/$shield.conf" ]; then files+=("config/$shield.conf"); fi
  lost="$(awk '
    function on(symbol) { return (symbol in have) && have[symbol] == "y" }
    function want(symbol, value) {
      if (!(symbol in wanted)) order[++count] = symbol
      wanted[symbol] = value
      from[symbol] = FILENAME
    }
    /^CONFIG_[A-Za-z0-9_]+=/ && kind != "defconfig" {
      symbol = $0
      sub(/=.*/, "", symbol)
      value = substr($0, length(symbol) + 2)
      sub(/[ \t\r]+$/, "", value)
      # As Kconfig: the y or n of a bool, a string to its closing quote.
      if (value ~ /^[yn]/) value = substr(value, 1, 1)
      else if (match(value, /^"([^\\"]|\\.)*"/)) value = substr(value, 1, RLENGTH)
      if (kind == "config") have[symbol] = value
      else want(symbol, value)
      next
    }
    kind == "conf" && /^# CONFIG_[A-Za-z0-9_]+ is not set/ { want($2, "n") }
    kind != "defconfig" { next }

    # The part of Kconfig that a shield defconfig here uses. Any other line
    # fails the check, which would otherwise leave a default out.
    NF == 0 || $1 ~ /^#/ || $1 == "endif" || $1 == "endchoice" { next }
    $1 == "if" && NF == 2 && on("CONFIG_" $2) { next }
    ($1 == "configdefault" || $1 == "choice") && NF == 2 { block = $1; name = "CONFIG_" $2; given = 0; next }
    $1 == "default" && (NF == 2 || (NF == 4 && $3 == "if" && $4 ~ /^[A-Za-z0-9_]+$/)) {
      # The first default whose condition holds is the one Kconfig takes.
      if (!given && (NF == 2 || on("CONFIG_" $4))) {
        given = 1
        if (block == "choice") want("CONFIG_" $2, "y")
        else want(name, $2)
      }
      next
    }
    { print "line " FNR "\t" FILENAME }

    END {
      # The GIF symbol has no dependency, so it takes in a build that embeds
      # nothing.
      gif = "CONFIG_BEACON_SPRITE_GIF"
      if ((gif in wanted) && wanted[gif] ~ /^".+"$/) {
        want("CONFIG_BEACON_SPRITE_EMBEDDED", "y")
        from["CONFIG_BEACON_SPRITE_EMBEDDED"] = from[gif]
      }
      for (i = 1; i <= count; i++) {
        symbol = order[i]
        if (wanted[symbol] == "n") took = !(symbol in have)
        else took = (symbol in have) && have[symbol] == wanted[symbol]
        if (!took) print symbol "\t" from[symbol]
      }
      print "=== CHECKED " (count + 0) " settings of " ARGV[2] > "/dev/stderr"
    }
  ' kind=config "$config" "${files[@]}" "$@")" || return
  if [ -z "$lost" ]; then return 0; fi
  if [ "${GITHUB_ACTIONS:-}" = true ]; then level="::error::"; fi
  while IFS="$(printf '\t')" read -r name file; do
    file="${file#"$MODULE"/}"
    case "$name" in
      CONFIG_*) echo "$level$name did not take the value that $file gives it: a dependency is unmet, or another setting decides it (a Kconfig warning above can say which)" ;;
      *) echo "$level$file, $name: a form that scripts/zmk-west.sh does not check" ;;
    esac
  done <<<"$lost" >&2
  return 1
}

cmd_build() {
  [ $# -ge 3 ] || usage
  local board=$1 shield=$2 suffix=$3 dir args
  shift 3
  # An empty shield would make $dir build/ itself, and the rm below would take
  # every cached build with it.
  if [ -z "$board" ] || [ -z "$shield" ]; then usage; fi
  dir="build/$shield$suffix"
  args=(-DSHIELD="$shield" -DZMK_CONFIG="$PWD/config" -DZMK_EXTRA_MODULES="$MODULE")
  if [ $# -gt 0 ]; then args+=("-DEXTRA_CONF_FILE=$(IFS=';' && echo "$*")"); fi
  trust_workspace
  # Registers Zephyr in the CMake user package registry for zmk/app's
  # find_package(Zephyr); the registry lives in HOME, new in each container.
  west zephyr-export
  # Emptied first: the pristine step (-p) of an existing build would delete
  # build.log under tee. An empty directory is no build to clean.
  rm -rf "$dir"
  mkdir -p "$dir"
  echo "=== BUILD $board / $shield$suffix"
  west build -p -s zmk/app -d "$dir" -b "$board" -- "${args[@]}" 2>&1 | tee "$dir/build.log"
  check_settings "$dir/zephyr/.config" "$shield" "$@"
}

[ $# -ge 1 ] || usage
cmd=$1
shift
case "$cmd" in
  pairs) cmd_pairs ;;
  update) cmd_update "$@" ;;
  build) cmd_build "$@" ;;
  -h | --help) print_header ;;
  *) usage ;;
esac

# A line that the History check must refuse: t-0000.
