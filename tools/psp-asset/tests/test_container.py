import os, sys, tempfile, unittest
sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
from psp_asset.cookers.texture import cook_texture
from psp_asset.cookers.mesh import cook_mesh
from psp_asset.formats.container import parse_texture, parse_mesh
from PIL import Image

class T(unittest.TestCase):
    def test_texture_formats(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "a.png")
            Image.new("RGBA", (16, 16), (255, 0, 0, 255)).save(p)
            for fmt in ("5650", "5551", "4444", "8888", "clut8", "clut4"):
                o = os.path.join(d, fmt + ".pspa")
                cook_texture(p, o, fmt)
                info = parse_texture(open(o, "rb").read())
                self.assertEqual(info["width"], 16)
                self.assertEqual(info["format"], {"5650":0,"5551":1,"4444":2,"8888":3,"clut8":5,"clut4":4}[fmt])
    def test_mesh(self):
        with tempfile.TemporaryDirectory() as d:
            o = os.path.join(d, "c.obj")
            open(o, "w").write("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n")
            p = os.path.join(d, "c.pspa")
            cook_mesh(o, p)
            info = parse_mesh(open(p, "rb").read())
            self.assertEqual(info["vertexCount"], 3)
            self.assertEqual(info["triangleCount"], 1)
if __name__ == "__main__": unittest.main()
