#!/usr/bin/env python3
"""API parity check: src/raymath.h (upstream) vs src/psp_raymath.h (PSP fork)."""
import re, sys
from pathlib import Path

def norm_ws(s):
    return ' '.join(s.split())

def parse_functions(text):
    # RMAPI <ret> <name>(<params>) followed by { or ; (possibly multi-line)
    pat = re.compile(r'(?m)^RMAPI\s+(.*?)\b([A-Za-z_]\w*)\s*\(([^;]*?)\)\s*(?:\{|;)', re.S)
    funcs = {}
    for m in pat.finditer(text):
        ret = norm_ws(m.group(1))
        name = m.group(2)
        params = norm_ws(m.group(3))
        funcs[name] = (ret, params)
    return funcs

def parse_ops(text):
    # C++ operator overload declarations (inline ... operator OP (params))
    pat = re.compile(r'(?m)^\s*inline\s+(.*?)\boperator\s*([^\s(]+)\s*\(([^)]*)\)', re.S)
    ops = []
    for m in pat.finditer(text):
        ret = norm_ws(m.group(1))
        op = m.group(2)
        params = norm_ws(m.group(3))
        ops.append((ret, op, params))
    return ops

def parse_types(text):
    # type guard/typedef names and fields are compared via normalized type blocks
    wanted = ['Vector2','Vector3','Vector4','Matrix','float3','float16']
    out = {}
    for t in wanted:
        m = re.search(r'typedef\s+struct\s+'+t+r'\s*\{([^}]*)\}\s*'+t+r'\s*;', text, re.S)
        if not m:
            m = re.search(r'typedef\s+struct\s+'+t+r'\s*\{([^}]*)\}\s*'+t+r'\s*;', text, re.S)
        out[t] = norm_ws(m.group(1)) if m else None
    # Quaternion alias
    out['Quaternion'] = 'typedef Vector4 Quaternion' if re.search(r'typedef\s+Vector4\s+Quaternion\s*;', text) else None
    return out

def parse_macros(text):
    names = ['PI','EPSILON','DEG2RAD','RAD2DEG']
    out = {}
    for n in names:
        m = re.search(r'#ifndef\s+'+n+r'\s*\n\s*#define\s+'+n+r'\s+(.*)', text)
        out[n] = norm_ws(m.group(1)) if m else None
    for n in ['MatrixToFloat','Vector3ToFloat']:
        out[n] = bool(re.search(r'#ifndef\s+'+n+r'\s*\n\s*#define\s+'+n+r'\b', text))
    return out

def main():
    args = sys.argv[1:]
    if '--check' in args:
        args.remove('--check')
    if len(args) != 2:
        print('usage: psp-raymath-parity.py --check <upstream.h> <psp_raymath.h>', file=sys.stderr)
        return 2
    up = Path(args[0]).read_text()
    ps = Path(args[1]).read_text()
    fu, fp = parse_functions(up), parse_functions(ps)
    ou, op = parse_ops(up), parse_ops(ps)
    tu, tp = parse_types(up), parse_types(ps)
    mu, mp = parse_macros(up), parse_macros(ps)
    errors = []
    if fu != fp:
        for name in sorted(set(fu) | set(fp)):
            if name not in fp: errors.append(f'missing function: {name}')
            elif name not in fu: errors.append(f'extra function: {name}')
            elif fu[name] != fp[name]:
                errors.append(f'signature mismatch {name}: upstream={fu[name]} fork={fp[name]}')
    if sorted(ou) != sorted(op):
        errors.append(f'operator mismatch: upstream={len(ou)} fork={len(op)}')
        for a, b in zip(sorted(ou), sorted(op)):
            if a != b: errors.append(f'  {a} != {b}')
    for t in tu:
        if tu[t] != tp.get(t):
            errors.append(f'type mismatch {t}: upstream={tu[t]} fork={tp.get(t)}')
    for n in mu:
        if mu[n] != mp.get(n):
            errors.append(f'macro mismatch {n}: upstream={mu[n]} fork={mp.get(n)}')
    print(f'functions={len(fp)}/{len(fu)} operators={len(op)}/{len(ou)} types={len(tu)} macros={len(mu)}')
    if errors:
        for e in errors: print('PARITY FAIL:', e)
        print('PARITY FAIL count=%d' % len(errors))
        return 1
    print('PARITY PASS')
    return 0

if __name__ == '__main__':
    sys.exit(main())
