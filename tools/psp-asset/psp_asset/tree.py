"""Recursive asset-tree cooking with rules, incremental cache and verification."""
import fnmatch, hashlib, json, os, re, shutil, sys

from . import COOKER_VERSION
from .cookers.texture import cook_texture
from .cookers.mesh import cook_mesh
from .cookers.audio import cook_audio
from .cookers.font import cook_font
from .cookers.tilemap import cook_tilemap
from .cookers.model import cook_model
from .formats.container import (parse_header, parse_texture, parse_mesh, parse_audio, parse_font,
                               parse_tilemap, parse_model, KIND_TEXTURE, KIND_MESH, KIND_AUDIO,
                               KIND_TILEMAP, KIND_FONT, KIND_MODEL)

CACHE_NAME = ".psp-cook-cache.json"
CACHE_VERSION = 1

KIND_BY_EXT = {
    ".png": "texture", ".obj": "mesh",
    ".wav": "audio", ".mp3": "audio", ".ogg": "audio", ".flac": "audio", ".m4a": "audio",
    ".ttf": "font", ".otf": "font",
    ".tmj": "tilemap", ".json": "tilemap",
    ".gltf": "model", ".glb": "model",
}

DEFAULT_RULES = {
    "texture": {"kind": "texture", "format": "8888", "levels": 1, "pot": "pad", "legacy_psptck1": False},
    "mesh": {"kind": "mesh"},
    "audio": {"kind": "audio", "stereo": False},
    "font": {"kind": "font", "size": 32, "padding": 4, "charset": "ascii", "format": "8888"},
    "tilemap": {"kind": "tilemap"},
    "model": {"kind": "model", "textureFormat": "8888"},
}


def glob_to_regex(pattern):
    out = []
    i, n = 0, len(pattern)
    while i < n:
        c = pattern[i]
        if c == "*":
            if i + 1 < n and pattern[i + 1] == "*":
                if i + 2 < n and pattern[i + 2] == "/":
                    out.append("(?:.*/)?")
                    i += 3
                else:
                    out.append(".*")
                    i += 2
            else:
                out.append("[^/]*")
                i += 1
        elif c == "?":
            out.append("[^/]")
            i += 1
        elif c == "[":
            j = pattern.find("]", i + 1)
            if j == -1:
                out.append(re.escape(c))
                i += 1
            else:
                inner = pattern[i + 1:j]
                if inner.startswith("!"):
                    inner = "^" + inner[1:]
                out.append("[" + inner + "]")
                i = j + 1
        else:
            out.append(re.escape(c))
            i += 1
    return re.compile("^" + "".join(out) + "$")


def glob_match(rel, pattern):
    rx = glob_to_regex(pattern)
    if rx.match(rel):
        return True
    if "/" not in pattern and rx.match(rel.rsplit("/", 1)[-1]):
        return True
    return False


def load_rules(path):
    if path is None:
        return [], None
    with open(path, "r", encoding="utf-8") as f:
        doc = json.load(f)
    if not isinstance(doc, dict):
        raise ValueError("rules file must contain a JSON object")
    rules = doc.get("rules", [])
    if not isinstance(rules, list):
        raise ValueError("rules must be a list")
    for i, r in enumerate(rules):
        if not isinstance(r, dict) or "glob" not in r:
            raise ValueError("rule %d must be an object with a glob" % i)
        if "kind" in r and r["kind"] not in ("texture", "mesh", "audio", "font", "tilemap", "model"):
            raise ValueError("rule %d has unknown kind %r" % (i, r["kind"]))
    global_budget = doc.get("budgetBytes")
    return rules, global_budget


def select_rule(rel, ext_kind, rules):
    for r in rules:
        if glob_match(rel, r["glob"]):
            rule = dict(r)
            rule.setdefault("kind", ext_kind)
            if rule["kind"] != ext_kind:
                raise ValueError("rule %r kind %s does not match %s" % (r["glob"], rule["kind"], rel))
            return rule
    rule = dict(DEFAULT_RULES[ext_kind])
    rule["glob"] = "(default)"
    return rule


