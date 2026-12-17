#!/usr/bin/env python3
"""Stage the yaw-pitch-roll assets for PSP: copy plane.obj and resize the 1024x1024
plane_diffuse.png to 256x256 so the texture fits PSP VRAM (the GE limit is 512 and
the 1024 image is 4 MiB in 8888). Usage: gen_assets.py <host0-resources-dir>"""
import os
import shutil
import sys

from PIL import Image

ROOT = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.abspath(os.path.join(ROOT, "../../../../examples/models/resources/models/obj"))
OUT = os.path.join(sys.argv[1] if len(sys.argv) > 1 else ROOT, "models", "obj")

os.makedirs(OUT, exist_ok=True)
shutil.copy2(os.path.join(SRC, "plane.obj"), os.path.join(OUT, "plane.obj"))
Image.open(os.path.join(SRC, "plane_diffuse.png")).convert("RGB").resize((256, 256), Image.LANCZOS).save(
    os.path.join(OUT, "plane_diffuse.png"))
print("staged", OUT)
