"""GoldenEye VR trailer, "One mission. Every screen." (1:52, 16:9).

A scripted edit: the whole cut is the SEGMENTS list below, rendered frame
by frame. Every footage slot carries a shot ID from the community capture
kit (VR01, NET02, ...). Until a real clip exists, the slot plays a stand-in
from the footage and screenshots we already have and shows an amber
"STAND-IN" slate.

Drop-in: put contributor clips in build/trailer/shots/ named the way the
capture kit names them (VR01_T01_quest.mp4 ...). The first file whose name
starts with the shot ID fills the slot; "LOOK01#2" means the second take.
Set in-points in build/trailer/shots/inpoints.json, e.g. {"VR01": 3.5}.
Drop MUSIC.wav/.mp3/.m4a there to replace the temp score, and VO.wav to
replace the scratch narration. Then rerun:

    python tools/trailer/cut.py            # 1080p master + stems + SRT
    python tools/trailer/cut.py --preview  # 640x360, fast
    python tools/trailer/cut.py --clean    # no slates (for review copies)
"""
import argparse
import csv
import glob
import json
import math
import os
import subprocess
import sys
from dataclasses import dataclass, field

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

sys.path.insert(0, os.path.dirname(__file__))
import score  # noqa: E402

FPS = 30
REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(REPO, "build", "trailer")
SHOTS = os.path.join(OUT, "shots")
OP = os.environ.get("GEVR_TRAILER_ASSETS", os.path.expanduser("~/Documents/other_projects")).replace("\\", "/")
MK = os.environ.get("GEVR_TRAILER_MARKETING", os.path.expanduser("~/Pictures/GoldenEye VR Marketing")).replace("\\", "/")
WEB = f"{OP}/goldeneyevr.com/media-src"
APP = f"{MK}/app-store/screenshots"

# Stand-in sources we already have (none of this ships in the final cut).
SRC = {
    "Q": f"{MK}/com.gevr.port-20261016-131429-0.mp4",  # Quest capture, Dam
    "WR": f"{WEB}/clips/watch-raise-src.mp4",            # wrist raise in VR
    "RG": f"{MK}/goldeneyevr-ragdoll-dismemberment.mp4",
    "VHS": f"{MK}/GoldenEyeVR_30s_VHS_Promo_640x480.mp4",  # player in headset
}
TV_BOX = (0.16, 0.25, 0.84, 0.92)
PAD_BOX = (0.05, 0.29, 0.95, 0.89)
PHONE_BOX = (0.24, 0.28, 0.72, 0.91)
IMG = {
    "cover": f"{WEB}/shots/cover.jpg", "facility": f"{WEB}/shots/facility-action.jpg",
    "reload": f"{WEB}/shots/gex-reload.jpg", "lobby": f"{WEB}/shots/lobby.jpg",
    "coop": f"{WEB}/shots/coop-lobby.jpg", "rifle": f"{WEB}/shots/rifle.jpg",
    "scope": f"{WEB}/shots/scope.jpg", "screen": f"{WEB}/shots/screen.jpg",
    "spectate": f"{WEB}/shots/spectate-follow.jpg", "stereo": f"{WEB}/shots/stereo.jpg",
    "watch": f"{WEB}/shots/watch-settings.jpg", "wheel": f"{WEB}/shots/wheel.jpg",
    "agent": f"{MK}/goldeneye-flavor-character.png",
    # app-store shots: (path, crop box) keeps only the gameplay inside the frame
    "tv": (f"{APP}/appletv/02_dam.png", TV_BOX), "tv3": (f"{APP}/appletv/03_aztec.png", TV_BOX),
    "ipad": (f"{APP}/ipad-13/02_dam.png", PAD_BOX), "ipad5": (f"{APP}/ipad-13/05_cradle.png", PAD_BOX),
    "iphone": (f"{APP}/iphone-6.9/03_frigate.png", PHONE_BOX), "iphone4": (f"{APP}/iphone-6.9/04_jungle.png", PHONE_BOX),
    "avp": (f"{APP}/visionpro/02_dam.png", TV_BOX), "avp6": (f"{APP}/visionpro/06_surface.png", TV_BOX),
    "surface": (f"{APP}/iphone-6.3/06_surface.png", PHONE_BOX), "boat": (f"{APP}/iphone-6.3/05_boat.png", PHONE_BOX),
    "jungle": (f"{APP}/appletv/04_jungle.png", TV_BOX), "frigate": (f"{APP}/appletv/05_frigate.png", TV_BOX),
    "dam_banner": f"{REPO}/docs/art/banner_dam.png",
    "logo": f"{MK}/GoldenEye VR Reticle Logo.png",
}

GOLD = (232, 182, 60)
AMBER = (255, 170, 40)
INK = (8, 9, 8)
FONT_BOLD = "C:/Windows/Fonts/bahnschrift.ttf"
FONT_MONO = "C:/Windows/Fonts/consolab.ttf"


# ------------------------------------------------------------------ the edit
@dataclass
class Tile:
    shot: str                 # capture-kit shot ID; "LOOK01#2" = second take
    standin: tuple            # ("v", key, in_s) | ("i", key) | ("i", key, "n64"/"ai")
    label: str = ""           # chip on the tile (grids)
    flip: bool = False        # Mirror Mode stand-in
    ghost: bool = False       # speedrun ghost stand-in


@dataclass
class Seg:
    t: float
    dur: float
    layout: str               # full | grid | compare | mirror | card | end
    tiles: list = field(default_factory=list)
    kicker: str = ""
    title: str = ""
    sub: str = ""
    pos: str = "lowleft"      # lowleft | center | top
    from_n: int = 0           # grid grows from this many tiles
    pop: float = 0.0          # grid: seconds between tile pop-ins
    hit: bool = False         # white flash + impact on the cut
    glitch: bool = True
    audio: float = 0.0        # game audio gain from the first tile
    timer: float = -1.0       # speedrun clock start value (s)
    zoom: float = 0.06        # push-in over the segment


B = score.BAR  # 2.0 s; every cut lands on a bar or half bar

