#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <PR/os_internal.h>
#include <PR/rcp.h>
#include "gevr_control.h"
#include "platform.h"
#include "gevr_sched.h"
#include "system.h"
#include "input.h"
#include "video.h"
#include "audio.h"
#include "fs.h"
#include "gevr_romlayout.h"
#include "gevr_modpack.h"
#include "gevr_icloud.h"
#include "gevr_sync.h"
#include "gevr_fsreplace.h"

#define EEPROM_SIZE (EEP16K_MAXBLOCKS * 8)
#define EEPROM_FNAME "eeprom.bin"
#define EEPROM_PATH "$S/" EEPROM_FNAME

#define OS_COUNTER_RATE 46875000ULL
#define OS_COUNTER_NUM (OS_COUNTER_RATE / 1000ULL)
#define OS_COUNTER_DEN (1000000ULL / 1000ULL)

u64 osClockRate = OS_CLOCK_RATE;
u32 osMemSize = 16 * 1024 * 1024; /* expansion pak installed plus some extra */
u32 osTvType = OS_TV_NTSC;        /* 0 = PAL, 1 = NTSC, 2 = MPAL */
u32 osResetType = 0;              /* 0 = cold reset */
s32 osViClock = VI_NTSC_CLOCK;

static u8 eeprom[EEPROM_SIZE];
static char eepromPath[FS_MAXPATH + 1];
static s32 eepromLoaded = 0;

/* Time */

OSTime osGetTime(void)
{
	// u64 should be enough to last a while
	return (sysGetMicroseconds() * OS_COUNTER_NUM) / OS_COUNTER_DEN;
}

/*
 * The game measures a tick's length with osGetCount() and turns it into a
 * whole number of 1/60 s frames (frametiming.c, boss.c). The N64 counter
 * advanced by exactly one frame's worth between retraces; the headset's
 * retraces land on 72 Hz frame boundaries, so real time between them
 * alternates 13.9 and 27.8 ms and the rounding ran the game fast. The count
 * therefore advances one frame per delivered retrace, plus real time inside
 * the current frame, capped so a tick never sees more than one frame.
 */
u32 gevrRetraceClockFrames;   /* set by the frame pump */
u64 gevrRetraceClockUs;
#define GEVR_COUNTS_PER_FRAME (OS_COUNTER_RATE / 60ULL)

u32 osGetCount(void)
{
	u64 sub = sysGetMicroseconds() - gevrRetraceClockUs;
	if (gevrRetraceClockUs == 0) {
		return (u32)osGetTime();
	}
	if (sub > 16000) {
		sub = 16000;
	}
	return (u32)((u64)gevrRetraceClockFrames * GEVR_COUNTS_PER_FRAME + sub * OS_COUNTER_RATE / 1000000ULL);
}

/* Thread */

void osCreateThread(OSThread *thrd, OSId id, void (*entry)(void *), void *arg, void *sp, OSPri p)
{
	thrd->id = id;
	thrd->state = OS_STATE_STOPPED;
}

void osDestroyThread(OSThread *thrd)
{
	thrd->id = 0;
	thrd->state = 0;
}

void osYieldThread(void)
{

}

void osStartThread(OSThread *thrd)
{
	thrd->state = OS_STATE_RUNNING;
}

void osStopThread(OSThread *thrd)
{
	thrd->state = OS_STATE_STOPPED;
}

OSPri osGetThreadPri(OSThread *thrd)
{
	return 0;
}

void osSetThreadPri(OSThread *thrd, OSPri pri)
{

}

/* Mesg */

void osCreateMesgQueue(OSMesgQueue *mq, OSMesg *msgBuf, s32 count)
{
	mq->validCount = 0;
	mq->first = 0;
	mq->msgCount = count;
	mq->msg = msgBuf;
}

void osSetEventMesg(OSEvent e, OSMesgQueue *mq, OSMesg msg)
{

}

