#!/usr/bin/env python3
"""Generate the 2D showcase's glow/ring assets for the offline CLUT8 arm.

The formulas mirror genGlow()/genRing() in main.c in float32. Glow is padded to a
128x128 power-of-two canvas (the 96x96 region is sampled by src rect in the demo).
Usage: gen_assets.py <outdir>
"""
import os
import sys

import numpy as np
from PIL import Image


def f32(v):
    return np.float32(v)


def glow_png():
    n = 96
    img = np.zeros((128, 128, 4), dtype=np.uint8)
    y, x = np.mgrid[0:n, 0:n]
    x = x.astype(np.float32)
    y = y.astype(np.float32)
    dx = ((x + f32(0.5)) / f32(n)) * f32(2.0) - f32(1.0)
    dy = ((y + f32(0.5)) / f32(n)) * f32(2.0) - f32(1.0)
    d = np.sqrt(dx * dx + dy * dy)
    a = np.where(d >= f32(1.0), f32(0.0), (f32(1.0) - d) * (f32(1.0) - d))
    alpha = (a * f32(255.0)).astype(np.uint8)
    region = img[0:n, 0:n]
    region[..., 0] = 255
    region[..., 1] = 255
    region[..., 2] = 255
    region[..., 3] = alpha
    return Image.fromarray(img, "RGBA")


def ring_png():
    n = 128
    y, x = np.mgrid[0:n, 0:n]
    x = x.astype(np.float32)
    y = y.astype(np.float32)
    dx = ((x + f32(0.5)) / f32(n)) * f32(2.0) - f32(1.0)
    dy = ((y + f32(0.5)) / f32(n)) * f32(2.0) - f32(1.0)
    d = np.sqrt(dx * dx + dy * dy)
    a = f32(1.0) - np.abs(d - f32(0.82)) * f32(9.0)
    a = np.where(a < f32(0.0), f32(0.0), a)
    alpha = (a * f32(255.0)).astype(np.uint8)
    img = np.zeros((n, n, 4), dtype=np.uint8)
    img[..., 0] = 255
    img[..., 1] = 255
    img[..., 2] = 255
    img[..., 3] = alpha
    return Image.fromarray(img, "RGBA")


def main():
    if len(sys.argv) < 2:
        sys.exit("usage: gen_assets.py <outdir>")
    outdir = sys.argv[1]
    os.makedirs(outdir, exist_ok=True)
    glow = glow_png()
    ring = ring_png()
    glow.save(os.path.join(outdir, "glow128.png"))
    ring.save(os.path.join(outdir, "ring128.png"))
    print("glow128.png unique RGBA", len(set(glow.getdata())),
          "ring128.png unique RGBA", len(set(ring.getdata())))


if __name__ == "__main__":
    main()
