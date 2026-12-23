#!/usr/bin/env bash
# package.sh: build the release binary and assemble SpriteSender.app beside
# this script, with tools/sprite_pack.py, gifpics.py, sprite_colours.py and
# name_dictionary.py in its Resources (the tools the sender runs; Tools.swift
# looks there first, and a bare build falling back to tools/ would hide a tool
# left out here).
#
#   ./package.sh                      # SpriteSender.app
#   SIGN_IDENTITY=<name> ./package.sh # another signing identity
#
# macOS gives the Bluetooth permission to the process it holds responsible for
# the run, and keys it to that process's signing identity and bundle id:
#   - launchd runs the app's executable itself: the app;
#   - launchd runs a script that starts the app: the script's shell (seen with
#     bash, not tried with /bin/sh);
#   - a terminal or an editor starts it: the terminal or the editor.
# An ad-hoc signature changes with every build, so for a permission of the
# app's own to survive a rebuild the app is signed with a persistent
# self-signed identity when the login keychain has one: `sprite-sender` by
# default (README's Mac route says how to make one). Without it the app is
# signed ad hoc, and macOS asks for the app again after every build.
# `security find-identity -p codesigning` lists trusted identities only, so a
# self-signed one is looked up with find-certificate.
#
# The app's Info.plist gets the checkout's commit, which `--version` prints,
# with `-dirty` when a tracked file differs from it. A tree that git does not
# track, such as an unpacked `git archive`, gives none, and `--version` prints
# `unpackaged`.
set -euo pipefail
cd "$(dirname "$0")"

app=SpriteSender.app
contents="$app/Contents"
identity="${SIGN_IDENTITY:-sprite-sender}"

# Asked of this file, not of the directory: a tree unpacked inside some other
# checkout must not get that checkout's commit. The tags are left out because
# a release's number is the module's, not the sender's.
commit=""
if git ls-files --error-unmatch package.sh >/dev/null 2>&1; then
  commit="$(git describe --always --dirty --abbrev=12 --exclude '*')"
fi

swift build -c release >&2

rm -rf "$app"
mkdir -p "$contents/MacOS" "$contents/Resources"
cp .build/release/sprite-sender "$contents/MacOS/sprite-sender"
cp Info.plist "$contents/Info.plist"
if [ -n "$commit" ]; then
  plutil -insert SpriteSenderCommit -string "$commit" "$contents/Info.plist"
fi
cp ../sprite_pack.py ../gifpics.py ../sprite_colours.py ../name_dictionary.py "$contents/Resources/"

if security find-certificate -c "$identity" "$HOME/Library/Keychains/login.keychain-db" >/dev/null 2>&1; then
  codesign --force --options runtime --sign "$identity" "$app"
else
  echo "package.sh: no '$identity' identity in the login keychain; signing ad hoc (a Bluetooth permission of the app's own will not survive a rebuild)" >&2
  codesign --force --options runtime --sign - "$app"
fi
codesign --verify --strict "$app"
echo "$PWD/$app"
