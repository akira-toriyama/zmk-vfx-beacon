#!/usr/bin/env bash
# Table-test scripts/build-scope.sh, which decides whether the build jobs of a
# pull request build. A wrong `false` is silent: the jobs pass without a build,
# and one of them is the required check. So the table holds every way to a
# `false` next to the smallest change that must turn it into a `true`.
#
# Each case is a throwaway git repository with the commits GitHub would hand
# the workflow: a merge commit for a pull request. Runs the REAL script;
# .github/workflows/build-scope-test.yml invokes this. Needs git only.
set -uo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
root="$(dirname "$here")"
script="$root/scripts/build-scope.sh"
fails=0

[ -f "$script" ] || { echo "FAIL - $script is missing"; exit 1; }

# The workflows run the script directly, so a missing exec bit is a
# "Permission denied" that the cases below, run through `bash`, cannot see.
if [ -x "$script" ]; then
  echo "ok   - the script is executable"
else
  echo "FAIL - the script is not executable, and the workflows run it directly"
  fails=$((fails + 1))
fi

work="$(mktemp -d "${TMPDIR:-/tmp}/build-scope-test.XXXXXX")" || exit 1
trap 'rm -rf "$work"' EXIT
# The runner sets these for the job that runs this table.
unset GITHUB_OUTPUT GITHUB_STEP_SUMMARY
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1

n=0
dir=""
g() { git -C "$dir" "$@"; }

put() { # put <path> [<line>]
  mkdir -p "$dir/$(dirname "$1")"
  printf '%s\n' "${2:-changed}" >> "$dir/$1"
}

commit() { g add -A && g commit -q --allow-empty -m "$1"; }

# The repository every case starts from: one file of each kind that the rule
# tells apart. Only the names matter, the script reads no file's content.
dir="$work/template"
mkdir -p "$dir"
g init -q -b main
g config user.name test
g config user.email test@example.invalid
for f in build.yaml config/west.yml config/corne_left.conf \
  zephyr/module.yml Kconfig CMakeLists.txt \
  boards/shields/prospector/prospector.conf boards/shields/prospector/prospector.overlay \
  src/sprite.c src/sprite.h \
  tools/sprite_pack.py tools/gifpics.py tools/test_sprite_pack.py tools/beacon_port.py \
  tools/sprite-sender/Package.swift tools/sprite-sender/Sources/SpriteSender/Main.swift \
  scripts/zmk-west.sh scripts/image_diff.py scripts/build-scope.sh scripts/build.sh \
  scripts/harness/run.sh scripts/harness/key-state/harness.c \
  scripts/ble-sim/run.sh scripts/ble-sim/observer/main.c \
  .github/workflows/build.yml .github/workflows/zmk-build.yml \
  .github/workflows/release.yml .github/workflows/prospector-sprite.yml \
  .github/prospector-sprite.conf .github/dependabot.yml \
  tests/build-scope.test.sh \
  .vscode/settings.json .gitignore CLAUDE.md README.md LICENSE glyph.toml \
  docs/sprite-pack.md docs/screen.svg docs/plain.md; do
  put "$f" 'first'
done
commit base

package() {
  n=$((n + 1))
  dir="$work/$n"
  cp -R "$work/template" "$dir"
}

# expect <name> <true|false> <reason, a fixed string> — runs the script with the
# EVENT_NAME, BASE_REF and SHA in `event`, `base_ref` and `sha`. The reason must
# be in the log and in the job summary.
expect() {
  local name="$1" want="$2" why="$3" out rc=0 got
  : > "$work/output"
  : > "$work/summary"
  out="$(cd "$dir" && EVENT_NAME="$event" BASE_REF="$base_ref" SHA="$sha" \
    GITHUB_OUTPUT="$work/output" GITHUB_STEP_SUMMARY="$work/summary" bash "$script" 2>&1)" || rc=$?
  got="$(cat "$work/output")"
  if [ "$rc" -eq 0 ] && [ "$got" = "build=$want" ] && grep -qF -e "$why" <<< "$out" &&
    grep -qF -e "build=$want" "$work/summary" && grep -qF -e "$why" "$work/summary"; then
    echo "ok   - $name"
  else
    echo "FAIL - $name (want build=$want because \"$why\")"
    echo "       rc=$rc output: $got"
    echo "       log: $out"
    echo "       summary: $(cat "$work/summary")"
    fails=$((fails + 1))
  fi
}

