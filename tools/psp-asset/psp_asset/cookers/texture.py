"""PNG -> PSPA1 texture (all six PSM formats, pre-swizzled)."""
import struct, sys
from ..formats.container import pack_header, TEX_SUB, KIND_TEXTURE, FORMAT_IDS
from PIL import Image

PSPTCK1_MAGIC = b"PSPTCK1\x00"


def next_pow2(v):
    p = 1
    while p < v:
        p <<= 1
    return p


def swizzle_offset(x, y, tbw, fmt):
    if fmt == 4:  # T4: 32 texels per 16-byte block
        width_bytes = tbw // 2
        block = (y // 8) * (width_bytes // 16) + (x // 32)
        return block * 128 + (y % 8) * 16 + ((x % 32) // 2), (x % 2)
    bpp = 1 if fmt == 5 else (4 if fmt == 3 else 2)
    width_bytes = tbw * bpp
    texels_per_block = 16 // bpp
    block = (y // 8) * (width_bytes // 16) + (x // texels_per_block)
    return block * 128 + (y % 8) * 16 + (x % texels_per_block) * bpp, 0


def pack_pixel(r, g, b, a, fmt):
    if fmt == 0:  # 5650 red low
        return (((r >> 3) & 31) | (((g >> 2) & 63) << 5) | (((b >> 3) & 31) << 11)).to_bytes(2, "little")
    if fmt == 1:  # 5551
        v = ((r >> 3) & 31) | (((g >> 3) & 31) << 5) | (((b >> 3) & 31) << 10) | (0x8000 if a >= 128 else 0)
        return v.to_bytes(2, "little")
    if fmt == 2:  # 4444
        v = ((r >> 4) & 15) | (((g >> 4) & 15) << 4) | (((b >> 4) & 15) << 8) | (((a >> 4) & 15) << 12)
        return v.to_bytes(2, "little")
    return bytes((r, g, b, a))


def swizzle_level(raw, w, h, tbw, fmt):
    if fmt == 4:
        if w < 32:
            return raw
        out = bytearray(w * h // 2)
        for y in range(h):
            for x in range(w):
                off, nib = swizzle_offset(x, y, tbw, fmt)
                src = y * w + x
                byte = raw[src // 2]
                idx = (byte >> 4) if (src & 1) else (byte & 15)
                if nib == 0:
                    out[off] = (idx & 15) | (out[off] & 0xF0)
                else:
                    out[off] = (out[off] & 0x0F) | ((idx & 15) << 4)
        return bytes(out)
    bpp = 1 if fmt == 5 else (4 if fmt == 3 else 2)
    texels_per_block = 16 // bpp
    if w < texels_per_block:
        return raw
    out = bytearray(w * h * bpp)
    for y in range(h):
        for x in range(w):
            off, _ = swizzle_offset(x, y, tbw, fmt)
            src = (y * w + x) * bpp
            out[off:off + bpp] = raw[src:src + bpp]
    return bytes(out)


def mip_chain(img, levels):
    out = [img]
    while len(out) < levels and min(out[-1].size) > 1:
        w, h = out[-1].size
        out.append(out[-1].resize((max(1, w // 2), max(1, h // 2)), Image.BOX))
    return out


def build_clut(img, entries):
    rgba = img.convert("RGBA")
    colors = list(dict.fromkeys(rgba.getdata()))
    if len(colors) <= entries:
        pal = colors + [(0, 0, 0, 0)] * (entries - len(colors))
        palette = b"".join(bytes(c) for c in pal)
        return palette, True, {c: i for i, c in enumerate(colors)}, colors, None

    p = img.convert("RGB").quantize(colors=entries, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    raw_pal = p.getpalette() or []
    pal = []
    for i in range(entries):
        if (i * 3 + 2) < len(raw_pal):
            pal.append((raw_pal[i * 3], raw_pal[i * 3 + 1], raw_pal[i * 3 + 2], 255))
        else:
            pal.append((0, 0, 0, 255))
    palette = b"".join(bytes(c) for c in pal)
    pal_img = Image.new("P", (1, 1))
    pal_img.putpalette(raw_pal)
    return palette, False, None, pal, pal_img


def encode_clut(lv, entries, exact, exact_map, colors, pal_img):
    if exact:
        nearest = {}
        out = bytearray()
        for c in lv.convert("RGBA").getdata():
            v = exact_map.get(c)
            if v is None:
                v = nearest.get(c)
                if v is None:
                    v = min(range(len(colors)),
                            key=lambda k: sum((colors[k][j] - c[j]) ** 2 for j in range(4)))
                    nearest[c] = v
            out.append(v)
        return bytes(out)
    q = lv.convert("RGB").quantize(palette=pal_img, dither=Image.Dither.NONE)
    if q.size != lv.size:
        q = q.resize(lv.size, Image.NEAREST)
    return q.tobytes()


def cook_pixels(img, fmt_name, levels=1):
    """img must be POT RGBA. Returns (payload, fmt_id, w, h, entries, level_blobs, palette)."""
    fmt = FORMAT_IDS[{"clut8": "T8", "clut4": "T4"}.get(fmt_name, fmt_name)]
    w, h = img.size
    entries = 0
    palette = b""
    clamp_levels = 1 if fmt not in (4, 5) else max(1, min(8, levels))
    chain = mip_chain(img, clamp_levels)
    if fmt in (4, 5):
        entries = 16 if fmt == 4 else 256
        palette, exact, exact_map, colors, pal_img = build_clut(img, entries)

    level_blobs = []
    for lv in chain:
        lw, lh = lv.size
        if fmt == 4:
            idx = encode_clut(lv, entries, exact, exact_map, colors, pal_img)
            raw = bytes((idx[i] | ((idx[i + 1] if i + 1 < len(idx) else 0) << 4))
                        for i in range(0, len(idx), 2))
        elif fmt == 5:
            raw = encode_clut(lv, entries, exact, exact_map, colors, pal_img)
        else:
            raw = b"".join(pack_pixel(*c, fmt) for c in lv.convert("RGBA").getdata())
        blob = swizzle_level(raw, lw, lh, lw, fmt)
        if len(blob) % 16:
            blob += b"\0" * (16 - len(blob) % 16)
        level_blobs.append(blob)

    level_bytes = [len(b) for b in level_blobs] + [0] * (8 - len(level_blobs))
    sub = TEX_SUB.pack(w, h, w, fmt, len(level_blobs), entries, 0, *level_bytes, b"\0" * 12)
    payload = sub + b"\0" * 8 + palette + b"".join(level_blobs)
    if len(payload) % 16:
        payload += b"\0" * (16 - len(payload) % 16)
    return payload, fmt, w, h, entries, level_blobs, palette


def build_texture_payload(img, fmt_name="8888", levels=1):
    """Build a §2 texture payload from an RGBA PIL image (POT, <=512)."""
    payload, _, _, _, _, _, _ = cook_pixels(img, fmt_name, levels)
    return payload


def cook_texture(src, out, fmt_name, levels=1, pot="pad", legacy=False, warn=True):
    fmt_key = {"clut8": "T8", "clut4": "T4"}.get(fmt_name, fmt_name)
    if fmt_key not in FORMAT_IDS:
        raise ValueError("unknown texture format %r" % fmt_name)
    if pot not in ("pad", "resize"):
        raise ValueError("pot mode must be pad or resize")
    fmt_id = FORMAT_IDS[fmt_key]
    if legacy and fmt_id not in (4, 5):
        raise ValueError("--legacy-psptck1 requires clut8 or clut4")

    img = Image.open(src).convert("RGBA")
    w, h = img.size
    if w > 512 or h > 512:
        s = min(512.0 / w, 512.0 / h)
        if warn:
            print("WARNING: %s: %dx%d exceeds 512, downsampled to fit" % (src, w, h), file=sys.stderr)
        img = img.resize((max(1, int(w * s)), max(1, int(h * s))), Image.LANCZOS)
        w, h = img.size
    pw, ph = next_pow2(w), next_pow2(h)
    if (pw, ph) != (w, h):
        if pot == "pad":
            canvas = Image.new("RGBA", (pw, ph), (0, 0, 0, 0))
            canvas.paste(img, (0, 0))
            img = canvas
        else:
            img = img.resize((pw, ph), Image.LANCZOS)

    payload, fmt, w, h, entries, level_blobs, palette = cook_pixels(img, fmt_name, levels)

    if legacy:
        level_bytes = [len(b) for b in level_blobs] + [0] * (8 - len(level_blobs))
        header = PSPTCK1_MAGIC + struct.pack("<BBHHHH", fmt, len(level_blobs), entries, w, h, w)
        header += struct.pack("<8I", *level_bytes)
        blob = header + palette + b"".join(level_blobs)
    else:
        blob = pack_header(KIND_TEXTURE, payload)
    with open(out, "wb") as f:
        f.write(blob)
    return len(blob)
