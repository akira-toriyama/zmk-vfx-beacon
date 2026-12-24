#!/usr/bin/env bash
#
# The host harness: the plain C sources of src/ compiled for this computer,
# under AddressSanitizer and UndefinedBehaviorSanitizer, and run. CI runs all
# of it (.github/workflows/harness.yml).
#
#   ./scripts/harness/run.sh                # every harness
#   ./scripts/harness/run.sh sprite-pack    # the named ones
#
# A harness is a directory beside this script. run.sh finds it by its file
# `sources`, so a new one needs no change here nor in CI:
#   sources    the files of src/ under test, one name a line; empty when all of
#              it is in a header
#   *.c        the program that calls them, compiled in one command with them
#   flags.sh   optional: run.sh runs it with an empty directory as its argument,
#              for what it makes, and compiles with the arguments it prints, one
#              a line
#   check.py   optional: run.sh runs it with the program's path as its
#              argument, instead of the program itself
# A harness passes when it exits 0. The programs go into a temporary directory
# that the script removes.
#
# Exit 0 when every harness passed, 1 when one failed or did not compile, 2 on
# a name that is no harness.
#
# Environment: CC (default cc), PYTHON (default python3).
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC="$(cd "$HERE/../../src" && pwd)"
CC="${CC:-cc}"
PYTHON="${PYTHON:-python3}"
# The C standard is the one Zephyr compiles src/ with.
CFLAGS=(-std=c99 -O1 -g -Wall -Wextra "-fsanitize=address,undefined" -fno-sanitize-recover=all)

case "${1:-}" in
  -h | --help)
    awk 'NR>1 && /^#/{sub(/^# ?/,""); print; next} NR>1{exit}' "${BASH_SOURCE[0]}"
    exit 0
    ;;
esac

if [ $# -eq 0 ]; then
  for f in "$HERE"/*/sources; do set -- "$@" "$(basename "$(dirname "$f")")"; done
fi
for name in "$@"; do
  if [ ! -f "$HERE/$name/sources" ]; then
    echo "run.sh: no harness named $name (no $name/sources)" >&2
    exit 2
  fi
done

# A template: macOS's mktemp takes no notice of TMPDIR without one.
OUT="$(mktemp -d "${TMPDIR:-/tmp}/beacon-harness.XXXXXX")"
trap 'rm -rf "$OUT"' EXIT

# run_one NAME: compile the harness and run it; its exit code is the result.
run_one() {
  local dir="$HERE/$1" program="$OUT/$1" f
  local files=("$dir"/*.c)
  while read -r f || [ -n "$f" ]; do files+=("$SRC/$f"); done <"$dir/sources"
  if [ -f "$dir/flags.sh" ]; then
    mkdir "$program.made"
    CC="$CC" bash "$dir/flags.sh" "$program.made" >"$program.flags" || return
    while read -r f; do files+=("$f"); done <"$program.flags"
  fi
  "$CC" "${CFLAGS[@]}" -I "$SRC" -I "$dir" "${files[@]}" -o "$program" || return
  if [ -f "$dir/check.py" ]; then
    "$PYTHON" "$dir/check.py" "$program"
  else
    "$program"
  fi
}

failed=()
for name in "$@"; do
  echo "== $name"
  run_one "$name" || failed+=("$name")
done
if [ ${#failed[@]} -gt 0 ]; then
  echo "harness: failed: ${failed[*]}"
  exit 1
fi
echo "harness: passed: $*"
