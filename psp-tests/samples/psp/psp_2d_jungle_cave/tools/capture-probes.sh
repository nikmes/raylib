#!/usr/bin/env bash
# Build the desktop CAVE_TEST/TITLE_TEST arms and capture fixed screenshots under Xvfb.
set -euo pipefail
S="$(cd "$(dirname "$0")/.." && pwd)"
cd "$S"
export PLAYOS_SDK="${PLAYOS_SDK:-/home/nikmes/playos/playos-tools/sdk}"
OUT="${1:-$S/baseline/probes}"
mkdir -p "$OUT"
TMP="${TMPDIR:-/tmp}/cave-probes"
rm -rf "$TMP-desk" "$TMP-ttest"
"$PLAYOS_SDK/scripts/build-desktop.sh" . "$TMP-desk" -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u >/dev/null 2>&1
"$PLAYOS_SDK/scripts/build-desktop.sh" . "$TMP-ttest" -DTITLE_TEST=ON -DCAVE_FRAMES=150 -DCAVE_FIXED_SEED=0x5EED1234u >/dev/null 2>&1
DISPLAY_NUM=:91
Xvfb "$DISPLAY_NUM" -screen 0 1920x1080x24 >/tmp/cave-xvfb-probe.log 2>&1 &
XP=$!
sleep 1.5
DISPLAY="$DISPLAY_NUM" "$TMP-desk/bin/game" > "$OUT/cave-test.log" 2>&1 &
GP=$!
sleep 3
if command -v ffmpeg >/dev/null 2>&1; then
    DISPLAY="$DISPLAY_NUM" timeout 10 ffmpeg -loglevel error -y -f x11grab -video_size 1920x1080 -i "$DISPLAY_NUM" -frames:v 1 "$OUT/gameplay-full.png" || true
fi
wait "$GP" || true
DISPLAY="$DISPLAY_NUM" "$TMP-ttest/bin/game" > "$OUT/title-test.log" 2>&1 &
GP=$!
sleep 1.0
if command -v ffmpeg >/dev/null 2>&1; then
    DISPLAY="$DISPLAY_NUM" timeout 10 ffmpeg -loglevel error -y -f x11grab -video_size 1920x1080 -i "$DISPLAY_NUM" -frames:v 1 "$OUT/title-full.png" || true
fi
wait "$GP" || true
kill "$XP" 2>/dev/null || true
python3 - "$OUT" <<'PY'
import os, sys
out = sys.argv[1]
try:
    from PIL import Image
    for name in ('gameplay', 'title'):
        p = os.path.join(out, name + '-full.png')
        if os.path.exists(p):
            im = Image.open(p).convert('RGB')
            bb = im.getbbox()
            if bb:
                im.crop(bb).save(os.path.join(out, name + '.png'))
except Exception as e:
    print('crop skipped:', e)
PY
echo "probes saved in $OUT"
ls -1 "$OUT" | head -20
