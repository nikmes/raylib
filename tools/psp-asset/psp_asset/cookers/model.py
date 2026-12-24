"""Static multi-material glTF/GLB -> PSPA1 v2 kind 6 model (embedded cooked textures)."""
import base64, io, json, math, os, struct, sys
from urllib.parse import unquote
from PIL import Image
from ..formats.container import pack_header, pack_model_payload, KIND_MODEL
from .texture import build_texture_payload, next_pow2

MODEL_TRIANGLES, MODEL_STRIP, MODEL_FAN = 4, 5, 6
UNSUPPORTED_EXT = ("KHR_draco_mesh_compression", "KHR_texture_basisu", "EXT_texture_webp")


def _reject_extensions(gltf):
    req = gltf.get("extensionsRequired") or []
    for e in req:
        if e not in ("KHR_materials_unlit",):
            raise ValueError("unsupported glTF extension required: %s" % e)
    for e in gltf.get("extensionsUsed") or []:
        if e in UNSUPPORTED_EXT:
            raise ValueError("unsupported compressed glTF extension: %s" % e)
    if gltf.get("skins"):
        raise ValueError("skinned/animated glTF (skins) is not supported")
    if gltf.get("animations"):
        raise ValueError("animated glTF (animations) is not supported")


def _load_gltf(src):
    raw = open(src, "rb").read()
    base_dir = os.path.dirname(os.path.abspath(src))
    bin_chunk = None
    if raw[:4] == b"glTF":
        if len(raw) < 12:
            raise ValueError("short GLB header")
        magic, version, length = struct.unpack_from("<4sII", raw, 0)
        if version != 2:
            raise ValueError("unsupported GLB version %d" % version)
        if length > len(raw):
            raise ValueError("truncated GLB")
        off = 12
        json_data = None
        while off + 8 <= len(raw):
            clen, ctype = struct.unpack_from("<I4s", raw, off)
            off += 8
            if off + clen > len(raw):
                raise ValueError("truncated GLB chunk")
            chunk = raw[off:off + clen]
            off += clen
            if ctype == b"JSON":
                json_data = chunk
            elif ctype == b"BIN\x00":
                bin_chunk = chunk
        if json_data is None:
            raise ValueError("GLB has no JSON chunk")
        gltf = json.loads(json_data.decode("utf-8"))
    else:
        try:
            gltf = json.loads(raw.decode("utf-8"))
        except ValueError as e:
            raise ValueError("invalid glTF JSON: %s" % e)
    if not isinstance(gltf, dict) or gltf.get("asset", {}).get("version", "").split(".")[0] != "2":
        raise ValueError("only glTF 2.0 is supported")
    _reject_extensions(gltf)
    buffers = []
    for i, b in enumerate(gltf.get("buffers", [])):
        uri = b.get("uri")
        if uri is None:
            if i != 0 or bin_chunk is None:
                raise ValueError("buffer %d has no data" % i)
            data = bin_chunk
        elif uri.startswith("data:"):
            if "," not in uri:
                raise ValueError("bad buffer data URI")
            try:
                data = base64.b64decode(uri.split(",", 1)[1])
            except Exception:
                raise ValueError("bad base64 buffer")
        else:
            path = os.path.join(base_dir, unquote(uri))
            try:
                data = open(path, "rb").read()
            except OSError as e:
                raise ValueError("cannot read buffer %s: %s" % (uri, e))
        if "byteLength" in b and len(data) < int(b["byteLength"]):
            raise ValueError("buffer %d shorter than byteLength" % i)
        buffers.append(data)
    return gltf, buffers, base_dir


