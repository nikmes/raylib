#!/usr/bin/env bash
# Build all available targets/arms with the refactored layout, report warnings,
# run host tests, and check PSP preprocessed platform tokens.
set -uo pipefail
S="$(cd "$(dirname "$0")/.." && pwd)"
cd "$S"
export PLAYOS_SDK="${PLAYOS_SDK:-/home/nikmes/playos/playos-tools/sdk}"
TMP="${TMPDIR:-/tmp}/cave-matrix"
fail=0
check_log() {
    local name="$1" log="$2"
    local w e
    w=$(grep -ci 'warning:' "$log" || true)
    e=$(grep -ci 'error:' "$log" || true)
    printf "%-28s warnings=%s errors=%s\n" "$name" "$w" "$e"
    if [ "$w" != "0" ] || [ "$e" != "0" ]; then
        grep -E 'warning:|error:' "$log" | head -20
        fail=1
    fi
}

# Host tests + stub platform proof (PlayOS desktop raylib, stub HAL)
if command -v cmake >/dev/null 2>&1; then
    rm -rf "$TMP-host"
    cmake -S . -B "$TMP-host" -DPLAYOS_PROFILE=desktop -DCAVE_HOST_TESTS=ON > "$TMP-host-cfg.log" 2>&1 || { cat "$TMP-host-cfg.log"; fail=1; }
    cmake --build "$TMP-host" --target cave_host_tests cave_stub_game -j"$(nproc 2>/dev/null || echo 2)" > "$TMP-host-build.log" 2>&1 || fail=1
    check_log "host/stub build" "$TMP-host-build.log"
    if [ -x "$TMP-host/cave_host_tests" ]; then
        (cd "$TMP-host" && ctest --output-on-failure) || fail=1
    fi
fi

# PlayOS desktop arms
if [ -x "$PLAYOS_SDK/scripts/build-desktop.sh" ]; then
    "$PLAYOS_SDK/scripts/build-desktop.sh" . "$TMP-desk" > "$TMP-desk.log" 2>&1 || fail=1
    check_log "playos desktop" "$TMP-desk.log"
    "$PLAYOS_SDK/scripts/build-desktop.sh" . "$TMP-desk-test" -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u > "$TMP-desk-test.log" 2>&1 || fail=1
    check_log "playos desktop CAVE_TEST" "$TMP-desk-test.log"
    "$PLAYOS_SDK/scripts/build-desktop.sh" . "$TMP-desk-ttest" -DTITLE_TEST=ON -DCAVE_FRAMES=150 -DCAVE_FIXED_SEED=0x5EED1234u > "$TMP-desk-ttest.log" 2>&1 || fail=1
    check_log "playos desktop TITLE_TEST" "$TMP-desk-ttest.log"
fi

# PlayOS device arm
if [ -x "$PLAYOS_SDK/bin/playos" ]; then
    "$PLAYOS_SDK/bin/playos" build . --profile device --variant es3 --build-dir "$TMP-device" > "$TMP-device.log" 2>&1 || fail=1
    check_log "playos device" "$TMP-device.log"
fi

# PSP arms + preprocess token check
export PSPDEV="${PSPDEV:-/home/psp/pspdev}"
if [ -x "$PSPDEV/bin/psp-gcc" ]; then
    export PATH="$PSPDEV/bin:$PATH"
    for cfg in "psp default|" "psp CAVE_TEST|DEBUG_FLAGS=-DCAVE_TEST" "psp TITLE_TEST|DEBUG_FLAGS=-DTITLE_TEST"; do
        name="${cfg%%|*}"; arg="${cfg#*|}"
        make clean >/dev/null 2>&1
        make NATIVE=1 FRAMES=600 VSYNC=1 $arg > "$TMP-${name// /_}.log" 2>&1 || fail=1
        check_log "$name" "$TMP-${name// /_}.log"
    done
    make clean >/dev/null 2>&1
    tok=0
    for f in $(find src -name '*.c' | sort); do
        psp-gcc -E -I.. -I../.. -I/home/psp/raylib-psp/src -I"$PSPDEV/psp/include" -I"$PSPDEV/psp/sdk/include" \
            -I../../../profile -Isrc -Iplatform/include -Iplatform/psp -Iassets \
            -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1 -DFRAMES=600 -DVSYNC=1 \
            -DCAVE_PLATFORM_PSP=1 -DCAVE_LIGHTS=1 -DCAVE_LIGHT_DOWNSCALE=2 -DCAVE_INTERP=0 \
            -DCAVE_ZOOM=1 -DCAVE_DEPTH=1 -DCAVE_DEPTH_FG=0 -DCAVE_DEPTH_SHADOWS=1 \
            -DCAVE_DEPTH_HERO_LIGHT=1 -DCAVE_DEPTH_MIST=0 -DCAVE_DEPTH_TINT=1 -DCAVE_PSP_POLISH \
            "$f" -o /tmp/cave_psp_pre.i 2>/dev/null || { echo "preprocess failed: $f"; fail=1; continue; }
        n=$(grep -cE 'CAVE_PLAYOS|CAVE_VITA|playos_compat|vita_compat|vita_post|vita_save_path|cave_playos_|rlpsp_light2d' /tmp/cave_psp_pre.i || true)
        tok=$((tok + n))
    done
    printf "%-28s platform_tokens=%s\n" "psp preprocess" "$tok"
    [ "$tok" = "0" ] || fail=1
else
    echo "psp: psp-gcc not found (skipped)"
fi

if [ "$fail" = "0" ]; then echo "build matrix: OK"; else echo "build matrix: FAILED"; fi
exit "$fail"
