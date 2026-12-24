import contextlib, hashlib, io, os, subprocess, sys, tempfile, unittest
sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
from PIL import Image
from psp_asset.cookers.texture import cook_texture, swizzle_offset
from psp_asset.cookers.mesh import cook_mesh
from psp_asset.formats.container import parse_texture, parse_mesh, parse_header, HEADER, MAGIC

QUAD = [(255, 0, 0, 255), (0, 255, 0, 255), (0, 0, 255, 255), (255, 255, 255, 255)]


def quad_png(path, size=32):
    img = Image.new("RGBA", (size, size))
    px = img.load()
    half = size // 2
    for y in range(size):
        for x in range(size):
            px[x, y] = QUAD[(0 if y < half else 2) + (0 if x < half else 1)]
    img.save(path)


def swizzle_off_ref(offset, log2_w):
    fixed = offset & ((~7 << log2_w) | 0xF)
    w_mask = (1 << log2_w) - 1
    bx = offset & w_mask & ~0xF
    my = offset & (7 << log2_w)
    return fixed | (bx << 3) | (my >> (log2_w - 4))


def sha(path):
    return hashlib.sha256(open(path, "rb").read()).hexdigest()


def get_level(data, info, levels_off=64):
    off = 32 + levels_off + info["paletteBytes"]
    return data[off:off + info["levelBytes"][0]]


