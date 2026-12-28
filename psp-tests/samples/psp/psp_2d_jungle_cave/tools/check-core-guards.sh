#!/usr/bin/env bash
# Fail if platform-specific APIs/tokens leak into the game core (src/ except config.h).
set -euo pipefail
S="$(cd "$(dirname "$0")/.." && pwd)"
python3 - "$S" <<'PY'
import re, sys, glob, os
root = sys.argv[1]
bad = []
files = glob.glob(os.path.join(root, 'src', '**', '*.c'), recursive=True) + \
        glob.glob(os.path.join(root, 'src', '**', '*.h'), recursive=True)
def strip_comments(t):
    t = re.sub(r'/\*.*?\*/', ' ', t, flags=re.S)
    t = re.sub(r'//[^\n]*', ' ', t)
    t = re.sub(r'"(\\.|[^"\\])*"', '""', t)
    return t
tokens = re.compile(r'\b(CAVE_PLAYOS|CAVE_VITA|CAVE_PSP_POLISH|CAVE_PLATFORM_PSP|CAVE_PLATFORM_VITA|CAVE_PLATFORM_PLAYOS|CAVE_PLATFORM_STUB|PLATFORM_PSP|playos_|cave_playos_|vita_|rlpsp_|PSP_|sce[A-Z][A-Za-z0-9_]*)\b')
for f in sorted(files):
    rel = os.path.relpath(f, root)
    if rel in ('src/config.h',):
        continue
    txt = strip_comments(open(f).read())
    for i, line in enumerate(txt.splitlines(), 1):
        if line.strip().startswith('#include'):
            if re.search(r'platforms/|platform/|playos_compat|vita_compat|vita_post|psp_counters|psp_selfreport|v2d\.h|playos/playos', line):
                bad.append(f"{rel}:{i}: platform include: {line.strip()}")
            continue
        for m in tokens.finditer(line):
            if rel == 'src/hal/hal.h':
                continue
            bad.append(f"{rel}:{i}: platform token '{m.group(1)}'")
if bad:
    print("core guard FAILED:")
    print('\n'.join(bad[:60]))
    sys.exit(1)
print("core guard OK: no platform tokens/includes in src/ (config.h excluded)")
PY
