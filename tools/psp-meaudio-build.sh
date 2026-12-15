#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Build and install the default PSP libraylib.a cleanly: compile raylib's PSP
# target with PSP_AUDIO_BACKEND=meaudio (the default arm), merge the libmeaudio
# runtime archives into the result, audit it, and install it into $PSPDEV/psp/lib.
# The same archive is also installed as libraylib_meaudio.a for old link lines.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
PSPDEV="${PSPDEV:-/home/psp/pspdev}"
ME_AUDIO_ROOT="${ME_AUDIO_ROOT:-/home/psp/libmeaudio}"
export PSPDEV
export PATH="$PSPDEV/bin:$PATH"

if [ ! -f "$ME_AUDIO_ROOT/libs/libmeaudio/include/meaudio.h" ]; then
    echo "psp-meaudio-build: missing libmeaudio at $ME_AUDIO_ROOT" >&2
    exit 1
fi

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
cp -a "$ROOT/src" "$TMP/src"
rm -f "$TMP/src"/*.o "$TMP/src"/platforms/*.o "$TMP/src"/libraylib*.a

log="$TMP/build.log"
if ! make -C "$TMP/src" -j"${JOBS:-$(nproc)}" \
        PLATFORM=PLATFORM_PSP PSP_AUDIO_BACKEND=meaudio \
        ME_AUDIO_ROOT="$ME_AUDIO_ROOT" \
        RAYLIB_RELEASE_PATH="$TMP/src" \
        >"$log" 2>&1; then
    tail -80 "$log" >&2
    exit 1
fi

ARCHIVE="$TMP/src/libraylib.a"
[ -f "$ARCHIVE" ] || { echo "psp-meaudio-build: archive not generated" >&2; exit 1; }

# The meaudio arm must not link miniaudio symbols.
if psp-nm "$TMP/src/raudio.o" 2>/dev/null | grep -E '[[:space:]]ma_[A-Za-z0-9_]+$' >/dev/null; then
    echo "psp-meaudio-build: miniaudio symbols found in raudio.o" >&2
    psp-nm "$TMP/src/raudio.o" | grep -E '[[:space:]]ma_[A-Za-z0-9_]+$' | head >&2
    exit 1
fi

# The self-contained archive must carry the libmeaudio runtime and ME entries.
for sym in me_audio_open me_fence_wait meLibOnProcess meLibHandler; do
    if ! psp-nm --defined-only "$ARCHIVE" 2>/dev/null | grep -E "[[:space:]]${sym}$" >/dev/null; then
        echo "psp-meaudio-build: merged archive is missing ${sym}" >&2
        exit 1
    fi
done

install -d "$PSPDEV/psp/lib"
cp "$ARCHIVE" "$PSPDEV/psp/lib/libraylib.a"
cp "$ARCHIVE" "$PSPDEV/psp/lib/libraylib_meaudio.a"
echo "installed $PSPDEV/psp/lib/libraylib.a (and libraylib_meaudio.a alias)"
echo "sha256: $(sha256sum "$PSPDEV/psp/lib/libraylib.a" | cut -d' ' -f1)"
echo "raudio.o defined ma_*: $(psp-nm --defined-only "$TMP/src/raudio.o" 2>/dev/null | grep -Ec '[[:space:]]ma_[A-Za-z0-9_]+$' || true)"
echo "raudio.o undefined ma_*: $(psp-nm -u "$TMP/src/raudio.o" 2>/dev/null | grep -Ec '[[:space:]]ma_[A-Za-z0-9_]+$' || true)"
