"""PSPA1 v1 container header/validation helpers."""
import math, struct
MAGIC = b"PSPA1\0\0\0"
HEADER = struct.Struct("<8sHBB I 16s")
TEX_SUB = struct.Struct("<HHHBBHH8I12s")
MESH_SUB = struct.Struct("<IIHH I 3f 3f 3f f 8s")
AUDIO_SUB = struct.Struct("<BBHIII")
FONT_SUB = struct.Struct("<HHHHIIII8s")
GLYPH_ENTRY = struct.Struct("<iiii4f")
TILE_SUB = struct.Struct("<HHHHHHHH16s")
MODEL_SUB = struct.Struct("<IHHHHIIIII32s")
MODEL_MESH = struct.Struct("<IIHHHHIIII")
MODEL_MATERIAL = struct.Struct("<4BiIIf12s")
MODEL_TEXTURE = struct.Struct("<IIII")
KIND_TEXTURE, KIND_MESH, KIND_AUDIO, KIND_TILEMAP, KIND_FONT, KIND_MODEL = 1, 2, 3, 4, 5, 6
PSM_NAMES = {0: "5650", 1: "5551", 2: "4444", 3: "8888", 4: "T4", 5: "T8"}
FORMAT_IDS = {v: k for k, v in PSM_NAMES.items()}


def pack_header(kind, payload, version=1, flags=0):
    return HEADER.pack(MAGIC, version, kind, flags, len(payload), b"\0" * 16) + payload


def parse_header(data):
    if len(data) < HEADER.size:
        raise ValueError("short header")
    magic, version, kind, flags, payload_bytes, reserved = HEADER.unpack_from(data, 0)
    if magic != MAGIC: raise ValueError("bad magic")
    if version not in (1, 2): raise ValueError("bad version")
    if version == 1 and kind not in (KIND_TEXTURE, KIND_MESH, KIND_AUDIO, KIND_TILEMAP, KIND_FONT):
        raise ValueError("bad kind")
    if version == 2 and kind != KIND_MODEL:
        raise ValueError("bad kind for v2")
    if flags != 0: raise ValueError("bad flags")
    if any(reserved): raise ValueError("reserved non-zero")
    if payload_bytes % 16 != 0 or len(data) != HEADER.size + payload_bytes:
        raise ValueError("bad payload length")
    return kind, payload_bytes


def parse_texture_payload(data, offset=0, payload_bytes=None):
    if payload_bytes is None:
        payload_bytes = len(data) - offset
    if payload_bytes < 64 or offset + payload_bytes > len(data):
        raise ValueError("short texture payload")
    payload = memoryview(data)[offset:offset + payload_bytes]
    (w, h, tbw, fmt, levels, entries, rsv, *level_bytes, rsv2) = TEX_SUB.unpack_from(payload, 0)
    if rsv or any(rsv2): raise ValueError("reserved non-zero")
    if fmt not in PSM_NAMES: raise ValueError("bad format")
    if w < 8 or h < 8 or w > 512 or h > 512 or (w & (w - 1)) or (h & (h - 1)) or tbw != w:
        raise ValueError("bad dimensions")
    if fmt in (4, 5):
        if not 1 <= levels <= 8: raise ValueError("bad levels")
        if entries != (16 if fmt == 4 else 256): raise ValueError("bad entries")
    else:
        if levels != 1 or entries != 0: raise ValueError("bad levels/entries")
    if any(level_bytes[levels:]): raise ValueError("unused levelBytes non-zero")
    for i in range(levels):
        if level_bytes[i] == 0 or (level_bytes[i] % 16): raise ValueError("bad levelBytes")
    total = 64 + entries * 4 + sum(level_bytes[:levels])
    if total != payload_bytes: raise ValueError("payload size mismatch")
    return {"width": w, "height": h, "tbw": tbw, "format": fmt, "levels": levels,
            "entries": entries, "levelBytes": list(level_bytes[:levels]),
            "paletteBytes": entries * 4, "payloadBytes": payload_bytes}


def parse_texture(data):
    kind, payload_bytes = parse_header(data)
    if kind != KIND_TEXTURE: raise ValueError("not texture")
    return parse_texture_payload(data, HEADER.size, payload_bytes)


