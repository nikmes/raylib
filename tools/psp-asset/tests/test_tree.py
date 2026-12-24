import hashlib, json, os, sys, tempfile, unittest
sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
from PIL import Image
from psp_asset.cookers.texture import cook_texture
from psp_asset.cookers.mesh import cook_mesh
import psp_asset.tree as tree
from psp_asset.tree import cook_tree


def sha(path):
    return hashlib.sha256(open(path, "rb").read()).hexdigest()


def make_png(path, size=(16, 16), colour=(255, 0, 0, 255)):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    Image.new("RGBA", size, colour).save(path)


def make_obj(path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "w").write("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n")


class TreeTests(unittest.TestCase):
    def test_mirror_paths_and_collision(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "src"); out = os.path.join(d, "out")
            make_png(os.path.join(src, "a", "b", "tree.png"))
            make_obj(os.path.join(src, "a", "b", "tree.obj"))
            s = cook_tree(src, out)
            self.assertEqual(s["errors"], [])
            self.assertEqual(s["cooked"], 2)
            self.assertTrue(os.path.isfile(os.path.join(out, "a", "b", "tree.png.pspa")))
            self.assertTrue(os.path.isfile(os.path.join(out, "a", "b", "tree.obj.pspa")))
            self.assertTrue(os.path.isfile(os.path.join(out, ".psp-cook-cache.json")))

    def test_matches_single_file_cook_and_deterministic(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "src"); o1 = os.path.join(d, "o1"); o2 = os.path.join(d, "o2")
            png = os.path.join(src, "hero.png"); obj = os.path.join(src, "cube.obj")
            make_png(png); make_obj(obj)
            one = os.path.join(d, "one.pspa"); cook_texture(png, one, "8888", 1, "pad", False)
            mone = os.path.join(d, "mone.pspa"); cook_mesh(obj, mone)
            cook_tree(src, o1); cook_tree(src, o2)
            self.assertEqual(sha(os.path.join(o1, "hero.png.pspa")), sha(one))
            self.assertEqual(sha(os.path.join(o1, "cube.obj.pspa")), sha(mone))
            self.assertEqual(sha(os.path.join(o1, "hero.png.pspa")), sha(os.path.join(o2, "hero.png.pspa")))
            self.assertEqual(sha(os.path.join(o1, "cube.obj.pspa")), sha(os.path.join(o2, "cube.obj.pspa")))

    def test_rules_precedence_and_default_format(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "src"); out = os.path.join(d, "out")
            make_png(os.path.join(src, "ui", "btn.png"))
            make_png(os.path.join(src, "world", "tree.png"))
            rules = os.path.join(d, "psp-asset.json")
            json.dump({"rules": [
                {"glob": "ui/*.png", "kind": "texture", "format": "5650"},
                {"glob": "**/*.png", "kind": "texture", "format": "4444"},
            ]}, open(rules, "w"))
            s = cook_tree(src, out, rules_path=rules)
            self.assertEqual(s["errors"], [])
            from psp_asset.formats.container import parse_texture
            ui = parse_texture(open(os.path.join(out, "ui", "btn.png.pspa"), "rb").read())
            world = parse_texture(open(os.path.join(out, "world", "tree.png.pspa"), "rb").read())
            self.assertEqual(ui["format"], 0)     # first rule: 5650
            self.assertEqual(world["format"], 2)  # second rule: 4444
            # no rules file: default 8888
            out2 = os.path.join(d, "out2")
            cook_tree(src, out2)
            default = parse_texture(open(os.path.join(out2, "ui", "btn.png.pspa"), "rb").read())
            self.assertEqual(default["format"], 3)

    def test_rule_kind_mismatch_is_error(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "src"); out = os.path.join(d, "out")
            make_png(os.path.join(src, "a.png"))
            rules = os.path.join(d, "r.json")
            json.dump({"rules": [{"glob": "*.png", "kind": "mesh"}]}, open(rules, "w"))
            s = cook_tree(src, out, rules_path=rules)
            self.assertEqual(s["cooked"], 0)
            self.assertTrue(any("does not match" in e for e in s["errors"]))

    def test_incremental_skip_and_recook(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "src"); out = os.path.join(d, "out")
            png = os.path.join(src, "a.png"); make_png(png); make_obj(os.path.join(src, "b.obj"))
            s1 = cook_tree(src, out)
            self.assertEqual(s1["cooked"], 2); self.assertEqual(s1["skipped"], 0)
            s2 = cook_tree(src, out)
            self.assertEqual(s2["cooked"], 0); self.assertEqual(s2["skipped"], 2)
            # one source changes: only it recooks
            make_png(png, colour=(0, 255, 0, 255))
            s3 = cook_tree(src, out)
            self.assertEqual(s3["cooked"], 1); self.assertEqual(s3["skipped"], 1)
            self.assertEqual([f["rel"] for f in s3["files"] if f["action"] == "cook"], ["a.png"])
            # rule change: recook with new format
            rules = os.path.join(d, "r.json")
            json.dump({"rules": [{"glob": "*.png", "kind": "texture", "format": "5650"}]}, open(rules, "w"))
            s4 = cook_tree(src, out, rules_path=rules)
            self.assertEqual(s4["cooked"], 1); self.assertEqual(s4["skipped"], 1)
            # cooker version change: recook both
            old = tree.COOKER_VERSION
            try:
                tree.COOKER_VERSION = "test-next"
                s5 = cook_tree(src, out, rules_path=rules)
                self.assertEqual(s5["cooked"], 2); self.assertEqual(s5["skipped"], 0)
            finally:
                tree.COOKER_VERSION = old

    def test_clean_and_removed_source(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "src"); out = os.path.join(d, "out")
            p = os.path.join(src, "a.png"); make_png(p)
            make_obj(os.path.join(src, "b.obj"))
            cook_tree(src, out)
            os.unlink(os.path.join(src, "b.obj"))
            s2 = cook_tree(src, out)
            self.assertEqual(s2["cooked"], 0); self.assertEqual(s2["skipped"], 1)
            cache = json.load(open(os.path.join(out, ".psp-cook-cache.json")))
            self.assertNotIn("b.obj", cache["entries"])
            os.makedirs(os.path.join(out, "stale"), exist_ok=True)
            open(os.path.join(out, "stale", "x"), "w").write("x")
            s3 = cook_tree(src, out, clean=True)
            self.assertEqual(s3["cooked"], 1)
            self.assertFalse(os.path.exists(os.path.join(out, "stale")))

    def test_verify_and_errors(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "src"); out = os.path.join(d, "out")
            make_png(os.path.join(src, "a.png"))
            s = cook_tree(src, out, verify=True)
            self.assertEqual(s["errors"], [])
            # unsupported file reported
            open(os.path.join(src, "notes.txt"), "w").write("hi")
            s2 = cook_tree(src, out)
            self.assertTrue(any("unsupported" in e for e in s2["errors"]))
            os.unlink(os.path.join(src, "notes.txt"))
            # strict budget fails and removes output
            rules = os.path.join(d, "r.json")
            json.dump({"rules": [{"glob": "*.png", "kind": "texture", "budgetBytes": 8}]}, open(rules, "w"))
            out3 = os.path.join(d, "out3")
            s3 = cook_tree(src, out3, rules_path=rules, strict_budget=True)
            self.assertTrue(any("exceeds budget" in e for e in s3["errors"]))
            self.assertFalse(os.path.exists(os.path.join(out3, "a.png.pspa")))
            # non-strict: warning only, output present
            s4 = cook_tree(src, os.path.join(d, "out4"), rules_path=rules)
            self.assertEqual(s4["errors"], [])
            self.assertTrue(any("exceeds budget" in w for w in s4["warnings"]))
            # missing source dir raises
            with self.assertRaises(ValueError):
                cook_tree(os.path.join(d, "nope"), os.path.join(d, "o5"))


if __name__ == "__main__":
    unittest.main()
