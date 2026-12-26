#!/usr/bin/env python3
"""Bake models/*.sculta into models_data.h via Sculta's multi-part GLB export.

Each named Sculta part carries a material name; parts sharing a material are grouped
into one vertex/index array. GLB is Y-up already, matching raylib's coordinates.
Run from this directory:  python3 gen_models.py
"""
import json
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
MODELS = os.path.join(HERE, "models")
OUT = os.path.join(HERE, "models_data.h")

MODEL_NAMES = [
    "galleon", "sloop", "ship_far", "island", "island_low", "palm_low", "tree_low",
]

# Composite island models built from existing parts: a base island plus beach-level palms
# and a broadleaf tree, transformed into the island's local frame and merged per material.
# Keeps a streamed island at 9-13 draw parts with the vegetation inside the island model.
# Entry: (target_slot, source_model, scale, yaw, x, y, z)
COMPOSITES = [
    ("islet_grove", "island_low", [
        ("palm_low", 0.95, 0.6, -3.4, 0.55,  2.8),
        ("palm_low", 1.05, 3.1,  3.2, 0.55,  2.2),
    ]),
    ("island_grove", "island", [
        ("palm_low", 0.95, 0.5, -4.0, 0.45,  2.6),
        ("palm_low", 1.05, 3.0,  4.2, 0.45,  1.8),
        ("tree_low", 1.00, 2.1,  0.2, 0.50, -3.4),
    ]),
]

def read_glb(path):
    data = open(path, "rb").read()
    magic, ver, total = struct.unpack_from("<III", data, 0)
    if magic != 0x46546C67 or ver != 2:
        raise RuntimeError("not a GLB 2 file: %s" % path)
    off = 12
    chunks = {}
    while off < total:
        clen, ctype = struct.unpack_from("<II", data, off)
        body = data[off + 8:off + 8 + clen]
        chunks[ctype] = body
        off += 8 + clen
    doc = json.loads(chunks[0x4E4F534A].decode("utf-8"))
    blob = chunks[0x004E4942]
    return doc, blob

def accessor(doc, blob, idx):
    acc = doc["accessors"][idx]
    bv = doc["bufferViews"][acc["bufferView"]]
    comp = acc["componentType"]
    count = acc["count"]
    ncomp = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[acc["type"]]
    fmt = {5126: "f", 5123: "H", 5125: "I", 5121: "B"}[comp]
    size = struct.calcsize(fmt) * ncomp
    stride = bv.get("byteStride", size)
    base = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    out = []
    for i in range(count):
        vals = struct.unpack_from("<" + fmt * ncomp, blob, base + i * stride)
        out.append(vals if ncomp > 1 else vals[0])
    return out

def node_matrix(node):
    if "matrix" in node:
        m = node["matrix"]  # column-major
        return [[m[c * 4 + r] for c in range(4)] for r in range(4)]
    t = node.get("translation", [0.0, 0.0, 0.0])
    q = node.get("rotation", [0.0, 0.0, 0.0, 1.0])
    s = node.get("scale", [1.0, 1.0, 1.0])
    x, y, z, w = q
    r = [
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
    ]
    m = [[0.0] * 4 for _ in range(4)]
    for i in range(3):
        for j in range(3):
            m[i][j] = r[i][j] * s[j]
        m[i][3] = t[i]
    m[3][3] = 1.0
    return m

def mat3_inv_transpose(m):
    a, b, c = m[0][0], m[0][1], m[0][2]
    d, e, f = m[1][0], m[1][1], m[1][2]
    g, h, i = m[2][0], m[2][1], m[2][2]
    det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g)
    if abs(det) < 1e-12:
        return [[1, 0, 0], [0, 1, 0], [0, 0, 1]]
    inv = [
        [(e * i - f * h) / det, (c * h - b * i) / det, (b * f - c * e) / det],
        [(f * g - d * i) / det, (a * i - c * g) / det, (c * d - a * f) / det],
        [(d * h - e * g) / det, (b * g - a * h) / det, (a * e - b * d) / det],
    ]
    # inverse transpose
    return [[inv[j][i] for j in range(3)] for i in range(3)]

