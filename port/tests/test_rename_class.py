"""No bare rename() over a file that may be there (gevr_fsreplace.h).

Windows' rename() refuses when the destination exists (EEXIST). Every crash
report from Windows logged "could not replace EEPROM `...`: File exists":
osEeepromSave wrote eeprom.bin.tmp and rename()d it over eeprom.bin, which
failed on every save there and fell back to writing in place (fixed in
ccf7c95f). The settings, the photos and the faces, the Bean cache, the ROM
import and the old pd.ini had the same rename, several of them behind a
"remove(to), then rename" that loses the old file whenever the second step
fails. They all go through gevrFileReplace now (MoveFileEx with
MOVEFILE_REPLACE_EXISTING on Windows, rename() elsewhere).

This scans the game's and the port's sources for rename( / fs::rename( /
_wrename( and fails on any call not in ALLOWED below, each reviewed with the
reason it may stay. A new save should call gevrFileReplace; a new folder move
or a destination checked absent first goes in ALLOWED with its reason. An
entry that no longer matches a call fails too, so the list stays the truth.
port/external (vendored libraries) and port/tests are not scanned.
"""
from pathlib import Path
from gevr_sources import repo_files
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
SCANNED = ["port", "src", "android"]
SKIPPED = ["port/external", "port/tests"]
SUFFIXES = {".c", ".h", ".cpp", ".cc", ".hpp", ".m", ".mm"}
CALL = re.compile(r"(?<![\w.>])(?:std::|fs::|std::filesystem::|_w)?rename\s*\(")

# (file, the call's line as it reads stripped, or None for every call in the file): reason
ALLOWED = {
    ("port/src/gevr_fsreplace.c", "return rename(from, to) == 0;"):
        "the helper itself: POSIX rename() replaces (Windows takes MoveFileExW)",
    ("port/pc/gevr_sync.cpp", "return rename(from.c_str(), to.c_str()) == 0;"):
        "POSIX branch of replaceFile; Windows uses MoveFileExW REPLACE_EXISTING | WRITE_THROUGH",
    ("port/pc/pc_files.cpp", "fs::rename(P(from), P(to), ec);"):
        "POSIX branch of movePath (its `replace` flag checked first); Windows uses MoveFileExW",
    ("port/src/gevr_photo.c", "if (fileThere(to) || rename(from, to) != 0) remove(from);"):
        "destination checked absent first: a face's own line-up picture is kept on purpose",
    ("port/src/system.c", "rename(current, previous);"):
        "Android only (__ANDROID__): POSIX rename() replaces gevr.prev.log",
    ("port/src/system.c", 'if (rename("gevr.log", "gevr.rot.log") == 0) {'):
        "gevr.rot.log removed just before; failing while another run holds gevr.log is the point",
    ("port/src/gevr_romimport.c", "if (rename(path, hidden) != 0) remove(path);"):
        "the pick may be a folder (MoveFileEx cannot move one with REPLACE_EXISTING); "
        "the hidden name is only for a pick that could not be deleted",
    ("port/src/gevr_bean_ce.c", "if (rename(outDir, done) != 0) {"):
        "a folder: the old overlay folder is removed (removeTree) just before",
    ("port/src/gevr_modpack.c", "if (isDir(dest) && rename(dest, backup) != 0) {"):
        "a folder: the old .backup is removed (removeTree) just before",
    ("port/src/gevr_modpack.c", "if (rename(staging, dest) != 0) {"):
        "a folder: dest was just moved aside to .backup",
    ("port/src/gevr_modpack.c", "rename(backup, dest);"):
        "a folder: putting .backup back after the staging move failed (dest absent)",
    ("port/src/gevr_modpack.c", "if (rename(dest, gone) != 0) {"):
        "a folder: the old .removing is removed (removeTree) just before",
    ("port/src/gevr_modpack.c", "&& rename(path, dest) == 0) {"):
        "a folder: restored only when !isDir(dest)",
    ("port/ios/ios_icloud.mm", None):
        "Apple only: POSIX rename() replaces a file; its folder moves clear or move aside the target first",
    ("port/tvos/tvos_upload.mm", None):
        "Apple only: POSIX rename() replaces a file",
}


def strip_comments(text):
    """comments, string and character literals blanked, line breaks kept (so line numbers hold)"""
    return re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'',
                  lambda m: re.sub(r"[^\n]", " ", m.group(0)), text, flags=re.S)


def calls():
    for top in SCANNED:
        for path in repo_files(top + "/**/*"):
            rel = path.relative_to(ROOT).as_posix()
            if path.suffix not in SUFFIXES or not path.is_file() or any(rel.startswith(s + "/") for s in SKIPPED):
                continue
            text = path.read_text(encoding="utf-8", errors="replace")
            code = strip_comments(text).splitlines()
            lines = text.splitlines()
            for n, line in enumerate(code):
                if CALL.search(line):
                    yield rel, n + 1, lines[n].strip()


def main():
    failed = 0
    used = set()
    found = 0
    for rel, n, line in calls():
        found += 1
        key = (rel, line) if (rel, line) in ALLOWED else (rel, None) if (rel, None) in ALLOWED else None
        if key:
            used.add(key)
            continue
        print(f"FAIL {rel}:{n}: bare rename(), which Windows refuses over an existing file: {line}\n"
              f"     use gevrFileReplace (gevr_fsreplace.h), or add it to ALLOWED in {Path(__file__).name} with why")
        failed += 1
    for key, why in ALLOWED.items():
        if key not in used:
            print(f"FAIL ALLOWED entry matches no call any more (remove it): {key[0]}: {key[1]!r} ({why})")
            failed += 1
    if not failed:
        print(f"PASS {found} rename() calls, every one reviewed ({len(ALLOWED)} entries)")
    # the scanner sees what it must: a call, a std:: one, and not one in a comment or a string
    probe = strip_comments('a(); rename(x, y);\n/* rename(a, b) */ s = "rename(c, d)";\nfs::rename(p, q, ec);\n'
                           'gevrFileReplace(x, y); vr_log("rename failed");\n').splitlines()
    hits = [bool(CALL.search(l)) for l in probe]
    if hits != [True, False, True, False]:
        print(f"FAIL the scanner's self-check: {hits}")
        failed += 1
    else:
        print("PASS the scanner finds calls, skips comments and strings")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