/*
 * Real queues, single-threaded. Nothing here can wait for another thread, so
 * a blocking call on a full or empty queue cannot block: sends to a full queue
 * fail, and a receive from an empty queue is answered by the frame pump when
 * it is the frame queue (see gevr_sched.h) and fails otherwise. The callers
 * left in the build that block on other queues - the controller handshakes,
 * romReceiveMesg, the boot timer - ignore the result, which is what the
 * earlier stubs gave them too.
 *
 * A queue that was never created (msg == NULL) is treated as empty and
 * refuses sends; the scheduler's queues were created by the excluded N64
 * boot code and are now created by the pump on first use.
 */
s32 osSendMesg(OSMesgQueue *mq, OSMesg msg, s32 flag)
{
	(void)flag;

	if (gevrSchedSend(mq, msg)) {
		return 0;
	}

	if (!mq || !mq->msg || mq->validCount >= mq->msgCount) {
		return -1;
	}

	mq->msg[(mq->first + mq->validCount) % mq->msgCount] = msg;
	mq->validCount++;
	return 0;
}

s32 osJamMesg(OSMesgQueue *mq, OSMesg msg, s32 flag)
{
	(void)flag;

	if (!mq || !mq->msg || mq->validCount >= mq->msgCount) {
		return -1;
	}

	mq->first = (mq->first + mq->msgCount - 1) % mq->msgCount;
	mq->msg[mq->first] = msg;
	mq->validCount++;
	return 0;
}

s32 osRecvMesg(OSMesgQueue *mq, OSMesg *msg, s32 flag)
{
	if (mq && mq->msg && mq->validCount > 0) {
		if (msg) {
			*msg = mq->msg[mq->first];
		}
		mq->first = (mq->first + 1) % mq->msgCount;
		mq->validCount--;
		return 0;
	}

	if (flag == OS_MESG_BLOCK && gevrSchedBlockedRecv(mq, msg)) {
		return 0;
	}

	return -1;
}

/* Vi */

void osCreateViManager(OSPri pri)
{

}

void osViSetMode(OSViMode *mode)
{

}

void osViSetEvent(OSMesgQueue *mq, OSMesg msg, u32 retraceCount)
{

}

void osViBlack(u8 active)
{
	/*
	 * PORT: the cartridge blanked the VI output around a video-mode change
	 * (fr.c, MD_BLACK). The Perfect Dark version cleared the screen with a
	 * start/end-frame pair issued from the game thread, which the frame
	 * pump in gevr_engine_shim.c knows nothing about; on the title reload it
	 * left the folder screen black. Blanking is cosmetic here, so it is a
	 * no-op.
	 */
	(void)active;
}

void osViSetSpecialFeatures(u32 func)
{

}

void osViSwapBuffer(void *vaddr)
{

}

void osViSetXScale(f32 value)
{

}

void osViSetYScale(f32 value)
{

}

/* Ai */

s32 osAiSetFrequency(u32 frequency)
{
	// we can allow for any freq
	return (s32)frequency;
}

u32 osAiGetLength(void)
{
	return audioGetBytesBuffered();
}

s32 osAiSetNextBuffer(void *bufPtr, u32 size)
{
	audioSetNextBuffer(bufPtr, size);
	return 0;
}

/* Cont */

s32 osContInit(OSMesgQueue *mesgq, u8 *bitpattern, OSContStatus *data)
{
	if (bitpattern) {
		*bitpattern = inputControllerMask();
	}
	if (data) {
		osContGetQuery(data);
	}
	return 0;
}

s32 osContStartReadData(OSMesgQueue *mesgq)
{
	osSendMesg(mesgq, (OSMesg)0, OS_MESG_NOBLOCK);
	return 0;
}

/*
 * PORT test hook: a file named gevr_input.txt in the app's external files
 * directory holds a hex button mask (N64 layout: 1000 = START, 8000 = A,
 * 4000 = B) and an optional stick pair, e.g. "1000" or "0000 0 -80". It is
 * applied to pad 0 for a few frames and the file is deleted, so menus can be
 * driven from the PC: adb shell "echo 1000 > /sdcard/Android/data/com.gevr.port/files/gevr_input.txt".
 * An optional 5th field, -100..100, is the VR right stick's turn for those
 * frames (input.c gevrVrTurnAxis), so stereo play can be turned too.
 * An optional 6th field, 1..60000, holds the input for that many milliseconds
 * instead of a frame count, so benchmark phases do not depend on the tick rate.
 * The active input is recorded in profiling traces (gevrFrameTimingInput).
 */
