"""A feature short (24-30 s, vertical 1080x1920 + widescreen 1920x1080) rendered from its spec.

    python tools/trailer/short.py tools/trailer/shorts/your_house.json            # both cuts
    python tools/trailer/short.py SPEC --proof                 # contact sheets only (fast)
    python tools/trailer/short.py SPEC --only vertical --out %TEMP%/gevr-short
    python tools/trailer/short.py SPEC --voice-from "<marketing>/GEVR - Your House"

The spec (tools/trailer/shorts/*.json, PLAYBOOK.md) holds everything per short: sources,
beats (clip in/out, focus, zoom, layout, kicker + title), the end card and the audio
(narration lines, impacts, music cues). sound.py makes the audio; this draws every frame
with numpy + Pillow and pipes it to ffmpeg (H.264 CRF 16, AAC 256k, loudnorm to -15 LUFS
integrated / -1.6 dBTP: what the published shorts measured).

Output: build/trailer/shorts/<slug>/ unless --out (never the marketing folder by default):
"Vertical - <Title>.mp4", "Widescreen - <Title>.mp4", Voice.wav, Effects.wav, <Title>.srt.
Check them with tools/trailer/check.py.
"""
import argparse
import json
import math
import os
import subprocess as sp
import sys
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sound  # noqa: E402
import trailer_paths  # noqa: E402

FPS = 30
SIZES = {True: (1080, 1920), False: (1920, 1080)}
CYAN = (242, 195, 45)        # the thin rule on boxed shots and panels (RGB)
SCAN = (244, 195, 66)        # the house-scan sweep and reticle
INK = (9, 13, 18)
IMAGE_EXT = (".png", ".jpg", ".jpeg", ".bmp", ".webp")

# what every short shares; a spec's "theme" overrides any of it ([widescreen, vertical] pairs)
THEME = {
    "gold": "#ffda3a", "ivory": "#fff1d5", "kicker_color": "#fff6df",
    "title_top": [845, 1390], "title_size": [111, 111], "kicker_size": [56, 56], "kicker_gap": 79,
    "title_width": [1640, 873], "drop": 22, "flash": 62, "flash_decay": 13, "shade": True,
    "kicker_top": None,
    "end": {"brand_top": [110, 505], "brand_width": [1140, 946], "feature_top": [528, 884], "feature_size": 116,
            "sub_top": [664, 1020], "sub_size": 53, "url_top": [796, 1190], "url_size": 68,
            "credit_top": [943, 1430], "credit_size": 36, "blur": 4,
            "url": "GOLDENEYEVR.COM", "credit": "MUSIC  /  ANDY GILLION  \u2022  FULL METAL REMIX"},
}


def pair(value, vertical):
    """a [widescreen, vertical] pair, or one value for both"""
    return value[1 if vertical else 0] if isinstance(value, list) and len(value) == 2 and not isinstance(value[0], list) else value


def lerp_param(value, phase, src_time=None, default=0.0):
    """a number, [start, end] over the beat, or {"src": [[t, v], ...]} keyed by the source time"""
    if value is None:
        return default
    if isinstance(value, dict):
        keys = value.get("src") or value.get("phase")
        x = src_time if "src" in value else phase
        xs, ys = zip(*keys)
        return float(np.interp(x, xs, ys))
    if isinstance(value, list):
        return value[0] + (value[1] - value[0]) * phase
    return float(value)


