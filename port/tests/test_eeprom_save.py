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

And a save that is there but cannot be read (another program has it open; here a folder in its
place, which neither platform opens or reads) is never written over: the game took it for damaged
and wrote empty folders in its place, every mission lost. The real osEepromLongRead and
osEepromLongWrite: no save yet is a new one, written; an unreadable one is tried again, left alone,
and nothing is written until a read works, then the save is as it was and saving goes on.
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
typedef long long s64;
typedef int OSMesgQueue;
#define FS_MAXPATH 1024
#define EEPROM_SIZE %d
#define LOG_NOTE 1
#define LOG_WARNING 2
#define LOG_ERROR 3
static u8 eeprom[EEPROM_SIZE];
static s32 eepromLoaded;
static char eepromPath[FS_MAXPATH + 1];
static int slept;
static void sysSleep(const s64 hns) { slept += (int)(hns / 10000); }
static void osEepromSetPath(void) {}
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
static FILE *fsFileOpenRead(const char *name) { return fopen(name, "rb"); }
static void fsFileFree(FILE *f) { fclose(f); }
static void gevrCloudFileSaved(const char *path) { (void)path; cloudSaved++; }
static void gevrSyncFileSaved(const char *path) { (void)path; syncSaved++; }
/* vr_settings.cpp's save thread, at once (test_background_files.py has the thread) */
static int flushed;
static void vrSettingsFlush(void) { flushed++; }
static void gevrSaveSoon(const char *path, const void *data, size_t n, void (*write)(const char *path, const void *data, size_t n)) { write(path, data, n); }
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
	if (argc < 3) return 0;
	/* the new file of the second argument, then the unreadable one, as the game reads and saves */
	u8 word[8], got[8];
	memset(word, 0x33, sizeof(word));
	memset(eeprom, 0, sizeof(eeprom));
	snprintf(eepromPath, sizeof(eepromPath), "%%s/save folder/%%s", argv[1], argv[2]);
	osEepromLongRead(NULL, 4, got, 8);
	printf("READ %%02x loaded %%d slept %%d\n", got[0], eepromLoaded, slept);
	printf("FLUSHED %%d\n", flushed);
	printf("WRITE %%d\n", osEepromLongWrite(NULL, 4, word, 8));
	if (argc > 3) {
		/* the other program done with it */
		rename(eepromPath, argv[3]);
		remove(eepromPath);
		{ char from[FS_MAXPATH + 16]; snprintf(from, sizeof(from), "%%s.held", eepromPath); rename(from, eepromPath); }
		osEepromLongRead(NULL, 0, got, 8);
		printf("READ %%02x loaded %%d\n", got[0], eepromLoaded);
		printf("WRITE %%d\n", osEepromLongWrite(NULL, 4, word, 8));
	}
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
        src.write_text(FIXTURE.replace("/* SAVE */", "\n".join(function(libultra, f) for f in (
            "static inline void osEeepromLoad(", "static void osEeepromWrite(", "static inline void osEeepromSave(", "s32 osEepromLongRead(", "s32 osEepromLongWrite("))),
                       encoding="utf-8")
        exe = base / "eeprom_save_native.exe"
        subprocess.run([gcc, "-std=c11", "-O1", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror", "-I" + str(ROOT / "port/include"),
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
        # no save yet: a new one
        new = subprocess.run([str(exe), str(base), "new.bin"], capture_output=True, text=True).stdout
        made = folder / "new.bin"
        checks += [("READ 00 loaded 1 slept 0" in new and "WRITE 0" in new, f"no save yet is a new one, at once ({new.strip()[-60:]})"),
                   ("FLUSHED 1" in new, "the first read waits for a save on its way to the drive"),
                   (made.exists() and made.read_bytes()[32:40] == b"\x33" * 8, "and it is written")]
        # there and unreadable, then readable again
        held = folder / "held.bin"
        held.mkdir()
        (folder / "held.bin.held").write_bytes(b"\x44" * SIZE)
        out = subprocess.run([str(exe), str(base), "held.bin", str(folder / "was the folder")], capture_output=True, text=True).stdout
        words = [l for l in out.splitlines() if l.startswith(("READ", "WRITE"))]
        now = held.read_bytes() if held.is_file() else b""
        checks += [(words[:2] == ["READ 00 loaded -1 slept 1950", "WRITE -1"], f"an unreadable save is tried for two seconds and not written over {words}"),
                   (words[2:] == ["READ 44 loaded 1", "WRITE 0"], "readable again: read as it was, and saving goes on"),
                   (now[:32] == b"\x44" * 32 and now[32:40] == b"\x33" * 8 and now[40:] == b"\x44" * (SIZE - 40), "the save has every byte it had, and the new ones")]
        for ok, what in checks:
            print(("PASS " if ok else "FAIL ") + what)
            failed += not ok
    finally:
        shutil.rmtree(base, ignore_errors=True)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
