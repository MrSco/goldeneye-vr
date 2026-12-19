"""Build the Community Trailer Challenge kit: two ZIPs (Full and Discord) plus organizer notes.

    python tools/trailer/contest_kit.py [--out DIR] [--footage-from GEVR-Trailer-Challenge-Full.zip]

Everything the kit says lives in tools/trailer/contest/ (contest.json: the 16 clips, the
editions and the shot ideas; the .txt and .html files: the brief, entry form, capture card,
media notes, START HERE page, cue sheet and the organizer's notes). This tool:

  1. cuts each clip from its source take (shoot.py captures, the headset recording in the
     marketing folder) into each edition: Full 60 fps CRF 16, Discord 640x360 24 fps;
     --footage-from takes the Full clips out of an earlier Full ZIP instead (re-encoding
     only the Discord previews), for a text-only update without the takes
  2. writes the texts, Brand/Logo.png, Brand/End card.png and the Discord banner
  3. synthesizes the audio: "Night Shift" (a 60 s, 120 bpm original score in three stems
     and a mix), the Click/Signal/Sweep/Impact one-shots; Switch.wav, the 0.6.0 trailer's
     original cue, is copied from the marketing folder (--switch-cue) when it is there
  4. zips each edition as "GoldenEye VR Challenge/...", writes SHA256.txt, and checks the
     result: testzip, every clip in the page exists, every MP4 decodes (ffmpeg -xerror),
     the page has no user paths or unfilled [LINK]/[CHANNEL] fields, node --check passes

Output: --out (default build/trailer/contest): Full/, Discord/, Organizer/ and the two ZIPs.
The marketing folder is only read. Fill in the announcement's [fields] before posting.
"""
import argparse
import hashlib
import html as htmllib
import json
import re
import shutil
import subprocess as sp
import sys
import tempfile
import wave
import zipfile
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageOps

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import trailer_paths  # noqa: E402

TEXTS = HERE / "contest"
RATE = 48000
GOLD, IVORY, INK = "#FFDA3A", "#FFF1D5", "#090D12"
TOP = "GoldenEye VR Challenge"
# a user's path, a test address or an announcement field left unfilled
LEAKS = re.compile(r"[A-Za-z]:[\\/]Users|/home/|127\.0\.0\.1|\[LINK\]|\[CHANNEL\]")


def text(path, copy):
    Path(path).write_text(copy.strip() + "\n", encoding="utf-8")


def read(name):
    return (TEXTS / name).read_text(encoding="utf-8").strip()


# ---------------------------------------------------------------- footage

def cut_clips(spec, out, captures, footage_from):
    """Footage/NN.mp4 in each edition"""
    full = out / "Full" / "Footage"
    small = out / "Discord" / "Footage"
    full.mkdir(parents=True, exist_ok=True)
    small.mkdir(parents=True, exist_ok=True)
    eds = spec["editions"]
    archive = zipfile.ZipFile(footage_from) if footage_from else None
    for clip in spec["clips"]:
        dest = full / f"{clip['id']}.mp4"
        if archive:
            dest.write_bytes(archive.read(f"{TOP}/Footage/{clip['id']}.mp4"))
        else:
            src = trailer_paths.resolve(clip["src"], captures)
            if not src.is_file():
                raise SystemExit(f"contest_kit: clip {clip['id']} needs {src} (shoot.py, or --footage-from an earlier Full ZIP)")
            encode(src, clip["start"], clip["seconds"], dest, ["-vf", f"fps={eds['Full']['fps']}", *eds["Full"]["video"]])
        # the previews come from the Full clip: the same frames, whatever its source
        small_ed = eds["Discord"]
        encode(dest, 0, clip["seconds"], small / dest.name,
               ["-vf", f"fps={small_ed['fps']},scale={small_ed['scale']}", *small_ed["video"]])
        print(f"  clip {clip['id']} {clip['name']}", flush=True)


