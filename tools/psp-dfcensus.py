#!/usr/bin/env python3
"""psp-dfcensus - count soft-double call sites in libraylib and check the handoff allowlist.

Why this exists (sprint 055 T3). A `double` on Allegrex is a libgcc call: `__adddf3` and
friends. The number that matters is *call sites in the linked objects*, not the number of
undefined symbols an object references - sprint 055's T1 counted the latter and read 26
where the census says 2192. Run this after a PSP library build; it reads the .o files the
archive was made from, because attribute->function needs the symbol table.

Every site is owned by some phase. The allowlist (tools/psp-dfcensus.allow) says which
function belongs to whom; a site in a function that is not listed is "owned" by this phase
and fails the check. That is the guard: a new double added to the frame path shows up as
one unlisted site, instead of hiding in a total.

Usage:
    python3 tools/psp-dfcensus.py                     # census table, human readable
    python3 tools/psp-dfcensus.py --check             # exit 1 on any unlisted site
    python3 tools/psp-dfcensus.py --write-allow       # regenerate the allowlist (deliberate)
    python3 tools/psp-dfcensus.py --total             # allowlisted site count, for the header
    python3 tools/psp-dfcensus.py --markdown          # the owner table for the sprint page

The owner of the four frame-path timing functions is `055-t2` and is parked: the integer
clock was re-scoped, so their sites are listed as an allowed residue rather than owned.
"""

import argparse
import collections
import glob
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'src')
ALLOW = os.path.join(ROOT, 'tools', 'psp-dfcensus.allow')

REL = re.compile(
    r'^([0-9a-f]{8})\s+\S+\s+(R_MIPS_\S+)\s+\S+\s+'
    r'(__\w*df\w*|__fixdf\w*|__\w*float\w*|__\w*trunc\w*|__\w*extend\w*)$')

# Named owners. Anything not named falls through to the object's default owner.
PHASE8 = {'ProcessGestureEvent'}
PHASE10 = {
    'BeginMode3D', 'EndMode3D', 'rlOrtho', 'rlFrustum', 'rlMatrixMode', 'rlPushMatrix',
    'rlPopMatrix', 'rlLoadIdentity', 'rlTranslatef', 'rlRotatef', 'rlScalef',
    'rlMultMatrixf', 'rlSetMatrixModelview', 'rlSetMatrixProjection',
}
FRAME_PARKED = {
    'BeginDrawing', 'EndDrawing', 'WaitTime', 'GetFPS', 'GetFrameTime', 'GetTime',
    'SetTargetFPS', 'DrawFPS',
}
DEFAULT_OWNER = {
    'rcore.o': ('055', 'rcore outside the frame clock and the renderer matrices'),
    'rtextures.o': ('071', 'image and texture conversion: resampling, formats'),
    'rtext.o': ('071', 'font rasterisation and atlas building'),
    'rmodels.o': ('072', 'mesh generation and upload packing'),
    'raudio.o': ('009', 'miniaudio filters and conversion: the audio backend owns them, out of 056 scope'),
    'rlpsp_mesh.o': ('072', 'PSP mesh upload packing'),
    'gl_matrix.o': ('005', 'native GU backend: matrix stack (glOrtho, glFrustum, upload)'),
    'gl_draw.o': ('005', 'native GU backend: draw submission'),
    'gl_state.o': ('005', 'native GU backend: state and matrices'),
}


def owner_of(obj, fn):
    base = os.path.basename(obj)
    if base == 'rcore.o':
        if fn in PHASE8:
            return '008', 'gesture processing: phase 8 owns it'
        if fn in PHASE10:
            return '010', 'renderer matrix and camera setup: phase 10 owns it'
        if fn in FRAME_PARKED:
            return '055-t2', 'frame clock: integer-clock rewrite parked by sprint 055 T2'
    return DEFAULT_OWNER.get(base, ('unknown', 'not classified'))


