"""Tiled JSON orthogonal map -> PSPA1 v1 kind 4 tilemap (flat u16 tile IDs)."""
import json, os, sys
from ..formats.container import pack_header, pack_tilemap_payload, KIND_TILEMAP

MAX_LAYERS = 8
WARN_LAYERS = 4


def _warn(msg, warn):
    if warn:
        print("WARNING: " + msg, file=sys.stderr)


def cook_tilemap(src, out, strict_budget=False, warn=True):
    try:
        with open(src, "r", encoding="utf-8") as f:
            data = json.load(f)
    except (OSError, ValueError) as e:
        raise ValueError("cannot read Tiled JSON: %s" % e)
    if not isinstance(data, dict):
        raise ValueError("map JSON must be an object")
    if data.get("orientation", "orthogonal") != "orthogonal":
        raise ValueError("only orthogonal maps are supported")
    if data.get("infinite", False):
        raise ValueError("infinite/chunked maps are not supported")
    map_w = int(data.get("width", 0))
    map_h = int(data.get("height", 0))
    tile_w = int(data.get("tilewidth", 0))
    tile_h = int(data.get("tileheight", 0))
    if not 1 <= map_w <= 256 or not 1 <= map_h <= 256:
        raise ValueError("map dimensions %dx%d out of range (1..256)" % (map_w, map_h))
    if not 8 <= tile_w <= 64 or not 8 <= tile_h <= 64:
        raise ValueError("tile size %dx%d out of range (8..64)" % (tile_w, tile_h))

    tilesets = data.get("tilesets", [])
    if not isinstance(tilesets, list) or len(tilesets) == 0:
        raise ValueError("map has no tileset")
    if len(tilesets) > 1:
        raise ValueError("multiple tilesets are not supported in v1 (got %d)" % len(tilesets))
    ts = tilesets[0]
    if not isinstance(ts, dict):
        raise ValueError("bad tileset entry")
    first_gid = int(ts.get("firstgid", 1))
    if not 1 <= first_gid <= 65535:
        raise ValueError("tileset firstgid out of range")
    cols = ts.get("columns")
    if cols is None:
        iw = ts.get("imagewidth")
        if iw is not None and tile_w > 0:
            cols = int(iw) // tile_w
        else:
            raise ValueError("tileset has no columns/imagewidth")
    cols = int(cols)
    if not 1 <= cols <= 256:
        raise ValueError("tileset columns out of range (1..256)")
    name = ts.get("name") or ""
    if not name and ts.get("image"):
        name = os.path.splitext(os.path.basename(ts["image"]))[0]

    raw_layers = data.get("layers", [])
    if not isinstance(raw_layers, list):
        raise ValueError("layers must be a list")
    tile_layers = []
    for layer in raw_layers:
        if not isinstance(layer, dict):
            raise ValueError("bad layer entry")
        if layer.get("type") != "tilelayer":
            _warn("%s: ignoring non-tile layer %r" % (src, layer.get("name", "?")), warn)
            continue
        if layer.get("chunks") is not None or "encoding" in layer or "compression" in layer:
            raise ValueError("base64/compressed/chunked tile layers are unsupported; export flat JSON arrays")
        ldata = layer.get("data")
        if not isinstance(ldata, list):
            raise ValueError("tile layer %r has no flat data array" % layer.get("name", "?"))
        if len(ldata) != map_w * map_h:
            raise ValueError("tile layer %r has %d entries, expected %d" %
                             (layer.get("name", "?"), len(ldata), map_w * map_h))
        tile_layers.append(layer)
    if not tile_layers:
        raise ValueError("map has no tile layers")
    if len(tile_layers) > MAX_LAYERS:
        raise ValueError("%d tile layers exceeds the %d-layer limit" % (len(tile_layers), MAX_LAYERS))

    tiles = []
    for layer in tile_layers:
        for raw in layer["data"]:
            if not isinstance(raw, int) or isinstance(raw, bool):
                raise ValueError("non-integer tile id %r" % (raw,))
            if raw < 0:
                raise ValueError("negative tile id %d" % raw)
            if raw & 0xE0000000:
                raise ValueError("flipped/rotated tile gid 0x%x is unsupported" % raw)
            if raw != 0:
                if raw > 65535:
                    raise ValueError("tile gid %d exceeds u16 range" % raw)
                if raw < first_gid:
                    raise ValueError("tile gid %d below tileset firstgid %d" % (raw, first_gid))
            tiles.append(0 if raw == 0 else raw)

    if len(tile_layers) > WARN_LAYERS:
        msg = "%s: %d tile layers exceeds the %d-layer advisory" % (src, len(tile_layers), WARN_LAYERS)
        if strict_budget:
            raise ValueError(msg)
        _warn(msg, warn)

    payload = pack_tilemap_payload(map_w, map_h, tile_w, tile_h, len(tile_layers), cols,
                                   first_gid, name, tiles)
    msg = None
    if len(payload) > 256 * 1024:
        msg = "%s: tilemap payload %d B exceeds 256 KiB advisory" % (src, len(payload))
    if msg is not None:
        if strict_budget:
            raise ValueError(msg)
        _warn(msg, warn)

    blob = pack_header(KIND_TILEMAP, payload, version=1)
    with open(out, "wb") as f:
        f.write(blob)
    return len(blob)
