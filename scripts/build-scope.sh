#!/usr/bin/env bash
#
# Decide whether a pull request can change a firmware image, so that the build
# jobs of .github/workflows/zmk-build.yml and the sprite and consumer jobs of
# build.yml build only when it can. Writes `build=true` or `build=false` to
# $GITHUB_OUTPUT, with the reason in the log and the job summary.
#
#   build-scope.sh              decide, from the environment:
#                                 EVENT_NAME  github.event_name
#                                 BASE_REF    github.base_ref: the branch it goes to
#                                 SHA         github.sha: a pull request's merge commit
#   build-scope.sh unread       a filter: NUL-separated paths on stdin, those
#                               that the build does not read on stdout
#   build-scope.sh -h | --help  this header
#
# Deciding runs in a checkout that holds the merge commit and both its parents
# (fetch-depth: 2).
#
# `false` needs proof: a pull request to main whose every changed file is on
# the list in unread(). A file that the list lacks, another base branch, an
# event that is not a pull request (the weekly run, a manual run, release.yml's
# build of a push to main), a commit that cannot be resolved and a command that
# fails all answer `true`: a needless build costs minutes, while a wrong
# `false` reports the required checks, `build / Build (<board>, <shield>)` and
# the sprite job's, as passed for a change that nothing built.
#
# The list holds only what no step of those jobs reads: with every file that
# `unread` passes deleted after the checkout, each image, the sprite job's
# among them, had the sha256 that it has with them in place
# (https://github.com/akira-toriyama/zmk-vfx-beacon/actions/runs/51545083644),
# and so had the consumer job's
# (https://github.com/akira-toriyama/zmk-vfx-beacon/actions/runs/51598558806).
# A new entry takes the same measurement: on a throwaway branch, put
#   git ls-files -z | scripts/build-scope.sh unread | xargs -0 rm -f --
# after the checkout of each job, build with and without that step through
# workflow_dispatch, and compare the images' sha256.
set -uo pipefail

usage() {
  awk 'NR>1 && /^#/{sub(/^# ?/,""); print; next} NR>1{exit}' "${BASH_SOURCE[0]}"
}

# unread <path>: 0 when no step of the build jobs reads the file, 1 when the
# build reads it, 2 when the list does not know it. `*` in a case pattern
# crosses `/`.
unread() {
  case "$1" in
    # What the build reads, first, so that no pattern below takes one of them:
    # the targets, ZMK_CONFIG with the west manifest, the Zephyr module, the
    # sprite job's conf and the Python that it and CMakeLists.txt run, the
    # steps' script and workflows, and this rule.
    build.yaml | config/*) return 1 ;;
    zephyr/* | boards/* | src/* | Kconfig | CMakeLists.txt) return 1 ;;
    tools/*.py | .github/prospector-sprite.conf) return 1 ;;
    scripts/zmk-west.sh | scripts/image_diff.py | scripts/build-scope.sh) return 1 ;;
    .github/workflows/build.yml | .github/workflows/zmk-build.yml) return 1 ;;

    # Documents.
    *.md | docs/* | LICENSE) return 0 ;;
    # The other workflows and the tools' settings. A workflow or an action
    # that the build jobs come to call joins the first group in the same pull
    # request.
    .github/* | .vscode/* | glyph.toml) return 0 ;;
    # The local build, and what harness.yml, ble-sim.yml and tools-test.yml
    # run: the host harness, the BLE simulation and the sprite sender. By
    # name: a new script stays the build's until it is listed, and one that
    # zmk-west.sh comes to call leaves the list in the same pull request.
    scripts/build.sh | scripts/harness/* | scripts/ble-sim/*) return 0 ;;
    tools/sprite-sender/*) return 0 ;;
    # This script's table test.
    tests/build-scope.test.sh) return 0 ;;

    *) return 2 ;;
  esac
}

case "${1:-}" in
  "") ;;
  unread)
    while IFS= read -r -d '' file; do
      if unread "$file"; then printf '%s\0' "$file"; fi
    done
    exit 0
    ;;
  -h | --help)
    usage
    exit 0
    ;;
  *)
    usage >&2
    exit 2
    ;;
esac

decide() { # decide <true|false> <reason>
  echo "build-scope: build=$1 ($2)"
  if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then
    echo "build-scope: build=$1 ($2)" >> "$GITHUB_STEP_SUMMARY"
  fi
  if [ -n "${GITHUB_OUTPUT:-}" ]; then
    echo "build=$1" >> "$GITHUB_OUTPUT"
  fi
  exit 0
}

event="${EVENT_NAME:-}"
base_ref="${BASE_REF:-}"
sha="${SHA:-}"

[ "$event" = pull_request ] || decide true "only a pull request can skip the build, and the event is '$event'"
# A new base starts no run of build.yml, and the checks stay on the head: a
# skip against another branch would still pass once the pull request goes to
# main, where its diff also holds that branch's changes
# (https://github.com/akira-toriyama/canon/pull/370 did).
[ "$base_ref" = main ] || decide true "only a pull request to main can skip the build, and the base is '$base_ref'"

# Each side is resolved to a commit before the comparison, so that the reason
# names the one that is missing.
commit() { git rev-parse --verify --quiet "$1^{commit}"; }

head="$(commit "$sha")" || decide true "cannot resolve the commit under test '$sha'"
# Against the merge commit's first parent, the diff is this pull request's
# change and nothing else. A commit with one parent is not that merge.
commit "$head^2" > /dev/null || decide true "$head is not a merge commit, or its parents are not fetched"
base="$(commit "$head^1")" || decide true "cannot resolve the first parent of $head"

changed="$(mktemp "${TMPDIR:-/tmp}/build-scope.XXXXXX")" || decide true "cannot create a temporary file"
trap 'rm -f "$changed"' EXIT

# -z keeps a name with special characters intact. diff-tree pairs no renames by
# default, so a moved file is listed under its old name too.
git diff-tree -r -z --name-only "$base" "$head" > "$changed" ||
  decide true "git cannot compare $base with $head"

[ -s "$changed" ] || decide true "the pull request changes no file"

while IFS= read -r -d '' file; do
  rc=0
  unread "$file" || rc=$?
  # %q: a name can hold a newline, and a log line that starts with `::` is a
  # command to the runner.
  case "$rc" in
    0) ;;
    1) decide true "$(printf '%q' "$file") changed, and the build reads it" ;;
    *) decide true "$(printf '%q' "$file") changed, and unread() in scripts/build-scope.sh does not list it" ;;
  esac
done < "$changed" || decide true "cannot read the list of changed files"

decide false "the pull request changes no file that the build reads"
