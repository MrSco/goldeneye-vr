"""Where the trailer tools find things, on any PC (no user paths in the code).

  GEVR_TRAILER_MARKETING  the marketing folder (default ~/Pictures/GoldenEye VR Marketing):
                          key art, logo, fonts, the metal remix, finished trailers
  GEVR_TRAILER_ASSETS     the other_projects folder (default ~/Documents/other_projects)
  GEVR_TRAILER_MUSIC      the music file a short's cues cut from (default: the marketing
                          folder's goldneye-metal.opus, an external input that is never committed)

A spec names a file as "marketing:<path>", "captures:<path>", "repo:<path>" or "assets:<path>"
(or a plain absolute path). captures: is tools/trailer/shoot.py's output folder,
build/trailer/captures unless --captures says otherwise.
"""
import os
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
BUILD = REPO / "build" / "trailer"
MK = os.environ.get("GEVR_TRAILER_MARKETING", os.path.expanduser("~/Pictures/GoldenEye VR Marketing")).replace("\\", "/")
OP = os.environ.get("GEVR_TRAILER_ASSETS", os.path.expanduser("~/Documents/other_projects")).replace("\\", "/")
CAPTURES = BUILD / "captures"


def marketing():
    return Path(MK)


def music():
    """the remix the shorts cut their cues from, or None when it is not on this PC"""
    path = Path(os.environ.get("GEVR_TRAILER_MUSIC") or marketing() / "goldneye-metal.opus")
    return path if path.is_file() else None


def resolve(ref, captures=None):
    """a spec's file reference as a Path"""
    ref = str(ref)
    roots = {"marketing": marketing(), "captures": Path(captures or CAPTURES), "repo": REPO, "assets": Path(OP)}
    head, sep, rest = ref.partition(":")
    if sep and head in roots:
        return roots[head] / rest
    return Path(os.path.expanduser(ref))


def font(weight=700):
    """Barlow Semi Condensed (the App Store art's face) from the marketing folder, else Bahnschrift"""
    for path in (marketing() / f"app-store/tools/fonts/barlow-sc-{weight}.ttf",
                 Path("C:/Windows/Fonts/bahnschrift.ttf"),
                 Path("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf")):
        if path.is_file():
            return path
    raise FileNotFoundError("no title font: set GEVR_TRAILER_MARKETING to the marketing folder")


def logo():
    return marketing() / "GoldenEye VR Reticle Logo.png"
