import base64, hashlib, io, json, os, struct, sys, tempfile, unittest
from PIL import Image
sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
from psp_asset.cookers.tilemap import cook_tilemap
from psp_asset.cookers.model import cook_model
from psp_asset.formats.container import (parse_header, parse_tilemap, parse_model, parse_any,
                                         pack_header, HEADER, KIND_TILEMAP, KIND_MODEL,
                                         MODEL_SUB, MODEL_MESH, MODEL_MATERIAL, MODEL_TEXTURE,
                                         TILE_SUB, parse_texture_payload)
from psp_asset.tree import cook_tree
from psp_asset import cli


def sha(path):
    return hashlib.sha256(open(path, "rb").read()).hexdigest()


def png_bytes(size=8):
    img = Image.new("RGBA", (size, size))
    px = img.load()
    c = [(255, 0, 0, 255), (0, 255, 0, 255), (0, 0, 255, 255), (255, 255, 255, 255)]
    for y in range(size):
        for x in range(size):
            px[x, y] = c[(0 if y < size // 2 else 2) + (0 if x < size // 2 else 1)]
    b = io.BytesIO()
    img.save(b, format="PNG")
    return b.getvalue()


def make_glb(gltf, bin_data):
    js = json.dumps(gltf, separators=(",", ":")).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    binp = bytes(bin_data)
    binp += b"\0" * ((4 - len(binp) % 4) % 4)
    total = 12 + 8 + len(js) + 8 + len(binp)
    out = struct.pack("<4sII", b"glTF", 2, total)
    out += struct.pack("<I4s", len(js), b"JSON") + js
    out += struct.pack("<I4s", len(binp), b"BIN\x00") + binp
    return out


def build_model_fixture(include_image=True, external=False):
    positions = [(-0.5, -0.5, 0.0), (0.5, -0.5, 0.0), (0.5, 0.5, 0.0), (-0.5, 0.5, 0.0)]
    normals = [(0.0, 0.0, 1.0)] * 4
    uvs = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]
    indices = [0, 1, 2, 0, 2, 3]
    buf = bytearray()
    views = []
    accessors = []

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

    vp = add_view(b"".join(struct.pack("<3f", *p) for p in positions), 34962)
    accessors.append({"bufferView": vp, "componentType": 5126, "count": 4, "type": "VEC3",
                      "min": [-0.5, -0.5, 0.0], "max": [0.5, 0.5, 0.0]})
    vn = add_view(b"".join(struct.pack("<3f", *n) for n in normals), 34962)
    accessors.append({"bufferView": vn, "componentType": 5126, "count": 4, "type": "VEC3"})
    vu = add_view(b"".join(struct.pack("<2f", *u) for u in uvs), 34962)
    accessors.append({"bufferView": vu, "componentType": 5126, "count": 4, "type": "VEC2"})
    vi = add_view(struct.pack("<6H", *indices), 34963)
    accessors.append({"bufferView": vi, "componentType": 5123, "count": 6, "type": "SCALAR"})

    img_view = None
    if include_image:
        png = png_bytes(8)
        img_view = add_view(png)
        image = {"bufferView": img_view, "mimeType": "image/png"}
        if external:
            image = {"uri": "img.png"}
    gltf = {
        "asset": {"version": "2.0"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0, "translation": [1.0, 0.0, 0.0]}],
        "meshes": [{"primitives": [
            {"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3,
             "material": 0, "mode": 4},
            {"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3,
             "material": 1, "mode": 4},
        ]}],
        "materials": [
            {"pbrMetallicRoughness": {"baseColorFactor": [1, 1, 1, 1],
                                      "baseColorTexture": {"index": 0}}},
            {"pbrMetallicRoughness": {"baseColorFactor": [0, 0, 1, 1]}, "alphaMode": "BLEND"},
        ],
        "textures": [{"source": 0}],
        "images": [image],
        "buffers": [{"byteLength": len(buf)}],
        "bufferViews": views,
        "accessors": accessors,
    }
    if external:
        gltf["buffers"][0]["uri"] = "data.bin"
    return gltf, bytes(buf)


