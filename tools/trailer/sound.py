"""A short's sound from its spec: British narration, synthesized hits and the music cues.

    python tools/trailer/sound.py tools/trailer/shorts/keep_it.json [--out DIR] [--voice-from DIR]

Writes Voice.wav and Effects.wav (mono stems), "<Title>.srt" and mix.wav (the stereo review
mix short.py muxes; the final encode normalizes it to -15 LUFS, -1.6 dBTP). short.py calls
build() itself, so this CLI is for auditioning the sound alone.

The narrator is Microsoft's neural "en-GB-RyanNeural" through edge-tts (free, online, no key).
The tool runs: GEVR_EDGE_TTS (a command line), else edge-tts on PATH, else
"uvx --from edge-tts edge-tts", else "python -m edge_tts" (pip install edge-tts). Each line is
cached in build/trailer/voice-cache by its text and voice. A line's "say" is what the voice
reads when the caption must differ ("GoldenEye V R", "Quest three": the voice reads "VR"
and "3" badly); "text" is the caption.

--voice-from DIR takes Voice.wav and Effects.wav from a finished short's folder instead of
making them (an exact re-render of a published short, or no network). Captions then end
where the voice stem falls silent.
"""
import argparse
import hashlib
import json
import os
import shutil
import subprocess as sp
import sys
import wave
from pathlib import Path

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import trailer_paths  # noqa: E402

RATE = 48000
# the narration chain every short used: rumble off, a little presence, gentle compression
VOICE_FILTER = "highpass=f=82,equalizer=f=2800:t=q:w=1:g=2,acompressor=threshold=0.089:ratio=2.8:attack=8:release=105"
VOICE_LEVEL = .106          # RMS of the spoken part of each line
HEAD, TAIL = .17, .74       # edge-tts pads each line with silence: trimmed off
MIX_DRIVE = 1.28            # the review mix: tanh((voice + effects + music) * drive)
# a cut's impact (Your House's): sub [Hz, vol, decay, bend], tone [vol, decay], fifth [ratio
# (or Hz when >= 10), vol, decay, delay], snap [Hz, vol, decay, noise], riser [level, samples]
IMPACT = {"sub": [49, .34, 5, 2], "tone": [.11, 16], "fifth": [1.5, .08, 12, .085],
          "snap": [1700, .10, 95, .62], "riser": [.04, 10000]}