#include <stdio.h>
#include <unistd.h>
#include "gevr_frame_timing.h"
static u16 gevrInjectButtons; static s8 gevrInjectX, gevrInjectY; static s32 gevrInjectFrames;
static u64 gevrInjectUntilUs;
static s32 gevrInjectTaken;   /* a window (the panel, the online pause) had this input: none of it is the game's */
float gevrInjectTurn;
static void gevrInjectEnd(void)
{
	gevrInjectFrames = 0;
	gevrInjectUntilUs = 0;
	gevrInjectTaken = 0;
	gevrInjectTurn = 0.0f;
	gevrFrameTimingInput(0, 0, 0, 0);
}
/* The input being applied, for a headset's windows (vr_menus.cpp
 * gevrFeedPauseInput: the pause window and the match lobby's), which read the
 * controllers rather than pad 0; 0 when no gevr_input.txt is being applied. */
int gevrInjectedPad(unsigned *buttons, int *x, int *y)
{
	if (gevrInjectFrames <= 0 && !gevrInjectUntilUs) return 0;
	*buttons = gevrInjectButtons; *x = gevrInjectX; *y = gevrInjectY;
	return 1;
}
static void gevrPollInjectedInput(void)
{
	static u32 sTick;
#ifdef GEVR_IOS
	const char *path = "gevr_input.txt";   /* Apple: the app's Documents (its working folder) */
#else
	const char *path = "/sdcard/Android/data/com.gevr.port/files/gevr_input.txt";
#endif
	if (gevrInjectUntilUs) {
		if (sysGetMicroseconds() >= gevrInjectUntilUs) gevrInjectEnd();
		return;
	}
	if (gevrInjectFrames > 0) {
		if (--gevrInjectFrames == 0) gevrInjectEnd();
		return;
	}
	if ((++sTick % 15) != 0) {
		return;
	}
	{
		FILE *f = gevrControlOpen(path, "r");
		unsigned mask = 0; int x = 0, y = 0, frames = 4, turn = 0, ms = 0;
		if (!f) {
			return;
		}
		/* optional 4th field: how many frames to hold, e.g. "0010 0 0 120" to aim */
		if (fscanf(f, "%x %d %d %d %d %d", &mask, &x, &y, &frames, &turn, &ms) >= 1) {
			if (frames < 1) frames = 1;
			if (frames > 600) frames = 600;
			if (turn < -100) turn = -100;
			if (turn > 100) turn = 100;
			if (ms < 0) ms = 0;
			if (ms > 60000) ms = 60000;
			gevrInjectButtons = (u16)mask; gevrInjectX = (s8)x; gevrInjectY = (s8)y; gevrInjectFrames = frames;
			gevrInjectTurn = turn / 100.0f;
			gevrInjectUntilUs = ms ? sysGetMicroseconds() + (u64)ms * 1000 : 0;
			gevrFrameTimingInput(mask, gevrInjectX, gevrInjectY, turn);
			if (ms) sysLogPrintf(LOG_NOTE, "input: injecting buttons %04x stick %d,%d turn %d for %d ms", mask, x, y, turn, ms);
			else sysLogPrintf(LOG_NOTE, "input: injecting buttons %04x stick %d,%d turn %d for %d frames", mask, x, y, turn, frames);
		}
		fclose(f);
		unlink(path);
	}
}