def parse_mesh(data):
    kind, payload_bytes = parse_header(data)
    if kind != KIND_MESH: raise ValueError("not mesh")
    payload = memoryview(data)[HEADER.size:]
    if len(payload) < 64: raise ValueError("short mesh payload")
    (vc, ic, flags, rsv, tc, mnx, mny, mnz, mxx, mxy, mxz, cx, cy, cz, rad, rsv2) = MESH_SUB.unpack_from(payload, 0)
    if rsv or any(rsv2): raise ValueError("reserved non-zero")
    if flags & 7 != 7: raise ValueError("flags missing attributes")
    if not 1 <= vc <= 65535 or ic <= 0 or ic % 3 or ic > 196605 or tc != ic // 3:
        raise ValueError("bad counts")
    def pad16(n): return (n + 15) & ~15
    pos_off = 64; nor_off = pos_off + pad16(vc * 12); uv_off = nor_off + pad16(vc * 12)
    idx_off = uv_off + pad16(vc * 8); end = idx_off + pad16(ic * 2)
    if end != payload_bytes: raise ValueError("payload size mismatch")
    return {"vertexCount": vc, "indexCount": ic, "triangleCount": tc,
            "payloadBytes": payload_bytes, "indexOffset": idx_off,
            "positionOffset": pos_off, "normalOffset": nor_off, "uvOffset": uv_off,
            "radius": rad}


def pack_audio_payload(channels, frame_count, pcm):
    if channels not in (1, 2): raise ValueError("bad channels")
    if frame_count <= 0 or frame_count % 64: raise ValueError("frameCount must be a positive multiple of 64")
    if len(pcm) != frame_count * channels * 2: raise ValueError("dataBytes mismatch")
    return AUDIO_SUB.pack(channels, 16, 0, 44100, frame_count, len(pcm)) + bytes(pcm)


def parse_audio_payload(payload):
    if len(payload) < 16: raise ValueError("short audio payload")
    ch, bits, rsv, rate, frames, data_bytes = AUDIO_SUB.unpack_from(payload, 0)
    if ch not in (1, 2): raise ValueError("bad channels")
    if bits != 16: raise ValueError("bad bitsPerSample")
    if rsv != 0: raise ValueError("reserved non-zero")
    if rate != 44100: raise ValueError("bad sampleRate")
    if frames == 0 or frames % 64: raise ValueError("bad frameCount")
    if data_bytes != frames * ch * 2: raise ValueError("bad dataBytes")
    if len(payload) != 16 + data_bytes: raise ValueError("payload size mismatch")
    return {"channels": ch, "bitsPerSample": bits, "sampleRate": rate,
            "frameCount": frames, "dataBytes": data_bytes, "payloadBytes": len(payload)}


def parse_audio(data):
    kind, payload_bytes = parse_header(data)
    if kind != KIND_AUDIO: raise ValueError("not audio")
    return parse_audio_payload(memoryview(data)[HEADER.size:])


def pack_font_payload(base_size, glyph_padding, atlas_payload, glyphs):
    if not 1 <= base_size <= 128: raise ValueError("bad baseSize")
    if not 1 <= len(glyphs) <= 512: raise ValueError("bad glyphCount")
    if not 0 <= glyph_padding <= 16: raise ValueError("bad glyphPadding")
    if len(atlas_payload) % 16: raise ValueError("atlasBytes not aligned")
    glyphs = sorted(glyphs, key=lambda g: g[0])
    values = [g[0] for g in glyphs]
    if len(set(values)) != len(values): raise ValueError("duplicate glyph values")
    glyphs_off = 32 + len(atlas_payload)
    table = b"".join(GLYPH_ENTRY.pack(*g) for g in glyphs)
    payload = FONT_SUB.pack(base_size, len(glyphs), glyph_padding, 0, 32, len(atlas_payload),
                            glyphs_off, 0, b"\0" * 8) + bytes(atlas_payload) + table
    if len(payload) % 16:
        payload += b"\0" * (16 - len(payload) % 16)
    return payload