def encode(src, start, seconds, dest, options):
    sp.run(["ffmpeg", "-y", "-v", "error", "-ss", str(start), "-i", str(src), "-t", str(seconds), "-map", "0:v:0", "-an",
            "-map_metadata", "-1", "-c:v", "libx264", "-pix_fmt", "yuv420p", *options, "-movflags", "+faststart", str(dest)],
           check=True)


# ---------------------------------------------------------------- texts

def write_texts(spec, folder, edition):
    ed = spec["editions"][edition]
    clips, groups = spec["clips"], spec["groups"]
    brief, tips = read("brief.txt"), read("capture card.txt")
    ideas = "\n\n".join(f"{g['family']}   /   {g['name']}\n{g['idea']}" for g in groups)
    text(folder / "Brief.txt", brief)
    text(folder / "Capture card.txt", tips + "\n\n" + ideas)
    text(folder / "Entry form.txt", read("entry form.txt"))
    clip_lines = "\n".join(f"{c['id']}.mp4 | {c['name']} | {c['seconds']:g}s | {c['note']}" for c in clips)
    text(folder / "Media notes.txt", ed["about"] + "\n" + read("media notes.txt") + "\n\n" + clip_lines +
         "\n\nSee Audio/Cue sheet.txt for Night Shift, the 60-second score, and editing markers.")
    text(folder / "Audio" / "Cue sheet.txt", read("cue sheet.txt"))
    buttons = "".join(f'<button data-id="{c["id"]}" data-note="{htmllib.escape(c["note"])}">{c["id"]}　{c["name"]}</button>'
                      for c in clips)
    items = "".join(f'<label><input type="checkbox" value="{g["family"]} • {g["name"]}"><span><small>{g["family"]}</small>'
                    f'<b>{g["name"]}</b>{g["idea"]}</span></label>' for g in groups)
    page = read("start here.html")
    for token, value in [("BRIEFCOPY", brief + "\n"), ("EDITION", ed["about"]), ("BUTTONS", buttons), ("AUDIOEXT", ed["audio"]),
                         ("TIPS", tips + "\n"), ("ITEMS", items)]:
        page = page.replace(token, value)
    text(folder / "START HERE.html", page)


def organizer(out):
    host = out / "Organizer"
    host.mkdir(parents=True, exist_ok=True)
    text(host / "Discord announcement - edit first.txt", read("discord announcement.txt"))
    text(host / "Run of show.txt", read("run of show.txt"))
    text(host / "Judge sheet.txt", read("judge sheet.txt"))
    return host


# ---------------------------------------------------------------- brand