void osContGetReadData(OSContPad *pad)
{
	extern int gevrNativePauseOpen(void);
	gevrPollInjectedInput();
	// game always passes in an array of 4 OSContPads
	for (s32 i = 0; i < MAXCONTROLLERS; ++i, ++pad) {
		pad->button = 0;
		pad->stick_x = 0;
		pad->stick_y = 0;
		pad->rstick_x = 0;
		pad->rstick_y = 0;
		if (inputReadController(i, pad) < 0) {
			pad->errnum = CONT_NO_RESPONSE_ERROR;
		} else {
			pad->errnum = 0;
		}
		/* under a window the controllers' presses stop at it, and one still held as it
		 * closes is not the game's (input.c); the hook's the same */
		if (i == 0 && (gevrInjectFrames > 0 || gevrInjectUntilUs) && gevrNativePauseOpen()) gevrInjectTaken = 1;
		if (i == 0 && (gevrInjectFrames > 0 || gevrInjectUntilUs) && !gevrInjectTaken) {
			pad->button |= gevrInjectButtons;
			pad->stick_x = gevrInjectX;
			pad->stick_y = gevrInjectY;
			/* the move stick too: the Dam speedboat reads that (input.c) */
			extern float gevrMoveStickX, gevrMoveStickY;
			gevrMoveStickX = gevrInjectX / 80.0f;
			gevrMoveStickY = gevrInjectY / 80.0f;
		}
		/*
		 * An N64 stick reads about +/-80, never -128, and GoldenEye negates
		 * it into an s8 (front.c frontUpdateControlStickPosition: sticky =
		 * -joyGetStickY), where -(-128) wraps back to -128. The PC keyboard's
		 * full down (-0x80, the Perfect Dark port's) moved the folder cursor
		 * up (rivas_10, Windows flat, 2026-11-12); a pad's stick can reach
		 * -128 through its sensitivity too.
		 */
		if (pad->stick_x < -127) pad->stick_x = -127;
		if (pad->stick_y < -127) pad->stick_y = -127;
		if (i == 0 && (pad->button != 0 || pad->stick_x != 0 || pad->stick_y != 0)) {
			/* PORT probe: proof that controller input reaches the game */
			static u64 sLastLogUs;
			u64 now = sysGetMicroseconds();
			if (now - sLastLogUs > 1000000) {
				sLastLogUs = now;
				sysLogPrintf(LOG_NOTE, "input: pad0 buttons %04x stick %d,%d", pad->button, pad->stick_x, pad->stick_y);
			}
		}
	}
}

s32 osContStartQuery(OSMesgQueue *mq)
{
	return 0;
}

void osContGetQuery(OSContStatus *status)
{
	// also always 4 status structs here
	for (s32 i = 0; i < MAXCONTROLLERS; ++i, ++status) {
		if (inputControllerConnected(i)) {
			status->errnum = 0;
			/* An N64 pad reports CONT_JOYPORT too; joyRumblePakInit tests it. */
			status->type = CONT_ABSOLUTE | CONT_JOYPORT;
			status->status = CONT_CARD_ON;
		} else {
			status->errnum = CONT_NO_RESPONSE_ERROR;
			status->type = 0;
			status->status = 0;
		}
	}
}

/* Motor */

/* The game's channel is a player: in a local split screen, the slot of the
 * device that joined as it; solo, the pad played last (input.c) */
s32 osMotorProbe(OSMesgQueue *ctrlrqueue, OSPfs* pfs, s32 channel)
{
	if (pfs && inputRumbleSupported(inputPlayerRumbleSlot(channel))) {
		pfs->queue = ctrlrqueue;
		pfs->channel = channel;
		pfs->activebank = 0xff;
		pfs->status = PFS_MOTOR_INITIALIZED;
		return 0;
	}
	return PFS_ERR_NOPACK;
}

s32 __osMotorAccess(OSPfs *pfs, s32 cmd)
{
	if (!pfs || pfs->channel < 0 || pfs->channel >= INPUT_MAX_CONTROLLERS) {
		return PFS_ERR_NOPACK;
	}

	const f32 strength = (f32)(cmd == MOTOR_START);
	inputRumble(inputPlayerRumbleSlot(pfs->channel), strength, 5.f); // hope someone turns it off in those 5 seconds

	return 0;
}

/* Eeprom */

static inline void osEepromSetPath(void)
{
	const char *extPath = sysArgGetString("--eeprom-file");
	if (extPath && extPath[0]) {
		if (extPath[0] == '$' || fsPathIsAbsolute(extPath) || fsPathIsCwdRelative(extPath)) {
			strncpy(eepromPath, extPath, FS_MAXPATH);
		} else {
			// just a filename, look for it in the save dir
			snprintf(eepromPath, FS_MAXPATH, "$S/%s", extPath);
		}
	} else if (gevrModActive()) {
		/* a mod campaign: its own file (docs/mod-system.md, Saves and records) */
		snprintf(eepromPath, FS_MAXPATH, "$S/eeprom-mod-%s.bin", gevrModActive()->m.id);
	} else if (gevrRomIsVariant()) {
		/* a hack's missions use the same save slots as GoldenEye's: its own file */
		snprintf(eepromPath, FS_MAXPATH, "$S/eeprom-%s.bin", gevrRomActiveLayout()->tag);
	} else {
		strncpy(eepromPath, EEPROM_PATH, FS_MAXPATH);
	}
}