SEGMENTS = [
    # ---- cold open: one unmistakable VR moment
    Seg(0, 4, "full", [Tile("VR01", ("v", "WR", 1.0))], audio=0.6, glitch=False, zoom=0.03),
    Seg(4, 2, "full", [Tile("NET03", ("v", "Q", 48.0))], audio=0.5),
    Seg(6, 2, "card", [Tile("", ("i", "agent"))], kicker="1997", title="NOW YOU'RE INSIDE IT.", pos="center"),
    # ---- crossplay reveal: the wall of screens grows
    Seg(8, 2, "grid", [Tile("NET03", ("v", "Q", 64.0), "QUEST")], hit=True, kicker="CROSSPLAY"),
    Seg(10, 2, "grid", [Tile("NET03", ("v", "Q", 66.0), "QUEST"), Tile("NET02", ("i", "cover"), "WINDOWS")], from_n=1),
    Seg(12, 2, "grid", [Tile("NET03", ("v", "Q", 68.0), "QUEST"), Tile("NET02", ("i", "cover"), "WINDOWS"),
                        Tile("NET01", ("i", "facility"), "BROWSER")], from_n=2),
    Seg(14, 2, "grid", [Tile("NET03", ("v", "Q", 70.0), "QUEST"), Tile("NET02", ("i", "cover"), "WINDOWS"),
                        Tile("NET01", ("i", "facility"), "BROWSER"), Tile("NET04", ("i", "iphone"), "PHONE")], from_n=3),
    Seg(16, 4, "grid", [Tile("NET03", ("v", "Q", 72.0), "QUEST"), Tile("NET02", ("i", "cover"), "WINDOWS"),
                        Tile("NET01", ("i", "facility"), "BROWSER"), Tile("NET04", ("i", "iphone"), "PHONE"),
                        Tile("PLAT09", ("i", "tv"), "APPLE TV"), Tile("PLAT10", ("i", "avp"), "VISION PRO"),
                        Tile("PLAT07", ("i", "iphone4"), "ANDROID"), Tile("PLAT04", ("i", "ipad5"), "LINUX"),
                        Tile("PLAT06", ("v", "Q", 100.0), "STEAM FRAME")], from_n=4, pop=0.25,
        title="SAME MATCH. ANY SCREEN.", pos="center"),
    Seg(20, 2, "full", [Tile("NET05", ("i", "lobby"))], kicker="ONLINE", title="SEND THE LINK.",
        sub="Invites · Friends · Voice chat · Quick Play · Dedicated servers"),
    # ---- in your hands
    Seg(22, 2, "full", [Tile("VR02", ("v", "WR", 4.4))], kicker="STEREO VR", title="YOUR WATCH."),
    Seg(24, 2, "full", [Tile("VR03", ("i", "reload"))], title="YOUR HANDS."),
    Seg(26, 2, "full", [Tile("VR03#2", ("i", "scope"))], title="YOUR AIM."),
    Seg(28, 2, "full", [Tile("VR04", ("v", "Q", 88.0))], title="YOUR GADGETS."),
    Seg(30, 2, "full", [Tile("VR04#2", ("v", "Q", 52.0))], kicker="OPTIONAL", title="FORCE PULL."),
    Seg(32, 2, "full", [Tile("VR05", ("v", "Q", 40.0))], kicker="OR SIT BACK", title="THE BIG SCREEN."),
    Seg(34, 2, "full", [Tile("LOOK03", ("v", "RG", 0.5))], title="RAGDOLLS.", sub="Physics · Blood & dismemberment (optional)", audio=0.4),
    # ---- squad up
    Seg(36, 2, "full", [Tile("COOP01", ("i", "coop"))], hit=True, kicker="ONLINE", title="CAMPAIGN CO-OP"),
    Seg(38, 2, "full", [Tile("DM01", ("v", "Q", 74.0))], title="8-PLAYER DEATHMATCH", sub="Bots fill the empty slots", audio=0.3),
    Seg(40, 2, "full", [Tile("HORDE01", ("v", "Q", 108.0))], title="HORDE", sub="Mystery Box · Wall buys · Boss waves"),
    Seg(42, 2, "grid", [Tile("COUCH01", ("v", "Q", 96.0), "P1"), Tile("COUCH01", ("v", "Q", 112.0), "P2")],
        title="COUCH SPLIT-SCREEN", pos="center"),
    Seg(44, 2, "grid", [Tile("COUCH02", ("v", "Q", 98.0), "P1 · COUCH"), Tile("COUCH02", ("v", "Q", 114.0), "P2 · COUCH"),
                        Tile("COUCH02#2", ("i", "cover"), "P3 · ONLINE")], from_n=2,
        title="...NOW ONLINE.", pos="center"),
    Seg(46, 4, "grid", [Tile("MODE01", ("v", "Q", 76.0), "GUN GAME"), Tile("MODE01#4", ("v", "Q", 104.0), "CAPTURE THE FLAG"),
                        Tile("MODE01#5", ("v", "Q", 92.0), "SEARCH & DESTROY"), Tile("MODE01#3", ("i", "rifle"), "CATCH ODDJOB"),
                        Tile("MODE02", ("v", "Q", 116.0), "YOU ONLY LIVE TWICE"), Tile("MODE02#3", ("i", "facility"), "GOLDEN GUN"),
                        Tile("MODE02#2", ("v", "Q", 120.0), "FLAG TAG"), Tile("MODE02#4", ("i", "stereo"), "LICENSE TO KILL"),
                        Tile("MODE03", ("i", "lobby"), "2v2 · 3v1 · 3v3 · 4v4")], pop=0.25,
        title="PICK YOUR GAME.", pos="center"),
    Seg(50, 2, "full", [Tile("HAT01", ("v", "Q", 56.0))], kicker="ODDJOB HATS", title="YES. YOU CAN THROW THE HAT."),
    # ---- scale shift (music breakdown)
    Seg(52, 4, "full", [Tile("SPEC01", ("i", "spectate"))], kicker="LIVE DIORAMA", title="WATCH FROM ABOVE.", zoom=0.12),
    Seg(56, 4, "full", [Tile("MR01", ("v", "VHS", 6.0, 2.1, 0.27))], kicker="QUEST MIXED REALITY", title="THE MATCH, ON YOUR TABLE.", zoom=0.08),
    Seg(60, 6, "full", [Tile("MR02", ("v", "VHS", 6.6, 1.55, 0.3))], hit=True, kicker="HORDE · YOUR HOUSE",
        title="THEY'RE IN YOUR LIVING ROOM.", zoom=0.1),
    # ---- wrist + clock
    Seg(66, 4, "full", [Tile("WATCH01", ("i", "watch"))], kicker="APPLE WATCH COMPANION", title="BRIEFING ON YOUR WRIST."),
    Seg(70, 6, "full", [Tile("SPEED01", ("v", "Q", 64.0), ghost=True)], kicker="SPEEDRUN", title="RACE YOUR GHOST.",
        sub="Ghost boards · LiveSplit · Mission clock", timer=83.12),
    # ---- the looks
    Seg(76, 4, "compare", [Tile("LOOK01", ("i", "cover", "n64"), "ORIGINAL"), Tile("LOOK01#2", ("i", "cover"), "HD TEXTURES"),
                           Tile("LOOK01#3", ("i", "cover", "ai"), "HD + AI")], hit=True),
    Seg(80, 2, "full", [Tile("LOOK02", ("i", "ipad"))], kicker="XBLA", title="PROJECT BEAN"),
    Seg(82, 2, "full", [Tile("LOOK02#2", ("i", "rifle"))], title="GOLDENEYE X"),
    Seg(84, 2, "full", [Tile("LOOK03#2", ("i", "facility"))], title="DYNAMIC LIGHTS.", sub="Up to 120 Hz · Spatial audio"),
    # ---- more missions
    Seg(86, 2, "full", [Tile("CAMP01", ("i", "jungle"))], hit=True, kicker="CAMPAIGN", title="GOLDFINGER 64"),
    Seg(88, 2, "full", [Tile("CAMP02", ("i", "frigate"))], kicker="CAMPAIGN", title="TOMORROW NEVER DIES 64"),
    Seg(90, 2, "full", [Tile("CAMP03", ("i", "surface"))], kicker="CAMPAIGN", title="MARIO CHARACTERS"),
    Seg(92, 2, "mirror", [Tile("CAMP04", ("v", "Q", 100.0)), Tile("CAMP04#2", ("v", "Q", 100.0), flip=True)],
        kicker="CAMPAIGN", title="MIRROR MODE"),
    Seg(94, 2, "full", [Tile("EXTRA02", ("i", "stereo"))], title="CHEATS. FACES. MODS.", sub="Oddjob's hat mod · Custom faces · Classic cheats"),
    # ---- every screen
    Seg(96, 8, "grid", [
        Tile("PLAT01", ("v", "Q", 68.0), "QUEST 2 · 3 · 3S · PRO"), Tile("PLAT02", ("v", "Q", 108.0), "QUEST 1 (UNSUPPORTED)"),
        Tile("PLAT03", ("i", "cover"), "WINDOWS"), Tile("PLAT04", ("i", "facility"), "LINUX"),
        Tile("PLAT05", ("i", "stereo"), "PC VR"), Tile("PLAT06", ("v", "Q", 100.0), "STEAM FRAME"),
        Tile("PLAT07", ("i", "iphone4"), "ANDROID"), Tile("PLAT08", ("i", "iphone"), "IPHONE"),
        Tile("PLAT08#2", ("i", "ipad"), "IPAD"), Tile("PLAT09", ("i", "tv"), "APPLE TV"),
        Tile("PLAT10", ("i", "avp"), "VISION PRO"), Tile("PLAT11", ("i", "lobby"), "WEB BROWSER"),
        Tile("PLAT12", ("i", "watch"), "APPLE WATCH"), Tile("PLAT06#2", ("i", "boat"), "TOUCH + GYRO"),
        Tile("PLAT11#2", ("i", "coop"), "CROSSPLAY")], pop=0.25,
        title="ONE MISSION. EVERY SCREEN.", pos="center"),
    # ---- end card
    Seg(104, 8, "end", [], glitch=False, hit=True),
]
TOTAL = SEGMENTS[-1].t + SEGMENTS[-1].dur