def parse_font_payload(payload):
    if len(payload) < 32: raise ValueError("short font payload")
    base, count, pad, rsv, atlas_off, atlas_bytes, glyphs_off, rsv2, rsv3 = FONT_SUB.unpack_from(payload, 0)
    if not 1 <= base <= 128: raise ValueError("bad baseSize")
    if not 1 <= count <= 512: raise ValueError("bad glyphCount")
    if pad > 16: raise ValueError("bad glyphPadding")
    if rsv or rsv2 or any(rsv3): raise ValueError("reserved non-zero")
    if atlas_off != 32: raise ValueError("bad atlasOffset")
    if atlas_bytes == 0 or (atlas_bytes % 16): raise ValueError("bad atlasBytes")
    if glyphs_off % 16: raise ValueError("glyphsOffset not aligned")
    if glyphs_off != atlas_off + atlas_bytes: raise ValueError("glyphsOffset mismatch")
    end = glyphs_off + count * 32
    if len(payload) != ((end + 15) & ~15) or end > len(payload):
        raise ValueError("bad glyph table bounds")
    atlas = parse_texture_payload(payload, atlas_off, atlas_bytes)
    glyphs = []
    prev = None
    for i in range(count):
        g = GLYPH_ENTRY.unpack_from(payload, glyphs_off + i * 32)
        value, ox, oy, adv, rx, ry, rw, rh = g
        if prev is not None and value <= prev: raise ValueError("glyphs not strictly sorted")
        prev = value
        if rx < 0 or ry < 0 or rw < 0 or rh < 0:
            raise ValueError("bad glyph rectangle")
        if rx + rw > atlas["width"] or ry + rh > atlas["height"]:
            raise ValueError("glyph rectangle outside atlas")
        glyphs.append({"value": value, "offsetX": ox, "offsetY": oy, "advanceX": adv,
                       "recX": rx, "recY": ry, "recW": rw, "recH": rh})
    return {"baseSize": base, "glyphCount": count, "glyphPadding": pad,
            "atlasOffset": atlas_off, "atlasBytes": atlas_bytes,
            "glyphsOffset": glyphs_off, "atlas": atlas, "glyphs": glyphs,
            "payloadBytes": len(payload)}


def parse_font(data):
    kind, payload_bytes = parse_header(data)
    if kind != KIND_FONT: raise ValueError("not font")
    return parse_font_payload(memoryview(data)[HEADER.size:])


def pack_tilemap_payload(map_w, map_h, tile_w, tile_h, layer_count, tileset_columns,
                         tileset_first_gid, tileset_name, tiles):
    if not 1 <= map_w <= 256 or not 1 <= map_h <= 256: raise ValueError("bad map dimensions")
    if not 8 <= tile_w <= 64 or not 8 <= tile_h <= 64: raise ValueError("bad tile size")
    if not 1 <= layer_count <= 8: raise ValueError("bad layerCount")
    if not 1 <= tileset_columns <= 256: raise ValueError("bad tilesetColumns")
    if not 1 <= tileset_first_gid <= 65535: raise ValueError("bad tilesetFirstGid")
    if len(tiles) != layer_count * map_w * map_h: raise ValueError("tile data length mismatch")
    name = str(tileset_name or "").encode("utf-8")[:15]
    name = name + b"\0" * (16 - len(name))
    data = struct.pack("<%dH" % len(tiles), *[int(t) & 0xFFFF for t in tiles])
    payload = TILE_SUB.pack(map_w, map_h, tile_w, tile_h, layer_count, tileset_columns,
                            tileset_first_gid, 0, name) + data
    if len(payload) % 16:
        payload += b"\0" * (16 - len(payload) % 16)
    return payload


def parse_tilemap_payload(payload):
    if len(payload) < 32: raise ValueError("short tilemap payload")
    (mw, mh, tw, th, lc, cols, first_gid, flags, name) = TILE_SUB.unpack_from(payload, 0)
    if not 1 <= mw <= 256 or not 1 <= mh <= 256: raise ValueError("bad map dimensions")
    if not 8 <= tw <= 64 or not 8 <= th <= 64: raise ValueError("bad tile size")
    if not 1 <= lc <= 8: raise ValueError("bad layerCount")
    if not 1 <= cols <= 256: raise ValueError("bad tilesetColumns")
    if not 1 <= first_gid <= 65535: raise ValueError("bad tilesetFirstGid")
    if flags != 0: raise ValueError("reserved non-zero")
    nz = name.find(b"\0")
    if nz == -1: nz = len(name)
    if any(name[nz:]): raise ValueError("name padding non-zero")
    data_bytes = lc * mw * mh * 2
    if len(payload) != ((32 + data_bytes + 15) & ~15): raise ValueError("payload size mismatch")
    pad = payload[32 + data_bytes:]
    if any(pad): raise ValueError("padding non-zero")
    tiles = struct.unpack_from("<%dH" % (lc * mw * mh), payload, 32)
    for t in tiles:
        if t != 0 and t < first_gid: raise ValueError("tile id below firstgid")
    return {"mapWidth": mw, "mapHeight": mh, "tileWidth": tw, "tileHeight": th,
            "layerCount": lc, "tilesetColumns": cols, "tilesetFirstGid": first_gid,
            "tilesetName": name[:nz].decode("utf-8", "replace"),
            "tileCount": len(tiles), "payloadBytes": len(payload), "tiles": list(tiles)}