extern void vrSettingsFlush(void);   /* port/vr/vr_settings.cpp: the save thread's files written */
extern void gevrSaveSoon(const char *path, const void *data, size_t n, void (*write)(const char *path, const void *data, size_t n));

static inline void osEeepromLoad(const char *fname)
{
	/* no save yet is a new one. A save that is there and cannot be read (another program has it
	 * open, a disk's error) is tried again, then left as it is: the game took it for damaged and
	 * wrote empty folders over it. eepromLoaded stays -1, and nothing is written until a read works
	 * (front.c reads again at the file select): two seconds the first time, a scan or a sync done */
	static s32 waited = 0;
	const s32 most = waited ? 5 : 40;
	if (eepromLoaded != 1) {
		vrSettingsFlush();
	}
	for (s32 tries = 0; eepromLoaded != 1 && tries < most; tries++) {
		waited = tries > 0 || waited;
		if (tries) {
			sysSleep(500000);   /* 50 ms */
		}
		errno = 0;
		FILE *fp = fsFileOpenRead(fname);
		if (fp) {
			/* a shorter one is a cartridge's own size (512 bytes), or cut: the game checks each folder */
			eepromLoaded = fread(eeprom, 1, EEPROM_SIZE, fp) < EEPROM_SIZE && ferror(fp) ? -1 : 1;
			fsFileFree(fp);
		} else {
			eepromLoaded = errno == ENOENT ? 1 : -1;
		}
		if (eepromLoaded != 1 || !fp) {
			sysLogPrintf(eepromLoaded == 1 ? LOG_NOTE : LOG_WARNING, "could not read EEPROM from `%s`: %s", fsFullPath(fname), strerror(errno));
		}
	}
	if (eepromLoaded != 1) {
		memset(eeprom, 0, EEPROM_SIZE);
	}
}

/*
 * Written to a new file that then replaces the old one. A save the player
 * copied onto the headset (from a PC or another app) belongs to whoever
 * copied it: the game could read it but not write it, so no mission was ever
 * recorded (report 32aa670c, "Permission denied"). The folder is the game's
 * own, so replacing the file is allowed, and a write cut short no longer
 * leaves half a save.
 */
static void osEeepromWrite(const char *path, const void *data, size_t size)
{
	char tmp[FS_MAXPATH + 8];
	FILE *fp;

	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	fp = fopen(tmp, "wb");
	if (fp) {
		s32 ok = fwrite(data, 1, size, fp) == size;
		ok = fclose(fp) == 0 && ok;
		/* rename() does not replace an existing file on Windows: every save there took the
		 * in-place path below and warned "File exists" (gevrFileReplace = MoveFileEx;
		 * port/tests/test_eeprom_save.py) */
		if (ok && gevrFileReplace(tmp, path)) {
			gevrCloudFileSaved(path);   /* iCloud on the Apple builds (port/ios/ios_icloud.mm) */
			gevrSyncFileSaved(path);    /* the cross-platform sync (port/pc/gevr_sync.cpp) */
			return;
		}
		sysLogPrintf(LOG_WARNING, "could not replace EEPROM `%s`: %s", path, strerror(errno));
		remove(tmp);
	}
	/* in place, as before: over the old bytes, which need no new room on a full drive */
	fp = fopen(path, "r+b");
	if (!fp) fp = fopen(path, "wb");
	if (fp) {
		fwrite(data, 1, size, fp);
		fclose(fp);
		gevrCloudFileSaved(path);
		gevrSyncFileSaved(path);
	} else {
		sysLogPrintf(LOG_ERROR, "could not save EEPROM to `%s`: %s", path, strerror(errno));
	}
}