# start a pull request; its commits go on the branch `pr`
open_pr() { package; g switch -q -c pr; }

# merge it the way GitHub builds github.sha: base first, head second
merged() {
  g switch -q main
  g merge -q --no-ff -m merge pr
  event=pull_request base_ref=main sha="$(g rev-parse HEAD)"
}

# pr <name> <want> <reason> <path>... — a pull request that changes the paths
pr() {
  local name="$1" want="$2" why="$3" f
  shift 3
  open_pr
  for f in "$@"; do put "$f"; done
  commit change
  merged
  expect "pull request: $name" "$want" "$why"
}

none="the pull request changes no file that the build reads"
reads="changed, and the build reads it"
unlisted="changed, and unread() in scripts/build-scope.sh does not list it"

# --- pull_request: what may be skipped, and its nearest neighbour ------------
pr "CLAUDE.md alone skips" false "$none" CLAUDE.md
pr "a document under docs/ skips" false "$none" docs/plain.md
pr "a new document skips" false "$none" docs/new.md
pr "a file under docs/ that is not Markdown skips" false "$none" docs/screen.svg
pr "a document under config/ builds" true "config/NOTES.md $reads" config/NOTES.md
pr "a document under src/ builds" true "src/NOTES.md $reads" src/NOTES.md
pr "a document beside the shield builds" true "boards/shields/prospector/README.md $reads" boards/shields/prospector/README.md
pr "LICENSE and glyph.toml skip" false "$none" LICENSE glyph.toml
pr "a LICENSE below the root builds" true "vendor/LICENSE $unlisted" vendor/LICENSE
pr "the editor's settings skip" false "$none" .vscode/settings.json
pr "a file of no known kind builds" true ".gitignore $unlisted" .gitignore
pr "a new file at the root builds" true "west.yml $unlisted" west.yml
pr "a new directory builds" true "dts/bindings/new.yaml $unlisted" dts/bindings/new.yaml

# --- pull_request: the module and the build's config -------------------------
pr "a source builds" true "src/sprite.c $reads" src/sprite.c
pr "a header builds" true "src/sprite.h $reads" src/sprite.h
pr "a new source builds" true "src/new.c $reads" src/new.c
pr "the shield's conf builds" true "boards/shields/prospector/prospector.conf $reads" boards/shields/prospector/prospector.conf
pr "the shield's overlay builds" true "boards/shields/prospector/prospector.overlay $reads" boards/shields/prospector/prospector.overlay
pr "a new shield builds" true "boards/shields/new/new.overlay $reads" boards/shields/new/new.overlay
pr "the module's manifest builds" true "zephyr/module.yml $reads" zephyr/module.yml
pr "Kconfig builds" true "Kconfig $reads" Kconfig
pr "CMakeLists.txt builds" true "CMakeLists.txt $reads" CMakeLists.txt
pr "a Kconfig outside the module's directories builds" true "drivers/Kconfig $unlisted" drivers/Kconfig
pr "a target's conf builds" true "config/corne_left.conf $reads" config/corne_left.conf
pr "the west manifest builds" true "config/west.yml $reads" config/west.yml
pr "a new file below config/ builds" true "config/new.keymap $reads" config/new.keymap
pr "build.yaml builds" true "build.yaml $reads" build.yaml
pr "a document beside a source builds" true "src/sprite.c $reads" CLAUDE.md src/sprite.c

# --- pull_request: the tools -------------------------------------------------
pr "the sprite converter builds" true "tools/sprite_pack.py $reads" tools/sprite_pack.py
pr "the converter's GIF reader builds" true "tools/gifpics.py $reads" tools/gifpics.py
pr "the GIF writer of the sprite job builds" true "tools/test_sprite_pack.py $reads" tools/test_sprite_pack.py
pr "a Python tool that no build job runs builds" true "tools/beacon_port.py $reads" tools/beacon_port.py
pr "a new Python tool builds" true "tools/new.py $reads" tools/new.py
pr "the sprite sender skips" false "$none" tools/sprite-sender/Package.swift tools/sprite-sender/Sources/SpriteSender/Main.swift
pr "a new file of the sprite sender skips" false "$none" tools/sprite-sender/Sources/SpriteSender/New.swift
pr "a Python file in the sprite sender builds" true "tools/sprite-sender/pack.py $reads" tools/sprite-sender/pack.py
pr "a tool that is neither Python nor the sender's builds" true "tools/new.sh $unlisted" tools/new.sh