def normalize_rule(rule):
    if rule["kind"] == "texture":
        norm = {
            "kind": "texture",
            "format": rule.get("format", "8888"),
            "levels": int(rule.get("levels", 1)),
            "pot": rule.get("pot", "pad"),
            "legacy_psptck1": bool(rule.get("legacy_psptck1", False)),
        }
    elif rule["kind"] == "audio":
        norm = {"kind": "audio", "stereo": bool(rule.get("stereo", False))}
    elif rule["kind"] == "tilemap":
        norm = {"kind": "tilemap"}
    elif rule["kind"] == "model":
        norm = {"kind": "model",
                "textureFormat": rule.get("textureFormat", rule.get("format", "8888"))}
    elif rule["kind"] == "font":
        norm = {
            "kind": "font",
            "size": int(rule.get("size", 32)),
            "padding": int(rule.get("padding", 4)),
            "charset": rule.get("charset", "ascii"),
            "format": rule.get("format", "8888"),
        }
    else:
        norm = {"kind": "mesh"}
    for k in ("budgetBytes", "budget"):
        if k in rule:
            norm["budgetBytes"] = int(rule[k])
    return norm


def sha256_bytes(data):
    return hashlib.sha256(data).hexdigest()


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def verify_output(path, kind):
    with open(path, "rb") as f:
        data = f.read()
    got, _ = parse_header(data)
    expected = {"texture": KIND_TEXTURE, "mesh": KIND_MESH, "audio": KIND_AUDIO,
                "font": KIND_FONT, "tilemap": KIND_TILEMAP, "model": KIND_MODEL}[kind]
    if got != expected:
        raise ValueError("kind mismatch in %s" % path)
    if kind == "texture":
        parse_texture(data)
    elif kind == "mesh":
        parse_mesh(data)
    elif kind == "audio":
        parse_audio(data)
    elif kind == "tilemap":
        parse_tilemap(data)
    elif kind == "font":
        parse_font(data)
    else:
        parse_model(data)


def walk_sources(src):
    files = []
    for root, dirs, names in os.walk(src):
        dirs.sort()
        for name in sorted(names):
            if name == CACHE_NAME or name.endswith(".pspa"):
                continue
            full = os.path.join(root, name)
            rel = os.path.relpath(full, src).replace(os.sep, "/")
            files.append((rel, full))
    return files