def load(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def decode(path, filters=None, channels=1, start=None, seconds=None):
    cmd = ["ffmpeg", "-v", "error"]
    if start is not None:
        cmd += ["-ss", str(start)]
    cmd += ["-i", str(path)]
    if seconds is not None:
        cmd += ["-t", str(seconds)]
    if filters:
        cmd += ["-af", filters]
    cmd += ["-ar", str(RATE), "-ac", str(channels), "-f", "f32le", "-"]
    data = np.frombuffer(sp.check_output(cmd), np.float32)
    return data.reshape(-1, channels) if channels > 1 else data


def write_wav(path, signal, scale=32700):
    signal = np.asarray(signal)
    with wave.open(str(path), "wb") as track:
        track.setparams((1 if signal.ndim == 1 else signal.shape[1], 2, RATE, 0, "NONE", "not compressed"))
        track.writeframes((np.clip(signal, -.98, .98) * scale).astype("<i2").tobytes())


def read_wav(path):
    with wave.open(str(path)) as track:
        data = np.frombuffer(track.readframes(track.getnframes()), "<i2").astype(np.float32) / 32700
        return data.reshape(-1, track.getnchannels())[:, 0] if track.getnchannels() > 1 else data


def tts_command():
    if os.environ.get("GEVR_EDGE_TTS"):
        return os.environ["GEVR_EDGE_TTS"].split()
    if shutil.which("edge-tts"):
        return ["edge-tts"]
    if shutil.which("uvx"):
        return ["uvx", "--from", "edge-tts", "edge-tts"]
    return [sys.executable, "-m", "edge_tts"]


def narrate(text, voice, cache):
    """one line as an mp3 in the cache (made once)"""
    name = voice.get("name", "en-GB-RyanNeural")
    rate, pitch = voice.get("rate", "+0%"), voice.get("pitch", "+0Hz")
    digest = hashlib.sha1(f"{name}|{rate}|{pitch}|{text}".encode()).hexdigest()[:16]
    path = Path(cache) / f"{digest}.mp3"
    if not path.is_file():
        path.parent.mkdir(parents=True, exist_ok=True)
        sp.run(tts_command() + ["--voice", name, f"--rate={rate}", f"--pitch={pitch}", "--text", text,
                                "--write-media", str(path)], check=True)
    return path


def stamp(sec):
    return "%02d:%02d:%02d,%03d" % (sec // 3600, sec % 3600 // 60, int(sec) % 60, round(sec * 1000) % 1000)


class Mixer:
    def __init__(self, length, seed=97):
        self.timeline = np.arange(int(RATE * length)) / RATE
        self.voice = np.zeros_like(self.timeline)
        self.fx = np.zeros_like(self.timeline)
        self.music = np.zeros((len(self.timeline), 2))
        self.duck = np.ones_like(self.timeline)
        self.rng = np.random.default_rng(seed)

    def hit(self, at, freq, vol, decay, bend=0, noise=0, duration=1):
        """a decaying sine (pitch-bent up at its start) mixed with noise: thumps, ticks, chimes"""
        start = int(at * RATE)
        part = self.fx[start:start + int(duration * RATE)]
        time = np.arange(len(part)) / RATE
        sound = np.sin(2 * np.pi * (freq * time + bend * (1 - np.exp(-time * 35))))
        part += vol * ((1 - noise) * sound + noise * self.rng.standard_normal(len(part))) * np.exp(-time * decay) * np.minimum(1, time * 1000)

    def riser(self, at, level, samples=10000, kind="noise"):
        """a noise swell into a cut ("hiss": differenced noise, brighter, the watch shorts' swell)"""
        end = int(at * RATE)
        if end > samples:
            noise = np.diff(self.rng.normal(size=samples + 1)) if kind == "hiss" else self.rng.normal(size=samples)
            self.fx[end - samples:end] += level * np.linspace(0, 1, samples) ** 3 * noise

    def impact(self, at, freq, style):
        """the cut hit every short uses: sub thump, a tone, its fifth (or a fixed pitch), a noise snap"""
        hz, vol, decay, bend = style["sub"]
        self.hit(at, hz, vol, decay, bend)
        vol, decay = style["tone"]
        self.hit(at, freq, vol, decay)
        ratio, vol, decay, delay = style["fifth"]
        self.hit(at + delay, freq * ratio if ratio < 10 else ratio, vol, decay)
        hz, vol, decay, noise = style["snap"]
        self.hit(at, hz, vol, decay, 0, noise)

    def cue(self, song, at, offset, seconds, env):
        """seconds of the song from offset, placed at at, shaped by an envelope of (time, gain)"""
        segment = decode(song, channels=2, start=offset, seconds=seconds)
        clock = np.arange(len(segment)) / RATE
        start = round(at * RATE)
        segment = segment[:max(0, len(self.music) - start)]
        times, gains = zip(*env)
        self.music[start:start + len(segment)] += segment * np.interp(clock[:len(segment)], times, gains)[:, None]


def voice_end(stem, at, until):
    """where the voice stem falls silent after at (captions from a reused stem)"""
    seg = np.abs(stem[int(at * RATE):int(until * RATE)])
    loud = np.where(seg > .01)[0]
    return at + (loud[-1] / RATE if len(loud) else .5)


def build(spec, out, voice_from=None, cache=None, music=None, quiet=False):
    """the short's stems, captions and review mix in out; returns mix.wav's path"""
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    audio = spec.get("audio", {})
    length = spec["duration"]
    mix = Mixer(length, audio.get("seed", 97))
    lines = audio.get("lines", [])
    cache = cache or trailer_paths.BUILD / "voice-cache"
    captions = []
    duck_level = audio.get("duck")
    reused = Path(voice_from) if voice_from else None
    if reused:
        stem = read_wav(reused / "Voice.wav")
        mix.voice[:len(stem)] = stem[:len(mix.voice)]
        fx = read_wav(reused / "Effects.wav")
        mix.fx[:len(fx)] = fx[:len(mix.fx)]
    for num, line in enumerate(lines):
        at = line["at"]
        if reused:
            until = lines[num + 1]["at"] if num + 1 < len(lines) else length
            end = voice_end(mix.voice, at, until)
        else:
            clip = decode(narrate(line.get("say", line["text"]), audio.get("voice", {}), cache), VOICE_FILTER)
            clip = clip[int(HEAD * RATE):-int(TAIL * RATE)]
            spoken = clip[np.abs(clip) > .006]
            clip = clip * VOICE_LEVEL / (np.std(spoken) if len(spoken) else 1)
            start = round(at * RATE)
            clip = clip[:max(0, len(mix.voice) - start)]
            mix.voice[start:start + len(clip)] = clip
            end = at + len(clip) / RATE
        if duck_level is not None:
            mix.duck = np.minimum(mix.duck, np.interp(mix.timeline, [at - .16, at, end, end + .21], [1, duck_level, duck_level, 1]))
        captions.append(f"{num + 1}\n{stamp(at)} --> {stamp(end)}\n{line['text']}\n")
    (out / f"{spec['title']}.srt").write_text("\n".join(captions), encoding="utf-8")
    if not reused:
        fx = audio.get("effects", {})
        style = dict(IMPACT, **fx.get("impact", {}))
        level, samples = style["riser"]
        for at, freq in fx.get("impacts", []):
            mix.impact(at, freq, style)
            if level:
                mix.riser(at, level, samples)
        for args in fx.get("hits", []):
            mix.hit(*args)
        for args in fx.get("risers", []):
            mix.riser(*args)
    song = Path(music) if music else trailer_paths.music()
    cues = audio.get("music", [])
    if cues and song is None:
        print("sound: no music file (GEVR_TRAILER_MUSIC or the marketing folder's goldneye-metal.opus): "
              "the music cues are left out", file=sys.stderr)
    elif cues:
        for cue in cues:
            mix.cue(song, cue["at"], cue["offset"], cue["seconds"], cue["env"])
    mix.music *= mix.duck[:, None]
    if not reused:
        write_wav(out / "Voice.wav", mix.voice)
        write_wav(out / "Effects.wav", mix.fx)
    review = np.tanh(((mix.voice + mix.fx)[:, None] + mix.music) * MIX_DRIVE)
    write_wav(out / "mix.wav", review, 30200)
    if not quiet:
        print(f"sound: {len(lines)} lines, {len(cues)} music cues -> {out}")
    return out / "mix.wav"


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter,
                                 epilog=__doc__.split("\n\n", 1)[1])
    ap.add_argument("spec", help="a short's spec (tools/trailer/shorts/*.json)")
    ap.add_argument("--out", help="output folder (default build/trailer/shorts/<slug>)")
    ap.add_argument("--voice-from", help="reuse Voice.wav + Effects.wav from this folder")
    ap.add_argument("--music", help="the song the cues cut from (default the marketing folder's remix)")
    args = ap.parse_args()
    spec = load(args.spec)
    out = Path(args.out) if args.out else trailer_paths.BUILD / "shorts" / spec["slug"]
    build(spec, out, args.voice_from, music=args.music)


if __name__ == "__main__":
    main()
