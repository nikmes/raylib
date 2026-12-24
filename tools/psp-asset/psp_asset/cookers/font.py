"""TTF/OTF -> PSPA1 kind 5 bitmap font (sorted glyph table + nested swizzled atlas)."""
import sys
from PIL import Image, ImageFont
from ..formats.container import pack_header, pack_font_payload, KIND_FONT
from .texture import build_texture_payload

MAX_ATLAS = 512


def parse_charset(spec):
    if spec is None or spec == "" or spec == "ascii":
        return list(range(32, 127))
    cps = set()
    for tok in str(spec).split(","):
        tok = tok.strip()
        if not tok:
            continue
        if "-" in tok:
            a, b = tok.split("-", 1)
            a, b = int(a, 0), int(b, 0)
            if b < a:
                raise ValueError("bad charset range %r" % tok)
            cps.update(range(a, b + 1))
        else:
            cps.add(int(tok, 0))
    if not cps:
        raise ValueError("empty charset")
    out = sorted(cps)
    if len(out) > 512:
        raise ValueError("charset has %d codepoints (max 512)" % len(out))
    if any(cp < 0 or cp > 0x10FFFF for cp in out):
        raise ValueError("bad codepoint in charset")
    return out


def pack_glyphs(cells, size_w, size_h, codepoints=None):
    """Shelf-pack cells (value,w,h) into a size_w x size_h POT atlas."""
    placed = {}
    order = sorted(cells, key=lambda c: (-c[2], c[0]))
    x = y = row_h = 0
    for c in order:
        value, w, h = c[0], c[1], c[2]
        if w > size_w or h > size_h:
            return None
        if x + w > size_w:
            x = 0
            y += row_h
            row_h = 0
        if y + h > size_h:
            return None
        placed[value] = (x, y)
        x += w
        if h > row_h:
            row_h = h
    return placed


def cook_font(src, out, size=32, padding=4, charset="ascii", fmt_name="8888"):
    if not 1 <= size <= 128:
        raise ValueError("font size must be 1..128")
    if not 0 <= padding <= 16:
        raise ValueError("padding must be 0..16")
    codepoints = parse_charset(charset)
    if len(codepoints) > 512:
        raise ValueError("too many codepoints (max 512)")

    font = ImageFont.truetype(src, size)
    ascent, descent = font.getmetrics()

    raws = []
    for cp in codepoints:
        ch = chr(cp)
        try:
            mask, (ox, oy) = font.getmask2(ch, mode="L", anchor="ls")
            mw, mh = mask.size
            mbytes = Image.Image()._new(mask).tobytes() if (mw > 0 and mh > 0) else b""
            adv = int(round(font.getlength(ch)))
        except Exception:
            mw = mh = 0
            mbytes = b""
            ox, oy = 0, 0
            adv = 0
        if mw < 0 or mh < 0:
            mw = mh = 0
            mbytes = b""
        raws.append({"value": cp, "ox": int(ox), "oy": ascent + int(oy),
                     "mw": mw, "mh": mh, "mask": mbytes, "advanceX": max(0, adv)})

    cells = []
    for g in raws:
        w = g["mw"] + (2 * padding if g["mw"] > 0 and g["mh"] > 0 else 0)
        h = g["mh"] + (2 * padding if g["mw"] > 0 and g["mh"] > 0 else 0)
        cells.append((g["value"], w, h))

    chosen = None
    placed = None
    for cw, ch in ((64, 64), (128, 64), (64, 128), (128, 128), (256, 128), (128, 256),
                   (256, 256), (512, 128), (128, 512), (512, 256), (256, 512), (512, 512)):
        p = pack_glyphs(cells, cw, ch, codepoints)
        if p is not None:
            chosen, placed = (cw, ch), p
            break
    if chosen is None:
        raise ValueError("font atlas exceeds %dx%d; use fewer glyphs or a smaller size" % (MAX_ATLAS, MAX_ATLAS))

    alpha = Image.new("L", (chosen[0], chosen[1]), 0)
    glyph_tuples = []
    for g in raws:
        cx, cy = placed[g["value"]]
        w, h = g["mw"], g["mh"]
        if w > 0 and h > 0:
            px = cx + padding
            py = cy + padding
            mask_img = Image.frombytes("L", (w, h), g["mask"])
            alpha.paste(mask_img, (px, py))
            rec = (float(px), float(py), float(w), float(h))
        else:
            rec = (0.0, 0.0, 0.0, 0.0)
        glyph_tuples.append((g["value"], g["ox"], g["oy"], g["advanceX"],
                             rec[0], rec[1], rec[2], rec[3]))

    glyph_tuples.sort(key=lambda t: t[0])
    rgba = Image.new("RGBA", (chosen[0], chosen[1]), (255, 255, 255, 255))
    rgba.putalpha(alpha)
    atlas_payload = build_texture_payload(rgba, fmt_name, levels=1)
    payload = pack_font_payload(size, padding, atlas_payload, glyph_tuples)
    blob = pack_header(KIND_FONT, payload)
    with open(out, "wb") as f:
        f.write(blob)
    return len(blob)