def _accessor(gltf, buffers, idx, kind):
    if idx is None or not 0 <= idx < len(gltf.get("accessors", [])):
        raise ValueError("bad accessor index")
    acc = gltf["accessors"][idx]
    if acc.get("sparse") is not None:
        raise ValueError("sparse accessors are not supported")
    bv_idx = acc.get("bufferView")
    if bv_idx is None or not 0 <= bv_idx < len(gltf.get("bufferViews", [])):
        raise ValueError("accessor has no bufferView")
    bv = gltf["bufferViews"][bv_idx]
    buf_idx = bv.get("buffer")
    if buf_idx is None or not 0 <= buf_idx < len(buffers):
        raise ValueError("bad bufferView buffer")
    buf = buffers[buf_idx]
    comp = acc.get("componentType")
    typ = acc.get("type")
    count = int(acc.get("count", 0))
    if count <= 0 or count > 1000000:
        raise ValueError("bad accessor count")
    if kind == "indices":
        if comp not in (5121, 5123, 5125) or typ != "SCALAR":
            raise ValueError("unsupported index accessor (componentType=%r type=%r)" % (comp, typ))
        ncomp = 1
        fmt = {5121: "B", 5123: "H", 5125: "I"}[comp]
        size = {5121: 1, 5123: 2, 5125: 4}[comp]
    else:
        if comp != 5126:
            raise ValueError("unsupported %s accessor componentType=%r (float32 required)" % (kind, comp))
        if kind == "vec2" and typ == "VEC2":
            ncomp = 2
        elif kind == "vec3" and typ == "VEC3":
            ncomp = 3
        else:
            raise ValueError("unsupported accessor type %r for %s" % (typ, kind))
        fmt = "f"
        size = 4
    elem = size * ncomp
    bv_off = int(bv.get("byteOffset", 0))
    bv_len = int(bv.get("byteLength", len(buf) - bv_off))
    if bv_off < 0 or bv_len < 0 or bv_off + bv_len > len(buf):
        raise ValueError("bufferView out of bounds")
    acc_off = int(acc.get("byteOffset", 0))
    stride = int(bv.get("byteStride", elem))
    if stride < elem:
        raise ValueError("bad accessor stride")
    need = acc_off + (count - 1) * stride + elem
    if need > bv_len:
        raise ValueError("accessor out of bufferView bounds")
    base = bv_off + acc_off
    vals = []
    if fmt == "f":
        for i in range(count):
            off = base + i * stride
            v = struct.unpack_from("<%df" % ncomp, buf, off)
            vals.append(v if ncomp > 1 else v[0])
        return vals
    for i in range(count):
        vals.append(struct.unpack_from("<" + fmt, buf, base + i * stride)[0])
    return vals


def _ident():
    return [1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0]


def _mat_mul(a, b):
    c = [0.0] * 16
    for col in range(4):
        for row in range(4):
            s = 0.0
            for k in range(4):
                s += a[k * 4 + row] * b[col * 4 + k]
            c[col * 4 + row] = s
    return c


def _node_matrix(node):
    if "matrix" in node:
        m = [float(x) for x in node["matrix"]]
        if len(m) != 16 or not all(math.isfinite(x) for x in m):
            raise ValueError("bad node matrix")
        return m
    t = node.get("translation", [0.0, 0.0, 0.0])
    r = node.get("rotation", [0.0, 0.0, 0.0, 1.0])
    s = node.get("scale", [1.0, 1.0, 1.0])
    if len(t) != 3 or len(r) != 4 or len(s) != 3:
        raise ValueError("bad node TRS")
    tx, ty, tz = [float(x) for x in t]
    qx, qy, qz, qw = [float(x) for x in r]
    sx, sy, sz = [float(x) for x in s]
    ln = math.sqrt(qx * qx + qy * qy + qz * qz + qw * qw)
    if ln < 1e-9:
        qx, qy, qz, qw = 0.0, 0.0, 0.0, 1.0
    else:
        qx, qy, qz, qw = qx / ln, qy / ln, qz / ln, qw / ln
    xx, yy, zz = qx * qx, qy * qy, qz * qz
    xy, xz, yz = qx * qy, qx * qz, qy * qz
    wx, wy, wz = qw * qx, qw * qy, qw * qz
    rot = [
        1 - 2 * (yy + zz), 2 * (xy + wz), 2 * (xz - wy), 0.0,
        2 * (xy - wz), 1 - 2 * (xx + zz), 2 * (yz + wx), 0.0,
        2 * (xz + wy), 2 * (yz - wx), 1 - 2 * (xx + yy), 0.0,
        0.0, 0.0, 0.0, 1.0,
    ]
    ts = [tx, ty, tz]
    trans = _ident()
    trans[12], trans[13], trans[14] = tx, ty, tz
    scale = _ident()
    scale[0], scale[5], scale[10] = sx, sy, sz
    return _mat_mul(_mat_mul(trans, rot), scale)


