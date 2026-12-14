#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Build and install libraylib_meaudio.a cleanly: compile raylib's PSP target with
# PSP_AUDIO_BACKEND=meaudio in a temporary source copy, audit the archive, and
# install it into $PSPDEV/psp/lib without touching the CPU-arm libraylib.a.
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
        RAYLIB_LIB_NAME=raylib_meaudio RAYLIB_RELEASE_PATH="$TMP/src" \
        >"$log" 2>&1; then
    tail -80 "$log" >&2
    exit 1
fi

ARCHIVE="$TMP/src/libraylib_meaudio.a"
[ -f "$ARCHIVE" ] || { echo "psp-meaudio-build: archive not generated" >&2; exit 1; }

# The meaudio arm must not link miniaudio symbols.
if psp-nm "$TMP/src/raudio.o" 2>/dev/null | grep -Eq '[[:space:]]ma_[A-Za-z0-9_]+$'; then
    echo "psp-meaudio-build: miniaudio symbols found in raudio.o" >&2
    psp-nm "$TMP/src/raudio.o" | grep -E '[[:space:]]ma_[A-Za-z0-9_]+$' | head >&2
    exit 1
fi

install -d "$PSPDEV/psp/lib"
cp "$ARCHIVE" "$PSPDEV/psp/lib/libraylib_meaudio.a"
echo "installed $PSPDEV/psp/lib/libraylib_meaudio.a"
echo "sha256: $(sha256sum "$PSPDEV/psp/lib/libraylib_meaudio.a" | cut -d' ' -f1)"
echo "raudio.o defined ma_*: $(psp-nm --defined-only "$TMP/src/raudio.o" 2>/dev/null | grep -Ec '[[:space:]]ma_[A-Za-z0-9_]+$' || true)"
echo "raudio.o undefined ma_*: $(psp-nm -u "$TMP/src/raudio.o" 2>/dev/null | grep -Ec '[[:space:]]ma_[A-Za-z0-9_]+$' || true)"
