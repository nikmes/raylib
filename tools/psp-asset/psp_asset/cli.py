import argparse, sys
from .cookers.texture import cook_texture
from .cookers.mesh import cook_mesh
from .formats.container import parse_header, parse_texture, parse_mesh
from .tree import cook_tree, print_summary

def main(argv=None):
    ap = argparse.ArgumentParser(prog="psp-cook")
    sub = ap.add_subparsers(dest="cmd", required=True)
    ct = sub.add_parser("texture"); ct.add_argument("src"); ct.add_argument("out"); ct.add_argument("--format", default="8888"); ct.add_argument("--levels", type=int, default=1); ct.add_argument("--pot", default="pad"); ct.add_argument("--legacy-psptck1", action="store_true")
    cm = sub.add_parser("mesh"); cm.add_argument("src"); cm.add_argument("out"); cm.add_argument("--strict-budget", action="store_true")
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
        elif a.cmd == "cook":
            summary = cook_tree(a.src, a.out, a.rules, a.clean, a.verify, a.strict_budget)
            print_summary(summary, a.out)
            return 1 if summary["errors"] else 0
        else:
            data = open(a.path, "rb").read()
            kind, n = parse_header(data)
            info = parse_texture(data) if kind == 1 else parse_mesh(data)
            print(info)
    except (OSError, ValueError) as e:
        print("ERROR: %s" % e, file=sys.stderr)
        return 1
    return 0
