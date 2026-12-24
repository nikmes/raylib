"""PSPA1 v1 container header/validation helpers."""
import struct
MAGIC = b"PSPA1\0\0\0"
HEADER = struct.Struct("<8sHBB I 16s")
TEX_SUB = struct.Struct("<HHHBBHH8I12s")
MESH_SUB = struct.Struct("<IIHH I 3f 3f 3f f 8s")
AUDIO_SUB = struct.Struct("<BBHIII")
FONT_SUB = struct.Struct("<HHHHIIII8s")
GLYPH_ENTRY = struct.Struct("<iiii4f")
KIND_TEXTURE, KIND_MESH, KIND_AUDIO, KIND_FONT = 1, 2, 3, 5
PSM_NAMES = {0: "5650", 1: "5551", 2: "4444", 3: "8888", 4: "T4", 5: "T8"}
FORMAT_IDS = {v: k for k, v in PSM_NAMES.items()}


def pack_header(kind, payload, version=1, flags=0):
    return HEADER.pack(MAGIC, version, kind, flags, len(payload), b"\0" * 16) + payload


def parse_header(data):
    if len(data) < HEADER.size:
        raise ValueError("short header")
    magic, version, kind, flags, payload_bytes, reserved = HEADER.unpack_from(data, 0)
    if magic != MAGIC: raise ValueError("bad magic")
    if version != 1: raise ValueError("bad version")
    if kind not in (KIND_TEXTURE, KIND_MESH, KIND_AUDIO, KIND_FONT): raise ValueError("bad kind")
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


def parse_any(data):
    kind, _ = parse_header(data)
    if kind == KIND_TEXTURE: return "texture", parse_texture(data)
    if kind == KIND_MESH: return "mesh", parse_mesh(data)
    if kind == KIND_AUDIO: return "audio", parse_audio(data)
    return "font", parse_font(data)
