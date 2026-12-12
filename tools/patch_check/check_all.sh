#!/bin/sh
# Checks the decomp patches (cmake/DecompSources.cmake) for every build profile on every platform.
# Needs only cmake (3.20 or later) and python3: no game data, compiler or configure.
#   tools/patch_check/check_all.sh <NSDiablo3Decomp checkout>
set -u
decomp=${1:?usage: check_all.sh <NSDiablo3Decomp checkout>}
here=$(cd "$(dirname "$0")" && pwd)
out=${TMPDIR:-/tmp}/d3-patch-check
status=0
for platform in linux windows macos android ios; do
    for profile in switch ps4 headless probe; do
        # The probe and the headless host are desktop builds only.
        case "$profile:$platform" in
            probe:windows|probe:android|probe:ios|headless:android|headless:ios) continue ;;
        esac
        log="$out/$profile-$platform.log"
        mkdir -p "$out"
        if cmake -DD3_DECOMP_ROOT="$decomp" -DPROFILE=$profile -DPLATFORM=$platform \
            -DOUT="$out/$profile-$platform" -P "$here/check.cmake" >"$log" 2>&1; then
            grep '^-- patch check' "$log"
        else
            status=1
            grep -v '^-- Mod' "$log"
        fi
    done
done
if [ $status -eq 0 ]; then echo "patch check: every profile applies"; else echo "patch check: FAILED (see above)"; fi
exit $status
