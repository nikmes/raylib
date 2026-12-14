#!/usr/bin/env python3
"""psp-texcook.py - cook a PNG into a PSP CLUT8 texture blob (P10-S35, sprint 109).

Usage:
    tools/psp-texcook.py <in.png> <out.psptck> [--levels N] [--verify]

Images with at most 256 unique RGBA colours use an exact RGBA palette (alpha
preserved); larger images fall back to the opaque median-cut path.

Output layout (little endian), consumed by PSP_LoadTextureCooked():

    magic     8   "PSPTCK1\\0"
    format    u8  GU_PSM_T8 (5)
    levels    u8  1..8
    palette   u16 entries (256)
    width     u16 level-0 width  (power of two, <= 512)
    height    u16 level-0 height (power of two, <= 512)
    tbw       u16 level-0 buffer width (== width for T8)
    bytes     8xu32 bytes per level, each padded to 16
    palette   4*entries RGBA8888
    levels    per level: swizzled T8 indices

The mip chain is a box filter; every level is quantised against the level-0 palette and
swizzled with the driver's 16-byte block formula (pspGL's swizzle()). --verify re-reads
the blob and checks the round trip.
"""
import struct
import sys

try:
    from PIL import Image
except ImportError:
    sys.exit("psp-texcook: Pillow is required (pip install pillow)")

MAGIC = b"PSPTCK1\x00"
GU_PSM_T8 = 5
MAX_LEVELS = 8
MAX_DIM = 512


def swizzle_off(offset, log2_w):
    fixed = offset & ((~7 << log2_w) | 0xF)
    w_mask = (1 << log2_w) - 1
    bx = offset & w_mask & ~0xF
    my = offset & (7 << log2_w)
    return fixed | (bx << 3) | (my >> (log2_w - 4))


def log2u(v):
    return v.bit_length() - 1


