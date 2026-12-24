import argparse, sys
from .cookers.texture import cook_texture
from .cookers.mesh import cook_mesh
from .cookers.audio import cook_audio
from .cookers.font import cook_font
from .cookers.tilemap import cook_tilemap
from .cookers.model import cook_model
from .formats.container import (parse_any, parse_header, parse_texture, parse_mesh, parse_audio,
                               parse_font, parse_tilemap, parse_model)
from .tree import cook_tree, print_summary

def main(argv=None):
    ap = argparse.ArgumentParser(prog="psp-cook")
    sub = ap.add_subparsers(dest="cmd", required=True)
    ct = sub.add_parser("texture"); ct.add_argument("src"); ct.add_argument("out"); ct.add_argument("--format", default="8888"); ct.add_argument("--levels", type=int, default=1); ct.add_argument("--pot", default="pad"); ct.add_argument("--legacy-psptck1", action="store_true")
    cm = sub.add_parser("mesh"); cm.add_argument("src"); cm.add_argument("out"); cm.add_argument("--strict-budget", action="store_true")
    ca = sub.add_parser("audio"); ca.add_argument("src"); ca.add_argument("out"); ca.add_argument("--stereo", action="store_true"); ca.add_argument("--strict-budget", action="store_true")
    cf = sub.add_parser("font"); cf.add_argument("src"); cf.add_argument("out"); cf.add_argument("--size", type=int, default=32); cf.add_argument("--padding", type=int, default=4); cf.add_argument("--charset", default="ascii"); cf.add_argument("--format", default="8888")
    ctile = sub.add_parser("tilemap"); ctile.add_argument("src"); ctile.add_argument("out"); ctile.add_argument("--strict-budget", action="store_true")
    cmodel = sub.add_parser("model"); cmodel.add_argument("src"); cmodel.add_argument("out"); cmodel.add_argument("--texture-format", default="8888"); cmodel.add_argument("--strict-budget", action="store_true")
    cc = sub.add_parser("cook")
    cc.add_argument("src"); cc.add_argument("--out", required=True); cc.add_argument("--rules")
    cc.add_argument("--clean", action="store_true"); cc.add_argument("--verify", action="store_true")
    cc.add_argument("--strict-budget", action="store_true")
    for n in ("inspect", "verify"):
        p = sub.add_parser(n); p.add_argument("path")
    a = ap.parse_args(argv)
    try:
        if a.cmd == "texture":
            cook_texture(a.src, a.out, a.format, a.levels, a.pot, a.legacy_psptck1)
        elif a.cmd == "mesh":
            cook_mesh(a.src, a.out, a.strict_budget)
        elif a.cmd == "audio":
            cook_audio(a.src, a.out, a.stereo, a.strict_budget)
        elif a.cmd == "font":
            cook_font(a.src, a.out, a.size, a.padding, a.charset, a.format)
        elif a.cmd == "tilemap":
            cook_tilemap(a.src, a.out, a.strict_budget)
        elif a.cmd == "model":
            cook_model(a.src, a.out, a.texture_format, a.strict_budget)
        elif a.cmd == "cook":
            summary = cook_tree(a.src, a.out, a.rules, a.clean, a.verify, a.strict_budget)
            print_summary(summary, a.out)
            return 1 if summary["errors"] else 0
        else:
            data = open(a.path, "rb").read()
            kind, n = parse_header(data)
            if kind == 1: info = parse_texture(data)
            elif kind == 2: info = parse_mesh(data)
            elif kind == 3: info = parse_audio(data)
            elif kind == 4: info = parse_tilemap(data)
            elif kind == 5: info = parse_font(data)
            else: info = parse_model(data)
            print(info)
    except (OSError, ValueError) as e:
        print("ERROR: %s" % e, file=sys.stderr)
        return 1
    return 0