def _xform_pt(m, p):
    x, y, z = p
    return (m[0] * x + m[4] * y + m[8] * z + m[12],
            m[1] * x + m[5] * y + m[9] * z + m[13],
            m[2] * x + m[6] * y + m[10] * z + m[14])


def _normal_matrix(m):
    a00, a10, a20 = m[0], m[1], m[2]
    a01, a11, a21 = m[4], m[5], m[6]
    a02, a12, a22 = m[8], m[9], m[10]
    det = (a00 * (a11 * a22 - a12 * a21) -
           a01 * (a10 * a22 - a12 * a20) +
           a02 * (a10 * a21 - a11 * a20))
    if abs(det) < 1e-12:
        return [1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0]
    c00 = a11 * a22 - a12 * a21
    c01 = -(a10 * a22 - a12 * a20)
    c02 = a10 * a21 - a11 * a20
    c10 = -(a01 * a22 - a02 * a21)
    c11 = a00 * a22 - a02 * a20
    c12 = -(a00 * a21 - a01 * a20)
    c20 = a01 * a12 - a02 * a11
    c21 = -(a00 * a12 - a02 * a10)
    c22 = a00 * a11 - a01 * a10
    inv = 1.0 / det
    return [c00 * inv, c01 * inv, c02 * inv,
            c10 * inv, c11 * inv, c12 * inv,
            c20 * inv, c21 * inv, c22 * inv]


def _xform_norm(nm, n):
    x, y, z = n
    return (nm[0] * x + nm[1] * y + nm[2] * z,
            nm[3] * x + nm[4] * y + nm[5] * z,
            nm[6] * x + nm[7] * y + nm[8] * z)


def _norm3(v):
    x, y, z = v
    l = math.sqrt(x * x + y * y + z * z)
    if l < 1e-9:
        return (0.0, 1.0, 0.0)
    return (x / l, y / l, z / l)


def _load_image_bytes(gltf, buffers, base_dir, img_idx):
    imgs = gltf.get("images", [])
    if img_idx is None or not 0 <= img_idx < len(imgs):
        raise ValueError("bad image index")
    img = imgs[img_idx]
    if "KHR_texture_basisu" in (img.get("extensions") or {}):
        raise ValueError("KTX2/Basis textures are not supported")
    mime = img.get("mimeType", "")
    if "ktx" in mime.lower():
        raise ValueError("KTX2/KTX textures are not supported")
    if img.get("bufferView") is not None:
        bvi = img["bufferView"]
        if not 0 <= bvi < len(gltf.get("bufferViews", [])):
            raise ValueError("bad image bufferView")
        bv = gltf["bufferViews"][bvi]
        buf = buffers[bv.get("buffer", 0)]
        off = int(bv.get("byteOffset", 0))
        ln = int(bv.get("byteLength", 0))
        if off < 0 or ln <= 0 or off + ln > len(buf):
            raise ValueError("image bufferView out of bounds")
        return buf[off:off + ln]
    uri = img.get("uri")
    if uri is None:
        raise ValueError("image has neither bufferView nor uri")
    if uri.startswith("data:"):
        if "," not in uri:
            raise ValueError("bad image data URI")
        try:
            return base64.b64decode(uri.split(",", 1)[1])
        except Exception:
            raise ValueError("bad base64 image")
    low = uri.lower()
    if low.endswith(".ktx2") or low.endswith(".basis"):
        raise ValueError("KTX2/Basis textures are not supported")
    path = os.path.join(base_dir, unquote(uri))
    try:
        return open(path, "rb").read()
    except OSError as e:
        raise ValueError("cannot read image %s: %s" % (uri, e))


