#!/usr/bin/env python3
"""Generate deterministic fixtures for cooked_asset_probe (Sprint 137).

Stages into <stage> (the PSP host0 root):
  pa_8888/5650/5551/4444/t8/t4.pspa   32x32 quadrant texture, six PSM formats
  pa_big_8888.pspa                     256x256 texture for residency eviction/reload
  p15s1_t{64,128,256}.png + .pspa      raw PNG vs cooked load-time fixtures
  p15s1_cube.obj + .pspa               raw OBJ vs cooked mesh fixture
  bad_*.pspa                           malformed texture/mesh blobs
"""
import argparse, os, subprocess, sys
from PIL import Image

QUADS = [(255, 0, 0, 255), (0, 255, 0, 255), (0, 0, 255, 255), (255, 255, 255, 255)]
C1 = (200, 60, 20, 255)
C2 = (20, 170, 230, 255)


def make_quad(path, size):
    img = Image.new("RGBA", (size, size))
    px = img.load()
    half = size // 2
    for y in range(size):
        for x in range(size):
            px[x, y] = QUADS[(0 if y < half else 2) + (0 if x < half else 1)]
    img.save(path)


def make_checker(path, size):
    img = Image.new("RGBA", (size, size))
    px = img.load()
    blocks = 8
    for y in range(size):
        for x in range(size):
            px[x, y] = C1 if (((x // blocks) + (y // blocks)) & 1) == 0 else C2
    img.save(path)


def cube_obj():
    lines = [
        "v -1 -1 -1", "v 1 -1 -1", "v 1 1 -1", "v -1 1 -1",
        "v -1 -1 1", "v 1 -1 1", "v 1 1 1", "v -1 1 1",
        "vt 0 0", "vt 1 0", "vt 1 1", "vt 0 1",
        "vn 0 0 1", "vn 0 0 -1", "vn 0 1 0", "vn 0 -1 0", "vn 1 0 0", "vn -1 0 0",
    ]
    faces = [
        ((5, 6, 7, 8), 1), ((2, 1, 4, 3), 2), ((6, 2, 3, 7), 5),
        ((1, 5, 8, 4), 6), ((8, 7, 3, 4), 3), ((1, 2, 6, 5), 4),
    ]
    for (a, b, c, d), vn in faces:
        lines.append("f %d/1/%d %d/2/%d %d/3/%d" % (a, vn, b, vn, c, vn))
        lines.append("f %d/1/%d %d/3/%d %d/4/%d" % (a, vn, c, vn, d, vn))
    return "\n".join(lines) + "\n"


def run(cook, args):
    r = subprocess.run([sys.executable, os.path.abspath(cook)] + args, capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(r.stdout + r.stderr)
        raise SystemExit("psp-cook failed: %s" % " ".join(args))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stage", required=True)
    ap.add_argument("--cook", default="../../tools/psp-asset/psp-cook")
    a = ap.parse_args()
    root = a.stage
    os.makedirs(root, exist_ok=True)
    tmp = os.path.join(root, "p15s1_src")
    os.makedirs(tmp, exist_ok=True)

    quad = os.path.join(tmp, "quad32.png")
    make_quad(quad, 32)
    for fmt, name in (("8888", "pa_8888"), ("5650", "pa_5650"), ("5551", "pa_5551"),
                      ("4444", "pa_4444"), ("clut8", "pa_t8"), ("clut4", "pa_t4")):
        run(a.cook, ["texture", quad, os.path.join(root, name + ".pspa"), "--format", fmt])

    big = os.path.join(tmp, "big256.png")
    make_checker(big, 256)
    run(a.cook, ["texture", big, os.path.join(root, "pa_big_8888.pspa"), "--format", "8888"])

    for size in (64, 128, 256):
        raw = os.path.join(root, "p15s1_t%d.png" % size)
        make_checker(raw, size)
        run(a.cook, ["texture", raw, os.path.join(root, "p15s1_t%d.pspa" % size), "--format", "8888"])

    obj = os.path.join(root, "p15s1_cube.obj")
    with open(obj, "w") as f:
        f.write(cube_obj())
    run(a.cook, ["mesh", obj, os.path.join(root, "p15s1_cube.pspa")])

    def rd(name):
        return open(os.path.join(root, name), "rb").read()

    tex = rd("pa_8888.pspa")
    mesh = rd("p15s1_cube.pspa")
    with open(os.path.join(root, "bad_tex_magic.pspa"), "wb") as f:
        f.write(b"X" + tex[1:])
    with open(os.path.join(root, "bad_tex_trunc.pspa"), "wb") as f:
        f.write(tex[:40])
    with open(os.path.join(root, "bad_tex_kind.pspa"), "wb") as f:
        f.write(mesh)
    with open(os.path.join(root, "bad_mesh_magic.pspa"), "wb") as f:
        f.write(b"X" + mesh[1:])
    with open(os.path.join(root, "bad_mesh_trunc.pspa"), "wb") as f:
        f.write(mesh[:36])
    with open(os.path.join(root, "bad_mesh_kind.pspa"), "wb") as f:
        f.write(tex)

    for n in sorted(os.listdir(root)):
        if n.startswith("pa_") or n.startswith("p15s1_") or n.startswith("bad_"):
            print("staged %s %d B" % (n, os.path.getsize(os.path.join(root, n))))


if __name__ == "__main__":
    main()