/* Off the game's thread (vr_settings.cpp gevrSaveSoon): the game saves in the middle of play (an
 * objective, a mission's end), and a slow drive held its picture and sound for the new file */
static inline void osEeepromSave(const char *fname)
{
	char path[FS_MAXPATH + 1];

	strncpy(path, fsFullPath(fname), FS_MAXPATH);
	path[FS_MAXPATH] = '\0';
	gevrSaveSoon(path, eeprom, EEPROM_SIZE, osEeepromWrite);
}

s32 osEepromProbe(OSMesgQueue *mq)
{
	return EEPROM_TYPE_16K;
}

s32 osEepromLongRead(OSMesgQueue *mq, u8 address, u8 *buffer, int nbytes)
{
	if (!eepromPath[0]) {
		osEepromSetPath();
	}

	osEeepromLoad(eepromPath);

	memcpy(buffer, eeprom + address * 8, nbytes);

	return 0;
}

/* the save is there and has not been read: what the game holds is empty folders, never written */
s32 gevrEepromUnread(void)
{
	return eepromLoaded == -1;
}

s32 osEepromLongWrite(OSMesgQueue *mq, u8 address, u8 *buffer, int nbytes)
{
	if (!eepromPath[0]) {
		osEepromSetPath();
	}

	if (eepromLoaded == 0) {
		osEeepromLoad(eepromPath);
	}
	if (eepromLoaded != 1) {
		sysLogPrintf(LOG_ERROR, "EEPROM not saved: `%s` is there but could not be read", fsFullPath(eepromPath));
		return -1;
	}

	memcpy(eeprom + address * 8, buffer, nbytes);

	osEeepromSave(eepromPath);

	return 0;
}

/* Pfs */

s32 osPfsIsPlug(OSMesgQueue *queue, u8 *pattern)
{
	if (pattern) {
		*pattern = 0;
		for (s32 i = 0; i < MAXCONTROLLERS; ++i) {
			if (inputRumbleSupported(inputPlayerRumbleSlot(i))) {
				*pattern |= 1 << i;
			}
		}
	}
	return 0;
}

s32 osPfsInitPak(OSMesgQueue *queue, OSPfs *pfs, int channel)
{
	// if rumble is supported, indicate that we have a rumble pak instead
	return inputRumbleSupported(inputPlayerRumbleSlot(channel)) ? PFS_ERR_DEVICE : PFS_ERR_NOPACK;
}

s32 osPfsChecker(OSPfs *pfs)
{
	return PFS_ERR_NOPACK;
}

s32 osPfsFreeBlocks(OSPfs *pfs, s32 *remaining)
{
	return PFS_ERR_NOPACK;
}

s32 osPfsNumFiles(OSPfs *pfs, s32 *max_files, s32 *files_used)
{
	return PFS_ERR_NOPACK;
}

s32 osPfsAllocateFile(OSPfs *pfs, u16 company_code, u32 game_code, u8 *game_name, u8 *ext_name, int num_bytes, s32 *file_no)
{
	return PFS_ERR_NOPACK;
}

s32 osPfsFindFile(OSPfs *pfs, u16 company_code, u32 game_code, u8 *game_name, u8 *ext_name, s32 *file_no)
{
	return PFS_ERR_NOPACK;
}

s32 osPfsDeleteFile(OSPfs *pfs, u16 company_code, u32 game_code, u8 *game_name, u8 *ext_name)
{
	return PFS_ERR_NOPACK;
}

s32 osPfsReSizeFile(OSPfs *pfs, u16 company_code, u32 game_code, u8 *game_name, u8 *ext_name, int length)
{
	return PFS_ERR_NOPACK;
}

s32 osPfsFileState(OSPfs *pfs, s32 fileNo, OSPfsState *state)
{
	return PFS_ERR_NOPACK;
}

s32 osPfsReadWriteFile(OSPfs* pfs, s32 fileNo, u8 flag, int offset, int size, u8* data)
{
	return PFS_ERR_NOPACK;
}

/* Gbpak */

s32 osGbpakInit(OSMesgQueue *queue, OSPfs *pfs, s32 ch)
{
	return PFS_ERR_NOPACK;
}