# Mission Control, radio-filtered. (start s, line)
VO = [
    (4.15, "Agent. You're back in the field."),
    (10.1, "Send the link. Your squad joins from a headset, a P.C., a phone, or a browser."),
    (22.15, "Check your watch. Reload with your own hands."),
    (32.1, "Or sit back, on the big screen."),
    (36.15, "Run the campaign together."),
    (40.1, "Hold the line."),
    (46.15, "Pick your game."),
    (50.15, "And yes. The hat."),
    (53.0, "Watch the whole match from above."),
    (56.3, "Then bring it home."),
    (61.2, "Agent. They're in your living room."),
    (66.2, "Your briefing. On your actual wrist."),
    (70.6, "Your best time is still out there."),
    (76.3, "Original. H.D. Or Project Bean."),
    (86.2, "Four more campaigns."),
    (96.3, "Choose your screen."),
    (104.6, "GoldenEye V.R. Get it at GoldenEye V.R. dot com."),
]
CAPTIONS = [(t, line.replace("P.C.", "PC").replace("H.D.", "HD").replace("V.R.", "VR")
             .replace("GoldenEye VR dot com", "GoldenEyeVR.com")) for t, line in VO]

MUSIC_PLAN = {
    "intro": [(0, 8)],
    "groove": [(8, 52), (60, 96)],
    "lead": [(22, 36), (60, 66), (76, 96)],
    "stabs": [(36, 52), (86, 96)],
    "breakdown": [(52, 60)],
    "half": [(96, 104)],
    "risers": [(8, 2.0), (60, 4.0), (104, 4.0)],
    "impacts": [8, 60],
    "whooshes": [36, 76, 86],
    "stabs_at": [],
    "button": 104,
}


# ------------------------------------------------------------------ helpers
def font(size, mono=False, var="Bold Condensed"):
    f = ImageFont.truetype(FONT_MONO if mono else FONT_BOLD, size)
    if not mono:
        f.set_variation_by_name(var)
    return f


_text_cache = {}