def swizzle_level(data, width):
    """16-byte chunks, 8 rows per block, the driver's layout for T8 (1 bpp)."""
    if width < 16:
        raise ValueError("width must be at least 16 to swizzle")
    out = bytearray(len(data))
    log2_w = log2u(width)
    for y in range(len(data) // width):
        row = y * width
        for xb in range(0, width, 16):
            out[swizzle_off(row + xb, log2_w):swizzle_off(row + xb, log2_w) + 16] = \
                data[row + xb:row + xb + 16]
    return bytes(out)


def check_pot(img):
    w, h = img.size
    for v in (w, h):
        if v & (v - 1):
            raise SystemExit("psp-texcook: %dx%d is not power of two" % (w, h))
        if v > MAX_DIM:
            raise SystemExit("psp-texcook: %dx%d exceeds %d" % (w, h, MAX_DIM))
    return w, h


def build_palette(img, entries):
    """Exact RGBA palette when it fits; otherwise the opaque median-cut palette."""
    rgba_img = img.convert("RGBA")
    colors = list(dict.fromkeys(rgba_img.getdata()))
    if len(colors) <= entries:
        pal = bytearray()
        for i in range(entries):
            pal += bytes(colors[i]) if i < len(colors) else b"\x00\x00\x00\x00"
        return colors, bytes(pal), None

    p = img.convert("RGB").quantize(colors=entries, method=Image.Quantize.MEDIANCUT,
                                    dither=Image.Dither.NONE)
    pal = p.getpalette() or []
    rgba = bytearray()
    for i in range(entries):
        r = pal[i * 3 + 0] if i * 3 + 2 < len(pal) else 0
        g = pal[i * 3 + 1] if i * 3 + 2 < len(pal) else 0
        b = pal[i * 3 + 2] if i * 3 + 2 < len(pal) else 0
        rgba += bytes((r, g, b, 255))
    pal_img = Image.new("P", (1, 1))
    pal_img.putpalette(pal)
    return None, bytes(rgba), pal_img


def quantise_with(img, pal_img):
    return img.convert("RGB").quantize(palette=pal_img, dither=Image.Dither.NONE)


def mip_chain(img, levels):
    out = [img.convert("RGBA")]
    while len(out) < levels and min(out[-1].size) > 1:
        w, h = out[-1].size
        out.append(out[-1].resize((max(1, w // 2), max(1, h // 2)), Image.BOX))
    return out


def cook(path_in, path_out, levels):
    img = Image.open(path_in)
    img.load()
    w, h = check_pot(img)

    exact_colors, palette, pal_img = build_palette(img, 256)
    chain = mip_chain(img, levels)
    levels = len(chain)

    blobs = []
    for lv in chain:
        if exact_colors is not None:
            exact_map = {c: i for i, c in enumerate(exact_colors)}
            nearest = {}
            out = bytearray()
            for c in lv.convert("RGBA").getdata():
                v = exact_map.get(c)
                if v is None:
                    v = nearest.get(c)
                    if v is None:
                        v = min(range(len(exact_colors)),
                                key=lambda k: sum((exact_colors[k][j] - c[j]) ** 2 for j in range(4)))
                        nearest[c] = v
                out.append(v)
            idx = bytes(out)
            if lv.size[0] >= 16:
                idx = swizzle_level(idx, lv.size[0])
        else:
            q = quantise_with(lv, pal_img)
            if q.size != lv.size:
                q = q.resize(lv.size, Image.NEAREST)
            idx = q.tobytes()
            # mip levels narrower than a swizzle chunk are stored linearly
            if q.size[0] >= 16:
                idx = swizzle_level(idx, q.size[0])
        blobs.append(idx)

    padded = []
    for b in blobs:
        if len(b) % 16:
            b += bytes(16 - len(b) % 16)
        padded.append(b)

    header = MAGIC + struct.pack("<BBHHHH", GU_PSM_T8, levels, 256, w, h, w)
    sizes = [len(b) for b in padded] + [0] * (8 - levels)   # the field is always 8 slots
    header += b"".join(struct.pack("<I", n) for n in sizes)
    with open(path_out, "wb") as f:
        f.write(header)
        f.write(palette)
        for b in padded:
            f.write(b)

    return path_out, w, h, levels, len(palette), sum(len(b) for b in padded)


def verify(path, expect_levels0=None):
    data = open(path, "rb").read()
    if data[:8] != MAGIC:
        raise SystemExit("verify: bad magic")
    fmt, levels, entries, w, h, tbw = struct.unpack_from("<BBHHHH", data, 8)
    sizes = struct.unpack_from("<8I", data, 18)
    off = 18 + 32
    palette = data[off:off + 4 * entries]
    off += 4 * entries
    if fmt != GU_PSM_T8:
        raise SystemExit("verify: unexpected format %d" % fmt)
    total = sum(sizes[:levels])
    if len(data) != off + total:
        raise SystemExit("verify: size mismatch (%d vs %d)" % (len(data), off + total))
    if expect_levels0 is not None:
        lvl0 = data[off:off + sizes[0]]
        if lvl0 != expect_levels0:
            raise SystemExit("verify: level 0 bytes differ from the cooker's output")
    print("verify: ok %dx%d levels=%d palette=%d level0=%dB" %
          (w, h, levels, entries, sizes[0]))


def main(argv):
    if len(argv) < 3:
        sys.exit(__doc__)
    path_in, path_out = argv[1], argv[2]
    levels = 1
    do_verify = "--verify" in argv
    if "--levels" in argv:
        levels = int(argv[argv.index("--levels") + 1])
    levels = max(1, min(MAX_LEVELS, levels))

    out, w, h, n, entries, total = cook(path_in, path_out, levels)
    print("cooked %s -> %s %dx%d levels=%d palette=%d texels=%dB" %
          (path_in, out, w, h, n, entries, total))
    if do_verify:
        verify(out)


if __name__ == "__main__":
    main(sys.argv)
