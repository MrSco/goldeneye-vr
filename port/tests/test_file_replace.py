"""gevrFileReplace puts one file over another on Windows (gevr_fsreplace.c).

Windows' rename() refuses when the destination exists, which cost every
Windows save of eeprom.bin its atomic replace (test_eeprom_save.py) and made
the settings, photos and Bean cache delete the old file first. The helper is
MoveFileExW with MOVEFILE_REPLACE_EXISTING on the UTF-8 paths, then
MoveFileExA for a path in the ANSI code page. This builds it alone and checks:

- an existing file is replaced, its content is the new one's, no .tmp left;
- the same in a folder with a UTF-8 name (Japanese and an accent);
- a path in the ANSI code page (not UTF-8: a folder named with an e-acute);
- a source that is not there: 0, errno ENOENT, the destination untouched;
- a destination another program holds open without sharing delete: 0, and
  both files as they were (the old one is never lost, unlike remove-then-rename).

Windows only: elsewhere the helper is rename(), which replaces already, and
test_eeprom_save.py runs it there.
"""
# gevr_run_tests: only on windows (MoveFileExW; elsewhere gevrFileReplace is rename(), test_eeprom_save.py)
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]

HARNESS = r'''
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "gevr_fsreplace.h"

/* argv[1] is the folder (ASCII); the cases' own names are built here, as UTF-8 or ANSI bytes */
int main(int argc, char **argv)
{
	char from[1024], to[1024];
	int r;
	if (argc < 3) return 2;
	if (!strcmp(argv[2], "plain")) {
		snprintf(from, sizeof(from), "%s/save.bin.tmp", argv[1]);
		snprintf(to, sizeof(to), "%s/save.bin", argv[1]);
	} else if (!strcmp(argv[2], "utf8")) {
		snprintf(from, sizeof(from), "%s/\xe5\x86\x99\xe7\x9c\x9f \xc3\xa9/face.png.tmp", argv[1]);
		snprintf(to, sizeof(to), "%s/\xe5\x86\x99\xe7\x9c\x9f \xc3\xa9/face.png", argv[1]);
	} else if (!strcmp(argv[2], "ansi")) {
		/* e-acute in Windows-1252, not UTF-8: the second try (MoveFileExA) */
		snprintf(from, sizeof(from), "%s/caf\xe9/goldeneye-vr.ini.tmp", argv[1]);
		snprintf(to, sizeof(to), "%s/caf\xe9/goldeneye-vr.ini", argv[1]);
	} else if (!strcmp(argv[2], "missing")) {
		snprintf(from, sizeof(from), "%s/nothing.tmp", argv[1]);
		snprintf(to, sizeof(to), "%s/keep.bin", argv[1]);
	} else if (!strcmp(argv[2], "held")) {
		snprintf(from, sizeof(from), "%s/held.bin.tmp", argv[1]);
		snprintf(to, sizeof(to), "%s/held.bin", argv[1]);
	} else {
		return 2;
	}
	errno = 0;
	r = gevrFileReplace(from, to);
	printf("%d %s\n", r, r ? "-" : (errno == ENOENT ? "ENOENT" : errno == EACCES ? "EACCES"
	                                : errno == EBUSY ? "EBUSY" : errno ? strerror(errno) : "no-errno"));
	return 0;
}
'''


def main():
    if sys.platform != "win32":
        print("FAIL run on Windows only (the # gevr_run_tests mark keeps it there)")
        sys.exit(1)
    gcc = shutil.which("gcc")
    if not gcc:
        print("FAIL no gcc on PATH")
        sys.exit(1)
    base = Path(tempfile.mkdtemp(prefix="gevr-fsreplace-"))
    failed = 0

    def check(ok, what):
        nonlocal failed
        print(("PASS " if ok else "FAIL ") + what)
        failed += not ok

    def run(case):
        out = subprocess.run([str(exe), str(base), case], capture_output=True, text=True)
        return out.stdout.strip() if out.returncode == 0 else f"exit {out.returncode}: {out.stderr.strip()}"

    try:
        src = base / "file_replace_native.c"
        src.write_text(HARNESS, encoding="utf-8")
        exe = base / "file_replace_native.exe"
        subprocess.run([gcc, "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "port/include"),
                        str(src), str(ROOT / "port/src/gevr_fsreplace.c"), "-o", str(exe)], check=True)

        for case, folder, name in (("plain", base, "save.bin"),
                                   ("utf8", base / "\u5199\u771f \u00e9", "face.png"),
                                   ("ansi", base / "caf\u00e9", "goldeneye-vr.ini")):
            folder.mkdir(exist_ok=True)
            (folder / name).write_bytes(b"old " + case.encode())
            (folder / (name + ".tmp")).write_bytes(b"new " + case.encode())
            got = run(case)
            check(got == "1 -", f"{case}: replaced an existing file ({got})")
            check((folder / name).read_bytes() == b"new " + case.encode(), f"{case}: the content is the new file's")
            check(not (folder / (name + ".tmp")).exists(), f"{case}: no .tmp left behind")

        (base / "keep.bin").write_bytes(b"keep")
        got = run("missing")
        check(got == "0 ENOENT", f"missing source: 0 and ENOENT ({got})")
        check((base / "keep.bin").read_bytes() == b"keep", "missing source: the destination is untouched")

        (base / "held.bin").write_bytes(b"old held")
        (base / "held.bin.tmp").write_bytes(b"new held")
        with open(base / "held.bin", "rb") as held:   # Python opens without FILE_SHARE_DELETE
            got = run("held")
            check(got.startswith("0 "), f"held destination: refused ({got})")
            check(held.read() == b"old held", "held destination: the old file is still there, whole")
        check((base / "held.bin").read_bytes() == b"old held", "held destination: unchanged after")
        check((base / "held.bin.tmp").read_bytes() == b"new held", "held destination: the new file is kept")
    finally:
        shutil.rmtree(base, ignore_errors=True)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