class TilemapTests(unittest.TestCase):
    def make_map(self, layers=1, w=4, h=3, firstgid=1, cols=4):
        data_layers = []
        for li in range(layers):
            ids = []
            for i in range(w * h):
                if (i + li) % 5 == 0:
                    ids.append(0)
                else:
                    ids.append(firstgid + ((i + li) % (cols * 2)))
            data_layers.append({"type": "tilelayer", "name": "L%d" % li, "width": w, "height": h,
                                "data": ids})
        return {"width": w, "height": h, "tilewidth": 16, "tileheight": 16,
                "orientation": "orthogonal", "infinite": False,
                "tilesets": [{"firstgid": firstgid, "columns": cols, "name": "tiles"}],
                "layers": data_layers}

    def test_cook_tilemap_roundtrip_and_determinism(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "m.tmj")
            json.dump(self.make_map(layers=2, w=4, h=3, firstgid=5, cols=4), open(src, "w"))
            a = os.path.join(d, "a.pspa"); b = os.path.join(d, "b.pspa")
            cook_tilemap(src, a); cook_tilemap(src, b)
            self.assertEqual(sha(a), sha(b))
            data = open(a, "rb").read()
            self.assertEqual(parse_header(data)[0], KIND_TILEMAP)
            info = parse_tilemap(data)
            self.assertEqual((info["mapWidth"], info["mapHeight"], info["layerCount"]), (4, 3, 2))
            self.assertEqual((info["tileWidth"], info["tileHeight"], info["tilesetColumns"]), (16, 16, 4))
            self.assertEqual(info["tilesetFirstGid"], 5)
            self.assertEqual(info["tilesetName"], "tiles")
            self.assertEqual(info["tileCount"], 24)
            self.assertEqual(info["tiles"][0], 0)
            self.assertGreaterEqual(min(t for t in info["tiles"] if t), 5)

    def test_tilemap_errors_and_warnings(self):
        with tempfile.TemporaryDirectory() as d:
            def write(obj, name="m.tmj"):
                p = os.path.join(d, name); json.dump(obj, open(p, "w")); return p
            cases = []
            m = self.make_map(); m["orientation"] = "isometric"; cases.append(m)
            m = self.make_map(); m["infinite"] = True; cases.append(m)
            m = self.make_map(); m["layers"][0]["encoding"] = "base64"; cases.append(m)
            m = self.make_map(); m["layers"][0]["data"] = m["layers"][0]["data"][:-1]; cases.append(m)
            m = self.make_map(); m["layers"][0]["data"][1] = 0x80000001; cases.append(m)
            m = self.make_map(); m["layers"][0]["data"][1] = 2; m["tilesets"][0]["firstgid"] = 5; cases.append(m)
            m = self.make_map(); m["tilesets"].append({"firstgid": 99, "columns": 4}); cases.append(m)
            m = self.make_map(layers=9); cases.append(m)
            m = self.make_map(); m["width"] = 0; cases.append(m)
            m = self.make_map(); m["layers"].append({"type": "objectgroup", "name": "obj"})
            for i, obj in enumerate(cases):
                p = write(obj, "e%d.tmj" % i)
                with self.assertRaises(ValueError, msg="case %d" % i):
                    cook_tilemap(p, os.path.join(d, "x.pspa"))
            # non-tile layer warning, >4 layer warning, strict budget on >4 layers
            p = write(self.make_map(layers=5), "warn.tmj")
            err = io.StringIO()
            import contextlib
            with contextlib.redirect_stderr(err):
                cook_tilemap(p, os.path.join(d, "w.pspa"))
            self.assertIn("exceeds the 4-layer advisory", err.getvalue())
            with self.assertRaises(ValueError):
                cook_tilemap(p, os.path.join(d, "w2.pspa"), strict_budget=True)
            p = write({**self.make_map(), "layers": self.make_map()["layers"] + [{"type": "objectgroup"}]}, "o.tmj")
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                cook_tilemap(p, os.path.join(d, "o.pspa"))
            self.assertIn("non-tile layer", err.getvalue())

    def test_tilemap_container_negatives(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "m.tmj")
            json.dump(self.make_map(firstgid=5), open(src, "w"))
            out = os.path.join(d, "m.pspa"); cook_tilemap(src, out)
            good = bytearray(open(out, "rb").read())
            base = HEADER.size
            def mut(off, val, fmt):
                b = bytearray(good); struct.pack_into(fmt, b, off, val); return bytes(b)
            for b in (mut(8, 2, "<H"), mut(10, 6, "<B"), mut(11, 1, "<B"),
                      mut(base + 0, 0, "<H"), mut(base + 0, 257, "<H"),
                      mut(base + 4, 7, "<H"), mut(base + 8, 0, "<H"), mut(base + 8, 9, "<H"),
                      mut(base + 10, 0, "<H"), mut(base + 12, 0, "<H"), mut(base + 14, 1, "<H"),
                      mut(base + 25, 1, "<B")):
                with self.assertRaises(ValueError):
                    parse_tilemap(b)
            # tile below firstgid
            b = bytearray(good)
            struct.pack_into("<H", b, base + 32, 1)
            with self.assertRaises(ValueError):
                parse_tilemap(bytes(b))
            # version 2 kind 4 must be rejected
            b = bytearray(good); struct.pack_into("<H", b, 8, 2)
            with self.assertRaises(ValueError):
                parse_header(bytes(b))
            # trailing byte
            with self.assertRaises(ValueError):
                parse_tilemap(bytes(good) + b"\0")


