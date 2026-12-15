#!/usr/bin/env python3
"""Generate the 3D showcase's 64x64 checker and cook it for the CLUT8 arm (P10-S54 T6).

The pixels match GenImageChecked(64, 64, 8, 8, (236,242,255,255), (176,192,226,255))
in float-free byte order. Usage: gen_checker.py <outdir>
Writes showcase_checker.png and, when psp-texcook.py is reachable, showcase_checker.psptck.
"""
import os
import subprocess
import sys

from PIL import Image


def main():
    if len(sys.argv) < 2:
        sys.exit("usage: gen_checker.py <outdir>")
    outdir = sys.argv[1]
    os.makedirs(outdir, exist_ok=True)
    col1 = (236, 242, 255, 255)
    col2 = (176, 192, 226, 255)
    img = Image.new("RGBA", (64, 64))
    px = img.load()
    for y in range(64):
        for x in range(64):
            px[x, y] = col1 if ((x // 8 + y // 8) % 2) == 0 else col2
    png = os.path.join(outdir, "showcase_checker.png")
    pck = os.path.join(outdir, "showcase_checker.psptck")
    img.save(png)
    repo = os.path.abspath(os.path.join(os.path.dirname(__file__), "../../../.."))
    cook = os.path.join(repo, "tools/psp-texcook.py")
    if os.path.exists(cook):
        subprocess.check_call([sys.executable, cook, png, pck, "--levels", "1", "--verify"])
    print("checker", png, pck)


if __name__ == "__main__":
    main()
