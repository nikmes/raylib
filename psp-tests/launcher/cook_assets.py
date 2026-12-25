#!/usr/bin/env python3
"""Cook the corpus resources for the single-EBOOT launcher (P16-S1).

Usage: cook_assets.py <resources-dir> [--manifest out.tsv] [--cook tools/psp-asset/psp-cook]

Cooked outputs are written beside their sources as <name>.pspa (the sibling
convention consumed by LoadTexture/LoadModel/LoadWave/LoadSound/LoadFontEx/
LoadFont with PSP_COOKED_ASSETS=1). Unsupported inputs are reported with a
reason and left raw. The script is deterministic; rerun after changing sources.
"""
import argparse, csv, hashlib, os, re, subprocess, sys

TEX_4444 = {"booth_atlas_0.png", "booth_atlas_1.png", "booth_atlas_2.png",
            "texel_checker_256.png", "raysan.png"}
TEX_5650 = {"space_320x240.png"}
SKIP_AUDIO = {"country.mp3", "country_6s.mp3", "mini1111.xm", "mod.mod"}
NONCOOK = {
    "gif": "animated GIF (LoadImageAnim; CPU frames, no cooked kind)",
    "raw": "raw CPU image (LoadImageRaw)",
    "fnt": "BMFont image font (LoadFont .fnt; sprite atlas path)",
    "mod": "module music stream (LoadMusicStream)",
    "xm": "module music stream (LoadMusicStream)",
    "mp3": "compressed streaming music (LoadMusicStream; raw-path)",
    "m4a": "compressed streaming music (LoadMusicStream; raw-path)",
    "iqm": "IQM loader has no PSPA1 cooker/loader",
    "m3d": "M3D loader has no PSPA1 cooker/loader",
    "vox": "VOX loader has no PSPA1 cooker/loader",
    "txt": "text data file",
}

def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()

def dotgothic_charset(repo):
    src = os.path.join(repo, "psp-tests/samples/text/codepoints_loading/main.c")
    s = open(src, errors="ignore").read()
    m = re.search(r'static char \*text\s*=\s*"((?:[^"\\]|\\.)*)"', s)
    if not m:
        return "ascii"
    raw = m.group(1).encode().decode("unicode_escape")
    return ",".join(str(c) for c in sorted(set(ord(ch) for ch in raw)))

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("resources")
    ap.add_argument("--manifest")
    ap.add_argument("--cook", default=os.path.join(os.path.dirname(__file__), "../../tools/psp-asset/psp-cook"))
    a = ap.parse_args()
    repo = os.path.abspath(os.path.join(os.path.dirname(__file__), "../.."))
    root = os.path.abspath(a.resources)
    cook = os.path.abspath(a.cook)
    fonts = {
        "KAISG.ttf": ("32", "ascii"),
        "pixantiqua.ttf": ("16", "32-281"),
        "DotGothic16-Regular.ttf": ("36", dotgothic_charset(repo)),
    }
    rows = []

    def run(kind, src, out, extra):
        res = subprocess.run([cook, kind, src, out] + extra, capture_output=True, text=True)
        ok = res.returncode == 0 and os.path.exists(out)
        rows.append({
            "src": os.path.relpath(src, root), "out": os.path.relpath(out, root),
            "kind": kind, "args": " ".join(extra), "ok": int(ok),
            "src_bytes": os.path.getsize(src) if os.path.exists(src) else 0,
            "out_bytes": os.path.getsize(out) if ok else 0,
            "sha256": sha256(out) if ok else "",
            "msg": (res.stdout + res.stderr).strip().replace("\n", " | ")[:300],
        })
        return ok

    for base, dirs, files in os.walk(root):
        for f in sorted(files):
            p = os.path.join(base, f)
            rel = os.path.relpath(p, root)
            low = f.lower()
            if low.endswith(".pspa"):
                continue
            if low.endswith(".png"):
                fmt = "8888"
                if rel in TEX_4444:
                    fmt = "4444"
                elif rel in TEX_5650:
                    fmt = "5650"
                run("texture", p, p + ".pspa", ["--format", fmt])
            elif low.endswith(".obj"):
                run("mesh", p, p + ".pspa", [])
            elif low.endswith(".glb"):
                run("model", p, p + ".pspa", [])
            elif low.endswith(".wav") or f == "target.ogg":
                run("audio", p, p + ".pspa", [])
            elif low.endswith(".ttf") and f in fonts:
                size, charset = fonts[f]
                run("font", p, p + ".pspa", ["--size", size, "--charset", charset])
            else:
                reason = NONCOOK.get(low.rsplit(".", 1)[-1] if "." in low else "")
                if reason is None:
                    continue
                rows.append({
                    "src": rel, "out": "", "kind": "non-cookable", "args": "",
                    "ok": 0, "src_bytes": os.path.getsize(p), "out_bytes": 0,
                    "sha256": "", "msg": reason,
                })

    if a.manifest:
        with open(a.manifest, "w", newline="") as fh:
            w = csv.DictWriter(fh, fieldnames=list(rows[0].keys()), delimiter="\t")
            w.writeheader()
            w.writerows(rows)
    ok = sum(r["ok"] for r in rows)
    print("cooked %d/%d files (%d non-cookable/failed)" % (ok, len(rows), len(rows) - ok))
    return 0 if ok else 1

if __name__ == "__main__":
    sys.exit(main())
