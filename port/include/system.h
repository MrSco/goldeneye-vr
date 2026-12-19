#ifndef _IN_SYSTEM_H
#define _IN_SYSTEM_H

#ifdef __cplusplus
extern "C" {
#endif

#include <PR/ultratypes.h>

enum LogLevel {
  LOG_NOTE,
  LOG_WARNING,
  LOG_ERROR,
};

void sysInitArgs(s32 argc, const char **argv);
void sysInit(void);

s32 sysArgCheck(const char *arg);
const char *sysArgGetString(const char *arg);
s32 sysArgGetInt(const char *arg, s32 defval);

u64 sysGetMicroseconds(void);

void sysFatalError(const char *fmt, ...) __attribute__((noreturn));
void sysUserError(const char *fmt, ...) __attribute__((noreturn));

s32 sysLogIsOpen(void);
void sysLogPrintf(s32 level, const char *fmt, ...);
/*
 * Two kinds of line for a ROM hack's data, each a literal format, said once:
 *
 * sysLogHackData, "hack data: ": data the port can't play as the N64 does, so
 * it stands something in (an object left out, a stand-in body, an empty
 * string, silence) or names the data just before a fatal. In an imported
 * hack's run the first such line ends the session (gevr_modpack.h
 * GEVR_HACK_DATA_PREFIX).
 *
 * sysLogHackNote, "hack note: ": data GoldenEye itself never has, which the
 * port plays as the cartridge or the RDP does (a texture format read as the
 * RDP reads it, the death sting for a track the bank lacks). The hack plays
 * on; nothing keys on it. A line that can fire on retail says neither.
 *
 * test_hack_data.py lists every call with its kind. Real bank or heap
 * corruption stays sysFatalError.
 */
#define sysLogHackData(fmt, ...) sysLogPrintf(LOG_NOTE, "hack data: " fmt, ##__VA_ARGS__)
#define sysLogHackNote(fmt, ...) sysLogPrintf(LOG_NOTE, "hack note: " fmt, ##__VA_ARGS__)

void sysGetExecutablePath(char *outPath, const u32 outLen);
void sysGetHomePath(char *outPath, const u32 outLen);

void *sysMemAlloc(const u32 size);
void *sysMemZeroAlloc(const u32 size);
void *sysMemRealloc(void *ptr, const u32 newSize);
void sysMemFree(void *ptr);

// hns is specified in 100ns units
void sysSleep(const s64 hns);

// yield CPU if supported (e.g. during a busy loop)
void sysCpuRelax(void);

void crashInit(void);
void crashShutdown(void);

#ifdef __cplusplus
}
#endif

#endif
