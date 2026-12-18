#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Source-only mod tests on macOS/Linux. Do not use a game/decomp build or
# anything under the player's data directory. Run via the tool-tests workflow.
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d "${TMPDIR:-/tmp}/d3-mod-cpp.XXXXXX")
trap 'rm -rf "$out"' EXIT
cxx=${CXX:-c++}
command -v "$cxx" >/dev/null

printf 'Testing Shadow detail settings\n'
: > "$out/mod_defaults.inc"  # Synthetic defaults: deliberately no build-generated settings.
"$cxx" -std=c++17 -I src -I "$out" tools/test_shadow_size.cpp src/mods/settings_game.cpp \
    src/host/mod_settings.cpp -pthread -o "$out/shadows"
"$out/shadows"

printf 'Testing hideout save replacement\n'
"$cxx" -std=c++17 -I src tools/test_hideout_save.cpp -o "$out/hideout"
"$out/hideout"

printf 'Testing unlock setting dispatch\n'
"$cxx" -std=c++11 -I src tools/test_unlock_settings.cpp -o "$out/unlocks"
"$out/unlocks"

printf 'Testing damaged pack archives\n'
"$cxx" -std=c++17 -I src tools/test_pack_index.cpp src/host/pack.cpp -o "$out/pack"
"$out/pack"
