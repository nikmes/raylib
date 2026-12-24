#!/usr/bin/env python3
"""Generate fixtures for cooked_model_probe (Sprint 142)."""
import argparse, io, json, os, shutil, struct, subprocess, sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))


def checker_png():
    img = Image.new("RGBA", (8, 8))
    px = img.load()
    c1 = (255, 36, 36, 255)
    c2 = (36, 180, 255, 255)
    for y in range(8):
        for x in range(8):
            px[x, y] = c1 if ((x // 2 + y // 2) & 1) == 0 else c2
    b = io.BytesIO()
    img.save(b, format="PNG")
    return b.getvalue()


def build_glb():
    buf = bytearray()
    views = []
    accs = []

    def add_view(data, target=None):
        while len(buf) % 4:
            buf.append(0)
        off = len(buf)
        buf.extend(data)
        v = {"buffer": 0, "byteOffset": off, "byteLength": len(data)}
        if target:
            v["target"] = target
        views.append(v)
        return len(views) - 1

    def quad(x0, x1):
        pos = [(x0, -0.5, 0.0), (x1, -0.5, 0.0), (x1, 0.5, 0.0), (x0, 0.5, 0.0)]
        nor = [(0.0, 0.0, 1.0)] * 4
        uv = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]
        idx = [0, 1, 2, 0, 2, 3]
        pv = add_view(b"".join(struct.pack("<3f", *p) for p in pos), 34962)
        accs.append({"bufferView": pv, "componentType": 5126, "count": 4, "type": "VEC3",
                     "min": [x0, -0.5, 0.0], "max": [x1, 0.5, 0.0]})
        nv = add_view(b"".join(struct.pack("<3f", *n) for n in nor), 34962)
        accs.append({"bufferView": nv, "componentType": 5126, "count": 4, "type": "VEC3"})
        uv_idx = add_view(b"".join(struct.pack("<2f", *u) for u in uv), 34962)
        accs.append({"bufferView": uv_idx, "componentType": 5126, "count": 4, "type": "VEC2"})
        iv = add_view(struct.pack("<6H", *idx), 34963)
        accs.append({"bufferView": iv, "componentType": 5123, "count": 6, "type": "SCALAR"})
        return len(accs) - 4

    p0 = quad(-1.5, -0.5)
    p1 = quad(0.5, 1.5)
    img_view = add_view(checker_png())
    gltf = {
        "asset": {"version": "2.0"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0, "translation": [0.0, 0.25, 0.0]}],
        "meshes": [{"primitives": [
            {"attributes": {"POSITION": p0, "NORMAL": p0 + 1, "TEXCOORD_0": p0 + 2},
             "indices": p0 + 3, "material": 0, "mode": 4},
            {"attributes": {"POSITION": p1, "NORMAL": p1 + 1, "TEXCOORD_0": p1 + 2},
             "indices": p1 + 3, "material": 1, "mode": 4},
        ]}],
        "materials": [
            {"pbrMetallicRoughness": {"baseColorFactor": [1.0, 1.0, 1.0, 1.0],
                                      "baseColorTexture": {"index": 0}}},
            {"pbrMetallicRoughness": {"baseColorFactor": [0.8, 0.2, 0.2, 1.0]}},
        ],
        "textures": [{"source": 0}],
        "images": [{"bufferView": img_view, "mimeType": "image/png"}],
        "buffers": [{"byteLength": len(buf)}],
        "bufferViews": views,
        "accessors": accs,
    }
    js = json.dumps(gltf, separators=(",", ":")).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    binp = bytes(buf) + b"\0" * ((4 - len(buf) % 4) % 4)
    total = 12 + 8 + len(js) + 8 + len(binp)
    out = struct.pack("<4sII", b"glTF", 2, total)
    out += struct.pack("<I4s", len(js), b"JSON") + js
    out += struct.pack("<I4s", len(binp), b"BIN\x00") + binp
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stage", required=True)
    ap.add_argument("--cook", default="../../tools/psp-asset/psp-cook")
    a = ap.parse_args()
    root = os.path.join(a.stage, "p15s4", "model")
    if os.path.isdir(root):
        shutil.rmtree(root)
    src = os.path.join(root, "src")
    cooked = os.path.join(root, "cooked")
    invalid = os.path.join(root, "invalid")
    for d in (src, cooked, invalid):
        os.makedirs(d, exist_ok=True)
    glb = build_glb()
    src_path = os.path.join(src, "model.glb")
    open(src_path, "wb").write(glb)
    cooked_path = os.path.join(cooked, "model.glb.pspa")
    subprocess.check_call([sys.executable, os.path.abspath(a.cook), "model", src_path,
                           cooked_path, "--texture-format", "8888"])
    open(os.path.join(invalid, "model.glb"), "wb").write(glb)
    good = open(cooked_path, "rb").read()
    open(os.path.join(invalid, "model.glb.pspa"), "wb").write(good[:64])
    with open(os.path.join(root, "expected.txt"), "w") as f:
        f.write("meshCount=2 materialCount=2 textureCount=1 texture=8x8 8888\n")
    print("staged model fixtures: src %d B, cooked %d B" % (len(glb), len(good)))


if __name__ == "__main__":
    main()