s32 osGbpakPower(OSPfs *pfs, s32 flag)
{
	return PFS_ERR_NOPACK;
}

s32 osGbpakReadWrite(OSPfs *pfs, u16 flag, u16 addr, u8 *buf, u16 size)
{
	return PFS_ERR_NOPACK;
}

s32 osGbpakReadId(OSPfs *pfs, OSGbpakId *id, u8 *status)
{
	return PFS_ERR_NOPACK;
}

/* Misc */

void osWritebackDCacheAll(void)
{

}

void osWritebackDCache(void *a, s32 b)
{

}

void osInvalDCache(void *a, s32 b)
{

}

s32 osPiStartDma(OSIoMesg *mb, s32 priority, s32 direction, uintptr_t devAddr, void *vAddr, u32 nbytes, OSMesgQueue *mq)
{
	memcpy(vAddr, (const void *)devAddr, nbytes);
	return 0;
}

s32 osPiReadIo(u32 devaddr, u32 *data)
{
	return 0;
}

uintptr_t osVirtualToPhysical(void *addr)
{
	return (uintptr_t)addr;
}

u32 osGetMemSize(void)
{
	return osMemSize;
}

OSIntMask osGetIntMask(void)
{
	return 0;
}

OSIntMask osSetIntMask(OSIntMask mask)
{
	return 0;
}

/* libc compatibility wrappers (Apple's libc has them: macOS, iOS) */

#if !defined(PLATFORM_OSX) && !defined(__APPLE__)

void bzero(void *ptr, size_t size)
{
	memset(ptr, 0, size);
}

void bcopy(const void *src, void *dst, size_t n)
{
	memcpy(dst, src, n);
}

s32 bcmp(const void *s1, const void *s2, size_t n)
{
	return memcmp(s1, s2, n);
}

#endif

/*
 * The rest of libultra that GoldenEye's engine reaches for. These drove N64
 * hardware that has no counterpart here: the PI manager serialised cartridge
 * DMA (osPiStartDma above is a memcpy, so nothing needs serialising), EEPROM
 * held the saves (port/src/libultra.c keeps those in a file), and osSetTimer
 * paced on the VI, which OpenXR now owns.
 */

void osCreatePiManager(OSPri pri, OSMesgQueue *cmdQ, OSMesg *cmdBuf, s32 cmdMsgCnt)
{
	(void)pri; (void)cmdQ; (void)cmdBuf; (void)cmdMsgCnt;
}

s32 osPiWriteIo(u32 devAddr, u32 data)
{
	(void)devAddr; (void)data;
	return 0;
}

s32 osPfsInit(OSMesgQueue *queue, OSPfs *pfs, int channel)
{
	(void)queue; (void)pfs;
	/*
	 * joyRumblePakInit only tries osMotorInit when osPfsInit says the pak is a
	 * device that is not a controller pak - which is what a Rumble Pak is. With
	 * NOPACK here the game never enabled rumble, so firing (gunfire.c, 0.1 s)
	 * and damage never reached the Quest controllers. Report a Rumble Pak
	 * wherever the port can vibrate; GoldenEye saves to EEPROM, not a pak.
	 */
	if (inputRumbleSupported(channel)) {
		return PFS_ERR_DEVICE;
	}
	return PFS_ERR_NOPACK;
}

s32 osEepromRead(OSMesgQueue *queue, u8 address, u8 *buffer)
{
	(void)queue;
	return osEepromLongRead(queue, address, buffer, 8);
}

s32 osEepromWrite(OSMesgQueue *queue, u8 address, u8 *buffer)
{
	(void)queue;
	return osEepromLongWrite(queue, address, buffer, 8);
}

int osSetTimer(OSTimer *t, OSTime countdown, OSTime interval, OSMesgQueue *mq, OSMesg msg)
{
	/*
	 * Fires at once. The only user left is the controller start-up delay in
	 * bossInitMainthreadData, which waits on the message and has nothing to
	 * wait for here.
	 */
	(void)t; (void)countdown; (void)interval;
	if (mq) {
		osSendMesg(mq, msg, OS_MESG_NOBLOCK);
	}
	return 0;
}
