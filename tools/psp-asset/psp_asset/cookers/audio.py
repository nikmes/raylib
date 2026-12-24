"""WAV/compressed audio -> PSPA1 kind 3 PCM (s16, 44100 Hz, 64-frame aligned)."""
import os, struct, subprocess, sys, tempfile, wave
from ..formats.container import pack_header, pack_audio_payload, KIND_AUDIO

TARGET_RATE = 44100
FFMPEG_EXTS = {".mp3", ".ogg", ".flac", ".m4a", ".aac", ".opus"}


def _decode_wav_samples(path):
    with wave.open(path, "rb") as w:
        channels = w.getnchannels()
        width = w.getsampwidth()
        rate = w.getframerate()
        frames = w.getnframes()
        raw = w.readframes(frames)
    if channels < 1 or width not in (1, 2, 3, 4) or rate <= 0:
        raise ValueError("unsupported WAV layout (%d ch, %d-bit, %d Hz)" % (channels, width * 8, rate))

    samples = []
    if width == 1:
        for b in raw:
            samples.append((b - 128) << 8)
    elif width == 2:
        samples = list(struct.unpack("<%dh" % (len(raw) // 2), raw))
    elif width == 3:
        for i in range(0, len(raw), 3):
            v = raw[i] | (raw[i + 1] << 8) | (raw[i + 2] << 16)
            if v & 0x800000:
                v -= 0x1000000
            samples.append((v >> 8))
    else:
        for (v,) in struct.iter_unpack("<i", raw):
            samples.append(v >> 16)

    if channels > 2:
        nframes = len(samples) // channels
        mixed = []
        for f in range(nframes):
            base = f * channels
            evens = [samples[base + c] for c in range(0, channels, 2)]
            odds = [samples[base + c] for c in range(1, channels, 2)]
            mixed.append(int(sum(evens) / len(evens)))
            mixed.append(int(sum(odds) / len(odds)))
        channels = 2
        samples = mixed

    if channels == 1:
        interleaved = samples
    else:
        interleaved = samples
    return channels, rate, interleaved


def _resample(samples, channels, rate):
    if rate == TARGET_RATE:
        return samples
    src_frames = len(samples) // channels
    if src_frames <= 0:
        return []
    out_frames = (src_frames * TARGET_RATE + rate // 2) // rate
    if out_frames < 1:
        out_frames = 1
    out = [0] * (out_frames * channels)
    for ch in range(channels):
        for i in range(out_frames):
            num = i * rate
            idx = num // TARGET_RATE
            frac = num % TARGET_RATE
            if idx >= src_frames - 1:
                a = samples[(src_frames - 1) * channels + ch]
                b = a
            else:
                a = samples[idx * channels + ch]
                b = samples[(idx + 1) * channels + ch]
            out[i * channels + ch] = (a * (TARGET_RATE - frac) + b * frac) // TARGET_RATE
    return out


def _ffmpeg_to_wav(src):
    tmp = tempfile.NamedTemporaryFile(suffix=".wav", delete=False)
    tmp.close()
    try:
        r = subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", src, "-c:a", "pcm_s16le", tmp.name],
                           capture_output=True, text=True)
    except FileNotFoundError:
        os.unlink(tmp.name)
        raise ValueError("ffmpeg is required for compressed audio input (%s)" % src)
    if r.returncode != 0:
        os.unlink(tmp.name)
        raise ValueError("ffmpeg could not decode %s: %s" % (src, r.stderr.strip()[:120]))
    return tmp.name


def cook_audio(src, out, stereo=False, strict_budget=False, warn=True):
    ext = os.path.splitext(src)[1].lower()
    tmp = None
    path = src
    try:
        if ext in FFMPEG_EXTS:
            tmp = _ffmpeg_to_wav(src)
            path = tmp
        try:
            channels, rate, samples = _decode_wav_samples(path)
        except (wave.Error, ValueError) as e:
            if ext == ".wav" and tmp is None:
                try:
                    tmp = _ffmpeg_to_wav(src)
                    path = tmp
                    channels, rate, samples = _decode_wav_samples(path)
                except Exception:
                    raise ValueError(str(e))
            else:
                raise ValueError(str(e))

        samples = _resample(samples, channels, rate)
        if channels == 1 and stereo:
            stereo_samples = []
            for s in samples:
                stereo_samples.append(s)
                stereo_samples.append(s)
            samples = stereo_samples
            channels = 2

        frames = len(samples) // channels
        if frames <= 0:
            raise ValueError("no audio frames")
        pad_frames = (64 - (frames % 64)) % 64
        if pad_frames:
            samples.extend([0] * (pad_frames * channels))
            frames += pad_frames

        pcm = struct.pack("<%dh" % len(samples), *samples)
        payload = pack_audio_payload(channels, frames, pcm)
        blob = pack_header(KIND_AUDIO, payload)

        duration = frames / float(TARGET_RATE)
        message = None
        if duration > 10.0:
            message = "%s: %.2f s exceeds 10 s advisory (consider streaming)" % (src, duration)
        elif len(payload) > 2 * 1024 * 1024:
            message = "%s: PCM %d B exceeds 2 MiB advisory (consider streaming)" % (src, len(payload))
        if message is not None:
            if strict_budget:
                raise ValueError(message)
            if warn:
                print("WARNING: " + message, file=sys.stderr)

        with open(out, "wb") as f:
            f.write(blob)
        return len(blob)
    finally:
        if tmp is not None and os.path.exists(tmp):
            os.unlink(tmp)