def parse_tilemap(data):
    kind, payload_bytes = parse_header(data)
    if kind != KIND_TILEMAP: raise ValueError("not tilemap")
    if struct.unpack_from("<H", data, 8)[0] != 1: raise ValueError("tilemap requires v1")
    return parse_tilemap_payload(memoryview(data)[HEADER.size:])


def pack_model_payload(meshes, materials, textures):
    """meshes: [{vertices,normals,uvs,indices,material}]. materials: [{r,g,b,a,texture,alphaMode,alphaCutoff}].
    textures: list of nested §2 texture payload bytes."""
    if not 1 <= len(meshes) <= 32: raise ValueError("bad meshCount")
    if not 1 <= len(materials) <= 16: raise ValueError("bad materialCount")
    if not 0 <= len(textures) <= 16: raise ValueError("bad textureCount")
    mesh_table_off = 64
    mat_table_off = mesh_table_off + len(meshes) * 32
    tex_table_off = mat_table_off + len(materials) * 32
    data_off = (tex_table_off + len(textures) * 16 + 15) & ~15
    tex_entries = []
    data = bytearray()
    for tb in textures:
        if len(tb) % 16: raise ValueError("texture payload not aligned")
        tex_entries.append(MODEL_TEXTURE.pack(data_off + len(data), len(tb), 0, 0))
        data += tb
    mesh_entries = []
    for m in meshes:
        vc = len(m["vertices"]); ic = len(m["indices"])
        if not 1 <= vc <= 65535 or ic <= 0 or ic % 3 or ic > 196605: raise ValueError("bad mesh counts")
        if m["material"] >= len(materials) or m["material"] < 0: raise ValueError("bad material index")
        mesh_entries.append(MODEL_MESH.pack(vc, ic, 7, m["material"], 0, 0, 0, 0, 0, 0))
        pos = b"".join(struct.pack("<3f", *p) for p in m["vertices"])
        nor = b"".join(struct.pack("<3f", *n) for n in m["normals"])
        uv = b"".join(struct.pack("<2f", *u) for u in m["uvs"])
        idx = struct.pack("<%dH" % ic, *m["indices"])
        for b in (pos, nor, uv, idx):
            if len(b) % 16: b += b"\0" * (16 - len(b) % 16)
            data += b
    if data_off + len(data) > 0xFFFFFFFF: raise ValueError("model too large")
    mat_entries = []
    for m in materials:
        if m["texture"] < -1 or m["texture"] >= len(textures): raise ValueError("bad texture index")
        if m["alphaMode"] not in (0, 1, 2): raise ValueError("bad alphaMode")
        mat_entries.append(MODEL_MATERIAL.pack(m["r"], m["g"], m["b"], m["a"], m["texture"],
                                               m["alphaMode"], 0, m["alphaCutoff"], b"\0" * 12))
    pad = data_off - (tex_table_off + len(textures) * 16)
    header = MODEL_SUB.pack(0, len(meshes), len(materials), len(textures), 0,
                            mesh_table_off, mat_table_off, tex_table_off, data_off, 0, b"\0" * 32)
    return header + b"".join(mesh_entries) + b"".join(mat_entries) + b"".join(tex_entries) + b"\0" * pad + bytes(data)


