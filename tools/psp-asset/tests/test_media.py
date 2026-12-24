import hashlib, io, os, struct, sys, tempfile, unittest, wave
from unittest.mock import patch
sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
from psp_asset.cookers.audio import cook_audio
from psp_asset.cookers.font import cook_font, parse_charset
from psp_asset.cookers.mesh import cook_mesh
from psp_asset.cookers.texture import cook_texture
from psp_asset.formats.container import (parse_audio, parse_font, parse_font_payload, parse_header,
                                         AUDIO_SUB, FONT_SUB, GLYPH_ENTRY, HEADER, pack_header,
                                         KIND_AUDIO, KIND_FONT)
from psp_asset.tree import cook_tree
from psp_asset import cli

TTF = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..",
                                  "examples", "text", "resources", "KAISG.ttf"))


def write_wav(path, channels, width, rate, frames, gen):
    with wave.open(path, "wb") as w:
        w.setnchannels(channels)
        w.setsampwidth(width)
        w.setframerate(rate)
        buf = bytearray()
        for i in range(frames):
            for c in range(channels):
                v = gen(i, c)
                if width == 1:
                    buf.append(max(0, min(255, v + 128)))
                elif width == 2:
                    buf += struct.pack("<h", max(-32768, min(32767, v)))
                elif width == 3:
                    v = max(-8388608, min(8388607, v))
                    buf += (v & 0xFFFFFF).to_bytes(3, "little")
                else:
                    buf += struct.pack("<i", v)
        w.writeframes(bytes(buf))


def sha(path):
    return hashlib.sha256(open(path, "rb").read()).hexdigest()


class AudioCookerTests(unittest.TestCase):
    def test_mono_padding_and_pcm(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "a.wav")
            write_wav(src, 1, 2, 44100, 100, lambda i, c: i * 10)
            out = os.path.join(d, "a.pspa")
            cook_audio(src, out)
            data = open(out, "rb").read()
            info = parse_audio(data)
            self.assertEqual(info["channels"], 1)
            self.assertEqual(info["sampleRate"], 44100)
            self.assertEqual(info["bitsPerSample"], 16)
            self.assertEqual(info["frameCount"], 128)
            pcm = data[HEADER.size + 16:]
            vals = struct.unpack("<128h", pcm)
            self.assertEqual(vals[0], 0)
            self.assertEqual(vals[99], 990)
            self.assertTrue(all(v == 0 for v in vals[100:]))
            out2 = os.path.join(d, "a2.pspa")
            cook_audio(src, out2)
            self.assertEqual(sha(out), sha(out2))

    def test_widths_stereo_resample_and_downmix(self):
        with tempfile.TemporaryDirectory() as d:
            # 8-bit mono 22050 -> resampled 44100, padded to 64 frames
            s8 = os.path.join(d, "s8.wav")
            write_wav(s8, 1, 1, 22050, 50, lambda i, c: (i % 10) - 5)
            o8 = os.path.join(d, "s8.pspa"); cook_audio(s8, o8, stereo=True)
            i8 = parse_audio(open(o8, "rb").read())
            self.assertEqual(i8["channels"], 2)
            self.assertEqual(i8["frameCount"] % 64, 0)
            self.assertEqual(i8["sampleSize"] if "sampleSize" in i8 else 16, 16)

            # 24-bit and 32-bit decode: constant sample survives downshift
            for width, val, want in ((3, 0x123456, (0x123456 >> 8)),
                                     (4, 0x12345678, (0x12345678 >> 16))):
                src = os.path.join(d, "w%d.wav" % width)
                write_wav(src, 1, width, 44100, 64, lambda i, c, v=val: v)
                out = os.path.join(d, "w%d.pspa" % width); cook_audio(src, out)
                pcm = open(out, "rb").read()[HEADER.size + 16:]
                self.assertEqual(struct.unpack("<h", pcm[:2])[0], want)

            # 4-channel downmix to stereo
            s4 = os.path.join(d, "s4.wav")
            write_wav(s4, 4, 2, 44100, 64, lambda i, c: (c + 1) * 1000)
            o4 = os.path.join(d, "s4.pspa"); cook_audio(s4, o4)
            info = parse_audio(open(o4, "rb").read())
            self.assertEqual(info["channels"], 2)
            pcm = open(o4, "rb").read()[HEADER.size + 16:]
            l, r = struct.unpack("<2h", pcm[:4])
            self.assertEqual((l, r), (2000, 3000))

    def test_errors_and_ffmpeg_absent(self):
        with tempfile.TemporaryDirectory() as d:
            bad = os.path.join(d, "bad.wav")
            open(bad, "wb").write(b"not a wave")
            with patch("subprocess.run", side_effect=FileNotFoundError()):
                with self.assertRaises(ValueError):
                    cook_audio(bad, os.path.join(d, "x.pspa"))
            ogg = os.path.join(d, "x.ogg")
            open(ogg, "wb").write(b"OggS")
            with patch("subprocess.run", side_effect=FileNotFoundError()):
                with self.assertRaises(ValueError) as cm:
                    cook_audio(ogg, os.path.join(d, "y.pspa"))
                self.assertIn("ffmpeg", str(cm.exception))

    def test_audio_payload_negatives(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "a.wav")
            write_wav(src, 1, 2, 44100, 64, lambda i, c: 0)
            out = os.path.join(d, "a.pspa"); cook_audio(src, out)
            good = bytearray(open(out, "rb").read())

            def mutate(off, val):
                b = bytearray(good); b[off] = val; return bytes(b)

            self.assertEqual(parse_header(bytes(good))[0], KIND_AUDIO)
            for b in (mutate(HEADER.size + 0, 0), mutate(HEADER.size + 0, 3),
                      mutate(HEADER.size + 1, 8), mutate(HEADER.size + 2, 1),
                      mutate(HEADER.size + 4, 0), mutate(HEADER.size + 8, 0),
                      mutate(HEADER.size + 12, 0)):
                with self.assertRaises(ValueError):
                    parse_audio(b)
            b = bytearray(good); b[12:16] = struct.pack("<I", 16)
            b = b[:-16]
            with self.assertRaises(ValueError):
                parse_audio(bytes(b))
            with self.assertRaises(ValueError):
                parse_audio(bytes(good) + b"\0" * 16)