def brand(spec, out, host):
    logo = Image.open(trailer_paths.logo()).convert("RGBA")
    full, small = out / "Full" / "Brand", out / "Discord" / "Brand"
    for folder in (full, small):
        folder.mkdir(parents=True, exist_ok=True)
    logo.save(full / "Logo.png")
    logo.resize((1200, 400), Image.Resampling.LANCZOS).quantize(256).save(small / "Logo.png")
    face = str(trailer_paths.font(700))

    def place(canvas, width, top):
        resized = logo.resize((width, width // 3), Image.Resampling.LANCZOS)
        canvas.paste(resized, ((canvas.width - width) // 2, top), resized)

    def title(canvas, copy, size, top, color=IVORY):
        draw = ImageDraw.Draw(canvas)
        font = ImageFont.truetype(face, size)
        assert draw.textlength(copy, font=font) < canvas.width * .94, copy
        draw.text((canvas.width // 2, top), copy, font=font, fill=color, anchor="mt")

    card = Image.new("RGB", (1920, 1080), INK)
    place(card, 1280, 160)
    title(card, "GoldenEyeVR.com", 108, 655, GOLD)
    title(card, "Original GoldenEye 007 ROM required.", 50, 845)
    card.save(full / "End card.png")
    card.quantize(256).save(small / "End card.png")

    banner = Image.new("RGB", (1600, 900), INK)
    for index, code in enumerate(spec["banner_clips"]):
        frame = sp.run(["ffmpeg", "-v", "error", "-i", str(out / "Full" / "Footage" / f"{code}.mp4"), "-vf", r"select=eq(n\,122)",
                        "-frames:v", "1", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], capture_output=True, check=True).stdout
        probe = sp.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height", "-of", "csv=p=0",
                        str(out / "Full" / "Footage" / f"{code}.mp4")], capture_output=True, text=True, check=True).stdout
        w, h = map(int, probe.strip().split(",")[:2])
        tile = ImageOps.fit(Image.frombytes("RGB", (w, h), frame[:w * h * 3]), (530, 480))
        banner.paste(tile, (index * 535, 0))
    pixels = np.asarray(banner).astype(float)
    alpha = np.interp(np.arange(900), [0, 160, 300, 480, 900], [.7, .98, .9, 0, 0])[:, None, None]
    banner = Image.fromarray(np.uint8(np.clip(pixels * alpha * 1.24 + (1 - alpha) * np.array([9, 13, 18]), 0, 255)))
    place(banner, 680, 230)
    title(banner, "COMMUNITY TRAILER CHALLENGE", 110, 507, GOLD)
    title(banner, "Your friend hasn’t played since 1997. Bring them back.", 56, 644)
    ImageDraw.Draw(banner).line((230, 748, 1370, 748), fill="#605431", width=2)
    title(banner, "45–90 SECONDS     /     16:9     /     NO HEADSET REQUIRED", 40, 792, GOLD)
    banner.save(host / "Discord banner.png")


# ---------------------------------------------------------------- audio

class Synth:
    """the kit's original score: three stems (percussion, pulse, keys)"""

    def __init__(self, seconds, seed=707):
        self.rng = np.random.default_rng(seed)
        self.tracks = np.zeros((3, RATE * seconds), np.float32)

    def sound(self, at, duration, hz, kind, level, bank=None):
        bank = self.tracks if bank is None else bank
        track = 0 if kind in ("kick", "rim", "tick") else 1 if kind == "bass" else 2
        part = bank[track, round(at * RATE):round((at + duration) * RATE)]
        clock = np.arange(len(part)) / RATE
        phase = clock * 2 * np.pi * hz
        if kind == "kick":
            signal = np.sin(phase + 15 * (1 - np.exp(-clock * 48))) * np.exp(-clock * 11)
        elif kind in ("rim", "tick", "rise"):
            noise = np.diff(self.rng.normal(size=len(part)), prepend=0) * .23
            if kind == "rise":
                signal = np.convolve(noise, np.ones(6), mode="same") * (clock / duration) ** 3
            else:
                signal = (noise + .44 * np.sin(phase)) * np.exp(-clock * (29 if kind == "rim" else 70))
        elif kind == "bass":
            signal = np.tanh(1.5 * np.sin(phase) + .34 * np.sin(phase * 2) + .14 * np.sin(phase * 3)) * np.exp(-clock * 3.4)
        elif kind == "pluck":
            signal = (np.sin(phase) + .27 * np.sin(2.008 * phase) + .14 * np.sin(3 * phase)) * np.exp(-clock * 6)
        else:   # pad
            signal = (np.sin(phase) + .75 * np.sin(phase * 1.004) + .35 * np.sin(phase * 2)) * np.minimum(clock * 4, 1) * np.exp(-clock * .6)
        part += level * signal * np.minimum(1, clock * 500) * np.minimum(1, (duration - clock) * 90)


def night_shift():
    """30 two-second bars: sparse open, drums at 0:08, break at 0:38, double time, sweep, final hit"""
    s = Synth(60)
    for bar in range(30):
        at = 2 * bar
        root = [38, 38, 34, 36, 38, 41, 36, 33][bar % 8]
        hz = 73.416 if bar == 29 else 440 * 2 ** ((root - 69) / 12)
        if bar in (7, 19, 28):
            s.sound(at, 1.94, 0, "rise", .38)
        if bar in (8, 20, 29):
            s.sound(at, .96, 44, "kick", .87)
        if bar in (19, 28):
            continue
        for interval in [12, 19, 27 if root in (38, 33) else 28]:
            s.sound(at, 1.93, hz * 2 ** (interval / 12), "pad", .066)
        if bar == 29:
            s.sound(at, 1.92, hz, "bass", .62)
            s.sound(at, 1.8, hz * 4, "pluck", .32)
            break
        for offset in ([0, 1.5] if bar < 4 else [0, .75, 1, 1.75]):
            s.sound(at + offset, .46, hz * (2 if offset == 1.75 else 1), "bass", .34)
        for beat in range(8 if bar < 20 else 16):
            s.sound(at + beat / (4 if bar < 20 else 8), .095, 2300, "tick", .11 if beat % 2 else .055)
        if bar >= 4:
            for offset in ([0, .75, 1.25] if bar % 2 else [0, 1, 1.375]):
                s.sound(at + offset, .42, 50, "kick", .68)
            for offset in [.5, 1.5]:
                s.sound(at + offset, .24, 218, "rim", .45)
        if bar >= 8 or bar % 2 == 0:
            for offset, step in zip([.25, .625, 1.25, 1.5], ([24, 31, 29, 24] if bar % 2 else [31, 36, 34, 31])):
                s.sound(at + offset, .65, hz * 2 ** (step / 12), "pluck", .145)
                s.sound(at + offset + .375, .44, hz * 2 ** (step / 12), "pluck", .041)
    s.tracks *= .89 / abs(s.tracks.sum(axis=0)).max()
    return s


def wav(path, signal):
    with wave.open(str(path), "wb") as stream:
        stream.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        stream.writeframes((np.clip(signal, -.99, .99) * 32767).astype("<i2").tobytes())


def audio(out, switch_cue):
    full, small = out / "Full" / "Audio", out / "Discord" / "Audio"
    for folder in (full, small):
        folder.mkdir(parents=True, exist_ok=True)
    score = night_shift()
    for name, track in zip(["Percussion", "Pulse", "Keys"], score.tracks):
        wav(full / f"Stem - {name}.wav", track)
    wav(full / "Night Shift.wav", score.tracks.sum(axis=0))
    sp.run(["ffmpeg", "-y", "-v", "error", "-i", str(full / "Night Shift.wav"), "-b:a", "144k", str(small / "Night Shift.mp3")],
           check=True)
    for name, kind, hz, duration in [("Impact", "kick", 48, 1), ("Signal", "pluck", 880, .8), ("Sweep", "rise", 0, 1),
                                     ("Click", "tick", 1650, .16)]:
        bank = np.zeros((3, RATE), np.float32)
        score.sound(0, duration, hz, kind, .74, bank)
        for folder in (small, full):
            wav(folder / f"{name}.wav", bank.sum(axis=0)[:round(RATE * duration)])
    cue = Path(switch_cue) if switch_cue else trailer_paths.marketing() / "GEVR Switch 060" / "Switch - original cue.wav"
    if cue.is_file():
        for folder in (small, full):
            shutil.copyfile(cue, folder / "Switch.wav")
    else:
        print(f"contest_kit: no Switch cue at {cue}: the page's Switch link will be dead (--switch-cue)", file=sys.stderr)


# ---------------------------------------------------------------- package + check

def package(out):
    zips = []
    for label in ("Discord", "Full"):
        folder = out / label
        target = out / f"GEVR-Trailer-Challenge-{label}.zip"
        with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED, compresslevel=5) as bundle:
            for path in sorted(folder.rglob("*")):
                if path.is_file() and path.suffix in (".txt", ".html", ".mp4", ".png", ".mp3", ".wav"):
                    bundle.write(path, f"{TOP}/{path.relative_to(folder).as_posix()}")
        zips.append(target)
        print(f"{target.name}: {target.stat().st_size:,} bytes")
    text(out / "Organizer" / "SHA256.txt",
         "\n".join(f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}" for p in zips))
    return zips


def verify(spec, zips):
    problems = []
    for target in zips:
        with zipfile.ZipFile(target) as z:
            bad = z.testzip()
            if bad:
                problems.append(f"{target.name}: damaged at {bad}")
            names = set(z.namelist())
            page = z.read(f"{TOP}/START HERE.html").decode("utf-8")
            ids = re.findall(r'data-id="(\d+)"', page)
            if sorted(set(ids)) != sorted(c["id"] for c in spec["clips"]) or len(ids) != len(set(ids)):
                problems.append(f"{target.name}: the page's clips are not the 16 in contest.json")
            for ref in re.findall(r'(?:href|src)="([^"#:]+)"', page):
                if f"{TOP}/{ref}" not in names:
                    problems.append(f"{target.name}: the page links {ref}, not in the ZIP")
            for name in names:
                if name.endswith((".txt", ".html")):
                    leak = LEAKS.search(z.read(name).decode("utf-8", "replace"))
                    if leak:
                        problems.append(f"{target.name}: {name} has {leak[0]!r}")
            node = shutil.which("node")
            if node:
                script = page.split("<script>")[-1].split("</script>")[0]
                if sp.run([node, "--check"], input=script, text=True, encoding="utf-8", capture_output=True).returncode:
                    problems.append(f"{target.name}: the page's script does not parse")
            decoded = 0
            with tempfile.TemporaryDirectory() as tmp:
                for name in sorted(n for n in names if n.endswith((".mp4", ".mp3", ".wav"))):
                    path = Path(tmp) / Path(name).name
                    path.write_bytes(z.read(name))
                    result = sp.run(["ffmpeg", "-v", "error", "-xerror", "-i", str(path), "-f", "null", "-"], capture_output=True, text=True)
                    if result.returncode or result.stderr.strip():
                        problems.append(f"{target.name}: {name} does not decode cleanly: {result.stderr.strip()[:200]}")
                    else:
                        decoded += 1
                    path.unlink()
            print(f"{target.name}: {len(names)} files, {decoded} media decoded, {len(ids)} clip links")
    for problem in problems:
        print("PROBLEM", problem)
    return problems


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter,
                                 epilog=__doc__.split("\n\n", 1)[1])
    ap.add_argument("--out", help="output folder (default build/trailer/contest)")
    ap.add_argument("--captures", help="where shoot.py's takes are (default build/trailer/captures)")
    ap.add_argument("--footage-from", help="take the Full clips from an earlier GEVR-Trailer-Challenge-Full.zip")
    ap.add_argument("--switch-cue", help="the 16 s Switch cue (default: the marketing folder's GEVR Switch 060 copy)")
    ap.add_argument("--no-verify", action="store_true", help="skip the checks")
    args = ap.parse_args()
    spec = json.loads((TEXTS / "contest.json").read_text(encoding="utf-8"))
    out = Path(args.out or trailer_paths.BUILD / "contest")
    if out.resolve().is_relative_to(trailer_paths.marketing().resolve()):
        ap.error("--out is inside the marketing folder: build elsewhere and copy what you approve")
    for label in ("Full", "Discord"):
        if (out / label).exists():
            shutil.rmtree(out / label)
        (out / label / "Audio").mkdir(parents=True)
    print("footage")
    cut_clips(spec, out, args.captures, args.footage_from)
    print("texts, brand, audio")
    host = organizer(out)
    for label in ("Full", "Discord"):
        write_texts(spec, out / label, label)
    brand(spec, out, host)
    audio(out, args.switch_cue)
    zips = package(out)
    return len(verify(spec, zips)) if not args.no_verify else 0


if __name__ == "__main__":
    sys.exit(main())