def text_img(s, size, color=(255, 255, 255), mono=False, shadow=True, var="Bold Condensed", track=0):
    key = (s, size, color, mono, shadow, var, track)
    if key in _text_cache:
        return _text_cache[key]
    f = font(size, mono, var)
    l, t, r, b = f.getbbox(s)
    w = r - l + 4 + track * len(s) + size // 3
    h = b - t + size // 3
    img = Image.new("RGBA", (int(w), int(h)), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    x = size // 6 - l
    if track:
        cx = x
        for ch in s:
            if shadow:
                d.text((cx + 3, size // 6 - t + 4), ch, font=f, fill=(0, 0, 0, 170))
            d.text((cx, size // 6 - t), ch, font=f, fill=color)
            cx += f.getlength(ch) + track
    else:
        if shadow:
            sh = Image.new("RGBA", img.size, (0, 0, 0, 0))
            ImageDraw.Draw(sh).text((x + 3, size // 6 - t + 5), s, font=f, fill=(0, 0, 0, 200))
            img = Image.alpha_composite(img, sh.filter(ImageFilter.GaussianBlur(size / 18)))
            d = ImageDraw.Draw(img)
        d.text((x, size // 6 - t), s, font=f, fill=color)
    _text_cache[key] = img
    return img


def wrap(s, size, maxw):
    f = font(size)
    words, lines, cur = s.split(), [], ""
    for w in words:
        test = (cur + " " + w).strip()
        if f.getlength(test) > maxw and cur:
            lines.append(cur)
            cur = w
        else:
            cur = test
    lines.append(cur)
    return lines


def ease_out(x):
    x = min(max(x, 0.0), 1.0)
    return 1 - (1 - x) ** 3


def cover(img, w, h, zoom=1.0, cx=0.5, cy=0.5):
    """Resize-and-crop img to w x h, zoomed in by `zoom` around (cx, cy)."""
    iw, ih = img.size
    s = max(w / iw, h / ih) * zoom
    cw, ch = min(w / s, iw), min(h / s, ih)
    x0 = min(max(cx * iw - cw / 2, 0), iw - cw)
    y0 = min(max(cy * ih - ch / 2, 0), ih - ch)
    x0, y0 = max(0.0, x0), max(0.0, y0)
    return img.resize((w, h), Image.BILINEAR, box=(x0, y0, x0 + cw, y0 + ch))


def find_clip(shot):
    """Contributor clip for a slot, or None. 'LOOK01#2' = second take."""
    if not shot:
        return None
    sid, _, take = shot.partition("#")
    files = sorted(f for f in glob.glob(os.path.join(SHOTS, sid + "*"))
                   if f.lower().endswith((".mp4", ".mov", ".m4v", ".webm", ".mkv")))
    k = int(take) - 1 if take else 0
    return files[k] if k < len(files) else None


def inpoints():
    p = os.path.join(SHOTS, "inpoints.json")
    if os.path.exists(p):
        with open(p, encoding="utf-8") as fh:
            return json.load(fh)
    return {}


class VideoReader:
    """Sequential frames from ffmpeg at a fixed size and FPS."""

    def __init__(self, path, t0, dur, w, h):
        self.w, self.h = w, h
        vf = f"fps={FPS},scale={w}:{h}:force_original_aspect_ratio=increase,crop={w}:{h}"
        self.p = subprocess.Popen(
            ["ffmpeg", "-v", "error", "-ss", f"{max(t0, 0):.3f}", "-i", path, "-t", f"{dur + 0.5:.3f}",
             "-vf", vf, "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
            stdout=subprocess.PIPE, stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.last = Image.new("RGB", (w, h), (12, 12, 12))

    def next(self):
        buf = self.p.stdout.read(self.w * self.h * 3)
        if len(buf) == self.w * self.h * 3:
            self.last = Image.frombuffer("RGB", (self.w, self.h), buf)
        return self.last

    def close(self):
        try:
            self.p.stdout.close()
            self.p.kill()
        except Exception:
            pass


def img_path(key):
    v = IMG.get(key, "")
    return v[0] if isinstance(v, tuple) else v


def load_img(key):
    v = IMG[key]
    img = Image.open(img_path(key)).convert("RGB")
    if isinstance(v, tuple):
        w, h = img.size
        l, t, r, b = v[1]
        img = img.crop((int(l * w), int(t * h), int(r * w), int(b * h)))
    return img


def treat(img, mode):
    if mode == "n64":  # stand-in for the original textures: low res + blur
        w, h = img.size
        return img.resize((w // 6, h // 6), Image.BILINEAR).resize((w, h), Image.BILINEAR)
    if mode == "ai":
        img = img.filter(ImageFilter.UnsharpMask(3, 160, 2))
        arr = np.asarray(img).astype(np.float32)
        g = arr.mean(axis=2, keepdims=True)
        arr = np.clip(g + (arr - g) * 1.25, 0, 255)
        return Image.fromarray(arr.astype(np.uint8))
    return img


def chroma_key(img):
    """Key the flat backdrop out of a key-art still (colour sampled at the corners)."""
    a = np.asarray(img.convert("RGB")).astype(np.float32)
    h, w, _ = a.shape
    k = 12
    bg = np.concatenate([a[:k, :k], a[:k, -k:]]).reshape(-1, 3).mean(0)
    dist = np.sqrt(((a - bg) ** 2).sum(-1))
    alpha = np.clip((dist - 28) / 40, 0, 1)
    # despill: pull the backdrop colour cast out of semi-transparent edges
    g = a[..., 1]
    lim = np.maximum(a[..., 0], a[..., 2])
    a[..., 1] = np.where(alpha < 1, np.minimum(g, lim + 8), g)
    alpha = Image.fromarray((alpha * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.2))
    out = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).convert("RGBA")
    out.putalpha(alpha)
    return out


class TileSource:
    """Feeds one tile: a contributor clip, a stand-in video or a still."""

    def __init__(self, tile, dur, w, h, ins):
        self.tile, self.w, self.h = tile, w, h
        self.real = find_clip(tile.shot)
        self.reader = self.ghost = None
        self.frame_zoom, self.frame_cy = 1.0, 0.5
        if not self.real and tile.standin[0] == "v" and len(tile.standin) > 3:
            self.frame_zoom, self.frame_cy = tile.standin[3], tile.standin[4]
        self.still = None
        if self.real:
            sid = tile.shot.partition("#")[0]
            t0 = ins.get(tile.shot, ins.get(sid, ins.get(os.path.basename(self.real), 1.0)))
            self.reader = VideoReader(self.real, t0, dur, w, h)
            if tile.ghost:
                self.ghost = VideoReader(self.real, t0 - 0.6, dur, w, h)
        else:
            kind = tile.standin[0]
            if kind == "v" and os.path.exists(SRC[tile.standin[1]]):
                self.reader = VideoReader(SRC[tile.standin[1]], tile.standin[2], dur, w, h)
                if tile.ghost:
                    self.ghost = VideoReader(SRC[tile.standin[1]], tile.standin[2] - 0.6, dur, w, h)
            elif kind == "i" and os.path.exists(img_path(tile.standin[1])):
                img = load_img(tile.standin[1])
                img = cover(img, int(w * 1.25), int(h * 1.25))
                if len(tile.standin) > 2:
                    img = treat(img, tile.standin[2])
                self.still = img
            else:
                self.still = Image.new("RGB", (w, h), (20, 20, 18))

    def frame(self, lt, dur, zoom):
        z = 1.0 + zoom * (lt / max(dur, 0.01))
        if self.still is not None:
            img = cover(self.still, self.w, self.h, z * 1.0)
        else:
            img = self.reader.next()
            if zoom or self.frame_zoom != 1.0:
                img = cover(img, self.w, self.h, z * self.frame_zoom, 0.5, self.frame_cy)
            if self.ghost is not None:
                g = self.ghost.next()
                g = cover(g, self.w, self.h, z)
                ga = np.asarray(g).astype(np.float32) * np.array([0.55, 1.0, 1.15])
                img = Image.fromarray(np.clip(np.asarray(img) * 0.7 + ga * 0.38, 0, 255).astype(np.uint8))
        if self.tile.flip:
            img = img.transpose(Image.FLIP_LEFT_RIGHT)
        return img

    def close(self):
        for r in (self.reader, self.ghost):
            if r:
                r.close()


def grid_shape(n):
    return {1: (1, 1), 2: (2, 1), 3: (3, 1), 4: (2, 2), 5: (3, 2), 6: (3, 2), 9: (3, 3),
            12: (4, 3), 15: (5, 3), 16: (4, 4)}.get(n, (math.ceil(math.sqrt(n)), math.ceil(n / math.ceil(math.sqrt(n)))))


def grid_rects(n, W, H):
    if n == 1:
        return [(0, 0, W, H)]
    cols, rows = grid_shape(n)
    gap = int(W * 0.012)
    margin = int(W * 0.04)
    tw = (W - 2 * margin - gap * (cols - 1)) / cols
    th = tw * 9 / 16
    if th * rows + gap * (rows - 1) > H - 2 * margin:
        th = (H - 2 * margin - gap * (rows - 1)) / rows
        tw = th * 16 / 9
    gw, gh = tw * cols + gap * (cols - 1), th * rows + gap * (rows - 1)
    x0, y0 = (W - gw) / 2, (H - gh) / 2
    return [(x0 + (i % cols) * (tw + gap), y0 + (i // cols) * (th + gap), tw, th) for i in range(n)]


def lerp_rect(a, b, k):
    return tuple(a[i] + (b[i] - a[i]) * k for i in range(4))


# ------------------------------------------------------------------ renderer
class Renderer:
    def __init__(self, W, H, clean):
        self.W, self.H, self.clean = W, H, clean
        self.k = W / 1920.0
        yy, xx = np.mgrid[0:H, 0:W]
        d = np.sqrt(((xx - W / 2) / (W / 2)) ** 2 + ((yy - H / 2) / (H / 2)) ** 2)
        self.vignette = np.clip(1.08 - 0.32 * d ** 2, 0.55, 1.0)[..., None].astype(np.float32)
        rng = np.random.default_rng(3)
        self.grain = [rng.normal(0, 7, (H, W, 1)).astype(np.float32) for _ in range(6)]
        self.ins = inpoints()
        self.used = {}

    def s(self, v):
        return max(1, int(v * self.k))

    # -- overlays
    def paste_text(self, canvas, img, x, y, lt, delay=0.0, slam=True):
        a = ease_out((lt - delay) / 0.22)
        if a <= 0:
            return
        if slam and a < 1:
            sc = 1.18 - 0.18 * a
            img = img.resize((max(1, int(img.width * sc)), max(1, int(img.height * sc))), Image.BILINEAR)
            x -= (img.width - img.width / sc) / 2
            y -= (img.height - img.height / sc) / 2
        if a < 1:
            img = img.copy()
            img.putalpha(img.getchannel("A").point(lambda v: int(v * a)))
        canvas.alpha_composite(img, (int(x), int(y)))

    def titles(self, canvas, seg, lt):
        W, H = self.W, self.H
        if not (seg.title or seg.kicker or seg.sub):
            return
        size = self.s(132 if len(seg.title) < 18 else 104)
        lines = wrap(seg.title, size, W * 0.8) if seg.title else []
        imgs = [text_img(l, size) for l in lines]
        kick = text_img(seg.kicker, self.s(34), GOLD, mono=True, track=self.s(6)) if seg.kicker else None
        sub = text_img(seg.sub, self.s(36), (225, 225, 215), var="SemiBold SemiCondensed") if seg.sub else None
        block_h = sum(i.height * 0.86 for i in imgs) + (kick.height if kick else 0) + (sub.height if sub else 0)
        if seg.pos == "center":
            y = (H - block_h) / 2
            # dark band behind centred titles so grids stay readable
            band = Image.new("RGBA", (W, int(block_h + self.s(60))), (0, 0, 0, 0))
            a = ease_out(lt / 0.25)
            ImageDraw.Draw(band).rectangle([0, 0, W, band.height], fill=(0, 0, 0, int(150 * a)))
            canvas.alpha_composite(band, (0, int(y - self.s(30))))
        else:
            y = H - block_h - self.s(96)
            sc = Image.new("RGBA", (W, H // 2), (0, 0, 0, 0))
            g = np.linspace(0, 170, H // 2).astype(np.uint8)
            sc.putalpha(Image.fromarray(np.repeat(g[:, None], W, 1)))
            canvas.alpha_composite(sc, (0, H - H // 2))
        x_of = (lambda im: (W - im.width) / 2) if seg.pos == "center" else (lambda im: self.s(104))
        if kick:
            self.paste_text(canvas, kick, x_of(kick), y, lt, 0.0, slam=False)
            # gold rule that wipes in under the kicker
            k = ease_out(lt / 0.35)
            rw = int(self.s(90) * k)
            if rw > 0:
                rx = x_of(kick) + self.s(8) if seg.pos != "center" else (W - rw) / 2
                ImageDraw.Draw(canvas).rectangle([rx, y - self.s(10), rx + rw, y - self.s(6)], fill=GOLD + (255,))
            y += kick.height
        for i, im in enumerate(imgs):
            self.paste_text(canvas, im, x_of(im), y, lt, 0.06 + 0.07 * i)
            y += im.height * 0.86
        if sub:
            self.paste_text(canvas, sub, x_of(sub), y + self.s(6), lt, 0.25, slam=False)

    def chip(self, canvas, text, x, y, color=(255, 255, 255), bg=(0, 0, 0, 190), size=24):
        im = text_img(text, self.s(size), color, mono=True, shadow=False)
        pad = self.s(6)
        box = Image.new("RGBA", (im.width + 2 * pad, im.height + pad), bg)
        box.alpha_composite(im, (pad, pad // 2))
        canvas.alpha_composite(box, (int(x), int(y)))
        return box.size

    def slate(self, canvas, tile, src, x, y):
        if self.clean or not tile.shot:
            return
        if src.real:
            self.chip(canvas, f"{tile.shot} ✓", x, y, (120, 255, 140), size=20)
        else:
            self.chip(canvas, f"{tile.shot} · STAND-IN", x, y, (20, 14, 0), bg=AMBER + (230,), size=20)

    # -- layouts
    def render_seg(self, seg, enc):
        W, H = self.W, self.H
        n = len(seg.tiles)
        frames = int(round(seg.dur * FPS))
        if seg.layout == "grid":
            rects = grid_rects(n, W, H)
            prev = grid_rects(seg.from_n, W, H) if seg.from_n else None
        elif seg.layout == "compare":
            rects = [(i * W / 3, 0, W / 3, H) for i in range(3)]
        elif seg.layout == "mirror":
            rects = [(0, 0, W / 2, H), (W / 2, 0, W / 2, H)]
        elif seg.layout == "full":
            rects = [(0, 0, W, H)]
        else:
            rects = []
        srcs = []
        for i, tile in enumerate(seg.tiles if seg.layout != "card" else []):
            r = rects[i]
            srcs.append(TileSource(tile, seg.dur, int(r[2]), int(r[3]), self.ins))
            if tile.shot:
                self.used.setdefault(tile.shot, []).append((seg.t, seg.t + seg.dur, srcs[-1].real or "stand-in"))
        audio = None
        if seg.audio and seg.tiles and srcs:
            audio = (srcs[0].real or (SRC.get(seg.tiles[0].standin[1]) if seg.tiles[0].standin[0] == "v" else None),
                     seg.tiles[0].standin[2] if not srcs[0].real and seg.tiles[0].standin[0] == "v" else
                     self.ins.get(seg.tiles[0].shot, 1.0), seg.audio)
        for f in range(frames):
            lt = f / FPS
            canvas = Image.new("RGBA", (W, H), INK + (255,))
            if seg.layout == "card":
                self.card(canvas, seg, lt)
            elif seg.layout == "end":
                self.end_card(canvas, lt)
            else:
                for i, (src, tile) in enumerate(zip(srcs, seg.tiles)):
                    r = rects[i]
                    appear = 1.0
                    if seg.layout == "grid":
                        if prev and i < len(prev):
                            r = lerp_rect(prev[i], rects[i], ease_out(lt / 0.4))
                        elif seg.pop:
                            appear = ease_out((lt - (i - seg.from_n) * seg.pop) / 0.2)
                        elif prev:
                            appear = ease_out((lt - 0.15) / 0.25)
                    elif seg.layout == "compare":
                        appear = ease_out((lt - i * 0.45) / 0.3)
                    if appear <= 0:
                        src.frame(lt, seg.dur, 0)  # keep video streams in step
                        continue
                    img = src.frame(lt, seg.dur, seg.zoom if n == 1 or seg.layout != "grid" else 0.02)
                    tw, th = max(1, int(r[2])), max(1, int(r[3]))
                    if img.size != (tw, th):
                        img = img.resize((tw, th), Image.BILINEAR)
                    x, y = r[0], r[1]
                    if appear < 1:
                        sc = 0.85 + 0.15 * appear
                        img = img.resize((max(1, int(tw * sc)), max(1, int(th * sc))), Image.BILINEAR)
                        x += (tw - img.width) / 2
                        y += (th - img.height) / 2
                        im = img.convert("RGBA")
                        im.putalpha(int(255 * appear))
                        canvas.alpha_composite(im, (int(x), int(y)))
                    else:
                        canvas.paste(img, (int(x), int(y)))
                    if seg.layout in ("grid", "compare", "mirror") and n > 1:
                        d = ImageDraw.Draw(canvas)
                        if seg.layout == "grid":
                            d.rectangle([x, y, x + img.width - 1, y + img.height - 1], outline=GOLD + (200,), width=self.s(2))
                        else:
                            d.rectangle([x, 0, x + self.s(3), H], fill=GOLD + (255,))
                        if tile.label and appear > 0.6:
                            if seg.layout == "compare":
                                self.chip(canvas, tile.label, x + self.s(28), H - self.s(110), GOLD, size=34)
                            else:
                                self.chip(canvas, tile.label, x + self.s(10), y + img.height - self.s(40), size=20 if n > 6 else 26)
                    self.slate(canvas, tile, src, (x + self.s(10)) if n > 1 else self.s(28),
                               (y + self.s(10)) if n > 1 else self.s(24))
                if seg.layout == "mirror":
                    self.chip(canvas, "ORIGINAL", self.s(28), H - self.s(80), size=26)
                    self.chip(canvas, "MIRRORED", W / 2 + self.s(28), H - self.s(80), GOLD, size=26)
                if seg.timer >= 0:
                    self.timer(canvas, seg, lt)
                self.titles(canvas, seg, lt)
            enc.write(self.post(canvas, seg, f))
        for s in srcs:
            s.close()
        return audio

    def timer(self, canvas, seg, lt):
        t = seg.timer + lt
        s = f"{int(t // 60):02d}:{t % 60:05.2f}"
        im = text_img(s, self.s(92), (255, 255, 255), mono=True)
        x = self.W - im.width - self.s(70)
        canvas.alpha_composite(im, (x, self.s(54)))
        gh = seg.timer + lt - 0.6 + (0.9 if lt > 4.2 else 0)
        g = text_img(f"GHOST {int(gh // 60):02d}:{gh % 60:05.2f}", self.s(34), (120, 230, 255), mono=True)
        canvas.alpha_composite(g, (self.W - g.width - self.s(74), self.s(54) + im.height))
        if lt > 4.2:  # you pass the ghost
            d = text_img("-0.90  NEW BEST", self.s(40), (120, 255, 140), mono=True)
            self.paste_text(canvas, d, self.W - d.width - self.s(74), self.s(54) + im.height + g.height, lt, 4.2)

    def card(self, canvas, seg, lt):
        W, H = self.W, self.H
        # the agent steps out of the dark, keyed off his green screen
        if not hasattr(self, "_agent"):
            p = IMG["agent"]
            self._agent = chroma_key(Image.open(p)) if os.path.exists(p) else None
        if self._agent is not None:
            ah = int(H * (1.02 + 0.05 * lt / seg.dur))
            ag = self._agent.resize((int(self._agent.width * ah / self._agent.height), ah), Image.BILINEAR)
            a = ease_out(lt / 0.5)
            ag.putalpha(ag.getchannel("A").point(lambda v: int(v * a * 0.95)))
            canvas.alpha_composite(ag, (int(W * 0.62 - ag.width / 2 + self.s(40) * lt), H - ag.height + self.s(40)))
        big = text_img(seg.kicker, self.s(300), GOLD)
        if lt < 0.9:
            self.paste_text(canvas, big, (W - big.width) / 2 - self.s(260), (H - big.height) / 2, lt, 0.0)
        else:
            t = text_img(seg.title, self.s(116))
            self.paste_text(canvas, t, self.s(110), (H - t.height) / 2, lt, 0.9)

    def end_card(self, canvas, lt):
        W, H = self.W, self.H
        if not hasattr(self, "_endbg"):
            p = os.path.join(OUT, "cache", "endbg.png")
            if not os.path.exists(p) and os.path.exists(SRC["Q"]):
                subprocess.run(["ffmpeg", "-v", "error", "-y", "-ss", "96", "-i", SRC["Q"], "-frames:v", "1", p])
            bg = cover(Image.open(p).convert("RGB"), W, H) if os.path.exists(p) else Image.new("RGB", (W, H), INK)
            bg = bg.filter(ImageFilter.GaussianBlur(self.s(10)))
            self._endbg = Image.fromarray((np.asarray(bg) * 0.32).astype(np.uint8)).convert("RGBA")
            lp = IMG["logo"]
            self._logo = Image.open(lp).convert("RGBA") if os.path.exists(lp) else text_img("GOLDENEYE VR", self.s(160), GOLD)
        canvas.alpha_composite(self._endbg)
        a = ease_out(lt / 0.6)
        lw = int(W * (0.56 + 0.04 * (1 - a)) + self.s(16) * lt)
        logo = self._logo.resize((lw, int(self._logo.height * lw / self._logo.width)), Image.LANCZOS)
        logo.putalpha(logo.getchannel("A").point(lambda v: int(v * a)))
        glow = logo.filter(ImageFilter.GaussianBlur(self.s(28)))
        y = int(H * 0.36 - logo.height / 2)
        canvas.alpha_composite(glow, ((W - lw) // 2, y))
        canvas.alpha_composite(logo, ((W - lw) // 2, y))
        url = "GOLDENEYEVR.COM"
        n = int(len(url) * min(1, max(0, (lt - 0.9) / 0.6)))
        if n:
            u = text_img(url[:n] + ("_" if n < len(url) and int(lt * 8) % 2 else ""), self.s(96), (255, 255, 255))
            canvas.alpha_composite(u, ((W - text_img(url, self.s(96)).width) // 2, int(H * 0.6)))
        if lt > 1.7:
            l1 = text_img("PLAY IN YOUR BROWSER  ·  QUEST  ·  PC  ·  MOBILE  ·  APPLE  ·  STEAM FRAME", self.s(30), GOLD, mono=True)
            self.paste_text(canvas, l1, (W - l1.width) / 2, H * 0.6 + self.s(124), lt, 1.7, slam=False)
        if lt > 2.3:
            l2 = text_img("Fan project. Requires your own GoldenEye 007 (USA) ROM. Not affiliated with Nintendo, Rare, MGM or EON.",
                          self.s(24), (190, 190, 180), var="SemiLight SemiCondensed")
            self.paste_text(canvas, l2, (W - l2.width) / 2, H - self.s(80), lt, 2.3, slam=False)

    def post(self, canvas, seg, f):
        arr = np.asarray(canvas.convert("RGB")).astype(np.float32)
        # glitch on the cut: RGB split + slice jitter for 3 frames
        if seg.glitch and f < 3 and seg.t > 0:
            k = (3 - f) * self.s(9)
            out = arr.copy()
            out[..., 0] = np.roll(arr[..., 0], k, axis=1)
            out[..., 2] = np.roll(arr[..., 2], -k, axis=1)
            rng = np.random.default_rng(int(seg.t * 100) + f)
            for _ in range(5):
                y0 = rng.integers(0, self.H - 20)
                hh = rng.integers(self.s(6), self.s(60))
                out[y0:y0 + hh] = np.roll(out[y0:y0 + hh], rng.integers(-self.s(60), self.s(60)), axis=1)
            arr = out
        if seg.hit and f < 5:
            arr = arr + (255 - arr) * (0.85 * (1 - f / 5))
        arr = arr * self.vignette + self.grain[f % len(self.grain)]
        # gentle teal/orange grade
        arr[..., 0] *= 1.03
        arr[..., 2] *= 0.97
        return np.clip(arr, 0, 255).astype(np.uint8).tobytes()


# ------------------------------------------------------------------ audio
def read_audio(path, t0, dur):
    p = subprocess.run(["ffmpeg", "-v", "error", "-ss", f"{max(0, t0):.3f}", "-i", path, "-t", f"{dur:.3f}",
                        "-ac", "1", "-ar", str(score.SR), "-f", "f32le", "-"], capture_output=True)
    return np.frombuffer(p.stdout, dtype=np.float32).copy()


def piper_line(text, path):
    py = os.environ.get("GEVR_PIPER_PY")
    model = os.environ.get("GEVR_PIPER_VOICE")
    if not (py and model):
        return False
    p = subprocess.run([py, "-m", "piper", "-m", model, "-f", path, "--length-scale", "1.0",
                        "--sentence-silence", "0.15"], input=text.encode(), capture_output=True)
    return p.returncode == 0 and os.path.exists(path)


def radio(x):
    """Mission Control comms: band-limited, a bit of drive, squelch clicks."""
    x = score.bandpass(x, 280, 3600, order=3)
    x = np.tanh(x * 2.2) / np.tanh(2.2)
    x = x / (np.abs(x).max() + 1e-6) * 0.9
    sq = score.bandpass(np.random.default_rng(1).standard_normal(int(0.06 * score.SR)), 1500, 5000) * 0.18
    sq *= np.linspace(1, 0, len(sq))
    return np.concatenate([sq, x, sq * 0.7])


def build_vo(total, cache):
    from scipy.signal import resample_poly
    vo = np.zeros(int(total * score.SR) + score.SR * 4)
    custom = glob.glob(os.path.join(SHOTS, "VO.*"))
    if custom:
        x = read_audio(custom[0], 0, total)
        vo[: len(x)] = x
        return vo[: int(total * score.SR)], True
    ok = True
    for t, line in VO:
        wav = os.path.join(cache, "vo_" + __import__("hashlib").md5(line.encode()).hexdigest()[:10] + ".wav")
        if not os.path.exists(wav) and not piper_line(line, wav):
            ok = False
            continue
        x = read_audio(wav, 0, 30)
        x = radio(x)
        a = int(t * score.SR)
        vo[a:a + len(x)] += x[: len(vo) - a]
    return vo[: int(total * score.SR)], ok


def duck(music, vo, depth=0.45):
    from scipy.signal import lfilter
    e = np.abs(vo)
    a = np.exp(-1 / (0.12 * score.SR))
    e = lfilter([1 - a], [1, -a], e)
    g = 1 - depth * np.clip(e / 0.05, 0, 1)
    return music * g


def write_wav(path, x):
    import wave
    x = np.clip(x, -1, 1)
    st = np.repeat((x * 32767).astype(np.int16)[:, None], 2, axis=1)
    with wave.open(path, "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(score.SR)
        w.writeframes(st.tobytes())


def srt(path):
    def ts(t):
        return f"{int(t // 3600):02d}:{int(t % 3600 // 60):02d}:{int(t % 60):02d},{int(t * 1000 % 1000):03d}"
    with open(path, "w", encoding="utf-8") as fh:
        for i, (t, line) in enumerate(CAPTIONS):
            end = CAPTIONS[i + 1][0] - 0.1 if i + 1 < len(CAPTIONS) else TOTAL
            end = min(end, t + 0.35 * len(line.split()) + 1.0)
            fh.write(f"{i + 1}\n{ts(t)} --> {ts(end)}\n{line}\n\n")


# ------------------------------------------------------------------ main
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview", action="store_true", help="640x360, fast")
    ap.add_argument("--clean", action="store_true", help="hide shot slates")
    ap.add_argument("--from", dest="start", type=float, default=0, help="render from this time (s)")
    ap.add_argument("--to", dest="end", type=float, default=TOTAL)
    ap.add_argument("--out", default=None)
    a = ap.parse_args()
    W, H = (640, 360) if a.preview else (1920, 1080)
    os.makedirs(SHOTS, exist_ok=True)
    cache = os.path.join(OUT, "cache")
    os.makedirs(cache, exist_ok=True)
    segs = [s for s in SEGMENTS if s.t + s.dur > a.start and s.t < a.end]
    t0, t1 = segs[0].t, segs[-1].t + segs[-1].dur
    name = a.out or os.path.join(OUT, "GoldenEyeVR_Trailer" + ("_preview" if a.preview else "") + ("_clean" if a.clean else "") + ".mp4")

    # ---- audio first (music + VO + game audio), written as stems too
    music_file = glob.glob(os.path.join(SHOTS, "MUSIC.*"))
    music = read_audio(music_file[0], 0, TOTAL) if music_file else score.build_score(TOTAL, MUSIC_PLAN)
    music = np.pad(music, (0, max(0, int(TOTAL * score.SR) - len(music))))[: int(TOTAL * score.SR)]
    vo, vo_ok = build_vo(TOTAL, cache)
    r = Renderer(W, H, a.clean)

    # ---- picture
    vid = name + ".video.mp4"
    enc = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}",
                            "-r", str(FPS), "-i", "-", "-c:v", "libx264", "-preset", "veryfast" if a.preview else "medium",
                            "-crf", "23" if a.preview else "17", "-pix_fmt", "yuv420p", vid], stdin=subprocess.PIPE)

    class Enc:
        def write(self, b):
            enc.stdin.write(b)

    game = np.zeros(int(TOTAL * score.SR))
    for seg in segs:
        print(f"  {seg.t:6.1f}s  {seg.layout:7s} {seg.title or seg.kicker or ''}", flush=True)
        au = r.render_seg(seg, Enc())
        if au and au[0] and os.path.exists(au[0]):
            x = read_audio(au[0], au[1], seg.dur) * au[2]
            fade = np.minimum(1, np.minimum(np.arange(len(x)), len(x) - np.arange(len(x))) / (0.05 * score.SR))
            s = int(seg.t * score.SR)
            game[s:s + len(x)] += (x * fade)[: len(game) - s]
    enc.stdin.close()
    enc.wait()

    mix = duck(music * 0.8, vo) + vo * 0.95 + duck(game, vo, 0.6)
    mix = mix / max(1.0, np.abs(mix).max() / 0.97)
    seg_mix = mix[int(t0 * score.SR): int(t1 * score.SR)]
    wav = name + ".wav"
    write_wav(wav, seg_mix)
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", vid, "-i", wav, "-c:v", "copy", "-c:a", "aac", "-b:a", "256k",
                    "-movflags", "+faststart", "-shortest", name], check=True)
    os.remove(vid)
    os.remove(wav)
    if not a.preview and a.start == 0 and a.end >= TOTAL:
        stems = os.path.join(OUT, "stems")
        os.makedirs(stems, exist_ok=True)
        write_wav(os.path.join(stems, "music_temp_score.wav"), music)
        write_wav(os.path.join(stems, "vo_mission_control_scratch.wav"), vo)
        write_wav(os.path.join(stems, "game_audio.wav"), game)
    srt(os.path.join(OUT, "GoldenEyeVR_Trailer.srt"))
    with open(os.path.join(OUT, "slots.csv"), "w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh)
        w.writerow(["shot", "start_s", "end_s", "source"])
        for shot, uses in sorted(r.used.items()):
            for s, e, src in uses:
                w.writerow([shot, f"{s:.1f}", f"{e:.1f}", src])
    real = sum(1 for u in r.used.values() if u[0][2] != "stand-in")
    print(f"done: {name}\n  {len(r.used)} slots, {real} filled with real clips; VO {'ok' if vo_ok else 'MISSING (set GEVR_PIPER_PY/GEVR_PIPER_VOICE)'}")


if __name__ == "__main__":
    main()