def cook_tree(src, out, rules_path=None, clean=False, verify=False, strict_budget=False):
    src = os.path.abspath(src)
    out = os.path.abspath(out)
    if not os.path.isdir(src):
        raise ValueError("source directory not found: %s" % src)
    if out == src:
        raise ValueError("output directory must differ from source directory")
    if out.startswith(src + os.sep):
        raise ValueError("output directory must not be inside source directory")

    rules, global_budget = load_rules(rules_path)
    cache_path = os.path.join(out, CACHE_NAME)

    if clean and os.path.isdir(out):
        for name in os.listdir(out):
            p = os.path.join(out, name)
            if os.path.isdir(p):
                shutil.rmtree(p)
            else:
                os.unlink(p)
    os.makedirs(out, exist_ok=True)

    cache = {"version": CACHE_VERSION, "cooker": COOKER_VERSION, "entries": {}}
    if (not clean) and os.path.isfile(cache_path):
        try:
            with open(cache_path, "r", encoding="utf-8") as f:
                loaded = json.load(f)
            if isinstance(loaded, dict) and loaded.get("version") == CACHE_VERSION:
                cache = loaded
                cache.setdefault("entries", {})
        except (OSError, ValueError):
            cache = {"version": CACHE_VERSION, "cooker": COOKER_VERSION, "entries": {}}

    summary = {
        "cooked": 0, "skipped": 0, "errors": [], "warnings": [],
        "inputBytes": 0, "outputBytes": 0, "files": [],
    }

    for rel, full in walk_sources(src):
        ext = os.path.splitext(rel)[1].lower()
        ext_kind = KIND_BY_EXT.get(ext)
        if ext_kind is None:
            summary["errors"].append("%s: unsupported file type" % rel)
            continue

        try:
            rule = normalize_rule(select_rule(rel, ext_kind, rules))
        except ValueError as e:
            summary["errors"].append("%s: %s" % (rel, e))
            continue

        with open(full, "rb") as f:
            src_data = f.read()
        src_sha = sha256_bytes(src_data)
        summary["inputBytes"] += len(src_data)

        out_rel = rel + ".pspa"
        out_path = os.path.join(out, out_rel.replace("/", os.sep))
        budget = rule.get("budgetBytes", global_budget)
        key = {
            "srcSha256": src_sha,
            "srcSize": len(src_data),
            "rule": rule,
            "cooker": COOKER_VERSION,
        }
        prev = cache["entries"].get(rel)
        skip = (prev is not None and prev.get("key") == key and os.path.isfile(out_path))
        if skip:
            try:
                if sha256_file(out_path) != prev.get("outSha256"):
                    skip = False
            except OSError:
                skip = False
        if skip and verify:
            try:
                verify_output(out_path, ext_kind)
            except ValueError:
                skip = False

        if skip:
            summary["skipped"] += 1
            summary["outputBytes"] += os.path.getsize(out_path)
            summary["files"].append({"rel": rel, "out": out_rel, "action": "skip"})
            continue

        os.makedirs(os.path.dirname(out_path), exist_ok=True)
        tmp_path = out_path + ".tmp"
        if ext_kind == "texture":
            try:
                from PIL import Image
                with Image.open(full) as im:
                    sw, sh = im.size
                if sw > 512 or sh > 512:
                    summary["warnings"].append("%s: source %dx%d exceeds 512, downsampled" % (rel, sw, sh))
                else:
                    pw = 1 << (sw - 1).bit_length()
                    ph = 1 << (sh - 1).bit_length()
                    if (pw, ph) != (sw, sh):
                        summary["warnings"].append("%s: source %dx%d padded to %dx%d POT" % (rel, sw, sh, pw, ph))
            except Exception:
                pass
        try:
            if ext_kind == "texture":
                cook_texture(full, tmp_path, rule["format"], rule["levels"], rule["pot"],
                             rule["legacy_psptck1"], warn=False)
            elif ext_kind == "mesh":
                cook_mesh(full, tmp_path, strict_budget)
            elif ext_kind == "audio":
                cook_audio(full, tmp_path, rule["stereo"], strict_budget, warn=False)
            elif ext_kind == "font":
                cook_font(full, tmp_path, rule["size"], rule["padding"], rule["charset"], rule["format"])
            elif ext_kind == "tilemap":
                cook_tilemap(full, tmp_path, strict_budget, warn=False)
            else:
                cook_model(full, tmp_path, rule["textureFormat"], strict_budget, warn=False)
            if verify:
                verify_output(tmp_path, ext_kind)
            os.replace(tmp_path, out_path)
        except Exception as e:  # noqa: BLE001 - reported in summary/exit code
            try:
                if os.path.exists(tmp_path):
                    os.unlink(tmp_path)
            except OSError:
                pass
            summary["errors"].append("%s: %s" % (rel, e))
            continue

        out_size = os.path.getsize(out_path)
        out_sha = sha256_file(out_path)
        summary["cooked"] += 1
        summary["outputBytes"] += out_size
        summary["files"].append({"rel": rel, "out": out_rel, "action": "cook", "bytes": out_size})
        if budget is not None and out_size > int(budget):
            msg = "%s: cooked size %d exceeds budget %d" % (rel, out_size, int(budget))
            if strict_budget:
                os.unlink(out_path)
                summary["errors"].append(msg)
                cache["entries"].pop(rel, None)
                continue
            summary["warnings"].append(msg)
        if ext_kind == "texture" and out_size > 512 * 1024:
            msg = "%s: cooked texture %d B exceeds 512 KiB advisory budget" % (rel, out_size)
            if strict_budget:
                os.unlink(out_path)
                summary["errors"].append(msg)
                cache["entries"].pop(rel, None)
                continue
            summary["warnings"].append(msg)
        if ext_kind == "mesh" and (out_size > 256 * 1024):
            msg = "%s: cooked mesh %d B exceeds 256 KiB advisory budget" % (rel, out_size)
            if strict_budget:
                os.unlink(out_path)
                summary["errors"].append(msg)
                cache["entries"].pop(rel, None)
                continue
            summary["warnings"].append(msg)
        cache["entries"][rel] = {
            "key": key,
            "out": out_rel,
            "outSha256": out_sha,
            "outSize": out_size,
        }

    # drop cache entries for sources that no longer exist
    present = {rel for rel, _ in walk_sources(src)}
    for rel in list(cache["entries"].keys()):
        if rel not in present:
            del cache["entries"][rel]
    cache["cooker"] = COOKER_VERSION
    with open(cache_path, "w", encoding="utf-8") as f:
        json.dump(cache, f, indent=2, sort_keys=True)
        f.write("\n")

    return summary


def print_summary(summary, out_dir):
    for w in summary["warnings"]:
        print("WARNING: %s" % w, file=sys.stderr)
    for e in summary["errors"]:
        print("ERROR: %s" % e, file=sys.stderr)
    print("cook: %d cooked, %d skipped, %d warnings, %d errors; input %d B -> output %d B -> %s" % (
        summary["cooked"], summary["skipped"], len(summary["warnings"]),
        len(summary["errors"]), summary["inputBytes"], summary["outputBytes"], out_dir))