def collect_model(path):
    doc, blob = read_glb(path)
    groups = {}
    for node in doc.get("nodes", []):
        if "mesh" not in node:
            continue
        m = node_matrix(node)
        nm = mat3_inv_transpose(m)
        mesh = doc["meshes"][node["mesh"]]
        for prim in mesh["primitives"]:
            if prim.get("mode", 4) != 4:
                raise RuntimeError("non-triangle primitive in %s" % path)
            mi = prim.get("material")
            matname = doc["materials"][mi]["name"] if mi is not None else "default"
            pos = accessor(doc, blob, prim["attributes"]["POSITION"])
            nrm = accessor(doc, blob, prim["attributes"]["NORMAL"])
            idx = accessor(doc, blob, prim["indices"])
            g = groups.setdefault(matname, {"v": [], "n": [], "i": [], "vc": 0})
            base = g["vc"]
            for p, n in zip(pos, nrm):
                x = m[0][0]*p[0] + m[0][1]*p[1] + m[0][2]*p[2] + m[0][3]
                y = m[1][0]*p[0] + m[1][1]*p[1] + m[1][2]*p[2] + m[1][3]
                z = m[2][0]*p[0] + m[2][1]*p[1] + m[2][2]*p[2] + m[2][3]
                nx = nm[0][0]*n[0] + nm[0][1]*n[1] + nm[0][2]*n[2]
                ny = nm[1][0]*n[0] + nm[1][1]*n[1] + nm[1][2]*n[2]
                nz = nm[2][0]*n[0] + nm[2][1]*n[1] + nm[2][2]*n[2]
                ln = (nx*nx + ny*ny + nz*nz) ** 0.5
                if ln > 1e-12:
                    nx /= ln; ny /= ln; nz /= ln
                else:
                    nx, ny, nz = 0.0, 1.0, 0.0
                g["v"].extend((float(x), float(y), float(z)))
                g["n"].extend((float(nx), float(ny), float(nz)))
                g["vc"] += 1
            # determinant of upper 3x3 to handle mirrored nodes
            det = (m[0][0]*(m[1][1]*m[2][2]-m[1][2]*m[2][1])
                   - m[0][1]*(m[1][0]*m[2][2]-m[1][2]*m[2][0])
                   + m[0][2]*(m[1][0]*m[2][1]-m[1][1]*m[2][0]))
            flip = det < 0.0
            for t in range(0, len(idx), 3):
                a, b, c = int(idx[t]) + base, int(idx[t+1]) + base, int(idx[t+2]) + base
                if flip:
                    b, c = c, b
                g["i"].extend((a, b, c))
    for slot in groups:
        g = groups[slot]
        if g["vc"] > 65535:
            raise RuntimeError("too many vertices in %s/%s" % (path, slot))
        if len(g["i"]) % 3:
            raise RuntimeError("non-triangle index count in %s/%s" % (path, slot))
    return groups

def slice_z(groups, cuts, max_span):
    """Split triangles longer than max_span in z across the given cut planes.

    A long triangle whose near vertex leaves the GE guard band is dropped whole, taking
    its visible far part with it. Cutting along z keeps each piece short enough that a
    band-rejected vertex cannot coexist with a visible vertex in the same triangle.
    """
    cuts = sorted(set(float(c) for c in cuts))
    for slot in groups:
        g = groups[slot]
        vs = [tuple(g["v"][k*3:k*3+3]) for k in range(g["vc"])]
        ns = [tuple(g["n"][k*3:k*3+3]) for k in range(g["vc"])]
        oi = g["i"]
        nv, nn, ni = [], [], []

        def add_vert(p, n):
            nv.extend(p)
            nn.extend(n)
            return len(nv)//3 - 1

        def clip(poly, z, keep_ge):
            out = []
            m = len(poly)
            for i in range(m):
                a = poly[i]
                b = poly[(i + 1) % m]
                da = a[0][2] - z
                db = b[0][2] - z
                ina = (da >= 0.0) if keep_ge else (da <= 0.0)
                inb = (db >= 0.0) if keep_ge else (db <= 0.0)
                if ina:
                    out.append(a)
                if ina != inb:
                    t = da / (da - db)
                    p = tuple(a[0][k] + (b[0][k] - a[0][k])*t for k in range(3))
                    n = tuple(a[1][k] + (b[1][k] - a[1][k])*t for k in range(3))
                    ln = (n[0]*n[0] + n[1]*n[1] + n[2]*n[2]) ** 0.5
                    if ln > 1e-12:
                        n = (n[0]/ln, n[1]/ln, n[2]/ln)
                    out.append((p, n))
            return out

        for t in range(0, len(oi), 3):
            tri = [(vs[oi[t + j]], ns[oi[t + j]]) for j in range(3)]
            zmin = min(q[0][2] for q in tri)
            zmax = max(q[0][2] for q in tri)
            if (zmax - zmin) <= max_span:
                ids = [add_vert(p, n) for (p, n) in tri]
                ni.extend(ids)
                continue
            inner = [c for c in cuts if (c > zmin + 1e-6) and (c < zmax - 1e-6)]
            if not inner:
                ids = [add_vert(p, n) for (p, n) in tri]
                ni.extend(ids)
                continue
            bounds = [zmin] + inner + [zmax]
            for i in range(len(bounds) - 1):
                poly = clip(tri, bounds[i], True)
                if len(poly) < 3:
                    continue
                poly = clip(poly, bounds[i + 1], False)
                if len(poly) < 3:
                    continue
                ids = [add_vert(p, n) for (p, n) in poly]
                for k in range(1, len(ids) - 1):
                    ni.extend((ids[0], ids[k], ids[k + 1]))
        g["v"], g["n"], g["i"], g["vc"] = nv, nn, ni, len(nv)//3

def fl(v):
    s = ("%.5f" % v).rstrip("0").rstrip(".")
    if s in ("", "-0"):
        s = "0"
    return s

