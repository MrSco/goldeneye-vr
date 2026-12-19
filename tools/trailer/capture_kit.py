"""Build a capture kit: the offline HTML page volunteers open to log and package their takes.

    python tools/trailer/capture_kit.py tools/trailer/kits/little_world.json [--out DIR]

A kit spec (tools/trailer/kits/*.json) rewrites a template page: the shot list (the page's
<script id="capture-data"> JSON), the notice, text replacements, extra CSS. It writes into
--out (default build/trailer/kits/<slug>, never the marketing folder):

  OPEN CAPTURE KIT.html   the page (works from disk: no upload service, no login)
  Shot card.txt           the shot list as plain text, for a phone or a DM ("card")
  START HERE.txt          ("start_here")
  <N>s edit.csv           the edit's timeline, when the shots come from "edit_rows"
  <zip>                   the files for sending ("zip"), checked with testzip

Templates: "template" is a file reference (trailer_paths: marketing:, assets:, repo:) or
"kit:<slug>", another kit's finished page (Little World starts from the 0.6.0 field kit's).
The original page is the v0.6.0 trailer capture kit, kept in goldeneye-vr-tools
(notes/trailer-docs/trailer-capture-kit.html).

Shots, one per line, either:
  "shots":      [id, title, rig, duration, direction]  (description "duration  /  id" + direction)
  "edit_rows":  ["in seconds", id, rig, title, direction] (description "rig  /  EDIT m:ss – m:ss";
                the next row's in is this one's out; END and OUT rows are edit only)
The page's inline script is checked with node --check when node is on PATH.
"""
import argparse
import csv
import json
import re
import shutil
import subprocess as sp
import sys
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import trailer_paths  # noqa: E402

KITS = HERE / "kits"


def load(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def lines(value):
    """a spec's text: a string or a list of lines"""
    return "\n".join(value) if isinstance(value, list) else value


def stamp(seconds):
    return f"{int(seconds) // 60}:{int(seconds) % 60:02d}"


def shot_list(spec):
    """the page's shots, and the edit's rows (or None)"""
    if "edit_rows" in spec:
        rows = spec["edit_rows"]
        shots, table = [], []
        for (start, code, rig, title, action), following in zip(rows, rows[1:]):
            stop = following[0]
            table.append([start, stop, code, rig, title, action])
            if code == "END":
                continue
            crossplay = code.startswith("C") or code in spec.get("crossplay_ids", [])
            shots.append(dict(id=code, title=title, rig=rig,
                              description=f"{rig}  /  EDIT {stamp(start)} – {stamp(stop)}\n{action}", crossplay=crossplay))
        shots.sort(key=lambda shot: shot["id"])
        return shots, table
    shots = [dict(id=code, title=title, rig=rig, description=f"{duration}  /  {code}\n{body}", crossplay=False)
             for code, title, rig, duration, body in spec["shots"]]
    return shots, None


def page(spec):
    """the kit's HTML"""
    ref = spec["template"]
    if ref.startswith("kit:"):
        html = page(load(KITS / f"{ref[4:]}.json"))
    else:
        path = trailer_paths.resolve(ref)
        if not path.is_file():
            raise SystemExit(f"capture_kit: no template at {path} (GEVR_TRAILER_ASSETS / GEVR_TRAILER_MARKETING)")
        html = path.read_text(encoding="utf-8-sig")
    shots, _ = shot_list(spec)
    data = dict(shots=shots, crossplay=lines(spec.get("crossplay", "")))
    html = re.sub(r'(<script id="capture-data"[^>]*>).*?</script>',
                  lambda m: m[1] + json.dumps(data, ensure_ascii=spec.get("ascii_data", False)) + "</script>", html, flags=re.S)
    for before, after in spec.get("replace_before", []):
        html = html.replace(before, after)
    if "notice" in spec:
        html = re.sub(r'<p class="notice">.*?</p>', lambda m: '<p class="notice">' + lines(spec["notice"]) + "</p>", html,
                      flags=re.S)
    if "style" in spec:
        html = html.replace("</style>", "\n" + lines(spec["style"]) + "\n </style>")
    for before, after in spec.get("replace", []):
        html = html.replace(before, after)
    for text in spec.get("absent", []):
        if text in html:
            raise SystemExit(f"capture_kit: {text!r} is still in the page (a replacement no longer matches the template)")
    return html


def check_script(html):
    """node --check on the page's own script (the last inline one)"""
    node = shutil.which("node")
    if not node:
        print("capture_kit: node not on PATH, the page's script is not checked")
        return
    script = html.split("<script>")[-1].split("</script>")[0]
    sp.run([node, "--check"], input=script, text=True, encoding="utf-8", check=True)


def build(spec, out):
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    html = page(spec)
    check_script(html)
    files = {"OPEN CAPTURE KIT.html": html}
    shots, table = shot_list(spec)
    if "card" in spec:
        card = spec["card"]
        body = "\n\n".join(f"{code}  {title}  •  {duration}\n{text}" for code, title, rig, duration, text in spec["shots"])
        files["Shot card.txt"] = lines(card["head"]) + "\n\n" + lines(spec["notice"]) + "\n\n" + body + "\n\n" + lines(card["foot"])
    if "start_here" in spec:
        files["START HERE.txt"] = lines(spec["start_here"]) + "\n"
    for name, text in files.items():
        (out / name).write_text(text, encoding="utf-8")
    written = list(files)
    if table:
        name = f"{table[-1][1]}s edit.csv"
        with (out / name).open("w", newline="", encoding="utf-8-sig") as handle:
            writer = csv.writer(handle)
            writer.writerow(["In seconds", "Out seconds", "ID", "Rig", "Beat", "Direction"])
            writer.writerows(table)
        written.append(name)
    if "zip" in spec:
        archive = out / spec["zip"]["name"]
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
            for name in spec["zip"]["files"]:
                z.write(out / name, name)
        with zipfile.ZipFile(archive) as z:
            bad = z.testzip()
            if bad:
                raise SystemExit(f"capture_kit: {archive} is damaged at {bad}")
        written.append(archive.name)
    print(f"{spec['title']}: {len(shots)} shots -> {out}")
    for name in written:
        print(f"  {name}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter,
                                 epilog=__doc__.split("\n\n", 1)[1])
    ap.add_argument("spec", help="a kit spec (tools/trailer/kits/*.json)")
    ap.add_argument("--out", help="output folder (default build/trailer/kits/<slug>)")
    args = ap.parse_args()
    spec = load(args.spec)
    build(spec, args.out or trailer_paths.BUILD / "kits" / spec["slug"])


if __name__ == "__main__":
    main()
