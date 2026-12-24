#!/usr/bin/env python3
"""Generate deterministic fixtures for cooked_loader_probe.

Stages three trees under <stage>/p15s2:
  src/      source PNG/OBJ only (arm A, raw load path)
  cooked/   only *.pspa siblings, no source files (arm B/F)
  invalid/  truncated/bad-magic *.pspa siblings (arm C)
"""
import argparse, os, shutil, subprocess, sys
from PIL import Image

C1 = (255, 60, 20, 255)
C2 = (20, 170, 230, 255)


def make_png(path, size):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img = Image.new("RGBA", (size, size))
    pix = img.load()
    blocks = 8 if size >= 64 else 4
    for y in range(size):
        for x in range(size):
            pix[x, y] = C1 if (((x // blocks) + (y // blocks)) & 1) == 0 else C2
    img.save(path)


def cube_obj():
    lines = [
        "v -1 -1 -1", "v 1 -1 -1", "v 1 1 -1", "v -1 1 -1",
        "v -1 -1 1", "v 1 -1 1", "v 1 1 1", "v -1 1 1",
        "vt 0 0", "vt 1 0", "vt 1 1", "vt 0 1",
        "vn 0 0 1", "vn 0 0 -1", "vn 0 1 0", "vn 0 -1 0", "vn 1 0 0", "vn -1 0 0",
    ]
    faces = [
        ((5, 6, 7, 8), 1),   # +Z
        ((2, 1, 4, 3), 2),   # -Z
        ((6, 2, 3, 7), 5),   # +X
        ((1, 5, 8, 4), 6),   # -X
        ((8, 7, 3, 4), 3),   # +Y
        ((1, 2, 6, 5), 4),   # -Y
    ]
    for (a, b, c, d), vn in faces:
        lines.append("f %d/1/%d %d/2/%d %d/3/%d" % (a, vn, b, vn, c, vn))
        lines.append("f %d/1/%d %d/3/%d %d/4/%d" % (a, vn, c, vn, d, vn))
    return "\n".join(lines) + "\n"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stage", required=True)
    ap.add_argument("--cook", default="../../tools/psp-asset/psp-cook")
    a = ap.parse_args()

    root = os.path.join(a.stage, "p15s2")
    if os.path.isdir(root):
        shutil.rmtree(root)
    src = os.path.join(root, "src")
    cooked = os.path.join(root, "cooked")
    invalid = os.path.join(root, "invalid")
    os.makedirs(src, exist_ok=True)

    make_png(os.path.join(src, "hero.png"), 64)
    for size in (64, 128, 256):
        make_png(os.path.join(src, "t%d.png" % size), size)
    with open(os.path.join(src, "cube.obj"), "w") as f:
        f.write(cube_obj())

    r = subprocess.run([sys.executable, os.path.abspath(a.cook), "cook", src, "--out", cooked, "--verify"],
                       capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(r.stdout + r.stderr)
        raise SystemExit("psp-cook failed")
    cache = os.path.join(cooked, ".psp-cook-cache.json")
    if os.path.exists(cache):
        os.unlink(cache)

    os.makedirs(invalid, exist_ok=True)
    good = open(os.path.join(cooked, "hero.png.pspa"), "rb").read()
    with open(os.path.join(invalid, "hero.png.pspa"), "wb") as f:
        f.write(good[:40])                      # truncated header/payload
    with open(os.path.join(invalid, "cube.obj.pspa"), "wb") as f:
        f.write(b"BADMAGIC" + b"\0" * 56)       # wrong magic

    for name in sorted(os.listdir(cooked)):
        print("staged %s %d B" % (name, os.path.getsize(os.path.join(cooked, name))))


if __name__ == "__main__":
    main()