class FontCookerTests(unittest.TestCase):
    def test_ascii_font_and_determinism(self):
        with tempfile.TemporaryDirectory() as d:
            a = os.path.join(d, "k.pspa"); b = os.path.join(d, "k2.pspa")
            cook_font(TTF, a, 32, 4, "ascii")
            cook_font(TTF, b, 32, 4, "ascii")
            self.assertEqual(sha(a), sha(b))
            data = open(a, "rb").read()
            info = parse_font(data)
            self.assertEqual(info["baseSize"], 32)
            self.assertEqual(info["glyphCount"], 95)
            self.assertEqual(info["glyphPadding"], 4)
            self.assertEqual(info["glyphs"][0]["value"], 32)
            self.assertEqual(info["glyphs"][-1]["value"], 126)
            vals = [g["value"] for g in info["glyphs"]]
            self.assertEqual(vals, sorted(vals))
            self.assertEqual(len(set(vals)), len(vals))
            self.assertEqual(info["atlas"]["format"], 3)
            self.assertLessEqual(info["atlas"]["width"], 512)
            gA = [g for g in info["glyphs"] if g["value"] == 65][0]
            self.assertGreater(gA["advanceX"], 0)
            self.assertGreaterEqual(gA["recX"], 4)
            self.assertGreaterEqual(gA["recY"], 4)
            self.assertGreater(info["atlas"]["payloadBytes"], 0)

    def test_charset_padding_format_and_overflow(self):
        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "small.pspa")
            cook_font(TTF, out, size=24, padding=2, charset="65-67,97", fmt_name="5650")
            info = parse_font(open(out, "rb").read())
            self.assertEqual([g["value"] for g in info["glyphs"]], [65, 66, 67, 97])
            self.assertEqual(info["baseSize"], 24)
            self.assertEqual(info["glyphPadding"], 2)
            self.assertEqual(info["atlas"]["format"], 0)
            self.assertEqual(parse_charset("ascii")[0], 32)
            with self.assertRaises(ValueError):
                parse_charset("10-5")
            with self.assertRaises(ValueError):
                cook_font(TTF, os.path.join(d, "big.pspa"), size=128, padding=16, charset="ascii")
            with self.assertRaises((OSError, ValueError)):
                cook_font(os.path.join(d, "missing.ttf"), os.path.join(d, "x.pspa"))

    def test_font_payload_negatives(self):
        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "k.pspa")
            cook_font(TTF, out, size=24, padding=2, charset="65-67")
            good = bytearray(open(out, "rb").read())
            info = parse_font(bytes(good))
            base = HEADER.size
            glyph_off = base + info["glyphsOffset"]

            def mut(off, val, fmt="<B"):
                b = bytearray(good); struct.pack_into(fmt, b, off, val); return bytes(b)

            self.assertEqual(parse_header(bytes(good))[0], KIND_FONT)
            for b in (mut(base + 0, 0, "<H"), mut(base + 0, 129, "<H"),
                      mut(base + 2, 0, "<H"), mut(base + 2, 513, "<H"),
                      mut(base + 4, 17, "<H"), mut(base + 6, 1, "<H"),
                      mut(base + 8, 16, "<I"), mut(base + 12, 0, "<I"),
                      mut(base + 16, base + 1, "<I"), mut(base + 20, 1, "<I")):
                with self.assertRaises(ValueError):
                    parse_font(b)
            # unsorted / duplicate glyph values
            b = bytearray(good)
            struct.pack_into("<i", b, glyph_off + 32, 65)
            with self.assertRaises(ValueError):
                parse_font(bytes(b))
            # rectangle outside atlas
            b = bytearray(good)
            struct.pack_into("<f", b, glyph_off + 28, 9999.0)
            with self.assertRaises(ValueError):
                parse_font(bytes(b))
            # corrupt nested atlas
            b = bytearray(good)
            b[base + 32 + 6] = 9
            with self.assertRaises(ValueError):
                parse_font(bytes(b))


