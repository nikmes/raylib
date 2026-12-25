#!/usr/bin/env python3
"""Stage the P13-S15 models corpus assets under a host0 resources directory.

Usage: gen_assets.py [hostfs-resources-dir]

Copies the upstream examples/models/resources files used by the ported samples
(relative paths preserved) and prepares the four downscaled textures / repacked
GLBs that would not fit PSP VRAM:

  models/obj/character_diffuse.png  1024x1024 -> 256x256 (decals)
  models/obj/castle_diffuse.png     1024x1024 -> 256x256 (loading)
  models/obj/plane_diffuse.png      1024x1024 -> 256x256 (yaw_pitch_roll)
  models/obj/turret_diffuse.png     1024x1024 -> 256x256 (mesh_picking)
  models/iqm/guytex.png             1024x1024 -> 256x256 (loading_iqm)
  models/gltf/greenman.glb          body image 512x512 -> 256x256 (animation_gpu_skinning, bone_socket)
  models/gltf/greenman_hat.glb      image 256x256 -> 128x128 (bone_socket)
  models/gltf/greenman_shield.glb   image 256x256 -> 128x128 (bone_socket)
  models/gltf/greenman_sword.glb    image 256x256 -> 128x128 (bone_socket)

All other files are byte copies from examples/models/resources. The generator is
deterministic; re-running it overwrites the staged files.
"""
import io
import json
import os
import shutil
import struct
import sys

from PIL import Image

ROOT = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.abspath(os.path.join(ROOT, "../../../examples/models/resources"))
OUT = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "resources"))


def stage(rel):
    src = os.path.join(SRC, rel)
    dst = os.path.join(OUT, rel)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copy2(src, dst)


def resize_png(rel, size):
    src = os.path.join(SRC, rel)
    dst = os.path.join(OUT, rel)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    im = Image.open(src).convert("RGB").resize((size, size), Image.LANCZOS)
    im.save(dst)
    print(f"resized {rel} -> {size}x{size}")


def resize_glb_image(rel, size):
    src = os.path.join(SRC, rel)
    dst = os.path.join(OUT, rel)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    data = open(src, "rb").read()
    magic, version, total = struct.unpack("<III", data[:12])
    assert magic == 0x46546C67 and version == 2, rel
    off = 12
    chunks = []
    while off < total:
        clen, ctype = struct.unpack("<II", data[off:off + 8])
        chunks.append((ctype, data[off + 8:off + 8 + clen]))
        off += 8 + clen
    json_chunk = next(c for t, c in chunks if t == 0x4E4F534A)
    bin_chunk = next(c for t, c in chunks if t == 0x004E4942)
    doc = json.loads(json_chunk)
    assert len(doc.get("images", [])) == 1, rel
    img = doc["images"][0]
    bv_index = img["bufferView"]
    old_bvs = doc["bufferViews"]
    # Resize the embedded PNG.
    old_bv = old_bvs[bv_index]
    raw = bin_chunk[old_bv.get("byteOffset", 0):old_bv.get("byteOffset", 0) + old_bv["byteLength"]]
    im = Image.open(io.BytesIO(raw)).convert("RGB").resize((size, size), Image.LANCZOS)
    buf = io.BytesIO()
    im.save(buf, format="PNG")
    new_png = buf.getvalue()
    # Rebuild the BIN chunk view by view (4-byte aligned) and update offsets.
    new_bin = bytearray()
    for i, bv in enumerate(old_bvs):
        if i == bv_index:
            data_i = new_png
        else:
            data_i = bin_chunk[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]]
        while len(new_bin) % 4:
            new_bin.append(0)
        bv["byteOffset"] = len(new_bin)
        bv["byteLength"] = len(data_i)
        new_bin += data_i
    while len(new_bin) % 4:
        new_bin.append(0)
    doc["buffers"][0]["byteLength"] = len(new_bin)
    new_json = json.dumps(doc, separators=(",", ":")).encode("utf-8")
    while len(new_json) % 4:
        new_json += b" "
    out = bytearray()
    total_len = 12 + 8 + len(new_json) + 8 + len(new_bin)
    out += struct.pack("<III", magic, version, total_len)
    out += struct.pack("<II", len(new_json), 0x4E4F534A) + new_json
    out += struct.pack("<II", len(new_bin), 0x004E4942) + bytes(new_bin)
    open(dst, "wb").write(out)
    print(f"repacked {rel} image -> {size}x{size} ({len(data)} -> {len(out)} B)")


def main():
    os.makedirs(OUT, exist_ok=True)
    for rel in [
        "cubicmap.png", "cubicmap_atlas.png", "heightmap.png", "billboard.png",
        "skillbot.png", "raylib_logo.png",
        "models/gltf/robot.glb", "models/iqm/guy.iqm", "models/iqm/guyanim.iqm",
        "models/obj/castle.obj", "models/obj/character.obj", "models/obj/turret.obj",
        "models/obj/plane.obj",
    ]:
        stage(rel)
    for rel in [
        "models/obj/character_diffuse.png", "models/obj/castle_diffuse.png",
        "models/obj/plane_diffuse.png", "models/obj/turret_diffuse.png",
        "models/iqm/guytex.png",
    ]:
        resize_png(rel, 256)
    resize_glb_image("models/gltf/greenman.glb", 256)
    for rel in ["models/gltf/greenman_hat.glb", "models/gltf/greenman_shield.glb", "models/gltf/greenman_sword.glb"]:
        resize_glb_image(rel, 128)
    print("staged", OUT)


if __name__ == "__main__":
    main()