# --- pull_request: workflows and scripts -------------------------------------
pr "a workflow that is not the build's skips" false "$none" .github/workflows/release.yml
pr "the reusable workflow that other repositories call skips" false "$none" .github/workflows/prospector-sprite.yml
pr "a new workflow and the other files of .github/ skip" false "$none" .github/workflows/new.yml .github/dependabot.yml
pr "the conf of the sprite job builds" true ".github/prospector-sprite.conf $reads" .github/prospector-sprite.conf
pr "build.yml builds" true ".github/workflows/build.yml $reads" .github/workflows/build.yml
pr "zmk-build.yml builds" true ".github/workflows/zmk-build.yml $reads" .github/workflows/zmk-build.yml
pr "the rule itself builds" true "scripts/build-scope.sh $reads" scripts/build-scope.sh
pr "the rule's table test skips" false "$none" tests/build-scope.test.sh
pr "another file under tests/ builds" true "tests/other.sh $unlisted" tests/other.sh
pr "zmk-west.sh builds" true "scripts/zmk-west.sh $reads" scripts/zmk-west.sh
pr "image_diff.py builds" true "scripts/image_diff.py $reads" scripts/image_diff.py
pr "the local build, the harness and the BLE simulation skip" false "$none" scripts/build.sh \
  scripts/harness/run.sh scripts/harness/key-state/harness.c scripts/ble-sim/run.sh scripts/ble-sim/observer/main.c
pr "a new file of the harness skips" false "$none" scripts/harness/new/harness.c
pr "a script that the list does not know builds" true "scripts/new.sh $unlisted" scripts/new.sh
pr "a script beside the local build builds when the list does not know it" true "scripts/build-new.sh $unlisted" scripts/build.sh scripts/build-new.sh

# --- pull_request: removals, moves and names ---------------------------------
open_pr
g rm -q config/corne_left.conf
commit "remove a conf"
merged
expect "pull request: the removal of a conf builds" true "config/corne_left.conf $reads"

open_pr
g rm -q docs/plain.md
commit "remove a document"
merged
expect "pull request: the removal of a document skips" false "$none"

open_pr
g mv src/sprite.c docs/sprite.md
commit "move a source"
merged
expect "pull request: a source moved to docs/ builds" true "src/sprite.c $reads"

open_pr
g mv docs/plain.md config/plain.md
commit "move a document"
merged
expect "pull request: a document moved into config/ builds" true "config/plain.md $reads"

open_pr
put "docs/用語 集.md"
commit "a name with a space and Japanese"
merged
expect "pull request: a name with a space and Japanese skips" false "$none"

open_pr
put $'a\n::error::b.toml'
commit "a name that would be a runner command"
merged
expect "pull request: a newline in a name does not start a log line" true "\$'a\\n::error::b.toml' changed"

# --- pull_request: which commits are compared --------------------------------
open_pr
put CLAUDE.md
commit change
g switch -q main
put src/sprite.c
commit "the base moves on"
merged
expect "pull request: a source the base changed meanwhile does not count" false "$none"

open_pr
put src/sprite.c
commit "source first"
put CLAUDE.md
commit "document last"
merged
expect "pull request: a source in an earlier commit counts" true "src/sprite.c $reads"

open_pr
put src/sprite.c
commit "change the source"
g revert --no-edit HEAD > /dev/null
put CLAUDE.md
commit "document last"
merged
expect "pull request: a source changed and changed back does not count" false "$none"

open_pr
commit "empty"
merged
expect "pull request: one that changes nothing builds" true "changes no file"

open_pr
put CLAUDE.md
commit change
event=pull_request sha="$(g rev-parse HEAD)"
expect "pull request: a commit that is not the merge builds" true "is not a merge commit"