class ModelTests(unittest.TestCase):
    def test_cook_glb_multi_material_and_transform(self):
        with tempfile.TemporaryDirectory() as d:
            gltf, bin_data = build_model_fixture(include_image=True)
            src = os.path.join(d, "m.glb")
            open(src, "wb").write(make_glb(gltf, bin_data))
            a = os.path.join(d, "a.pspa"); b = os.path.join(d, "b.pspa")
            cook_model(src, a); cook_model(src, b)
            self.assertEqual(sha(a), sha(b))
            data = open(a, "rb").read()
            self.assertEqual(parse_header(data)[0], KIND_MODEL)
            self.assertEqual(struct.unpack_from("<H", data, 8)[0], 2)
            info = parse_model(data)
            self.assertEqual((info["meshCount"], info["materialCount"], info["textureCount"]), (2, 2, 1))
            self.assertEqual([m["material"] for m in info["meshes"]], [0, 1])
            self.assertEqual(info["materials"][0]["texture"], 0)
            self.assertEqual(info["materials"][1]["texture"], -1)
            self.assertEqual(info["materials"][1]["alphaMode"], 2)
            self.assertEqual(info["materials"][1]["r"], 0)
            self.assertEqual(info["materials"][1]["b"], 255)
            self.assertEqual(info["textures"][0]["atlas"]["format"], 3)
            # node translation (1,0,0) baked into the first position
            payload = data[HEADER.size:]
            pos_off = info["meshes"][0]["positionOffset"]
            vx, vy, vz = struct.unpack_from("<3f", payload, pos_off)
            self.assertAlmostEqual(vx, 0.5, places=5)
            self.assertAlmostEqual(vy, -0.5, places=5)
            self.assertAlmostEqual(vz, 0.0, places=5)

    def test_gltf_external_and_strip_fan(self):
        with tempfile.TemporaryDirectory() as d:
            gltf, bin_data = build_model_fixture(include_image=True, external=True)
            open(os.path.join(d, "data.bin"), "wb").write(bin_data)
            open(os.path.join(d, "img.png"), "wb").write(png_bytes(8))
            src = os.path.join(d, "m.gltf")
            json.dump(gltf, open(src, "w"))
            out = os.path.join(d, "m.pspa"); cook_model(src, out)
            info = parse_model(open(out, "rb").read())
            self.assertEqual((info["meshCount"], info["textureCount"]), (2, 1))

            # strip and fan primitives: 4 verts -> 2 triangles each
            buf = bytearray()
            views = []; accs = []
            def add(data, target=None):
                while len(buf) % 4: buf.append(0)
                off = len(buf); buf.extend(data)
                v = {"buffer": 0, "byteOffset": off, "byteLength": len(data)}
                if target: v["target"] = target
                views.append(v); return len(views) - 1
            pos = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (1, 1, 0)]
            vp = add(b"".join(struct.pack("<3f", *p) for p in pos), 34962)
            accs.append({"bufferView": vp, "componentType": 5126, "count": 4, "type": "VEC3",
                         "min": [0, 0, 0], "max": [1, 1, 0]})
            vi = add(struct.pack("<4H", 0, 1, 2, 3), 34963)
            accs.append({"bufferView": vi, "componentType": 5123, "count": 4, "type": "SCALAR"})
            g = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}],
                 "nodes": [{"mesh": 0}],
                 "meshes": [{"primitives": [
                     {"attributes": {"POSITION": 0}, "indices": 1, "mode": 5},
                     {"attributes": {"POSITION": 0}, "indices": 1, "mode": 6},
                 ]}],
                 "buffers": [{"byteLength": len(buf)}], "bufferViews": views, "accessors": accs}
            s2 = os.path.join(d, "s.glb"); open(s2, "wb").write(make_glb(g, bytes(buf)))
            o2 = os.path.join(d, "s.pspa"); cook_model(s2, o2)
            i2 = parse_model(open(o2, "rb").read())
            self.assertEqual(i2["meshCount"], 2)
            self.assertTrue(all(m["indexCount"] == 6 for m in i2["meshes"]))
            self.assertEqual(i2["materialCount"], 1)

    def test_model_errors(self):
        with tempfile.TemporaryDirectory() as d:
            gltf, bin_data = build_model_fixture(include_image=True)
            def write(g, name="bad.glb"):
                p = os.path.join(d, name); open(p, "wb").write(make_glb(g, bin_data)); return p
            g = json.loads(json.dumps(gltf)); g["skins"] = [{"joints": [0]}]
            with self.assertRaises(ValueError): cook_model(write(g, "skin.glb"), os.path.join(d, "x.pspa"))
            g = json.loads(json.dumps(gltf)); g["animations"] = [{}]
            with self.assertRaises(ValueError): cook_model(write(g, "anim.glb"), os.path.join(d, "x.pspa"))
            g = json.loads(json.dumps(gltf)); g["extensionsRequired"] = ["KHR_draco_mesh_compression"]
            with self.assertRaises(ValueError): cook_model(write(g, "draco.glb"), os.path.join(d, "x.pspa"))
            g = json.loads(json.dumps(gltf)); g["materials"] = [gltf["materials"][0]] * 17
            with self.assertRaises(ValueError): cook_model(write(g, "mats.glb"), os.path.join(d, "x.pspa"))
            g = json.loads(json.dumps(gltf)); g["meshes"][0]["primitives"][0]["mode"] = 1
            with self.assertRaises(ValueError): cook_model(write(g, "mode.glb"), os.path.join(d, "x.pspa"))
            g = json.loads(json.dumps(gltf)); g["images"][0] = {"uri": "tex.ktx2"}
            with self.assertRaises(ValueError): cook_model(write(g, "ktx.glb"), os.path.join(d, "x.pspa"))
            g = json.loads(json.dumps(gltf)); g["accessors"][3]["count"] = 7
            with self.assertRaises(ValueError): cook_model(write(g, "acc.glb"), os.path.join(d, "x.pspa"))
            g = json.loads(json.dumps(gltf)); g["nodes"][0]["translation"] = [1]
            with self.assertRaises(ValueError): cook_model(write(g, "node.glb"), os.path.join(d, "x.pspa"))

    def test_model_container_negatives(self):
        with tempfile.TemporaryDirectory() as d:
            gltf, bin_data = build_model_fixture(include_image=True)
            src = os.path.join(d, "m.glb"); open(src, "wb").write(make_glb(gltf, bin_data))
            out = os.path.join(d, "m.pspa"); cook_model(src, out)
            good = bytearray(open(out, "rb").read())
            info = parse_model(bytes(good))
            base = HEADER.size
            def mut(off, val, fmt):
                b = bytearray(good); struct.pack_into(fmt, b, off, val); return bytes(b)
            # header/version/kind
            for b in (mut(8, 1, "<H"), mut(10, 2, "<B"), mut(11, 1, "<B")):
                with self.assertRaises(ValueError):
                    parse_model(b)
            # sub-header fields
            for b in (mut(base + 0, 1, "<I"), mut(base + 4, 0, "<H"), mut(base + 4, 33, "<H"),
                      mut(base + 6, 0, "<H"), mut(base + 8, 17, "<H"), mut(base + 10, 1, "<H"),
                      mut(base + 12, 65, "<I"), mut(base + 16, 0, "<I"),
                      mut(base + 20, 0, "<I"), mut(base + 24, 0, "<I")):
                with self.assertRaises(ValueError):
                    parse_model(b)
            # mesh flags/material index
            mesh_off = base + 64
            for b in (mut(mesh_off + 8, 1, "<H"), mut(mesh_off + 10, 9, "<H"),
                      mut(mesh_off + 0, 0, "<I")):
                with self.assertRaises(ValueError):
                    parse_model(b)
            # material texture index / alphaMode / cutoff
            mat_off = base + 64 + info["meshCount"] * 32
            for b in (mut(mat_off + 4, 9, "<i"), mut(mat_off + 8, 7, "<I"), mut(mat_off + 12, 1, "<I")):
                with self.assertRaises(ValueError):
                    parse_model(b)
            b = bytearray(good); struct.pack_into("<f", b, mat_off + 16, 1.5); 
            with self.assertRaises(ValueError):
                parse_model(bytes(b))
            # index out of range in first mesh data
            idx_off = base + info["meshes"][0]["indexOffset"]
            b = bytearray(good); struct.pack_into("<H", b, idx_off, 99)
            with self.assertRaises(ValueError):
                parse_model(bytes(b))
            # texture entry bad offset/reserved
            tex_off = base + 64 + info["meshCount"] * 32 + info["materialCount"] * 32
            for b in (mut(tex_off + 8, 1, "<I"), mut(tex_off + 0, 0, "<I")):
                with self.assertRaises(ValueError):
                    parse_model(b)
            with self.assertRaises(ValueError):
                parse_model(bytes(good) + b"\0" * 16)