class MediaTreeTests(unittest.TestCase):
    def test_recursive_audio_font_and_cli(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "src"); out = os.path.join(d, "out")
            os.makedirs(os.path.join(src, "sfx"), exist_ok=True)
            os.makedirs(os.path.join(src, "ui"), exist_ok=True)
            write_wav(os.path.join(src, "sfx", "blip.wav"), 1, 2, 44100, 64, lambda i, c: 100)
            import shutil
            shutil.copy(TTF, os.path.join(src, "ui", "font.ttf"))
            rules = os.path.join(d, "rules.json")
            import json
            json.dump({"rules": [
                {"glob": "sfx/*.wav", "kind": "audio", "stereo": True},
                {"glob": "ui/*.ttf", "kind": "font", "size": 24, "padding": 2, "charset": "65-67"},
            ]}, open(rules, "w"))
            s = cook_tree(src, out, rules_path=rules, verify=True)
            self.assertEqual(s["errors"], [])
            self.assertEqual(s["cooked"], 2)
            self.assertTrue(os.path.isfile(os.path.join(out, "sfx", "blip.wav.pspa")))
            self.assertTrue(os.path.isfile(os.path.join(out, "ui", "font.ttf.pspa")))
            ainfo = parse_audio(open(os.path.join(out, "sfx", "blip.wav.pspa"), "rb").read())
            self.assertEqual(ainfo["channels"], 2)
            finfo = parse_font(open(os.path.join(out, "ui", "font.ttf.pspa"), "rb").read())
            self.assertEqual(finfo["baseSize"], 24)
            self.assertEqual(finfo["glyphCount"], 3)
            s2 = cook_tree(src, out, rules_path=rules)
            self.assertEqual((s2["cooked"], s2["skipped"]), (0, 2))
            self.assertEqual(cli.main(["verify", os.path.join(out, "ui", "font.ttf.pspa")]), 0)
            self.assertEqual(cli.main(["verify", os.path.join(out, "sfx", "blip.wav.pspa")]), 0)
            self.assertEqual(cli.main(["inspect", os.path.join(out, "ui", "font.ttf.pspa")]), 0)
            self.assertEqual(cli.main(["texture", os.path.join(d, "missing.png"), os.path.join(d, "x")]), 1)


if __name__ == "__main__":
    unittest.main()
