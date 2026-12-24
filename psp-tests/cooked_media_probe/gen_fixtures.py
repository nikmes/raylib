#!/usr/bin/env python3
"""Generate deterministic fixtures for cooked_media_probe (Sprint 139).

Stages under <stage>/p15s3:
  src/      source WAV/TTF only (control)
  cooked/   only *.pspa siblings, no source files (transparent path)
  both/     TTF + .pspa sibling (size/coverage fallback arms)
  invalid/  source + malformed .pspa siblings (must fail without fallback)
"""
import argparse, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "psp-asset"))
from psp_asset.formats.container import parse_audio, parse_font


def fnv1a(data):
    h = 2166136261
    for b in data:
        h ^= b
        h = (h * 16777619) & 0xFFFFFFFF
    return h


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stage", required=True)
    ap.add_argument("--cook", default="../../tools/psp-asset/psp-cook")
    a = ap.parse_args()
    root = os.path.join(a.stage, "p15s3")
    if os.path.isdir(root):
        shutil.rmtree(root)
    src = os.path.join(root, "src")
    cooked = os.path.join(root, "cooked")
    both = os.path.join(root, "both")
    invalid = os.path.join(root, "invalid")
    for d in (src, both, invalid):
        os.makedirs(d, exist_ok=True)

    shutil.copyfile(os.path.join(REPO, "psp-tests/launcher/resources/sound.wav"), os.path.join(src, "sound.wav"))
    shutil.copyfile(os.path.join(REPO, "psp-tests/launcher/resources/coin.wav"), os.path.join(src, "coin.wav"))
    shutil.copyfile(os.path.join(REPO, "examples/text/resources/KAISG.ttf"), os.path.join(src, "KAISG.ttf"))

    r = subprocess.run([sys.executable, os.path.abspath(a.cook), "cook", src, "--out", cooked, "--verify"],
                       capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(r.stdout + r.stderr)
        raise SystemExit("psp-cook failed")
    cache = os.path.join(cooked, ".psp-cook-cache.json")
    if os.path.exists(cache):
        os.unlink(cache)

    shutil.copyfile(os.path.join(src, "KAISG.ttf"), os.path.join(both, "KAISG.ttf"))
    shutil.copyfile(os.path.join(cooked, "KAISG.ttf.pspa"), os.path.join(both, "KAISG.ttf.pspa"))
    shutil.copyfile(os.path.join(src, "KAISG.ttf"), os.path.join(invalid, "KAISG.ttf"))
    shutil.copyfile(os.path.join(src, "sound.wav"), os.path.join(invalid, "sound.wav"))

    lines = []
    for name in ("sound.wav", "coin.wav"):
        d = open(os.path.join(cooked, name + ".pspa"), "rb").read()
        info = parse_audio(d)
        pcm = d[32 + 16:]
        lines.append("audio %s frames=%d channels=%d fnv=%08x" %
                     (name, info["frameCount"], info["channels"], fnv1a(pcm)))
    d = open(os.path.join(cooked, "KAISG.ttf.pspa"), "rb").read()
    fi = parse_font(d)
    lines.append("font baseSize=%d glyphCount=%d padding=%d atlas=%dx%d atlasBytes=%d" %
                 (fi["baseSize"], fi["glyphCount"], fi["glyphPadding"],
                  fi["atlas"]["width"], fi["atlas"]["height"], fi["atlasBytes"]))
    with open(os.path.join(root, "expected.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")
    with open(os.path.join(invalid, "KAISG.ttf.pspa"), "wb") as f:
        f.write(d[:40])
    with open(os.path.join(invalid, "sound.wav.pspa"), "wb") as f:
        f.write(open(os.path.join(cooked, "sound.wav.pspa"), "rb").read()[:40])
    for line in lines:
        print(line)
    for dirpath, _, names in os.walk(root):
        for n in sorted(names):
            print("staged", os.path.relpath(os.path.join(dirpath, n), root),
                  os.path.getsize(os.path.join(dirpath, n)))


if __name__ == "__main__":
    main()