class CookerTests(unittest.TestCase):
    def test_six_formats_and_driver_swizzle(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "q.png")
            quad_png(src)
            expect = {
                "5650": (0, 2), "5551": (1, 2), "4444": (2, 2),
                "8888": (3, 4), "clut8": (5, 1), "clut4": (4, 1),
            }
            for name, (fmt, bpp) in expect.items():
                out = os.path.join(d, name + ".pspa")
                cook_texture(src, out, name)
                data = open(out, "rb").read()
                info = parse_texture(data)
                self.assertEqual((info["width"], info["height"], info["format"]), (32, 32, fmt), name)
                lvl = get_level(data, info)
                # driver swizzle: texel (3,5) must land at swizzle_offset(3,5,32,fmt)
                x, y = 3, 5
                if bpp == 4:
                    src_off, dst_off = (y * 32 + x) * 4, swizzle_offset(x, y, 32, fmt)[0]
                    self.assertEqual(lvl[dst_off:dst_off + 4], bytes(QUAD[0]), name)
                elif bpp == 2:
                    dst_off = swizzle_offset(x, y, 32, fmt)[0]
                    if name == "5650":
                        want = bytes((0x1F, 0x00))
                    elif name == "5551":
                        want = bytes((0x1F, 0x80))
                    else:
                        want = bytes((0x0F, 0xF0))
                    self.assertEqual(lvl[dst_off:dst_off + 2], want, name)
                else:
                    # CLUT: check palette colour (0) and decoded index at (3,5)
                    pal = data[32 + 64:32 + 64 + info["paletteBytes"]]
                    self.assertEqual(tuple(pal[0:4]), QUAD[0], name)
                    if fmt == 5:
                        off = swizzle_off_ref(y * 32 + x, 5)
                        self.assertEqual(lvl[off], 0, name)
                    else:
                        block = (y // 8) * (32 // 32) + x // 32
                        off = block * 128 + (y % 8) * 16 + ((x % 32) // 2)
                        nib = x & 1
                        self.assertEqual((lvl[off] >> (4 * nib)) & 15, 0, name)

    def test_t8_swizzle_matches_driver_reference(self):
        for w in (16, 32, 64):
            for y in (0, 1, 7, 8, 15):
                for x in (0, 1, 15):
                    off, _ = swizzle_offset(x, y, w, 5)
                    self.assertEqual(off, swizzle_off_ref(y * w + x, w.bit_length() - 1))

    def test_pot_pad_resize_and_downsample_warning(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "odd.png")
            Image.new("RGBA", (36, 20), (255, 0, 0, 255)).save(src)
            o1 = os.path.join(d, "pad.pspa")
            cook_texture(src, o1, "8888", pot="pad")
            self.assertEqual((parse_texture(open(o1, "rb").read())["width"],
                              parse_texture(open(o1, "rb").read())["height"]), (64, 32))
            o2 = os.path.join(d, "resize.pspa")
            cook_texture(src, o2, "8888", pot="resize")
            self.assertEqual(parse_texture(open(o2, "rb").read())["width"], 64)

            big = os.path.join(d, "big.png")
            Image.new("RGBA", (600, 600), (0, 255, 0, 255)).save(big)
            o3 = os.path.join(d, "big.pspa")
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                cook_texture(big, o3, "8888")
            self.assertEqual(parse_texture(open(o3, "rb").read())["width"], 512)
            self.assertIn("exceeds 512", err.getvalue())

    def test_clut_mips_determinism_and_legacy(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "q.png")
            quad_png(src, 16)
            a = os.path.join(d, "a.pspa")
            b = os.path.join(d, "b.pspa")
            cook_texture(src, a, "clut8", levels=3)
            cook_texture(src, b, "clut8", levels=3)
            self.assertEqual(sha(a), sha(b))
            info = parse_texture(open(a, "rb").read())
            self.assertEqual(info["levels"], 3)
            self.assertTrue(all(n % 16 == 0 for n in info["levelBytes"]))

            leg = os.path.join(d, "leg.psptck")
            cook_texture(src, leg, "clut8", levels=1, legacy=True)
            ref = os.path.join(d, "ref.psptck")
            subprocess.check_call([sys.executable, "tools/psp-texcook.py", src, ref])
            self.assertEqual(sha(leg), sha(ref))
            self.assertEqual(open(leg, "rb").read()[:8], b"PSPTCK1\x00")

            with self.assertRaises(ValueError):
                cook_texture(src, os.path.join(d, "x.psptck"), "8888", legacy=True)
            t4 = os.path.join(d, "leg4.psptck")
            cook_texture(src, t4, "clut4", levels=1, legacy=True)
            raw = open(t4, "rb").read()
            self.assertEqual(raw[:8], b"PSPTCK1\x00")
            self.assertEqual(raw[8], 4)

    def test_mesh_features_negative_refs_ngons_and_limits(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "m.obj")
            open(src, "w").write(
                "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nv 2 0 0\n"
                "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
                "f 1/1 2/2 3/3 4/4\n"
                "f -5 -1 -2\n")
            out = os.path.join(d, "m.pspa")
            cook_mesh(src, out)
            info = parse_mesh(open(out, "rb").read())
            self.assertEqual(info["vertexCount"], 6)
            self.assertEqual(info["triangleCount"], 3)

            huge = os.path.join(d, "huge.obj")
            with open(huge, "w") as f:
                for i in range(65536):
                    f.write("v %d 0 0\n" % i)
                for i in range(1, 65535):
                    f.write("f %d %d %d\n" % (i, i + 1, i + 2))
            with self.assertRaises(ValueError):
                cook_mesh(huge, os.path.join(d, "huge.pspa"))

            many = os.path.join(d, "many.obj")
            with open(many, "w") as f:
                for y in range(60):
                    for x in range(60):
                        f.write("v %d 0 %d\nv %d 0 %d\nv %d 0 %d\nv %d 0 %d\n" %
                                (x, y, x + 1, y, x + 1, y + 1, x, y + 1))
                for y in range(60):
                    for x in range(60):
                        b = (y * 60 + x) * 4 + 1
                        f.write("f %d %d %d %d\n" % (b, b + 1, b + 2, b + 3))
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                cook_mesh(many, os.path.join(d, "many.pspa"))
            self.assertIn("exceeds advisory 3000", err.getvalue())
            with self.assertRaises(ValueError):
                cook_mesh(many, os.path.join(d, "many2.pspa"), strict_budget=True)


class ContainerNegativeTests(unittest.TestCase):
    def _valid(self, d):
        src = os.path.join(d, "q.png"); quad_png(src, 16)
        t = os.path.join(d, "t.pspa"); cook_texture(src, t, "8888")
        o = os.path.join(d, "c.obj"); open(o, "w").write("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n")
        m = os.path.join(d, "m.pspa"); cook_mesh(o, m)
        return bytearray(open(t, "rb").read()), bytearray(open(m, "rb").read())

    def test_header_rejections(self):
        with tempfile.TemporaryDirectory() as d:
            t, m = self._valid(d)
            cases = []
            for idx, val in ((0, 0x00), (8, 2), (10, 9), (11, 1), (12, 15), (16, 1)):
                b = bytearray(t); b[idx] = val; cases.append(b)
            b = bytearray(t); b += b"\0"; cases.append(b)
            for b in cases:
                with self.assertRaises(ValueError):
                    parse_header(bytes(b))

    def test_texture_rejections(self):
        with tempfile.TemporaryDirectory() as d:
            t, m = self._valid(d)
            with self.assertRaises(ValueError):
                parse_texture(bytes(m))
            # width not power of two (payload offset 32)
            b = bytearray(t); b[32] = 24; b[33] = 0
            with self.assertRaises(ValueError):
                parse_texture(bytes(b))
            # format out of range
            b = bytearray(t); b[32 + 6] = 9
            with self.assertRaises(ValueError):
                parse_texture(bytes(b))
            # fixed format with levels != 1
            b = bytearray(t); b[32 + 7] = 2
            with self.assertRaises(ValueError):
                parse_texture(bytes(b))
            # tbw != width
            b = bytearray(t); b[32 + 4] = 8
            with self.assertRaises(ValueError):
                parse_texture(bytes(b))

    def test_mesh_rejections(self):
        with tempfile.TemporaryDirectory() as d:
            t, m = self._valid(d)
            with self.assertRaises(ValueError):
                parse_mesh(bytes(t))
            # indexCount not multiple of 3
            b = bytearray(m); b[32 + 4] = 4
            with self.assertRaises(ValueError):
                parse_mesh(bytes(b))
            # flags missing attributes
            b = bytearray(m); b[32 + 8] = 1
            with self.assertRaises(ValueError):
                parse_mesh(bytes(b))
            # triangleCount != indexCount/3
            b = bytearray(m); b[32 + 12] = 5
            with self.assertRaises(ValueError):
                parse_mesh(bytes(b))
            # vertexCount zero
            b = bytearray(m); b[32:36] = b"\0\0\0\0"
            with self.assertRaises(ValueError):
                parse_mesh(bytes(b))


if __name__ == "__main__":
    unittest.main()
