"""The save file is replaced, not refused: the game's osEeepromSave, saved twice.

Every crash report from Windows logged "could not replace EEPROM `...`: File
exists": osEeepromSave (port/src/libultra.c) writes eeprom.bin.tmp and moves
it over eeprom.bin, and Windows' rename() refuses an existing file, so each
save there failed the replace and fell back to writing in place (a write cut
short then left half a save). It uses gevrFileReplace (gevr_fsreplace.c,
MoveFileEx on Windows) since ccf7c95f.

This builds the real osEeepromSave, cut from libultra.c, with the real
gevr_fsreplace.c and a stand-in log, and saves twice over a save already
there (the player's): no "could not replace" line, the file holds the second save, no .tmp is left, and the iCloud and
sync hooks hear of both saves. Every platform (on Linux rename() replaces
already, and the test holds it to that).
"""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SIZE = 2048   # EEPROM_SIZE: EEP16K_MAXBLOCKS (256) * 8


def function(source, signature):
    start = source.index(signature)
    end = source.index("{", start)
    depth = 0
    while True:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
        if depth == 0:
            return source[start:end]


FIXTURE = r'''
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gevr_fsreplace.h"
typedef int s32;
typedef unsigned char u8;
#define FS_MAXPATH 1024
#define EEPROM_SIZE %d
#define LOG_WARNING 2
#define LOG_ERROR 3
static u8 eeprom[EEPROM_SIZE];
static int cloudSaved, syncSaved;
static void sysLogPrintf(int level, const char *format, ...)
{
	va_list args;
	printf("LOG %%d ", level);
	va_start(args, format);
	vprintf(format, args);
	va_end(args);
	printf("\n");
}
static const char *fsFullPath(const char *name) { return name; }   /* the harness passes the whole path */
static void gevrCloudFileSaved(const char *path) { (void)path; cloudSaved++; }
static void gevrSyncFileSaved(const char *path) { (void)path; syncSaved++; }
/* SAVE */
int main(int argc, char **argv)
{
	/* the save folder's path is the ANSI one fopen reads (fsFullPath); test_file_replace.py has
	 * the helper's UTF-8 and ANSI names */
	char path[FS_MAXPATH];
	if (argc < 2) return 2;
	snprintf(path, sizeof(path), "%%s/save folder/eeprom.bin", argv[1]);
	memset(eeprom, 0x11, sizeof(eeprom));
	osEeepromSave(path);
	memset(eeprom, 0x22, sizeof(eeprom));
	osEeepromSave(path);
	printf("HOOKS %%d %%d\n", cloudSaved, syncSaved);
	return 0;
}
''' % SIZE


def main():
    gcc = shutil.which("gcc")
    if not gcc:
        print("FAIL no gcc on PATH")
        sys.exit(1)
    libultra = (ROOT / "port/src/libultra.c").read_text(encoding="utf-8")
    base = Path(tempfile.mkdtemp(prefix="gevr-eeprom-"))
    failed = 0
    try:
        src = base / "eeprom_save_native.c"
        src.write_text(FIXTURE.replace("/* SAVE */", function(libultra, "static inline void osEeepromSave(")),
                       encoding="utf-8")
        exe = base / "eeprom_save_native.exe"
        subprocess.run([gcc, "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "port/include"),
                        str(src), str(ROOT / "port/src/gevr_fsreplace.c"), "-o", str(exe)], check=True)
        folder = base / "save folder"
        folder.mkdir()
        save = folder / "eeprom.bin"
        save.write_bytes(b"\x00" * SIZE)   # the player's save, there before the first
        out = subprocess.run([str(exe), str(base)], capture_output=True, text=True, encoding="utf-8",
                             errors="replace")
        print(out.stdout, end="")
        checks = [
            (out.returncode == 0, f"the harness ran (exit {out.returncode}) {out.stderr.strip()}"),
            ("could not replace EEPROM" not in out.stdout, 'no "could not replace EEPROM" line'),
            ("LOG" not in out.stdout, "nothing logged at all"),
            (save.read_bytes() == b"\x22" * SIZE, "eeprom.bin holds the second save"),
            (not (folder / "eeprom.bin.tmp").exists(), "no eeprom.bin.tmp left"),
            (sorted(p.name for p in folder.iterdir()) == ["eeprom.bin"], "nothing else in the folder"),
            ("HOOKS 2 2" in out.stdout, "the iCloud and sync hooks heard of both saves"),
        ]
        for ok, what in checks:
            print(("PASS " if ok else "FAIL ") + what)
            failed += not ok
    finally:
        shutil.rmtree(base, ignore_errors=True)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