pr "the control for the cases below skips" false "$none" CLAUDE.md
base_ref=wo/other
expect "pull request: one to another branch builds" true "only a pull request to main can skip the build, and the base is 'wo/other'"
base_ref=""
expect "pull request: one with no base named builds" true "only a pull request to main can skip the build, and the base is ''"
base_ref=main
full="$dir" good="$sha"
git clone -q --depth 1 "file://$full" "$work/shallow"
dir="$work/shallow"
expect "pull request: a checkout without the parents builds" true "is not a merge commit, or its parents are not fetched"
git clone -q --depth 2 "file://$full" "$work/depth2"
dir="$work/depth2"
expect "pull request: a checkout of depth 2 holds what the rule compares" false "$none"
dir="$full" sha=""
expect "pull request: an empty SHA builds" true "cannot resolve the commit under test ''"
sha=1111111111111111111111111111111111111111
expect "pull request: a SHA that is not in the checkout builds" true "cannot resolve the commit under test"
mkdir -p "$work/empty"
dir="$work/empty" sha="$good"
expect "outside a repository builds" true "cannot resolve the commit under test"

# A git whose one subcommand fails, and a mktemp whose file cannot be read back,
# in front of the real ones.
real_git="$(command -v git)" real_mktemp="$(command -v mktemp)"
mkdir -p "$work/bin"
cat > "$work/bin/git" << STUB
#!/usr/bin/env bash
if [ "\$1" = "\${GIT_FAILS:-}" ]; then echo "fatal: stub" >&2; exit 128; fi
exec "$real_git" "\$@"
STUB
cat > "$work/bin/mktemp" << STUB
#!/usr/bin/env bash
file="\$("$real_mktemp" "\$@")" && chmod "\${MKTEMP_MODE:-600}" "\$file" && echo "\$file"
STUB
chmod +x "$work/bin/git" "$work/bin/mktemp"
dir="$full" sha="$good"
path="$PATH"
export PATH="$work/bin:$path"
expect "the stubs alone change nothing" false "$none"
export GIT_FAILS=diff-tree
expect "a diff that git cannot read builds" true "git cannot compare"
export GIT_FAILS=rev-parse
expect "a git that cannot resolve a commit builds" true "cannot resolve the commit under test"
unset GIT_FAILS
export MKTEMP_MODE=200
expect "a list of changed files that cannot be read back builds" true "cannot read the list of changed files"
unset MKTEMP_MODE
export PATH="$path"

# --- other events ------------------------------------------------------------
# The commit is the control's, a skip for a pull request, so each `true` below
# comes from the event alone.
for event in schedule workflow_dispatch push pull_request_target ""; do
  expect "the event '$event' builds" true "only a pull request can skip the build, and the event is '$event'"
done

# --- the filter and the usage ------------------------------------------------
got="$(printf '%s\0' CLAUDE.md config/corne_left.conf 'docs/a b.md' .gitignore scripts/build.sh \
  scripts/zmk-west.sh tools/sprite_pack.py tools/sprite-sender/Package.swift |
  bash "$script" unread | tr '\0' '\n')"
want=$'CLAUDE.md\ndocs/a b.md\nscripts/build.sh\ntools/sprite-sender/Package.swift'
if [ "$got" = "$want" ]; then
  echo "ok   - unread passes the paths that the build does not read, and no other"
else
  echo "FAIL - unread passes the paths that the build does not read, and no other"
  echo "       got: $got"
  fails=$((fails + 1))
fi

: > "$work/output"
rc=0
GITHUB_OUTPUT="$work/output" bash "$script" unknown > /dev/null 2>&1 || rc=$?
if [ "$rc" -eq 2 ] && [ ! -s "$work/output" ]; then
  echo "ok   - an unknown argument is a usage error that decides nothing"
else
  echo "FAIL - an unknown argument is a usage error that decides nothing (rc=$rc, output: $(cat "$work/output"))"
  fails=$((fails + 1))
fi

echo
if [ "$fails" -eq 0 ]; then echo "all build-scope cases passed"; else echo "$fails case(s) failed"; exit 1; fi