def df_sites():
    """{(object, function): [(offset, symbol), ...]} over the built PSP objects."""
    objs = [os.path.join(SRC, n) for n in
            ('rcore.o', 'rshapes.o', 'rtextures.o', 'rtext.o', 'rmodels.o', 'raudio.o')]
    objs += sorted(glob.glob(os.path.join(SRC, 'platforms', '*.o')))
    # The shipped app links the pspgu driver too; its matrix stack carries its own sites.
    objs += sorted(glob.glob(os.path.join(ROOT, 'tools', 'pspgu', '*.o')))
    objs = [o for o in objs if os.path.exists(o)]
    if not objs:
        sys.exit('no objects in src/: build the PSP library first')

    out = collections.defaultdict(list)
    for obj in objs:
        rel = subprocess.run(['psp-readelf', '-r', obj], capture_output=True, text=True).stdout
        offsets = []
        for line in rel.splitlines():
            m = REL.match(line.strip())
            if m:
                offsets.append((int(m.group(1), 16), m.group(3)))
        if not offsets:
            continue

        syms = []
        nm = subprocess.run(['psp-nm', '--defined-only', '-S', obj], capture_output=True, text=True).stdout
        for line in nm.splitlines():
            p = line.split()
            if len(p) >= 4 and p[2] in ('T', 't'):
                syms.append((int(p[0], 16), int(p[1], 16), p[3]))
        syms.sort()

        for off, sym in offsets:
            fn = '?'
            for a, size, name in syms:
                if a <= off < a + max(size, 1):
                    fn = name
                    break
            out[(os.path.relpath(obj, ROOT), fn)].append((off, sym))
    return out


def load_allow():
    allow = {}
    if not os.path.exists(ALLOW):
        return allow
    with open(ALLOW) as f:
        for line in f:
            if line.startswith('#') or not line.strip():
                continue
            obj, fn, owner, reason = line.rstrip('\n').split('\t')
            allow[(obj, fn)] = (owner, reason)
    return allow


def write_allow(sites):
    lines = ['# object\tfunction\towner\treason',
             '# Regenerate with: python3 tools/psp-dfcensus.py --write-allow']
    for (obj, fn) in sorted(sites):
        owner, reason = owner_of(obj, fn)
        lines.append(f'{obj}\t{fn}\t{owner}\t{reason}')
    with open(ALLOW, 'w') as f:
        f.write('\n'.join(lines) + '\n')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    ap.add_argument('--write-allow', action='store_true')
    ap.add_argument('--total', action='store_true')
    ap.add_argument('--markdown', action='store_true')
    args = ap.parse_args()

    sites = df_sites()
    total = sum(len(v) for v in sites.values())

    if args.write_allow:
        write_allow(sites)
        print(f'wrote {ALLOW}: {len(sites)} functions, {total} sites')
        return 0

    if args.total:
        print(total)
        return 0

    allow = load_allow()
    unlisted = {k: v for k, v in sites.items() if k not in allow}
    stale = {k: v for k, v in allow.items() if k not in sites}
    allowed_sites = sum(len(v) for k, v in sites.items() if k in allow)
    owned_sites = sum(len(v) for k, v in sites.items() if k not in allow)

    if args.markdown:
        by_owner = collections.Counter()
        fns = collections.Counter()
        for (obj, fn), v in sites.items():
            owner = allow.get((obj, fn), (owner_of(obj, fn)[0], ''))[0]
            by_owner[owner] += len(v)
            fns[owner] += 1
        print('| owner | functions | sites | what it is |')
        print('|---|---|---|---|')
        for owner in sorted(by_owner, key=lambda o: -by_owner[o]):
            desc = {
                '008': 'gesture processing (`ProcessGestureEvent`)',
                '010': 'renderer matrices and camera (`BeginMode3D`, `rlOrtho`, `rlFrustum`)',
                '055-t2': 'frame clock, parked by 055 T2 (`EndDrawing`, `WaitTime`, `GetFPS`)',
                '055': '`rcore` outside the frame clock and the matrices',
                '009': 'miniaudio filters and sample conversion (phase 9 audio)',
                '071': 'image, texture and font conversion',
                '072': 'mesh generation and PSP upload packing',
                '005': 'native GU backend: matrix stack, draw state',
                'unknown': 'not classified',
            }.get(owner, '')
            print(f'| `{owner}` | {fns[owner]} | {by_owner[owner]} | {desc} |')
        print(f'| **total** | **{len(sites)}** | **{total}** | |')
        return 0

    print(f'df sites: {total} in {len(sites)} functions')
    print(f'allowlisted: {allowed_sites} sites in {len(sites) - len(unlisted)} functions')
    print(f'owned (unlisted): {owned_sites} sites in {len(unlisted)} functions')
    if stale:
        print(f'stale allowlist rows: {len(stale)}')
        for (obj, fn) in sorted(stale)[:10]:
            print(f'  {obj} {fn}')

    if args.check:
        rc = 0
        for (obj, fn), v in sorted(unlisted.items()):
            print(f'UNLISTED {obj} {fn}: {len(v)} sites')
            rc = 1
        if stale:
            print('STALE allowlist rows (function gone or renamed) - update the allowlist')
            rc = 1
        if rc == 0:
            print('OK: every site belongs to a listed owner')
        return rc
    return 0


if __name__ == '__main__':
    sys.exit(main())
