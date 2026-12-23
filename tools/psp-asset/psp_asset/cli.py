import argparse, sys
from .cookers.texture import cook_texture
from .cookers.mesh import cook_mesh
from .formats.container import parse_header, parse_texture, parse_mesh

def main(argv=None):
    ap = argparse.ArgumentParser(prog="psp-cook")
    sub = ap.add_subparsers(dest="cmd", required=True)
    ct = sub.add_parser("texture"); ct.add_argument("src"); ct.add_argument("out"); ct.add_argument("--format", default="8888"); ct.add_argument("--levels", type=int, default=1); ct.add_argument("--pot", default="pad"); ct.add_argument("--legacy-psptck1", action="store_true")
    cm = sub.add_parser("mesh"); cm.add_argument("src"); cm.add_argument("out")
    for n in ("inspect", "verify"):
        p = sub.add_parser(n); p.add_argument("path")
    a = ap.parse_args(argv)
    if a.cmd == "texture":
        cook_texture(a.src, a.out, a.format, a.levels, a.pot, a.legacy_psptck1)
    elif a.cmd == "mesh":
        cook_mesh(a.src, a.out)
    else:
        data = open(a.path, "rb").read()
        kind, n = parse_header(data)
        info = parse_texture(data) if kind == 1 else parse_mesh(data)
        print(info)
    return 0