class Source:
    """frames of a clip (sequential ffmpeg decode, seeking only when needed) or a still"""

    def __init__(self, path):
        self.path = Path(path)
        if not self.path.is_file():
            raise FileNotFoundError(f"source missing: {self.path}")
        self.proc = None
        self.still = None
        if self.path.suffix.lower() in IMAGE_EXT:
            self.still = np.asarray(Image.open(self.path).convert("RGB"))
            return
        info = json.loads(sp.check_output(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
                                           "stream=width,height,r_frame_rate:format=duration", "-of", "json", str(self.path)]))
        stream = info["streams"][0]
        self.w, self.h = int(stream["width"]), int(stream["height"])
        num, den = stream["r_frame_rate"].split("/")
        self.fps = float(num) / float(den)
        self.duration = float(info["format"]["duration"])
        self.next = 0
        self.last = np.zeros((self.h, self.w, 3), np.uint8)

    def open(self, index):
        self.close()
        self.proc = sp.Popen(["ffmpeg", "-v", "error", "-ss", f"{index / self.fps:.4f}", "-i", str(self.path),
                              "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], stdout=sp.PIPE, stdin=sp.DEVNULL,
                             stderr=sp.DEVNULL)   # killed mid-stream on every seek: its "broken pipe" is noise
        self.next = index

    def at(self, t):
        if self.still is not None:
            return self.still
        index = round(min(max(t, 0), self.duration - 1 / self.fps) * self.fps)
        if index == self.next - 1:
            return self.last
        if self.proc is None or index < self.next or index > self.next + 3 * self.fps:
            self.open(index)
        size = self.w * self.h * 3
        while self.next <= index:
            buf = self.proc.stdout.read(size)
            if len(buf) < size:
                self.next = index + 1
                break
            self.last = np.frombuffer(buf, np.uint8).reshape(self.h, self.w, 3)
            self.next += 1
        return self.last

    def close(self):
        if self.proc:
            self.proc.stdout.close()
            self.proc.kill()
            self.proc.wait()
            self.proc = None


def resize(frame, w, h):
    return np.array(Image.fromarray(np.ascontiguousarray(frame)).resize((int(w), int(h)), Image.BILINEAR))


def fit(frame, w, h, focus=.5, zoom=1.0, vfocus=.5):
    """fill w x h from frame: crop to the aspect (around focus), zoomed in by zoom"""
    rows, cols = frame.shape[:2]
    ratio = max(w / cols, h / rows) * zoom
    wide, high = min(cols, round(w / ratio)), min(rows, round(h / ratio))
    left = int(np.clip(cols * focus - wide / 2, 0, cols - wide))
    top = int(np.clip(rows * vfocus - high / 2, 0, rows - high))
    return resize(frame[top:top + high, left:left + wide], w, h)


def blurred(frame, w, h, divide):
    small = Image.fromarray(frame).resize((120, 90), Image.BILINEAR).filter(ImageFilter.GaussianBlur(2.2))
    return (np.asarray(small.resize((w, h), Image.BILINEAR)) // divide).astype(np.uint8)


def gain(frame, alpha=1.0, beta=0.0):
    if alpha == 1 and beta == 0:
        return frame
    return np.clip(frame.astype(np.float32) * alpha + beta, 0, 255).astype(np.uint8)


def trim(frame, crop):
    """crop: [top, bottom, left, right] pixels off the edges"""
    if not crop:
        return frame
    top, bottom, left, right = crop
    rows, cols = frame.shape[:2]
    return frame[top:rows - bottom, left:cols - right]


def cut(frame, beat):
    """rect: [y0, y1, x0, x1] in pixels; rect_frac: the same as fractions of the frame"""
    if beat.get("rect"):
        y0, y1, x0, x1 = beat["rect"]
        return frame[y0:y1, x0:x1]
    if beat.get("rect_frac"):
        rows, cols = frame.shape[:2]
        y0, y1, x0, x1 = beat["rect_frac"]
        return frame[round(rows * y0):round(rows * y1), round(cols * x0):round(cols * x1)]
    return frame


def hline(canvas, y, x0, x1, color, width):
    canvas[max(0, y - width // 2):y + (width + 1) // 2, max(0, x0):max(0, x1)] = color


def vline(canvas, x, y0, y1, color, width):
    canvas[max(0, y0):max(0, y1), max(0, x - width // 2):x + (width + 1) // 2] = color


def corners(canvas, rect, color, arm, width):
    left, top, right, bottom = rect
    for x, dx in ((left, 1), (right, -1)):
        for y, dy in ((top, 1), (bottom, -1)):
            hline(canvas, y, min(x, x + dx * arm), max(x, x + dx * arm), color, width)
            vline(canvas, x, min(y, y + dy * arm), max(y, y + dy * arm), color, width)


@lru_cache(None)
def lettering(text, size, color, maxwidth):
    """the title face, shrunk to fit, with a thin dark stroke (RGBA)"""
    face = ImageFont.truetype(str(trailer_paths.font()), size)
    box = face.getbbox(text)
    width = box[2] - box[0]
    if width > maxwidth and size > 12:
        return lettering(text, size - 2, color, maxwidth)
    image = Image.new("RGBA", (width + 22, box[3] - box[1] + 22))
    ImageDraw.Draw(image).text((11 - box[0], 11 - box[1]), text, font=face, fill=color, stroke_width=2, stroke_fill="#090d12")
    return np.asarray(image)


def paste(canvas, rgba, left, top):
    left, top = round(left), round(top)
    h, w = canvas.shape[:2]
    x0, y0, x1, y1 = max(left, 0), max(top, 0), min(w, left + rgba.shape[1]), min(h, top + rgba.shape[0])
    if x1 <= x0 or y1 <= y0:
        return
    patch = rgba[y0 - top:y1 - top, x0 - left:x1 - left].astype(np.float32)
    alpha = patch[:, :, 3:] / 255
    tile = canvas[y0:y1, x0:x1].astype(np.float32)
    canvas[y0:y1, x0:x1] = (patch[:, :, :3] * alpha + tile * (1 - alpha)).astype(np.uint8)


def words(canvas, text, size, center, top, color, maxwidth=950):
    if text:
        glyph = lettering(text, int(size), color, int(maxwidth))
        paste(canvas, glyph, center - glyph.shape[1] / 2, top)
    return canvas


@lru_cache(None)
def logo(width):
    image = Image.open(trailer_paths.logo()).convert("RGBA")
    return np.asarray(image.resize((int(width), int(width / 3)), Image.LANCZOS))


def brand(canvas, center, top, width):
    patch = logo(int(width))
    paste(canvas, patch, center - width / 2, top)


@lru_cache(None)
def shade(w, h):
    """darkens the top a little and the bottom a lot, so captions read"""
    ramp = np.interp(np.arange(h) / h, [0, .22, .61, .85, 1], [.62, 1, 1, .33, .1]).astype(np.float32)
    return ramp[:, None, None]


@lru_cache(None)
def room_art():
    """the 1997 living-room key art (Remember 1997_ GoldenEye Living Room.png, 941 x 1672),
    top 925 rows; its telly's screen is rows 405-695, columns 282-697"""
    path = next(trailer_paths.marketing().glob("Remember*.png"))
    return np.asarray(Image.open(path).convert("RGB"))[:925]


class Short:
    def __init__(self, spec, captures=None, overrides=None):
        self.spec = spec
        self.theme = dict(THEME, **spec.get("theme", {}))
        self.theme["end"] = dict(THEME["end"], **spec.get("theme", {}).get("end", {}))
        self.duration = spec["duration"]
        refs = dict(spec["sources"], **(overrides or {}))
        self.sources = {name: Source(trailer_paths.resolve(ref, captures)) for name, ref in refs.items()}
        self.beats = spec["beats"]
        self.end = spec.get("end")

    def close(self):
        for source in self.sources.values():
            source.close()

    def beat_at(self, t):
        index = max(i for i, beat in enumerate(self.beats) if t >= beat["at"])
        nxt = self.beats[index + 1]["at"] if index + 1 < len(self.beats) else (self.end["at"] if self.end else self.duration)
        return index, self.beats[index], nxt

    def src_time(self, beat, elapsed, span):
        start = beat.get("in", 0)
        if "out" in beat:
            t = start + (beat["out"] - start) * (elapsed / span if span else 0)
        else:
            t = start + elapsed * beat.get("speed", 1)
        return min(t, beat.get("max", t))

    def draw(self, t, vertical):
        w, h = SIZES[vertical]
        th = self.theme
        if self.end and t >= self.end["at"]:
            return self.end_card(t, vertical)
        index, raw, nxt = self.beat_at(t)
        beat = dict(raw, **raw.get("vertical" if vertical else "wide", {}))
        elapsed = t - beat["at"]
        span = nxt - beat["at"]
        phase = elapsed / span if span else 0
        at = self.src_time(beat, elapsed, span)
        layout = beat.get("layout", "fill")
        frame = None if layout == "panels" else cut(trim(self.sources[beat["src"]].at(at), beat.get("crop")), beat)
        focus = lerp_param(beat.get("focus"), phase, at, .5)
        zoom = lerp_param(beat.get("zoom"), phase, at, 1.0)
        if beat.get("zoom_curve") == "cubic" and isinstance(beat.get("zoom"), list):
            zoom = beat["zoom"][0] + (beat["zoom"][1] - beat["zoom"][0]) * phase ** 3
        if beat.get("stack_with"):
            other = trim(self.sources[beat["stack_with"]].at(at), beat.get("crop"))
            frame = np.vstack([other, frame]).copy()
            mid = other.shape[0]
            frame[mid - 5:mid + 5] = CYAN
        if layout == "room":
            back = self.room(frame, w, h, vertical, zoom if beat.get("zoom") is not None else 1.01 + .22 * phase ** 3)
        elif layout == "scan":
            back = self.scan(frame, w, h, vertical, focus, elapsed)
        elif layout == "boxed":
            back = self.boxed(frame, w, h, phase, beat.get("box_scale", 1))
        elif layout == "tiles" and vertical:
            back = self.tiles(frame, beat["tiles"])
        elif layout == "panels":
            back = self.panels(beat, elapsed, w, h, vertical)
        else:
            back = fit(frame, w, h, focus, zoom, beat.get("vfocus", .5))
        back = gain(back, *beat.get("gain", [1, 0]))
        if beat.get("shade", th["shade"]) and not (layout == "panels" and not beat.get("title")):
            back = (back.astype(np.float32) * shade(w, h)).astype(np.uint8)
        else:
            back = back.copy()
        if beat.get("brackets"):
            corners(back, beat["brackets"], (255, 220, 57), 78, 9)
        self.captions(back, beat, elapsed, vertical)
        for item in beat.get("texts", []):
            words(back, item["text"], pair(item["size"], vertical), w // 2, pair(item["y"], vertical),
                  item.get("color", th["ivory"]), pair(item.get("width", [1650, 950]), vertical))
        if beat.get("flash", index > 0):
            back = gain(back, 1, max(0, 1 - elapsed * th["flash_decay"]) * th["flash"])
        return back

    def captions(self, back, beat, elapsed, vertical):
        th = self.theme
        w = back.shape[1]
        center = w // 2
        top = pair(th["title_top"], vertical) + int(th["drop"] * max(0, 1 - elapsed * 6) ** 2 if beat.get("drop", True) else 0)
        top += beat.get("title_shift", 0)
        kicker, title = beat.get("kicker", ""), beat.get("title", "")
        if kicker:
            ktop = pair(th["kicker_top"], vertical) if th["kicker_top"] else top - th["kicker_gap"]
            words(back, kicker, pair(th["kicker_size"], vertical), center, ktop, th["kicker_color"], pair(th["title_width"], vertical))
        if beat.get("caption_box") and not vertical and title:
            glyph = lettering(title, 58, th["gold"], 710)
            middle = beat["caption_box"]
            half = glyph.shape[1] // 2 + 23
            back[middle - 42:middle + 42, center - half:center + half] = (11, 12, 14)
            paste(back, glyph, center - glyph.shape[1] / 2, middle - glyph.shape[0] / 2)
        elif vertical and beat.get("title_lines"):
            upper, lower = beat["title_lines"]
            words(back, upper, 102, center, top - 35, th["gold"], 890)
            words(back, lower, 112, center, top + 60, th["gold"], 890)
        elif title:
            words(back, title, pair(th["title_size"], vertical), center, top, th["gold"], pair(th["title_width"], vertical))

    def room(self, frame, w, h, vertical, zoom):
        """the game on the 1997 living room's telly (scanlines), pushing in"""
        photo = room_art().copy()
        screen = fit(frame, 415, 290).copy()
        screen[::3] //= 2
        photo[405:695, 282:697] = screen
        if vertical:
            body = photo[160:]
            body = np.vstack([body, body[::-1][:125]])
            return fit(body, w, h, .52, zoom)
        return fit(photo[195:915], w, h, .52, zoom)

    def scan(self, frame, w, h, vertical, focus, elapsed):
        """the house-scan model: brightened, a sweep line and a reticle"""
        model = gain(frame, 1.3)
        if vertical:
            back = np.zeros((h, w, 3), np.uint8)
            back[370:1450] = fit(model, 1080, 1080, focus)
        else:
            back = fit(model, w, h, focus)
        line = int((elapsed % 1.65) / 1.65 * h)
        hline(back, line, 0, w, SCAN, 2)
        center = w // 2
        corners(back, (center - 80, h // 2 - 80, center + 80, h // 2 + 80), SCAN, 32, 4)
        return back

    def boxed(self, frame, w, h, phase, scale_by):
        """a 16:9 (or any) picture letterboxed over its own blur, with thin rules"""
        back = blurred(frame, w, h, 4)
        scale = min(w / frame.shape[1], h * .71 / frame.shape[0]) * (1 + .045 * phase) * scale_by
        tile = resize(frame, frame.shape[1] * scale, frame.shape[0] * scale)
        left = max(0, (tile.shape[1] - w) // 2)
        tile = tile[:, left:left + w]
        top = int(h * .464 - tile.shape[0] / 2)
        left = (w - tile.shape[1]) // 2
        y0, y1 = max(0, top), min(h, top + tile.shape[0])
        back[y0:y1, left:left + tile.shape[1]] = tile[y0 - top:y1 - top]
        for row in (top, top + tile.shape[0]):
            hline(back, row, left, left + tile.shape[1], CYAN, 3)
        return back

    def tiles(self, frame, tiles):
        """split-screen panes rearranged for portrait: 1 band, 2 stacked, 4 in a 2x2 grid"""
        w, h = SIZES[True]
        back = blurred(frame, w, h, 3)
        panes = [frame[y0:y1, x0:x1] for y0, y1, x0, x1 in tiles]
        if len(panes) == 1:
            back[304:1516] = fit(panes[0], 1080, 1212)
        elif len(panes) == 2:
            for row, pane in enumerate(panes):
                top = 310 + row * 616
                back[top:top + 608] = fit(pane, 1080, 608)
        else:
            for num, pane in enumerate(panes[:4]):
                row, col = divmod(num, 2)
                top, left = 367 + row * 546, col * 544
                back[top:top + 540, left:left + 536] = fit(pane, 536, 540)
        return back

    def panels(self, beat, elapsed, w, h, vertical):
        """two or three sources side by side (stacked in portrait), each named"""
        th = self.theme
        items = beat["panels"]
        count = len(items)
        out = []
        for num, item in enumerate(items):
            at = item.get("in", beat.get("in", 0)) + elapsed * item.get("speed", beat.get("speed", 1))
            frame = trim(self.sources[item["src"]].at(at), item.get("crop", beat.get("crop")))
            wide, high = (w, h // count) if vertical else (w // count, h)
            panel = gain(fit(frame, wide, high), 1.18, 2).copy()
            name_y = pair(item.get("name_y", beat.get("name_y", [62, 164 if num == 0 else 62])), vertical)
            words(panel, item.get("name", ""), 54, wide // 2, name_y, th["gold"])
            if vertical:
                panel[:4] = CYAN
            else:
                panel[:, :4] = CYAN
            out.append(panel)
        back = np.vstack(out) if vertical else np.hstack(out)
        return np.ascontiguousarray(back[:h, :w])

    def end_card(self, t, vertical):
        w, h = SIZES[vertical]
        th, end = self.theme, self.theme["end"]
        card = dict(end, **self.end)
        elapsed = t - card["at"]
        src = self.sources[card["src"]]
        frame = trim(src.at(card.get("in", 0) + elapsed * card.get("speed", .77)), card.get("crop"))
        if card.get("room"):
            frame = self.room(frame, w, h, vertical, 1.12)
        back = blurred(frame, w, h, card["blur"])
        center = w // 2
        brand(back, center, pair(card["brand_top"], vertical), pair(card["brand_width"], vertical))
        words(back, card["feature"], card["feature_size"], center, pair(card["feature_top"], vertical), th["gold"], 900 if vertical else 1600)
        words(back, card.get("sub", ""), card["sub_size"], center, pair(card["sub_top"], vertical), th["ivory"], 1000 if vertical else 1700)
        words(back, card["url"], card["url_size"], center, pair(card["url_top"], vertical), th["gold"])
        words(back, card["credit"], card["credit_size"], center, pair(card["credit_top"], vertical), th["ivory"], 1000 if vertical else 1700)
        return gain(back, min(1, (self.duration - t) * 3))


def proof(short, spec, out):
    """contact sheets: 16 moments per orientation"""
    times = spec.get("proof") or list(np.linspace(.4, spec["duration"] - .6, 16).round(2))
    for vertical in (True, False):
        tiles = [resize(short.draw(t, vertical), *((225, 400) if vertical else (400, 225))) for t in times]
        rows = [np.hstack(tiles[i:i + 4]) for i in range(0, len(tiles) - len(tiles) % 4, 4)]
        name = out / f"proof-{'vertical' if vertical else 'widescreen'}.jpg"
        Image.fromarray(np.vstack(rows)).save(name, quality=88)
        print("proof:", name)


def encode(short, spec, out, vertical, mix):
    w, h = SIZES[vertical]
    name = out / f"{'Vertical' if vertical else 'Widescreen'} - {spec['title']}.mp4"
    credit = spec.get("credit", "Music: Goldeneye - Full Metal Remix (feat. Grant Kirkhope) by Andy Gillion.")
    proc = sp.Popen(["ffmpeg", "-y", "-v", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{w}x{h}", "-r", str(FPS),
                     "-i", "-", "-i", str(mix), "-map", "0:v", "-map", "1:a",
                     "-af", "loudnorm=I=-15:TP=-1.6:LRA=8,aformat=channel_layouts=stereo:sample_rates=48000",
                     "-c:a", "aac", "-b:a", "256k", "-c:v", "libx264", "-preset", "veryfast", "-crf", "16",
                     "-pix_fmt", "yuv420p", "-movflags", "+faststart", "-metadata", "artist=GoldenEye VR",
                     "-metadata", f"comment={credit}", str(name)], stdin=sp.PIPE)
    frames = round(spec["duration"] * FPS)
    for num in range(frames):
        proc.stdin.write(np.ascontiguousarray(short.draw(num / FPS, vertical)).tobytes())
        if num % 150 == 0:
            print(f"  {name.name}: {num}/{frames}", flush=True)
    proc.stdin.close()
    if proc.wait():
        raise SystemExit(f"ffmpeg failed on {name}")
    print("wrote", name)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter,
                                 epilog=__doc__.split("\n\n", 1)[1])
    ap.add_argument("spec", help="tools/trailer/shorts/<slug>.json")
    ap.add_argument("--out", help="output folder (default build/trailer/shorts/<slug>)")
    ap.add_argument("--captures", help="where captures: sources live (default build/trailer/captures)")
    ap.add_argument("--source", action="append", default=[], metavar="NAME=PATH",
                    help="use another file for one of the spec's sources (a stand-in take)")
    ap.add_argument("--only", choices=["vertical", "widescreen"], help="render one cut")
    ap.add_argument("--proof", action="store_true", help="contact sheets only, no audio or video")
    ap.add_argument("--voice-from", help="reuse Voice.wav + Effects.wav from a finished short's folder")
    ap.add_argument("--music", help="the song the music cues cut from (default the marketing folder's remix)")
    args = ap.parse_args()
    spec = sound.load(args.spec)
    out = Path(args.out) if args.out else trailer_paths.BUILD / "shorts" / spec["slug"]
    out.mkdir(parents=True, exist_ok=True)
    short = Short(spec, args.captures, dict(item.split("=", 1) for item in args.source))
    try:
        if args.proof:
            proof(short, spec, out)
            return
        mix = sound.build(spec, out, args.voice_from, music=args.music)
        for vertical in (True, False):
            if args.only and args.only != ("vertical" if vertical else "widescreen"):
                continue
            encode(short, spec, out, vertical, mix)
    finally:
        short.close()


if __name__ == "__main__":
    main()