def _decode_texture_payload(data, fmt_name):
    try:
        im = Image.open(io.BytesIO(data)).convert("RGBA")
    except Exception as e:
        raise ValueError("unsupported/corrupt embedded image: %s" % e)
    w, h = im.size
    if w > 512 or h > 512:
        s = min(512.0 / w, 512.0 / h)
        im = im.resize((max(1, int(w * s)), max(1, int(h * s))), Image.LANCZOS)
        w, h = im.size
    pw, ph = next_pow2(w), next_pow2(h)
    if (pw, ph) != (w, h):
        canvas = Image.new("RGBA", (pw, ph), (0, 0, 0, 0))
        canvas.paste(im, (0, 0))
        im = canvas
    return build_texture_payload(im, fmt_name, levels=1)


def cook_model(src, out, texture_format="8888", strict_budget=False, warn=True):
    from ..formats.container import FORMAT_IDS
    fmt_key = {"clut8": "T8", "clut4": "T4"}.get(texture_format, texture_format)
    if fmt_key not in FORMAT_IDS:
        raise ValueError("unknown texture format %r" % texture_format)
    gltf, buffers, base_dir = _load_gltf(src)
    if gltf.get("skins"):
        raise ValueError("skinned glTF is not supported")
    if gltf.get("animations"):
        raise ValueError("animated glTF is not supported")

    gltf_mats = gltf.get("materials", [])
    if len(gltf_mats) > 16:
        raise ValueError("too many materials (%d > 16)" % len(gltf_mats))
    img_payloads = {}
    img_order = []
    textures = []
    model_materials = []

    def texture_for_image(img_idx):
        if img_idx in img_payloads:
            return img_payloads[img_idx]
        if len(textures) >= 16:
            raise ValueError("too many embedded textures (>16)")
        data = _load_image_bytes(gltf, buffers, base_dir, img_idx)
        payload = _decode_texture_payload(data, texture_format)
        idx = len(textures)
        textures.append(payload)
        img_payloads[img_idx] = idx
        img_order.append(img_idx)
        return idx

    gltf_textures = gltf.get("textures", [])
    for mat in gltf_mats:
        if "KHR_texture_basisu" in (mat.get("extensions") or {}):
            raise ValueError("KTX2/Basis textures are not supported")
        pbr = mat.get("pbrMetallicRoughness") or {}
        factor = pbr.get("baseColorFactor", [1.0, 1.0, 1.0, 1.0])
        if len(factor) != 4:
            raise ValueError("bad baseColorFactor")
        rgba = [max(0, min(255, int(float(f) * 255.0))) for f in factor]
        tex_index = -1
        bct = pbr.get("baseColorTexture")
        if bct is not None:
            ti = bct.get("index")
            if ti is None or not 0 <= ti < len(gltf_textures):
                raise ValueError("bad baseColorTexture index")
            tdef = gltf_textures[ti]
            if "KHR_texture_basisu" in (tdef.get("extensions") or {}):
                raise ValueError("KTX2/Basis textures are not supported")
            source = tdef.get("source")
            if source is None:
                raise ValueError("texture has no source image")
            tex_index = texture_for_image(source)
        mode = {"OPAQUE": 0, "MASK": 1, "BLEND": 2}.get(mat.get("alphaMode", "OPAQUE"))
        if mode is None:
            raise ValueError("unsupported alphaMode %r" % mat.get("alphaMode"))
        cutoff = float(mat.get("alphaCutoff", 0.5))
        if not 0.0 <= cutoff <= 1.0:
            raise ValueError("bad alphaCutoff")
        model_materials.append({"r": rgba[0], "g": rgba[1], "b": rgba[2], "a": rgba[3],
                                "texture": tex_index, "alphaMode": mode, "alphaCutoff": cutoff})

    default_mat_index = None

    def default_material():
        nonlocal default_mat_index
        if default_mat_index is None:
            if len(model_materials) >= 16:
                raise ValueError("too many materials (>16 with default)")
            default_mat_index = len(model_materials)
            model_materials.append({"r": 255, "g": 255, "b": 255, "a": 255,
                                    "texture": -1, "alphaMode": 0, "alphaCutoff": 0.5})
        return default_mat_index

    meshes = []
    nodes = gltf.get("nodes", [])
    scenes = gltf.get("scenes", [])
    if nodes:
        roots = []
        if scenes:
            sidx = gltf.get("scene", 0)
            if not 0 <= sidx < len(scenes):
                raise ValueError("bad default scene")
            roots = list(scenes[sidx].get("nodes", []))
        else:
            parents = set()
            for n in nodes:
                for c in n.get("children", []):
                    parents.add(c)
            roots = [i for i in range(len(nodes)) if i not in parents]
        if not roots:
            roots = list(range(len(nodes)))
        processed = [0]

        def process_mesh(mesh_idx, world, nm):
            if mesh_idx is None or not 0 <= mesh_idx < len(gltf.get("meshes", [])):
                raise ValueError("bad mesh index")
            mesh = gltf["meshes"][mesh_idx]
            for prim in mesh.get("primitives", []):
                if "KHR_draco_mesh_compression" in (prim.get("extensions") or {}):
                    raise ValueError("Draco compressed meshes are not supported")
                mode = prim.get("mode", MODEL_TRIANGLES)
                if mode not in (MODEL_TRIANGLES, MODEL_STRIP, MODEL_FAN):
                    raise ValueError("unsupported primitive mode %d" % mode)
                attrs = prim.get("attributes") or {}
                if "POSITION" not in attrs:
                    raise ValueError("primitive has no POSITION")
                pos = _accessor(gltf, buffers, attrs["POSITION"], "vec3")
                nrm = _accessor(gltf, buffers, attrs["NORMAL"], "vec3") if "NORMAL" in attrs else None
                uv = _accessor(gltf, buffers, attrs["TEXCOORD_0"], "vec2") if "TEXCOORD_0" in attrs else None
                idx = _accessor(gltf, buffers, prim["indices"], "indices") if "indices" in prim else None
                if nrm is not None and len(nrm) != len(pos):
                    raise ValueError("NORMAL count mismatch")
                if uv is not None and len(uv) != len(pos):
                    raise ValueError("TEXCOORD count mismatch")
                seq = idx if idx is not None else list(range(len(pos)))
                for v in seq:
                    if v < 0 or v >= len(pos):
                        raise ValueError("primitive index out of range")
                tris = []
                if mode == MODEL_TRIANGLES:
                    if len(seq) % 3:
                        raise ValueError("triangle index count not a multiple of 3")
                    tris = [(seq[i], seq[i + 1], seq[i + 2]) for i in range(0, len(seq), 3)]
                elif mode == MODEL_STRIP:
                    if len(seq) < 3:
                        raise ValueError("triangle strip too short")
                    for i in range(len(seq) - 2):
                        if i % 2 == 0:
                            tris.append((seq[i], seq[i + 1], seq[i + 2]))
                        else:
                            tris.append((seq[i + 1], seq[i], seq[i + 2]))
                else:
                    if len(seq) < 3:
                        raise ValueError("triangle fan too short")
                    for i in range(1, len(seq) - 1):
                        tris.append((seq[0], seq[i], seq[i + 1]))

                wpos = [_xform_pt(world, p) for p in pos]
                wnrm = None
                if nrm is not None:
                    wnrm = [_norm3(_xform_norm(nm, n)) for n in nrm]
                mat_raw = prim.get("material")
                if mat_raw is None:
                    mat_i = default_material()
                else:
                    if not isinstance(mat_raw, int) or not 0 <= mat_raw < len(gltf_mats):
                        raise ValueError("bad primitive material index")
                    mat_i = mat_raw

                vmap = {}
                vpos, vnor, vuv, vind = [], [], [], []
                for tri in tris:
                    p0, p1, p2 = wpos[tri[0]], wpos[tri[1]], wpos[tri[2]]
                    if wnrm is None:
                        e1 = (p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2])
                        e2 = (p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2])
                        fn = _norm3((e1[1] * e2[2] - e1[2] * e2[1],
                                     e1[2] * e2[0] - e1[0] * e2[2],
                                     e1[0] * e2[1] - e1[1] * e2[0]))
                    for k in tri:
                        p = wpos[k]
                        n = wnrm[k] if wnrm is not None else fn
                        t = uv[k] if uv is not None else (0.0, 0.0)
                        key = (p[0], p[1], p[2], n[0], n[1], n[2], t[0], t[1])
                        if key not in vmap:
                            if len(vpos) >= 65535:
                                raise ValueError("mesh exceeds 65535 unique vertices")
                            vmap[key] = len(vpos)
                            vpos.append(p)
                            vnor.append(n)
                            vuv.append(t)
                        vind.append(vmap[key])
                if not vpos or len(vind) % 3 or len(vind) > 196605:
                    raise ValueError("bad primitive geometry")
                meshes.append({"vertices": vpos, "normals": vnor, "uvs": vuv,
                               "indices": vind, "material": mat_i})
                if len(meshes) > 32:
                    raise ValueError("model exceeds 32 meshes")
                processed[0] += 1

        def walk(node_idx, parent_m, depth):
            if depth > 64:
                raise ValueError("node hierarchy too deep/cyclic")
            if not 0 <= node_idx < len(nodes):
                raise ValueError("bad node index")
            node = nodes[node_idx]
            world = _mat_mul(parent_m, _node_matrix(node))
            if node.get("mesh") is not None:
                process_mesh(node["mesh"], world, _normal_matrix(world))
            for c in node.get("children", []):
                walk(c, world, depth + 1)

        ident = _ident()
        for r in roots:
            walk(r, ident, 0)
        if not meshes:
            raise ValueError("glTF contains no triangle meshes")
    else:
        if not gltf.get("meshes"):
            raise ValueError("glTF contains no meshes")
        # glTF without nodes: process each mesh at identity
        nodes = [{"mesh": i} for i in range(len(gltf["meshes"]))]
        roots = list(range(len(nodes)))
        # reuse the walker by rebuilding the closure below is not possible; simple inline path
        raise ValueError("glTF has no nodes to instance its meshes")

    if not meshes:
        raise ValueError("no meshes after cooking")
    if not model_materials:
        model_materials.append({"r": 255, "g": 255, "b": 255, "a": 255,
                                "texture": -1, "alphaMode": 0, "alphaCutoff": 0.5})
    if len(model_materials) > 16 or len(textures) > 16 or len(meshes) > 32:
        raise ValueError("model exceeds table limits")

    payload = pack_model_payload(meshes, model_materials, textures)
    blob = pack_header(KIND_MODEL, payload, version=2)
    tris = sum(len(m["indices"]) // 3 for m in meshes)
    msg = None
    if tris > 3000:
        msg = "%s: %d triangles exceeds advisory 3000" % (src, tris)
    elif len(blob) > 256 * 1024:
        msg = "%s: cooked model %d B exceeds advisory 256 KiB" % (src, len(blob))
    if msg is not None:
        if strict_budget:
            raise ValueError(msg)
        if warn:
            print("WARNING: " + msg, file=sys.stderr)
    with open(out, "wb") as f:
        f.write(blob)
    return len(blob)


def cook_glb_file(src, out, **kw):
    return cook_model(src, out, **kw)
