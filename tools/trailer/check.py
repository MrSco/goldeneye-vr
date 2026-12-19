"""Checks a trailer delivery before it goes anywhere: every video decodes, levels, zips, kits.

    python tools/trailer/check.py "build/trailer/shorts/your_house"/*.mp4
    python tools/trailer/check.py kit.zip --against kit-folder/
    python tools/trailer/check.py "OPEN CAPTURE KIT.html"

  .mp4/.mov/.wav/.mp3  ffmpeg -xerror decodes all of it (a bad frame fails); videos report size,
                       frame count and audio channels; anything with sound reports EBU R128
                       integrated loudness and true peak. The shorts were delivered at about
                       -15 LUFS / -2 dBTP: outside -16.5..-13.5 LUFS or above -1.0 dBTP fails.
  .zip                 testzip (CRCs), and with --against DIR every entry's bytes equal the
                       folder's file of the same relative path (the first path part, the
                       archive's top folder, may be dropped); media inside are decoded too.
  .html                inline scripts pass node --check (when node is installed), and no
                       local path, placeholder or 127.0.0.1 is left in it.
Exit status: the number of failures.
"""
import argparse
import json
import re
import shutil
import subprocess as sp
import sys
import tempfile
import zipfile
from pathlib import Path

MEDIA = (".mp4", ".mov", ".m4v", ".wav", ".mp3", ".m4a", ".opus")
LEAKS = re.compile(r"[A-Z]:\\\\Users|[A-Z]:\\Users|/Users/|127\.0\.0\.1|\[LINK\]|\[CHANNEL\]")


def probe(path):
    info = json.loads(sp.check_output(["ffprobe", "-v", "error", "-show_streams", "-show_format", "-of", "json", str(path)]))
    video = next((s for s in info["streams"] if s["codec_type"] == "video"), None)
    audio = next((s for s in info["streams"] if s["codec_type"] == "audio"), None)
    return video, audio, float(info["format"].get("duration", 0))


def check_media(path, loudness=True):
    problems = []
    video, audio, duration = probe(path)
    cmd = ["ffmpeg", "-hide_banner", "-nostats", "-xerror", "-i", str(path)]
    if audio and loudness:
        cmd += ["-map", "0:a:0", "-af", "ebur128=peak=true", "-f", "null", "-"]
    else:
        cmd += ["-f", "null", "-"]
    run = sp.run(cmd, stderr=sp.PIPE, stdin=sp.DEVNULL)
    log = run.stderr.decode(errors="replace")
    if run.returncode:
        problems.append("does not decode cleanly: " + log.strip().splitlines()[-1] if log.strip() else "ffmpeg failed")
    if audio and loudness:
        # with -map 0:a:0 only the audio was decoded above: decode the picture too
        if video and not run.returncode:
            pic = sp.run(["ffmpeg", "-v", "error", "-xerror", "-i", str(path), "-map", "0:v:0", "-f", "null", "-"],
                         stderr=sp.PIPE, stdin=sp.DEVNULL)
            if pic.returncode:
                problems.append("video does not decode cleanly: " + pic.stderr.decode(errors="replace").strip()[-200:])
    parts = [f"{duration:.2f}s"]
    if video:
        parts.append(f"{video['width']}x{video['height']} {video.get('nb_frames', '?')} frames")
    if audio:
        parts.append(f"{audio.get('channels')}ch")
        summary = log.split("Summary:")[-1]
        lufs = re.search(r"I:\s+(-?[\d.]+) LUFS", summary)
        peak = re.search(r"Peak:\s+(-?[\d.]+|-inf) dBFS", summary)
        if lufs and loudness:
            parts.append(f"{lufs.group(1)} LUFS")
            if video and not -16.5 <= float(lufs.group(1)) <= -13.5:
                problems.append(f"loudness {lufs.group(1)} LUFS (deliver about -15)")
        if peak and loudness and peak.group(1) != "-inf":
            parts.append(f"peak {peak.group(1)} dBTP")
            if video and float(peak.group(1)) > -1.0:
                problems.append(f"true peak {peak.group(1)} dBTP (keep under -1)")
    return " | ".join(parts), problems


def check_zip(path, against=None):
    problems = []
    with zipfile.ZipFile(path) as bundle:
        bad = bundle.testzip()
        if bad:
            problems.append(f"CRC error in {bad}")
        names = [n for n in bundle.namelist() if not n.endswith("/")]
        media = [n for n in names if n.lower().endswith(MEDIA)]
        if against:
            root = Path(against)
            for name in names:
                rel = name if (root / name).is_file() else name.split("/", 1)[-1]
                if not (root / rel).is_file():
                    problems.append(f"{name}: not in {root}")
                elif bundle.read(name) != (root / rel).read_bytes():
                    problems.append(f"{name}: differs from {root / rel}")
        with tempfile.TemporaryDirectory() as tmp:
            for name in media:
                target = Path(tmp) / Path(name).name
                target.write_bytes(bundle.read(name))
                _, issues = check_media(target, loudness=False)
                problems += [f"{name}: {issue}" for issue in issues]
                target.unlink()
    return f"{len(names)} files, {len(media)} media decoded", problems


def check_html(path):
    problems = []
    page = Path(path).read_text(encoding="utf-8", errors="replace")
    for leak in LEAKS.findall(page):
        problems.append(f"leftover {leak!r}")
    scripts = re.findall(r"<script>(.*?)</script>", page, re.S)
    node = shutil.which("node")
    if node:
        for num, code in enumerate(scripts):
            run = sp.run([node, "--check"], input=code.encode(), stderr=sp.PIPE)
            if run.returncode:
                problems.append(f"script {num + 1}: " + run.stderr.decode(errors="replace").strip()[-200:])
    return f"{len(scripts)} inline scripts" + ("" if node else " (node not found: not syntax-checked)"), problems


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter,
                                 epilog=__doc__.split("\n\n", 1)[1])
    ap.add_argument("files", nargs="+")
    ap.add_argument("--against", help="a zip's source folder: compare every entry byte for byte")
    args = ap.parse_args()
    failures = 0
    for name in args.files:
        path = Path(name)
        suffix = path.suffix.lower()
        try:
            if suffix in MEDIA:
                summary, problems = check_media(path)
            elif suffix == ".zip":
                summary, problems = check_zip(path, args.against)
            elif suffix in (".html", ".htm"):
                summary, problems = check_html(path)
            else:
                print(f"SKIP {path.name} (not a media file, zip or page)")
                continue
        except (OSError, sp.CalledProcessError, zipfile.BadZipFile, json.JSONDecodeError) as error:
            summary, problems = "unreadable", [str(error)]
        failures += bool(problems)
        print(f"{'FAIL' if problems else 'OK  '} {path.name}: {summary}")
        for problem in problems:
            print(f"     - {problem}")
    return failures


if __name__ == "__main__":
    sys.exit(main())
