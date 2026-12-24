#!/usr/bin/env python3
"""Generate fixtures for cooked_tilemap_probe (Sprint 142)."""
import argparse, json, os, subprocess, sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))

COLS = 4
ROWS = 2
TILE = 16
MAP_W, MAP_H = 6, 4
COLORS = [
    (255, 0, 0, 255), (0, 255, 0, 255), (0, 0, 255, 255), (255, 255, 0, 255),
    (255, 0, 255, 255), (0, 255, 255, 255), (255, 128, 0, 255), (128, 0, 255, 255),
]


def tile_id(x, y, layer):
    if layer == 0:
        if x == 1 and y == 1:
            return 0
        return 1 + ((x * 2 + y * 3) % 8)
    if layer == 1:
        if x == 5 and y == 3:
            return 5
        if x == 0 and y == 3:
            return 8
        return 0
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stage", required=True)
    ap.add_argument("--cook", default="../../tools/psp-asset/psp-cook")
    a = ap.parse_args()
    root = os.path.join(a.stage, "p15s4")
    os.makedirs(root, exist_ok=True)
    ts = Image.new("RGBA", (COLS * TILE, ROWS * TILE))
    px = ts.load()
    for ty in range(ROWS):
        for tx in range(COLS):
            c = COLORS[ty * COLS + tx]
            for y in range(TILE):
                for x in range(TILE):
                    px[tx * TILE + x, ty * TILE + y] = c
    ts_path = os.path.join(root, "tileset.png")
    ts.save(ts_path)
    subprocess.check_call([sys.executable, os.path.abspath(a.cook), "texture", ts_path,
                           os.path.join(root, "tileset.pspa"), "--format", "8888"])
    layers = []
    for li in range(2):
        data = []
        for y in range(MAP_H):
            for x in range(MAP_W):
                data.append(tile_id(x, y, li))
        layers.append({"type": "tilelayer", "name": "L%d" % li, "width": MAP_W,
                       "height": MAP_H, "data": data})
    m = {
        "width": MAP_W, "height": MAP_H, "tilewidth": TILE, "tileheight": TILE,
        "orientation": "orthogonal", "infinite": False,
        "tilesets": [{"firstgid": 1, "columns": COLS, "name": "tiles"}],
        "layers": layers,
    }
    map_path = os.path.join(root, "map.tmj")
    with open(map_path, "w") as f:
        json.dump(m, f, separators=(",", ":"))
    subprocess.check_call([sys.executable, os.path.abspath(a.cook), "tilemap", map_path,
                           os.path.join(root, "map.tmj.pspa"), "--strict-budget"])
    good = open(os.path.join(root, "map.tmj.pspa"), "rb").read()
    with open(os.path.join(root, "bad_tilemap_magic.pspa"), "wb") as f:
        f.write(b"X" + good[1:])
    with open(os.path.join(root, "bad_tilemap_trunc.pspa"), "wb") as f:
        f.write(good[:40])
    with open(os.path.join(root, "expected.txt"), "w") as f:
        f.write("map=%dx%d tile=%d layers=2 cols=%d firstgid=1 name=tiles tiles=%d\n" %
                (MAP_W, MAP_H, TILE, COLS, 2 * MAP_W * MAP_H))
    print("staged tilemap fixtures under", root)


if __name__ == "__main__":
    main()