def parse_model_payload(payload):
    if len(payload) < 64: raise ValueError("short model payload")
    (flags, mc, matc, tc, rsv, mesh_off, mat_off, tex_off, data_off, rsv2, rsv32) = MODEL_SUB.unpack_from(payload, 0)
    if flags or rsv or rsv2 or any(rsv32): raise ValueError("reserved non-zero")
    if not 1 <= mc <= 32: raise ValueError("bad meshCount")
    if not 1 <= matc <= 16: raise ValueError("bad materialCount")
    if not 0 <= tc <= 16: raise ValueError("bad textureCount")
    if mesh_off != 64: raise ValueError("bad meshTableOffset")
    if mat_off != 64 + mc * 32: raise ValueError("bad materialTableOffset")
    if tex_off != mat_off + matc * 32: raise ValueError("bad textureTableOffset")
    if data_off != ((tex_off + tc * 16 + 15) & ~15): raise ValueError("bad dataOffset")
    if any(payload[tex_off + tc * 16:data_off]): raise ValueError("padding non-zero")
    for i in range(mc):
        (vc, ic, fl, mi, r0, r1, r2, r3, r4, r5) = MODEL_MESH.unpack_from(payload, mesh_off + i * 32)
        if fl != 7: raise ValueError("mesh flags missing attributes")
        if not 1 <= vc <= 65535 or ic <= 0 or ic % 3 or ic > 196605: raise ValueError("bad mesh counts")
        if mi >= matc: raise ValueError("bad mesh material index")
        if r0 or r1 or r2 or r3 or r4 or r5: raise ValueError("mesh reserved non-zero")
    materials = []
    for i in range(matc):
        (r, g, b, a, ti, alpha_mode, r0, cutoff, rsv12) = MODEL_MATERIAL.unpack_from(payload, mat_off + i * 32)
        if ti < -1 or ti >= tc: raise ValueError("bad material texture index")
        if alpha_mode not in (0, 1, 2): raise ValueError("bad alphaMode")
        if r0 or any(rsv12): raise ValueError("material reserved non-zero")
        if not math.isfinite(cutoff) or cutoff < 0.0 or cutoff > 1.0: raise ValueError("bad alphaCutoff")
        materials.append({"r": r, "g": g, "b": b, "a": a, "texture": ti,
                          "alphaMode": alpha_mode, "alphaCutoff": cutoff})
    textures = []
    cursor = data_off
    for i in range(tc):
        off, nbytes, r0, r1 = MODEL_TEXTURE.unpack_from(payload, tex_off + i * 16)
        if r0 or r1: raise ValueError("texture reserved non-zero")
        if off != cursor or off % 16 or nbytes < 64 or nbytes % 16:
            raise ValueError("bad texture entry")
        if off + nbytes > len(payload): raise ValueError("texture outside payload")
        info = parse_texture_payload(payload, off, nbytes)
        textures.append({"offset": off, "bytes": nbytes, "atlas": info})
        cursor += nbytes
    meshes = []
    for i in range(mc):
        (vc, ic, fl, mi, r0, r1, r2, r3, r4, r5) = MODEL_MESH.unpack_from(payload, mesh_off + i * 32)
        def p16(n): return (n + 15) & ~15
        pos_off = cursor
        nor_off = pos_off + p16(vc * 12)
        uv_off = nor_off + p16(vc * 12)
        idx_off = uv_off + p16(vc * 8)
        end = idx_off + p16(ic * 2)
        if end > len(payload): raise ValueError("mesh data outside payload")
        idx = struct.unpack_from("<%dH" % ic, payload, idx_off)
        if any(v >= vc for v in idx): raise ValueError("index out of range")
        meshes.append({"vertexCount": vc, "indexCount": ic, "material": mi,
                       "positionOffset": pos_off, "normalOffset": nor_off,
                       "uvOffset": uv_off, "indexOffset": idx_off})
        cursor = end
    if cursor != len(payload): raise ValueError("payload size mismatch")
    return {"meshCount": mc, "materialCount": matc, "textureCount": tc,
            "meshes": meshes, "materials": materials, "textures": textures,
            "payloadBytes": len(payload)}


def parse_model(data):
    kind, payload_bytes = parse_header(data)
    if kind != KIND_MODEL: raise ValueError("not model")
    if struct.unpack_from("<H", data, 8)[0] != 2: raise ValueError("model requires v2")
    return parse_model_payload(memoryview(data)[HEADER.size:])


def parse_any(data):
    kind, _ = parse_header(data)
    if kind == KIND_TEXTURE: return "texture", parse_texture(data)
    if kind == KIND_MESH: return "mesh", parse_mesh(data)
    if kind == KIND_AUDIO: return "audio", parse_audio(data)
    if kind == KIND_TILEMAP: return "tilemap", parse_tilemap(data)
    if kind == KIND_FONT: return "font", parse_font(data)
    return "model", parse_model(data)