def emit_array(name, kind, vals, perline=18):
    lines = [f"static const {kind} {name}[] = {{"]
    chunk = []
    for v in vals:
        chunk.append(fl(v) if kind == "float" else str(int(v)))
        if len(chunk) >= perline:
            lines.append("  " + ", ".join(chunk) + ",")
            chunk = []
    if chunk:
        lines.append("  " + ", ".join(chunk) + ",")
    lines.append("};")
    return lines


def transform_groups(src, scale, yaw, tx, ty, tz):
    """Copy src groups into local space: RotY(yaw) * (scale * p) + (tx, ty, tz)."""
    import math
    c, s = math.cos(yaw), math.sin(yaw)
    out = {}
    for slot, g in src.items():
        og = out.setdefault(slot, {"v": [], "n": [], "i": [], "vc": 0})
        base = og["vc"]
        nv = len(g["v"]) // 3
        for k in range(nv):
            x, y, z = g["v"][k*3:k*3+3]
            nx, ny, nz = g["n"][k*3:k*3+3]
            px, py, pz = x*scale, y*scale, z*scale
            og["v"].extend((c*px + s*pz + tx, py + ty, -s*px + c*pz + tz))
            rx, ry, rz = nx, ny, nz
            og["n"].extend((c*rx + s*rz, ry, -s*rx + c*rz))
        for i in g["i"]:
            og["i"].append(base + i)
        og["vc"] += nv
    return out

def merge_groups(dst, src):
    for slot, g in src.items():
        og = dst.setdefault(slot, {"v": [], "n": [], "i": [], "vc": 0})
        base = og["vc"]
        og["v"].extend(g["v"])
        og["n"].extend(g["n"])
        og["i"].extend(base + i for i in g["i"])
        og["vc"] += len(g["v"]) // 3

def main():
    if not os.path.isdir(MODELS):
        print("models directory missing:", MODELS, file=sys.stderr)
        return 2
    out = []
    out.append("/* Generated by gen_models.py from the models directory. Do not edit by hand. */")
    out.append("#ifndef PSP_3D_PIRATE_MODELS_DATA_H")
    out.append("#define PSP_3D_PIRATE_MODELS_DATA_H")
    out.append("")
    out.append("typedef struct {")
    out.append("    const char *model;")
    out.append("    const char *slot;")
    out.append("    int vcount;")
    out.append("    int icount;")
    out.append("    const float *verts;")
    out.append("    const float *norms;")
    out.append("    const unsigned short *indices;")
    out.append("} ScultaModelPart;")
    out.append("")
    entries = []
    total_tris = 0
    built = {}
    with tempfile.TemporaryDirectory() as td:
        for model in MODEL_NAMES:
            src = os.path.join(MODELS, model + ".sculta")
            if not os.path.exists(src):
                print("missing model:", src, file=sys.stderr)
                return 2
            glb = os.path.join(td, model + ".glb")
            cmd = ["sculta", "eval", "--strict", "--scene", "--out", glb, src]
            r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            if r.returncode != 0:
                print(r.stdout)
                print("sculta failed for", model, file=sys.stderr)
                return 1
            built[model] = collect_model(glb)
        for comp, base, pieces in COMPOSITES:
            groups = {}
            for slot, g in built[base].items():
                groups[slot] = {"v": list(g["v"]), "n": list(g["n"]), "i": list(g["i"]), "vc": g["vc"]}
            for smodel, sc, yaw, x, y, z in pieces:
                merge_groups(groups, transform_groups(built[smodel], sc, yaw, x, y, z))
            built[comp] = groups
        for model in MODEL_NAMES + [c[0] for c in COMPOSITES]:
            groups = built[model]
            for slot in sorted(groups):
                g = groups[slot]
                vn = f"sc_{model}_{slot}_v"
                nn = f"sc_{model}_{slot}_n"
                iname = f"sc_{model}_{slot}_i"
                out.extend(emit_array(vn, "float", g["v"]))
                out.extend(emit_array(nn, "float", g["n"]))
                out.extend(emit_array(iname, "unsigned short", g["i"], 24))
                entries.append((model, slot, g["vc"], len(g["i"]), vn, nn, iname))
                tris = len(g["i"]) // 3
                total_tris += tris
                print("%-12s %-10s V=%4d T=%4d" % (model, slot, g["vc"], tris))
    out.append("")
    out.append("static const ScultaModelPart scultaModelParts[] = {")
    for model, slot, vc, ic, vn, nn, iname in entries:
        out.append(f'    {{ "{model}", "{slot}", {vc}, {ic}, {vn}, {nn}, {iname} }},')
    out.append("};")
    out.append("#define SCULTA_MODEL_PART_COUNT ((int)(sizeof(scultaModelParts)/sizeof(scultaModelParts[0])))")
    out.append("")
    out.append("#endif")
    open(OUT, "w").write("\n".join(out) + "\n")
    print("wrote %s: %d parts, %d triangles" % (OUT, len(entries), total_tris))
    return 0

if __name__ == "__main__":
    sys.exit(main())
