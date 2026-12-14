#!/bin/bash
# Build and install the pspgu driver (phase 5): a GE driver that supplies the GL 1.1
# subset raylib's GL11 path needs, replacing pspGL.
#
#   tools/pspgu-build.sh                 # build, install over libGL.a, keep the old one
#   tools/pspgu-build.sh --depth=0       # 2D-only build, 272 KiB of VRAM back
#   tools/pspgu-build.sh --texfmt=auto    # per-texture 16-bit formats (measured, not default)
#   PSPGU_TEXSYNC_FIRST=0 tools/pspgu-build.sh  # pre-P10-S9 TexFlush->TexSync order
#   PSPGU_FB_RESTORE=1 tools/pspgu-build.sh     # P10-S9 corrected screen-target save
#   tools/pspgu-build.sh --check         # is the installed libGL.a a pspgu build, and which?
#   tools/pspgu-build.sh --restore       # put pspGL back (rebuilds it from /home/psp/ref)
#   tools/pspgu-build.sh --verify-repeat # build twice, require the same content hash
#   tools/pspgu-build.sh --verify-install # do the installed objects match a fresh build?
#
# The archive's own sha256 is not stable (ar stores member mtimes; pspGL embeds __DATE__ in
# two objects). The contract is a hash over the object BYTES: extract the archive, hash the
# sorted members. A code-only change moves it; the symbol hash is printed as a legacy line
# for the b43..b48 records, which were taken before this (sprint 120).
set -u

PSPDEV="${PSPDEV:-/home/psp/pspdev}"
SRC="$(cd "$(dirname "$0")/pspgu" && pwd)"
LIB="${PSPDEV}/psp/lib/libGL.a"
NATIVE_LIB="${PSPDEV}/psp/lib/libpspgu_native.a"
NATIVE_HDR="${PSPDEV}/psp/include/pspgu_native.h"
BAKED_HDR="${PSPDEV}/psp/include/pspgu_baked.h"
BACKUP="${PSPDEV}/psp/lib/libGL.a.pspgl-backup"
PSPGL_SRC="/home/psp/ref/pspgl-themiriron2"
export PSPDEV
export PATH="${PSPDEV}/bin:${PATH}"

