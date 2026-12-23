"""PSPA1 v1 container header/validation helpers."""
import struct
MAGIC = b"PSPA1\0\0\0"
HEADER = struct.Struct("<8sHBB I 16s")
TEX_SUB = struct.Struct("<HHHBBHH8I12s")
MESH_SUB = struct.Struct("<IIHH I 3f 3f 3f f 8s")
KIND_TEXTURE, KIND_MESH = 1, 2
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
    if kind not in (KIND_TEXTURE, KIND_MESH): raise ValueError("bad kind")
    if flags != 0: raise ValueError("bad flags")
    if any(reserved): raise ValueError("reserved non-zero")
    if payload_bytes % 16 != 0 or len(data) != HEADER.size + payload_bytes:
        raise ValueError("bad payload length")
    return kind, payload_bytes

def parse_texture(data):
    kind, payload_bytes = parse_header(data)
    if kind != KIND_TEXTURE: raise ValueError("not texture")
    payload = memoryview(data)[HEADER.size:]
    if len(payload) < 64: raise ValueError("short texture payload")
    (w, h, tbw, fmt, levels, entries, rsv, *level_bytes, rsv2) = TEX_SUB.unpack_from(payload, 0)
    if rsv or any(rsv2): raise ValueError("reserved non-zero")
    if fmt not in PSM_NAMES: raise ValueError("bad format")
    if w < 8 or h < 8 or w > 512 or h > 512 or (w & (w-1)) or (h & (h-1)) or tbw != w:
        raise ValueError("bad dimensions")
    if fmt in (4, 5):
        if not 1 <= levels <= 8: raise ValueError("bad levels")
        if entries != (16 if fmt == 4 else 256): raise ValueError("bad entries")
    else:
        if levels != 1 or entries != 0: raise ValueError("bad levels/entries")
    if any(level_bytes[levels:]): raise ValueError("unused levelBytes non-zero")
    total = 64 + entries * 4 + sum(level_bytes[:levels])
    if total > payload_bytes: raise ValueError("payload too short")
    return {"width": w, "height": h, "tbw": tbw, "format": fmt, "levels": levels,
            "entries": entries, "levelBytes": list(level_bytes[:levels]),
            "paletteBytes": entries * 4, "payloadBytes": payload_bytes}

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
    if end > payload_bytes: raise ValueError("payload too short")
    return {"vertexCount": vc, "indexCount": ic, "triangleCount": tc,
            "payloadBytes": payload_bytes, "indexOffset": idx_off,
            "positionOffset": pos_off, "normalOffset": nor_off, "uvOffset": uv_off,
            "radius": rad}
