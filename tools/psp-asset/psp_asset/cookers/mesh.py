"""OBJ -> PSPA1 mesh (deduplicated 16-bit indexed)."""
import struct, math
from ..formats.container import pack_header, MESH_SUB, KIND_MESH

def pad16(b):
    b = bytes(b)
    return b + b"\0" * ((16 - len(b) % 16) % 16)

def cook_mesh(src, out, strict_budget=False):
    import sys
    verts = []; tcs = []; norms = []; faces = []
    for line in open(src, encoding="utf-8", errors="ignore"):
        p = line.split()
        if not p: continue
        if p[0] == "v": verts.append(tuple(float(x) for x in p[1:4]))
        elif p[0] == "vt": tcs.append(tuple(float(x) for x in p[1:3]))
        elif p[0] == "vn": norms.append(tuple(float(x) for x in p[1:4]))
        elif p[0] == "f":
            face = []
            for tok in p[1:]:
                a = tok.split("/")
                vi = int(a[0]); ti = int(a[1]) if len(a) > 1 and a[1] else 0
                ni = int(a[2]) if len(a) > 2 and a[2] else 0
                if vi < 0: vi = len(verts) + vi + 1
                if ti < 0: ti = len(tcs) + ti + 1
                if ni < 0: ni = len(norms) + ni + 1
                face.append((vi - 1, ti - 1, ni - 1))
            faces.append(face)
    def norm3(v):
        l = math.sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2])
        return (v[0]/l, v[1]/l, v[2]/l) if l > 0 else (0.0, 1.0, 0.0)
    vmap = {}; pos = []; nor = []; uv = []; idx = []
    for face in faces:
        for i in range(1, len(face) - 1):
            tri = (face[0], face[i], face[i + 1])
            p0, p1, p2 = verts[tri[0][0]], verts[tri[1][0]], verts[tri[2][0]]
            e1 = (p1[0]-p0[0], p1[1]-p0[1], p1[2]-p0[2]); e2 = (p2[0]-p0[0], p2[1]-p0[1], p2[2]-p0[2])
            fn = norm3((e1[1]*e2[2]-e1[2]*e2[1], e1[2]*e2[0]-e1[0]*e2[2], e1[0]*e2[1]-e1[1]*e2[0]))
            for (vi, ti, ni) in tri:
                n = norms[ni] if (ni >= 0 and ni < len(norms)) else fn
                n = norm3(n)
                t = tcs[ti] if (ti >= 0 and ti < len(tcs)) else (0.0, 0.0)
                t = (t[0], 1.0 - t[1])
                key = (round(verts[vi][0], 9), round(verts[vi][1], 9), round(verts[vi][2], 9),
                       round(n[0], 9), round(n[1], 9), round(n[2], 9), round(t[0], 9), round(t[1], 9))
                if key not in vmap:
                    vmap[key] = len(pos); pos.append(verts[vi]); nor.append(n); uv.append(t)
                idx.append(vmap[key])
                if len(pos) > 65535: raise ValueError("too many vertices")
    if not pos or len(idx) % 3: raise ValueError("empty mesh")
    if len(idx) > 196605: raise ValueError("too many indices")
    vc, ic = len(pos), len(idx)
    mn = [min(p[i] for p in pos) for i in range(3)]
    mx = [max(p[i] for p in pos) for i in range(3)]
    c = [(mn[i] + mx[i]) * 0.5 for i in range(3)]
    rad = max(math.sqrt(sum((p[j]-c[j])**2 for j in range(3))) for p in pos)
    posb = b"".join(struct.pack("<3f", *p) for p in pos)
    norb = b"".join(struct.pack("<3f", *n) for n in nor)
    uvb = b"".join(struct.pack("<2f", *t) for t in uv)
    idxb = struct.pack("<%dH" % ic, *idx)
    sub = MESH_SUB.pack(vc, ic, 7, 0, ic // 3, *mn, *mx, *c, rad, b"\0" * 8)
    payload = sub + pad16(posb) + pad16(norb) + pad16(uvb) + pad16(idxb)
    payload = pad16(payload)
    blob = pack_header(KIND_MESH, payload)
    message = None
    if ic // 3 > 3000:
        message = "%s: %d triangles exceeds advisory 3000" % (src, ic // 3)
    elif len(blob) > 256 * 1024:
        message = "%s: cooked mesh %d B exceeds advisory 256 KiB" % (src, len(blob))
    if message is not None:
        if strict_budget:
            raise ValueError(message)
        print("WARNING: " + message, file=sys.stderr)
    with open(out, "wb") as f:
        f.write(blob)
    return len(blob)