# P10-S45: hash the object BYTES. The old hash read `psp-nm` symbol lines, so a code-only
# change (b47's 24-bit paths, b48's atlas paths) did not move it and two different drivers
# claimed the same hash. Object files are stable for pspgu (no __DATE__); the archive's own
# bytes are not, because ar stores member mtimes.
content_hash() {
    local dir="$1" tmp=""

    # The archive is the truth; a directory's stray *.o are not (psp/lib holds crt0.o,
    # which made an earlier version of this hash constant).
    if [ -f "$dir/libGL.a" ]; then
        tmp="$(mktemp -d)"
        ( cd "$tmp" && psp-ar x "$dir/libGL.a" >/dev/null 2>&1 ) || { rm -rf "$tmp"; return 0; }
        dir="$tmp"
    elif ! ls "$dir"/*.o >/dev/null 2>&1; then
        return 0
    fi

    ( cd "$dir" && sha256sum *.o 2>/dev/null | sort -k2 | sha256sum | cut -d' ' -f1 )
    [ -n "$tmp" ] && rm -rf "$tmp"
}

symbol_hash() {   # legacy: what b43..b48 records quote, kept so old numbers can be matched
    (cd "$1" && psp-nm libGL.a 2>/dev/null | sed 's/^[0-9a-f]* //' | sort | sha256sum | cut -d' ' -f1)
}

build() {
    local depth="${1:-}"
    local args=()

    [ -n "$depth" ] && args+=("PSP_GU_DEPTH=${depth}")
    [ -n "${PSP_GU_TEXFMT:-}" ] && args+=("PSP_GU_TEXFMT=${PSP_GU_TEXFMT}")
    [ -n "${PSPGU_FAST2D:-}" ] && args+=("PSPGU_FAST2D=${PSPGU_FAST2D}")
    [ -n "${PSPGU_FAST_CLEAR:-}" ] && args+=("PSPGU_FAST_CLEAR=${PSPGU_FAST_CLEAR}")
    [ -n "${PSPGU_VFPU:-}" ] && args+=("PSPGU_VFPU=${PSPGU_VFPU}")
    [ -n "${PSPGU_TEXTURE_LOG:-}" ] && args+=("PSPGU_TEXTURE_LOG=${PSPGU_TEXTURE_LOG}")
    [ -n "${PSPGU_UPLOAD_STATS:-}" ] && args+=("PSPGU_UPLOAD_STATS=${PSPGU_UPLOAD_STATS}")
    [ -n "${PSPGU_NO_ROWCOPY:-}" ] && args+=("PSPGU_NO_ROWCOPY=${PSPGU_NO_ROWCOPY}")
    [ -n "${PSPGU_NO_RGBFAST:-}" ] && args+=("PSPGU_NO_RGBFAST=${PSPGU_NO_RGBFAST}")
    [ -n "${PSPGU_FUSED_UPLOAD:-}" ] && args+=("PSPGU_FUSED_UPLOAD=${PSPGU_FUSED_UPLOAD}")
    [ -n "${PSP_GU_TEXFMT_DEFAULT:-}" ] && args+=("PSP_GU_TEXFMT_DEFAULT=${PSP_GU_TEXFMT_DEFAULT}")
    [ -n "${PSPGU_VRAM_FLOOR_KB:-}" ] && args+=("PSPGU_VRAM_FLOOR_KB=${PSPGU_VRAM_FLOOR_KB}")
    [ -n "${PSPGU_VFPU_CLIP:-}" ] && args+=("PSPGU_VFPU_CLIP=${PSPGU_VFPU_CLIP}")
    [ -n "${PSPGU_REPLAY:-}" ] && args+=("PSPGU_REPLAY=${PSPGU_REPLAY}")
    [ -n "${PSPGU_QUEUE:-}" ] && args+=("PSPGU_QUEUE=${PSPGU_QUEUE}")
    [ -n "${PSPGU_LIST_VERTICES:-}" ] && args+=("PSPGU_LIST_VERTICES=${PSPGU_LIST_VERTICES}")
    [ -n "${PSPGU_SUBMIT:-}" ] && args+=("PSPGU_SUBMIT=${PSPGU_SUBMIT}")
    [ -n "${PSPGU_CLEAN_HINT:-}" ] && args+=("PSPGU_CLEAN_HINT=${PSPGU_CLEAN_HINT}")
    [ -n "${PSPGU_CLIP_PLANES:-}" ] && args+=("PSPGU_CLIP_PLANES=${PSPGU_CLIP_PLANES}")
    [ -n "${PSPGU_DITHER_ADDITIVE:-}" ] && args+=("PSPGU_DITHER_ADDITIVE=${PSPGU_DITHER_ADDITIVE}")
    [ -n "${PSPGU_TEXSYNC_FIRST:-}" ] && args+=("PSPGU_TEXSYNC_FIRST=${PSPGU_TEXSYNC_FIRST}")
    [ -n "${PSPGU_FB_RESTORE:-}" ] && args+=("PSPGU_FB_RESTORE=${PSPGU_FB_RESTORE}")

    # The Makefile's clean has been observed to leave objects behind on some checkouts;
    # a stale .o silently produces a false A/B (sprint 079 §9). Remove them explicitly.
    rm -f "$SRC"/*.o "$SRC"/libGL.a "$SRC"/libpspgu_native.a
    rm -rf "$SRC"/native
    make -C "$SRC" clean >/dev/null 2>&1
    make -C "$SRC" "${args[@]}" || return 1

    # P10-S47: the native archive must carry no gl* entry point. pspgu_native_rename.h
    # is a hand-kept list; a new GL entry point in the driver would otherwise reintroduce
    # one silently, and the ELF audit would fail at link time with a confusing message.
    if psp-nm --defined-only "$SRC/libpspgu_native.a" 2>/dev/null | awk '$2=="T" && $3 ~ /^gl/ {found=1} END {exit !found}'; then
        echo "native archive exports a gl* entry point; update pspgu_native_rename.h" >&2
        psp-nm --defined-only "$SRC/libpspgu_native.a" 2>/dev/null | awk '$2=="T" && $3 ~ /^gl/ {print "  " $3}' >&2
        return 1
    fi
    return 0
}

install_lib() {
    # Back up the previous archive only if it is NOT already pspgu. The old test
    # piped `grep -c` into `grep -q pspgu`, whose output ("1") never contains the
    # word, so every pspgu install overwrote the pspGL backup with pspgu. That cost
    # one session's A/B; test the archive's symbols directly now.
    if [ -f "$LIB" ] && ! psp-nm "$LIB" 2>/dev/null | grep -q pspguBeginFrame; then
        cp "$LIB" "$BACKUP"
    fi
    cp "$SRC/libGL.a" "$LIB"

    # P10-S47: the native archive and its contract header. The native app links
    # -lpspgu_native, not -lGL; the header is force-visible through the SDK include path.
    cp "$SRC/libpspgu_native.a" "$NATIVE_LIB"
    cp "$SRC/pspgu_native.h" "$NATIVE_HDR"
    # P10-S52: the thin baked-mesh struct is part of the driver contract too.
    cp "$SRC/pspgu_baked.h" "$BAKED_HDR"
}

case "${1---install}" in
    --check)
        if [ ! -f "$LIB" ]; then echo "no libGL.a installed"; exit 1; fi
        if psp-nm "$LIB" 2>/dev/null | grep -q pspguBeginFrame; then
            echo "installed libGL.a is a pspgu build"
            echo "content hash: $(content_hash "$(dirname "$LIB")")"
            echo "symbol hash : $(symbol_hash "$(dirname "$LIB")") (legacy, symbols only)"
            psp-nm "$LIB" 2>/dev/null | grep -c "pspgl_" | xargs echo "pspGL objects inside:"
            if [ -f "$NATIVE_LIB" ]; then
                echo "native archive: libpspgu_native.a present ($(content_hash "$(dirname "$NATIVE_LIB")" | cut -c1-16)…)"
            else
                echo "native archive: libpspgu_native.a MISSING"
            fi
            if [ -f "$NATIVE_HDR" ]; then echo "native header : pspgu_native.h installed"; else echo "native header : pspgu_native.h MISSING"; fi
            if [ -f "$BAKED_HDR" ]; then echo "baked header  : pspgu_baked.h installed"; else echo "baked header  : pspgu_baked.h MISSING"; fi
        else
            echo "installed libGL.a is NOT a pspgu build (pspGL or something else)"
            exit 1
        fi
        ;;
    --restore)
        # Only restore a real pspGL archive: an old bug could leave a pspgu build in
        # the backup slot, and restoring that silently makes every A/B a pspgu run.
        if [ -f "$BACKUP" ] && ! psp-nm "$BACKUP" 2>/dev/null | grep -q pspguBeginFrame; then
            cp "$BACKUP" "$LIB"; echo "restored the pspGL archive from $BACKUP"
        elif [ -f "$PSPGL_SRC/libGL.a" ] && ! psp-nm "$PSPGL_SRC/libGL.a" 2>/dev/null | grep -q pspguBeginFrame; then
            cp "$PSPGL_SRC/libGL.a" "$LIB"; echo "restored pspGL from $PSPGL_SRC"
        else
            echo "no valid pspGL archive to restore; run tools/pspgl-build.sh"; exit 1
        fi
        ;;
    --verify-repeat)
        build || exit 1
        a=$(content_hash "$SRC")
        build || exit 1
        b=$(content_hash "$SRC")
        if [ "$a" = "$b" ]; then echo "reproducible: $(echo "$a" | sha256sum | cut -d' ' -f1)"; else echo "NOT reproducible"; exit 1; fi
        ;;
    --verify-install)
        # A stale archive on the device has produced wrong measurements more than once.
        # Compare object bytes, not the symbol-list content hash: a code change does not
        # alter the symbols, which is exactly how a stale install goes unnoticed.
        if ! psp-nm "$LIB" 2>/dev/null | grep -q pspguBeginFrame; then
            echo "installed libGL.a is not a pspgu build"; exit 1
        fi
        build || exit 1
        tmp="$(mktemp -d)"
        ( cd "$tmp" && psp-ar x "$LIB" ) || { rm -rf "$tmp"; exit 1; }
        bad=0
        for o in $(cd "$SRC" && ls *.o); do
            a="$(sha256sum "$SRC/$o" | cut -d' ' -f1)"
            b="$(sha256sum "$tmp/$o" 2>/dev/null | cut -d' ' -f1)"
            if [ "$a" != "$b" ]; then echo "DIFF $o"; bad=1; fi
        done
        rm -rf "$tmp"
        if [ "$bad" = "0" ]; then
            echo "installed pspgu matches a fresh build"
        else
            echo "installed pspgu is STALE; run $0"; exit 1
        fi

        # P10-S47: the native archive and header are the same contract. A stale header
        # changes what the backend compiles against without moving libGL.a at all.
        if [ ! -f "$NATIVE_LIB" ]; then
            echo "native archive libpspgu_native.a is MISSING; run $0"; exit 1
        fi
        tmp="$(mktemp -d)"
        ( cd "$tmp" && psp-ar x "$NATIVE_LIB" ) || { rm -rf "$tmp"; exit 1; }
        bad=0
        for o in $(cd "$SRC/native" && ls *.o); do
            a="$(sha256sum "$SRC/native/$o" | cut -d' ' -f1)"
            b="$(sha256sum "$tmp/$o" 2>/dev/null | cut -d' ' -f1)"
            if [ "$a" != "$b" ]; then echo "DIFF native/$o"; bad=1; fi
        done
        rm -rf "$tmp"
        if [ "$bad" = "0" ]; then
            echo "installed libpspgu matches a fresh build"
        else
            echo "installed libpspgu is STALE; run $0"; exit 1
        fi
        if ! cmp -s "$SRC/pspgu_native.h" "$NATIVE_HDR"; then
            echo "installed pspgu_native.h is STALE; run $0"; exit 1
        fi
        if ! cmp -s "$SRC/pspgu_baked.h" "$BAKED_HDR"; then
            echo "installed pspgu_baked.h is STALE; run $0"; exit 1
        fi
        echo "installed pspgu_native.h matches the source"
        echo "installed pspgu_baked.h matches the source"
        ;;
    --depth=*)
        build "${1#--depth=}" || exit 1
        install_lib
        echo "installed pspgu with PSP_GU_DEPTH=${1#--depth=}"
        ;;
    --texfmt=*)
        PSP_GU_TEXFMT="${1#--texfmt=}"
        build || exit 1
        install_lib
        echo "installed pspgu with PSP_GU_TEXFMT=${PSP_GU_TEXFMT}"
        ;;
    *)
        build || exit 1
        install_lib
        echo "installed pspgu over $LIB"
        echo "  back up of the previous archive: $BACKUP"
        echo "  restore pspGL with: $0 --restore"
        ;;
esac