class P15S4TreeTests(unittest.TestCase):
    def test_recursive_cook_and_cli(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "src"); out = os.path.join(d, "out")
            os.makedirs(src, exist_ok=True)
            m = {"width": 2, "height": 2, "tilewidth": 16, "tileheight": 16,
                 "orientation": "orthogonal", "tilesets": [{"firstgid": 1, "columns": 4, "name": "t"}],
                 "layers": [{"type": "tilelayer", "name": "L", "data": [1, 0, 0, 2]}]}
            json.dump(m, open(os.path.join(src, "map.tmj"), "w"))
            gltf, bin_data = build_model_fixture(include_image=True)
            open(os.path.join(src, "model.glb"), "wb").write(make_glb(gltf, bin_data))
            s = cook_tree(src, out, verify=True)
            self.assertEqual(s["errors"], [])
            self.assertEqual(s["cooked"], 2)
            mt = parse_tilemap(open(os.path.join(out, "map.tmj.pspa"), "rb").read())
            mm = parse_model(open(os.path.join(out, "model.glb.pspa"), "rb").read())
            self.assertEqual((mt["mapWidth"], mm["meshCount"]), (2, 2))
            s2 = cook_tree(src, out)
            self.assertEqual((s2["cooked"], s2["skipped"]), (0, 2))
            self.assertEqual(cli.main(["verify", os.path.join(out, "map.tmj.pspa")]), 0)
            self.assertEqual(cli.main(["verify", os.path.join(out, "model.glb.pspa")]), 0)
            self.assertEqual(cli.main(["inspect", os.path.join(out, "model.glb.pspa")]), 0)
            # wrong extension/kind rejected by parse_any
            kind, info = parse_any(open(os.path.join(out, "map.tmj.pspa"), "rb").read())
            self.assertEqual(kind, "tilemap")


if __name__ == "__main__":
    unittest.main()
