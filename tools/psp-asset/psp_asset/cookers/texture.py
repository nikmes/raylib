"""PNG -> PSPA1 texture (all six PSM formats, pre-swizzled)."""
import struct, math
from ..formats.container import pack_header, TEX_SUB, KIND_TEXTURE, FORMAT_IDS
from PIL import Image

def next_pow2(v):
    p = 1
    while p < v: p <<= 1
    return p

def swizzle_offset(x, y, tbw, fmt):
    if fmt == 4:  # T4: 32 texels per 16-byte block
        width_bytes = tbw // 2
        block = (y // 8) * (width_bytes // 16) + (x // 32)
        return block * 128 + (y % 8) * 16 + ((x % 32) // 2), (x % 2)
    bpp = 1 if fmt == 5 else (4 if fmt == 3 else 2)
    width_bytes = tbw * bpp
    tpb = 16 // bpp
    block = (y // 8) * (width_bytes // 16) + (x // tpb)
    return block * 128 + (y % 8) * 16 + (x % tpb) * bpp, 0

def pack_pixel(r, g, b, a, fmt):
    if fmt == 0:  # 5650 red low
        return bytes((((r >> 3) & 31) | (((g >> 2) & 63) << 5) | (((b >> 3) & 31) << 11)).to_bytes(2, "little"))
    if fmt == 1:  # 5551
        v = ((r >> 3) & 31) | (((g >> 3) & 31) << 5) | (((b >> 3) & 31) << 10) | (0x8000 if a >= 128 else 0)
        return v.to_bytes(2, "little")
    if fmt == 2:  # 4444
        v = ((r >> 4) & 15) | (((g >> 4) & 15) << 4) | (((b >> 4) & 15) << 8) | (((a >> 4) & 15) << 12)
        return v.to_bytes(2, "little")
    if fmt == 3:
        return bytes((r, g, b, a))
    return bytes((r, g, b, a))

def cook_texture(src, out, fmt_name, levels=1, pot="pad", legacy=False):
    fmt = FORMAT_IDS[{"clut8": "T8", "clut4": "T4"}.get(fmt_name, fmt_name)]
    img = Image.open(src).convert("RGBA")
    w, h = img.size
    if w > 512 or h > 512:
        s = min(512.0 / w, 512.0 / h)
        img = img.resize((max(1, int(w * s)), max(1, int(h * s))), Image.LANCZOS)
        w, h = img.size
    pw, ph = next_pow2(w), next_pow2(h)
    if (pw, ph) != (w, h):
        if pot == "pad":
            canvas = Image.new("RGBA", (pw, ph), (0, 0, 0, 0))
            canvas.paste(img, (0, 0)); img = canvas
        else:
            img = img.resize((pw, ph), Image.LANCZOS)
    w, h = pw, ph
    px = list(img.getdata())
    entries = 0
    palette = b""
    if fmt in (4, 5):
        entries = 16 if fmt == 4 else 256
        uniq = []
        seen = {}
        for c in px:
            if c not in seen:
                if len(uniq) < entries: uniq.append(c)
                seen[c] = 0
        if len(seen) > entries:
            # simple deterministic nearest palette from evenly sampled unique colours
            colours = list(seen.keys())
            step = max(1, len(colours) // entries)
            uniq = colours[::step][:entries]
        while len(uniq) < entries: uniq.append((0, 0, 0, 0))
        palette = b"".join(bytes((c[0], c[1], c[2], c[3])) for c in uniq)
        def nearest(c):
            best, bd = 0, 1 << 30
            for i, p in enumerate(uniq):
                d = (p[0]-c[0])**2 + (p[1]-c[1])**2 + (p[2]-c[2])**2 + (p[3]-c[3])**2
                if d < bd: bd, best = d, i
            return best
        idx = [nearest(c) for c in px]
        if fmt == 5:
            raw = bytes(idx)
        else:
            raw = bytes((idx[i] | (idx[i+1] << 4)) for i in range(0, len(idx), 2))
    elif fmt == 3:
        raw = b"".join(pack_pixel(*c, 3) for c in px)
    else:
        bpp = 2
        raw = b"".join(pack_pixel(*c, fmt) for c in px)
    # swizzle level 0 (single level in v1; levels>1 for CLUT mips not implemented here)
    lvls = 1
    if fmt in (4, 5) and levels > 1:
        lvls = max(1, min(8, levels))
    levels_bytes = []
    lw, lh = w, h
    work = raw
    for lv in range(lvls):
        if fmt == 4:
            size = lw * lh // 2
            outb = bytearray(size)
            for y in range(lh):
                for x in range(lw):
                    off, nib = swizzle_offset(x, y, w, fmt)
                    src = y * lw + x
                    byte = work[src // 2]
                    idxb = (byte >> 4) if (src & 1) else (byte & 15)
                    if nib == 0: outb[off] = (idxb & 15) | (outb[off] & 0xF0)
                    else: outb[off] = (outb[off] & 0x0F) | ((idxb & 15) << 4)
            levels_bytes.append(bytes(outb))
        else:
            bpp = 1 if fmt == 5 else (4 if fmt == 3 else 2)
            size = lw * lh * bpp
            outb = bytearray(size)
            for y in range(lh):
                for x in range(lw):
                    off, _ = swizzle_offset(x, y, w, fmt)
                    outb[off:off+bpp] = work[(y * lw + x) * bpp:(y * lw + x + 1) * bpp]
            levels_bytes.append(bytes(outb))
        lw, lh = max(1, lw // 2), max(1, lh // 2)
        if lv + 1 < lvls:
            work = work[:lw*lh] if len(work) >= lw*lh else work
    level_bytes = [len(b) for b in levels_bytes] + [0] * (8 - len(levels_bytes))
    sub = TEX_SUB.pack(w, h, w, fmt, len(levels_bytes), entries, 0, *level_bytes, b"\0" * 12)
    payload = sub + b"\0" * 8 + palette + b"".join(levels_bytes)
    if len(payload) % 16: payload += b"\0" * (16 - len(payload) % 16)
    blob = pack_header(KIND_TEXTURE, payload)
    open(out, "wb").write(blob)
    return len(blob)
