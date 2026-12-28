/*
 * Scripted input for testing the PC game without touching the desktop
 * (docs/pc-platforms.md). The headset has its control files (gevr_cheat.txt,
 * gevr_warp.txt); here a script feeds mouse moves, clicks and held keys into
 * the game's own input, and writes the window's frames to files, so a test
 * runs while someone uses the computer: the game never grabs the real mouse
 * or raises its window.
 *
 *   GoldenEyeVR.exe --boot-stage 33 --input-script test.txt [--hidden]
 *
 * --hidden: the window is never shown (flat_window.cpp), for a run beside
 * someone at the desktop; the shots still read its frame. A scripted run
 * plays its own virtual pads only (pcTestInputPadAllowed).
 *
 * One command a line, at a time in milliseconds from the first game frame:
 *
 *   30000 capture            take the mouse for looking, as a click would
 *   30500 click 120          left button held 120 ms (fires)
 *   30400 point 640 360      the launcher's pointer at that spot of its canvas,
 *                            or the in-game panel's (the pause window, the
 *                            match lobby: its canvas, 960 high, the Friends
 *                            panel's width added; flat_launcher.cpp)
 *   30400 mouse 500 250      the free mouse over the game's window, in
 *                            thousandths of its width and height (the front
 *                            end's pointer, input.c inputMenuPointer)
 *   30400 touch down 300 300 a finger on the window, in thousandths of its
 *   30500 touch move 400 300 width and height, as SDL's touch events (one
 *   30600 touch up           finger: flat_touch.cpp's controls and pointer)
 *   31000 text ABCD1234      typed into whatever text box has the focus (one word;
 *                            on Vision Pro into its keyboard window, whose field
 *                            `key Return` ends while it is up)
 *   31000 keyboard a.b:27007 the rest of the line as a keyboard window's whole text
 *                            (input.c inputTextReplace, as Vision Pro's window and
 *                            the web page's field hand it to the game's own box)
 *   30500 rclick 400         right button held 400 ms (aims)
 *   30500 wheel -2           the mouse wheel turned two notches down (up positive),
 *                            as SDL's wheel event (the menus' lists scroll by it)
 *   31000 move 15 0 40       15, 0 counts a frame for 40 frames
 *   32000 key Up 1200        hold a key (an SDL scancode name, spaces written
 *                            as '_': Left_Ctrl) 1200 ms; its press is an event too
 *   33000 shot dam_turned    the window to shots/dam_turned.bmp
 *   33000 burst dam 48       the next 48 frames shown, every refresh (game
 *                            frames and the frames between them), kept in
 *                            memory and then written to shots/dam_000.bmp...
 *                            with shots/dam.txt (time, kind, alpha a frame;
 *                            docs/high-refresh.md, tools/gevr_interp_capture.py)
 *   34000 pad a 200          a virtual gamepad's button (SDL's names: a, b,
 *                            x, y, start, leftshoulder, dpup...) for 200 ms
 *   34000 pad2 a 200         pad2 to pad4 (axis2 to axis4): a second to fourth
 *                            virtual gamepad, for a local split screen
 *   34000 axis leftx 0.8 900 a virtual gamepad's axis (leftx, lefty, rightx,
 *                            righty, lefttrigger, righttrigger), -1..1 with
 *                            y down positive as SDL has it, for 900 ms
 *   34000 padtap a          a button pressed and let go again between two of the game's polls, as
 *                            SDL sees a tap that falls inside a stutter; lefttrigger and
 *                            righttrigger too (padtap2 to padtap4: the other gamepads)
 *   36000 unplug 2           virtual gamepad 2 unplugged (SDL's detach: input.c sees
 *                            it removed); its next pad2/axis2 line plugs it in again,
 *                            a new device as a real pad's reconnect is (#393)
 *   40000 quit
 *   40000 crash              a deliberate access violation (the crash report test)
 *   40000 restart            the restart to the title (gevrRestartToTitle), once:
 *                            it leaves restart.done in the folder, and the new
 *                            run, playing the same script, skips it then
 *   35000 pick C:/x/y z.zip  the answer of the next file picker (pc_launcher.cpp
 *                            pcOpenPicker), the rest of the line; "pick -" is
 *                            Cancel. A scripted run never opens the Open dialog:
 *                            with no pick waiting, a picker is cancelled.
 *                            "pick !" opens the real one, outside Windows (the
 *                            Apple TV's upload dialog, port/tvos/tvos_upload.mm).
 *   21000 wait online: folder open
 *                            the script's clock stops here until the game logs a
 *                            line with the rest of this line in it (sysLogPrintf or
 *                            vr_log, counted from the script's start: the second
 *                            wait on a text takes its second line), and the
 *                            commands after it keep their spacing from it. A test
 *                            waits for the game, not for time: a busy computer's
 *                            menus come up late. 90 s at most, then it goes on
 *                            ("input script: wait ... timed out") and the waits
 *                            after it no longer wait: the game is not where the
 *                            script thinks (a restarted copy plays its script
 *                            again from the start, from wherever it is).
 *   15000 packready          the clock stops, as at a wait, until the texture pack
 *                            has every picture drawn in place: none decoding or
 *                            queued for upload (gfx_pc.cpp gevrTexpackBusy). Uploads
 *                            are paced, and a busy computer's frames come far apart:
 *                            a shot of pack art waits for it. At once with no pack.
 *   15000 stall 400          the game stands still for 400 ms once it has this
 *                            frame's input, as on a computer whose drive or
 *                            processor stops it (test_script_player.py)
 *
 * The clock is the wall clock but for the time the game stands still: a frame
 * counts for 250 ms at most (the game's own clock leaves a stop out as well,
 * gevr_engine_shim.c nextRetraceUs). With it all counted, a 5 s stop had the next
 * commands run one a frame: a press, a move and an A meant to be half a second
 * apart (2026-12-27). A busy computer's frames come far apart all the same, so
 * the player keeps a script's order and its presses whole (tiHold): commands
 * due at different times never run in one frame, a press (a key, the mouse's
 * button, a pad's button or axis) is down until the game has shown a frame with
 * it (it may poll its input twice between two), the next press of the same key
 * or button waits until it has shown one without it, a shot waits for
 * the one before it to be written, and quit (restart, crash) for the shots.
 *
 * '#' starts a comment. gevr_script.txt adds lines to a running script
 * (tiLiveProbe), their times counted from when it is read.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include <PR/ultratypes.h>

#include "gevr_control.h"
#include "system.h"
#ifdef GEVR_VISIONOS
extern void vosKeyboardTestType(const char *utf8);   /* port/visionos/VosApp.swift */
extern s32 inputKeyboardShown(void);                 /* input.h */
#endif
extern void inputTextReplace(const char *utf8, s32 submit);   /* input.h */

/*
 * "windowdump <name>": a hack campaign's window (its data segment and
 * Expansion Pak pieces, gevr_romcampaign.c) to shots/<name>.bin, and the
 * ranges its level scripts wrote (gevr_footsteps.c) to shots/<name>.ranges,
 * to compare with an emulator's RDRAM at the same moment (tools/emu).
 */
extern unsigned int gevrRomWindowLength(void);
extern unsigned char *gevrRomWindowBytes(unsigned int vram, unsigned int need);
extern int gevrFootstepsTouchedWrites(unsigned int *start, unsigned int *len, int cap);

static void windowDump(const char *name)
{
	static unsigned int start[2048], len[2048];
	const unsigned int base = 0x80020d90u, n = gevrRomWindowLength();
	const unsigned char *w = n ? gevrRomWindowBytes(base, n) : NULL;
	char path[96];
	FILE *f;
	int count, i;

	if (!w) {
		sysLogPrintf(LOG_WARNING, "input script: windowdump: no hack campaign is bound");
		return;
	}
	snprintf(path, sizeof(path), "shots/%s.bin", name);
	f = fopen(path, "wb");
	if (f) {
		fwrite(w, 1, n, f);
		fclose(f);
	}
	count = gevrFootstepsTouchedWrites(start, len, 2048);
	snprintf(path, sizeof(path), "shots/%s.ranges", name);
	f = fopen(path, "w");
	if (f) {
		fprintf(f, "base %08X len %08X\n", base, n);
		for (i = 0; i < count; i++) {
			fprintf(f, "%08X %u\n", start[i], len[i]);
		}
		fclose(f);
	}
	sysLogPrintf(LOG_NOTE, "input script: window dump %s: %u bytes, %d written ranges", name, n, count);
}

#define TI_MAX 512
#define TI_FRAME_MS 250   /* the most a frame adds to the script's clock */

#ifdef GEVR_FLAT
extern int g_gevrFlatPresentRedraw;   /* gfx_pc.cpp: the frame being shown is drawn between two of the game's */
#else
#define g_gevrFlatPresentRedraw 0
#endif
extern int gevrTexpackBusy(void);   /* gfx_pc.cpp: a picture drawn still shows the game's own ("packready") */

enum { TI_CAPTURE, TI_RELEASE, TI_CLICK, TI_RCLICK, TI_MOVE, TI_KEY, TI_SHOT, TI_QUIT, TI_PAD, TI_AXIS, TI_POINT, TI_TEXT, TI_CRASH, TI_PICK, TI_MOUSE, TI_WINDOWDUMP, TI_RESTART, TI_UNPLUG, TI_BURST, TI_WHOLE, TI_WHEEL, TI_WAIT, TI_TOUCH, TI_PACKREADY, TI_STALL, TI_PADTAP };

struct ticmd {
	u32 at;
	s32 kind;
	s32 a, b, c;            /* click: ms; move: dx, dy, frames; key: scancode, ms; pad: button, ms; axis: axis, ms;
	                         * padtap: button, or 100 + axis */
	f32 value;              /* axis */
	s32 pad;                /* pad, axis: which virtual gamepad, 0-3 */
	char name[48];          /* shot */
};

static struct ticmd s_cmds[TI_MAX];
static s32 s_count;
static s32 s_next;
static s32 s_active = -1;   /* -1: not read yet */
static u64 s_start;          /* SDL_GetTicks64 at the first frame, and later by each stop since */
static s32 s_started;
struct tipress {
	u32 until;              /* pressed until then (SDL ms from s_start); 0: never yet */
	u32 shown;              /* s_shown as it last went down or up */
	s32 down;               /* as the last poll gave it to the game */
};
static u32 s_shown;            /* the game's frames shown so far: each asks for its shot (pcTestInputTakeShot) */
static struct tipress s_left, s_right;
static s32 s_moveDx, s_moveDy, s_moveFrames;
static struct tipress s_key[SDL_NUM_SCANCODES];
static u32 s_stall;                          /* the game stands still so long after this frame's input (ms) */
static u32 s_ownPresses;                     /* key and click commands run (pcTestInputOwnPresses) */
static char s_shotPending[48];
static char s_burstPending[48];
static s32 s_burstCount;
static s32 s_burstBusy;        /* a burst taken and not yet written (pcTestInputBurstDone) */
static u32 s_heldSince;        /* when the command at s_next first had to wait (tiHold), +1; 0: none */
/* "wait" texts: the lines seen with each since the script was read, and its waits so far */
#define TI_MAXWAITS 32
static struct {
	char text[96];
	SDL_atomic_t seen;
	s32 waits;
} s_waitText[TI_MAXWAITS];
static SDL_atomic_t s_waitTexts;
#define TI_WAIT_MS 90000   /* several copies drawn by a busy CPU: 30 s fell short of an intro's last shot */
static s32 s_waitsOff;         /* a wait timed out: the script is off its path, the rest don't wait */
static s32 s_pointX = -1, s_pointY = -1;   /* the launcher's scripted pointer, canvas units */
static s32 s_mouseX = -1, s_mouseY = -1;   /* the game's scripted mouse, thousandths of the window */
static s32 s_fingerDown;                   /* the script's finger is on the window (touch down .. up) */
#define TI_PADS 4
static s32 s_wantPads;                   /* the virtual gamepads the script drives, a bit each */
static SDL_Joystick *s_pad[TI_PADS];
static struct tipress s_padButton[TI_PADS][SDL_CONTROLLER_BUTTON_MAX];
static struct tipress s_axis[TI_PADS][SDL_CONTROLLER_AXIS_MAX];
static f32 s_axisValue[TI_PADS][SDL_CONTROLLER_AXIS_MAX];
static s32 s_padTap[TI_PADS];            /* a tap for this frame: padtap's button or axis, +1 */

/* "pad", "pad2".."pad4" (and "axis"...): the virtual gamepad a command names, or -1 */
static s32 tiPadWord(const char *word, const char *stem)
{
	const size_t n = strlen(stem);
	if (strncmp(word, stem, n) != 0) return -1;
	if (!word[n]) return 0;
	if (word[n] >= '2' && word[n] <= '0' + TI_PADS && !word[n + 1]) return word[n] - '1';
	return -1;
}
#define TI_MAXPICKS 8
static char s_picks[TI_MAXPICKS][400];   /* pick commands' paths */
static s32 s_pickCount;
static char s_pickPending[400];
static s32 s_pickWaiting;
#define TI_MAXWHOLE 8
static char s_whole[TI_MAXWHOLE][256];   /* keyboard commands' texts */
static s32 s_wholeCount;

/*
 * Script lines from f, each at base + its time, into the commands still to
 * run, in time order: the script, or gevr_script.txt's lines (tiLiveProbe).
 */
static void tiReadLines(FILE *f, u32 base)
{
	char line[512];

	while (fgets(line, sizeof(line), f) && s_count < TI_MAX) {
		struct ticmd *c = &s_cmds[s_count];
		char word[32] = "", arg[48] = "", extra[32] = "";
		char *hash = strchr(line, '#');
		u32 at;
		s32 n;

		if (hash) *hash = '\0';
		memset(c, 0, sizeof(*c));
		n = sscanf(line, "%u %31s %47s %31s %d", &at, word, arg, extra, &c->c);
		c->b = atoi(extra);
		if (n < 2) continue;
		c->at = base + at;
		if (!strcmp(word, "capture")) c->kind = TI_CAPTURE;
		else if (!strcmp(word, "release")) c->kind = TI_RELEASE;
		else if (!strcmp(word, "click")) { c->kind = TI_CLICK; c->a = n >= 3 ? atoi(arg) : 100; }
		else if (!strcmp(word, "rclick")) { c->kind = TI_RCLICK; c->a = n >= 3 ? atoi(arg) : 100; }
		else if (!strcmp(word, "wheel")) { c->kind = TI_WHEEL; c->a = n >= 3 ? atoi(arg) : -1; }
		else if (!strcmp(word, "move")) { c->kind = TI_MOVE; c->a = atoi(arg); if (n < 5) c->c = 1; }
		else if (!strcmp(word, "key")) {
			c->kind = TI_KEY;
			c->a = SDL_GetScancodeFromName(arg);
			if (c->a == SDL_SCANCODE_UNKNOWN) {
				/* SDL's names with a space ("Left Ctrl") are written Left_Ctrl */
				char spaced[48];
				snprintf(spaced, sizeof(spaced), "%s", arg);
				for (char *u = spaced; *u; u++) if (*u == '_') *u = ' ';
				c->a = SDL_GetScancodeFromName(spaced);
			}
			if (c->a == SDL_SCANCODE_UNKNOWN) {
				sysLogPrintf(LOG_ERROR, "input script: no key called %s", arg);
				continue;
			}
		}
		else if (!strcmp(word, "shot")) { c->kind = TI_SHOT; snprintf(c->name, sizeof(c->name), "%s", n >= 3 ? arg : "shot"); }
		else if (!strcmp(word, "burst")) { c->kind = TI_BURST; snprintf(c->name, sizeof(c->name), "%s", n >= 3 ? arg : "burst"); if (c->b <= 0) c->b = 48; }
		else if (!strcmp(word, "quit")) c->kind = TI_QUIT;
		else if (!strcmp(word, "windowdump")) { c->kind = TI_WINDOWDUMP; snprintf(c->name, sizeof(c->name), "%s", n >= 3 ? arg : "window"); }
		else if (!strcmp(word, "crash")) c->kind = TI_CRASH;
		else if (!strcmp(word, "restart")) c->kind = TI_RESTART;
		else if (!strcmp(word, "unplug")) {
			c->kind = TI_UNPLUG;
			c->pad = atoi(arg) - 1;
			if (c->pad < 0 || c->pad >= TI_PADS) {
				sysLogPrintf(LOG_ERROR, "input script: unplug needs a pad 1 to %d", TI_PADS);
				continue;
			}
		}
		else if (!strcmp(word, "text")) { c->kind = TI_TEXT; snprintf(c->name, sizeof(c->name), "%s", arg); }
		else if (!strcmp(word, "pick")) {
			/* the rest of the line, spaces and all */
			char *rest = strstr(line, "pick") + 4;
			size_t len;
			while (*rest == ' ' || *rest == '\t') rest++;
			len = strlen(rest);
			while (len > 0 && (rest[len - 1] == '\n' || rest[len - 1] == '\r' || rest[len - 1] == ' ')) rest[--len] = '\0';
			if (s_pickCount >= TI_MAXPICKS || len == 0 || len >= sizeof(s_picks[0])) {
				sysLogPrintf(LOG_ERROR, "input script: pick needs a path (at most %d picks)", TI_MAXPICKS);
				continue;
			}
			c->kind = TI_PICK;
			c->a = s_pickCount;
			memcpy(s_picks[s_pickCount++], rest, len + 1);
		}
		else if (!strcmp(word, "keyboard")) {
			/* the rest of the line, as pick's */
			char *rest = strstr(line, "keyboard") + 8;
			size_t len;
			while (*rest == ' ' || *rest == '\t') rest++;
			len = strlen(rest);
			while (len > 0 && (rest[len - 1] == '\n' || rest[len - 1] == '\r' || rest[len - 1] == ' ')) rest[--len] = '\0';
			if (s_wholeCount >= TI_MAXWHOLE || len >= sizeof(s_whole[0])) {
				sysLogPrintf(LOG_ERROR, "input script: keyboard takes at most %d texts of %d", TI_MAXWHOLE, (s32)sizeof(s_whole[0]) - 1);
				continue;
			}
			c->kind = TI_WHOLE;
			c->a = s_wholeCount;
			memcpy(s_whole[s_wholeCount++], rest, len + 1);
		}
		else if (!strcmp(word, "wait")) {
			/* the rest of the line, as pick's: the text a log line must have */
			char *rest = strstr(line, "wait") + 4;
			const s32 texts = SDL_AtomicGet(&s_waitTexts);
			size_t len;
			s32 i;
			while (*rest == ' ' || *rest == '\t') rest++;
			len = strlen(rest);
			while (len > 0 && (rest[len - 1] == '\n' || rest[len - 1] == '\r' || rest[len - 1] == ' ')) rest[--len] = '\0';
			if (len == 0 || len >= sizeof(s_waitText[0].text)) {
				sysLogPrintf(LOG_ERROR, "input script: a wait needs a text of at most %d characters",
						(s32)sizeof(s_waitText[0].text) - 1);
				continue;
			}
			for (i = 0; i < texts && strcmp(s_waitText[i].text, rest) != 0; i++) { }
			if (i == texts) {
				if (texts >= TI_MAXWAITS) {
					sysLogPrintf(LOG_ERROR, "input script: at most %d texts to wait for", TI_MAXWAITS);
					continue;
				}
				memcpy(s_waitText[i].text, rest, len + 1);
				SDL_AtomicSet(&s_waitText[i].seen, 0);
				SDL_AtomicSet(&s_waitTexts, texts + 1);   /* after the text: pcTestInputLogLine may be reading */
			}
			c->kind = TI_WAIT;
			c->a = i;
			c->b = ++s_waitText[i].waits;   /* the k-th wait on it takes its k-th line */
		}
		else if (!strcmp(word, "packready")) { c->kind = TI_PACKREADY; }
		else if (!strcmp(word, "stall")) { c->kind = TI_STALL; c->a = n >= 3 ? atoi(arg) : 400; }
		else if (!strcmp(word, "point")) { c->kind = TI_POINT; c->a = atoi(arg); c->b = atoi(extra); }
		else if (!strcmp(word, "mouse")) { c->kind = TI_MOUSE; c->a = atoi(arg); c->b = atoi(extra); }
		else if (!strcmp(word, "touch")) {
			/* a: 0 down, 1 move, 2 up; b, c: where, thousandths of the window */
			c->kind = TI_TOUCH;
			c->a = !strcmp(arg, "down") ? 0 : !strcmp(arg, "move") ? 1 : !strcmp(arg, "up") ? 2 : -1;
			if (c->a < 0 || (c->a < 2 && n < 5)) {
				sysLogPrintf(LOG_ERROR, "input script: touch needs down X Y, move X Y or up");
				continue;
			}
		}
		else if (tiPadWord(word, "pad") >= 0) {
			c->kind = TI_PAD;
			c->pad = tiPadWord(word, "pad");
			c->a = SDL_GameControllerGetButtonFromString(arg);
			c->b = n >= 4 ? atoi(extra) : 100;
			if (c->a == SDL_CONTROLLER_BUTTON_INVALID) {
				sysLogPrintf(LOG_ERROR, "input script: no pad button called %s", arg);
				continue;
			}
			s_wantPads |= 1 << c->pad;
		}
		else if (tiPadWord(word, "padtap") >= 0) {
			const SDL_GameControllerAxis axis = SDL_GameControllerGetAxisFromString(arg);
			c->kind = TI_PADTAP;
			c->pad = tiPadWord(word, "padtap");
			c->a = axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT || axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT
					? 100 + axis : (s32)SDL_GameControllerGetButtonFromString(arg);
			if (c->a == SDL_CONTROLLER_BUTTON_INVALID) {
				sysLogPrintf(LOG_ERROR, "input script: no pad button or trigger called %s", arg);
				continue;
			}
			s_wantPads |= 1 << c->pad;
		}
		else if (tiPadWord(word, "axis") >= 0) {
			c->kind = TI_AXIS;
			c->pad = tiPadWord(word, "axis");
			c->a = SDL_GameControllerGetAxisFromString(arg);
			c->value = (f32)atof(extra);
			if (c->a == SDL_CONTROLLER_AXIS_INVALID || n < 5) {
				sysLogPrintf(LOG_ERROR, "input script: axis needs a name, a value and ms (%s)", arg);
				continue;
			}
			c->b = c->c;
			s_wantPads |= 1 << c->pad;
		}
		else {
			sysLogPrintf(LOG_ERROR, "input script: unknown command %s", word);
			continue;
		}
		/* after any still to run that is due no later */
		for (s32 i = s_count++; i > s_next && s_cmds[i - 1].at > s_cmds[i].at; i--) {
			const struct ticmd t = s_cmds[i];
			s_cmds[i] = s_cmds[i - 1];
			s_cmds[i - 1] = t;
		}
	}
}

static void tiLoad(void)
{
	const char *path = sysArgGetString("--input-script");
	FILE *f;

	s_active = 0;
	if (!path || !*path) {
		return;
	}
	f = fopen(path, "r");
	if (!f) {
		sysLogPrintf(LOG_ERROR, "input script: can't open %s", path);
		return;
	}
	tiReadLines(f, 0);
	fclose(f);
	s_active = 1;
	sysLogPrintf(LOG_NOTE, "input script: %d commands from %s", s_count, path);
}

/*
 * gevr_script.txt in the game's folder, as gevr_cheat.txt: script lines whose
 * times count from now, added to the running script (one is needed), for a
 * test that answers what the game logs (tools/gevr_coop_playtest.py). Read
 * a few times a second, then deleted.
 */
static void tiLiveProbe(u32 now)
{
	static u32 tick;
	const char *path = "gevr_script.txt";
	const s32 before = s_count;
	FILE *f;

	if ((++tick % 15) != 0 || (f = gevrControlOpen(path, "r")) == NULL) return;
	tiReadLines(f, now);
	fclose(f);
	remove(path);
	sysLogPrintf(LOG_NOTE, "input script: %d commands from %s at %u ms", s_count - before, path, now);
}

/* A script is running: the game must not grab the real mouse or the focus. */
s32 pcTestInputActive(void)
{
	if (s_active < 0) tiLoad();
	return s_active;
}

/*
 * Whether the game may take SDL's device jidx as a pad. A scripted run plays
 * its own virtual pads only: it turns on SDL's background pad input for them
 * (the window never has the focus), and a real pad on the desk is someone's
 * in another window (owner, 2026-11-25: "goldeneye shouldn't take input when
 * not in focus"). Off a script, every pad.
 */
s32 pcTestInputPadAllowed(s32 jidx)
{
	return !pcTestInputActive() || SDL_JoystickIsVirtual(jidx);
}

/*
 * The script's pad as it is held now: buttons a bit each (SDL's numbers),
 * axes -1..1 as SDL has them. Vision Pro's runtime plays it as its pad
 * (port/visionos/vos_input.mm): SDL has no virtual pads there.
 */
s32 pcTestInputPadState(s32 pad, u32 *buttons, f32 *axes)
{
	u32 now;

	if (!pcTestInputActive() || !s_started || pad < 0 || pad >= TI_PADS) return 0;
	now = (u32)(SDL_GetTicks64() - s_start);
	*buttons = 0;
	for (s32 i = 0; i < SDL_CONTROLLER_BUTTON_MAX; i++) {
		if (now < s_padButton[pad][i].until) *buttons |= 1u << i;
	}
	for (s32 i = 0; i < SDL_CONTROLLER_AXIS_MAX; i++) {
		axes[i] = now < s_axis[pad][i].until ? s_axisValue[pad][i] : 0.0f;
	}
	return 1;
}

/*
 * A line the game logged (system.c sysLogPrintf, vr_log.c vr_log): counted for
 * each "wait" text it has. Any thread may log. The player's own lines are not
 * the game's ("input script: ...").
 */
void pcTestInputLogLine(const char *line)
{
	const s32 texts = s_active > 0 && line && strncmp(line, "input script:", 13) != 0 ? SDL_AtomicGet(&s_waitTexts) : 0;

	for (s32 i = 0; i < texts; i++) {
		if (strstr(line, s_waitText[i].text)) SDL_AtomicAdd(&s_waitText[i].seen, 1);
	}
}

/* flat_render.cpp: the burst taken (pcTestInputTakeBurst) is written, or given up */
void pcTestInputBurstDone(void)
{
	s_burstBusy = 0;
}

/* No frame has been shown since the press last went down or up. A second at most: where nothing
 * asks for shots (Vision Pro), or while a level loads, it goes by the clock. */
static s32 tiUnshown(const struct tipress *p, u32 now)
{
	return s_shown != 0 && p->until != 0 && p->shown == s_shown && now - p->until < 1000;
}

static void tiPress(struct tipress *p, s32 ms, u32 now)
{
	p->until = now + (u32)(ms > 0 ? ms : 0);
	p->shown = s_shown;
}

/* This poll's state of a press, for the game. */
static s32 tiPoll(struct tipress *p, u32 now)
{
	const s32 down = now < p->until || ((p->down || now == p->until) && tiUnshown(p, now));

	if (p->down && !down) p->shown = s_shown;
	p->down = down;
	return down;
}

/* Pressed again now, it would be one press with the last: that one still down though its time is up, or
 * its release not yet in a frame shown. */
static s32 tiPressRunsOn(const struct tipress *p, u32 now)
{
	return now >= p->until && (p->down || tiUnshown(p, now));
}

/*
 * Whether the command due next must wait for a later frame: the script's
 * order and presses kept whole on a busy computer, where frames come far
 * apart (the header). first is the time of the first command this frame
 * ran, or -1. A wait's shift moves the commands after it.
 */
static s32 tiHold(const struct ticmd *c, s64 first, u32 now)
{
	const u32 waited = s_heldSince ? now - (s_heldSince - 1) : 0;
	const s32 capturing = s_shotPending[0] || s_burstPending[0] || s_burstBusy;

	/* one script time a frame: a slow frame doesn't run commands meant to be apart together */
	if (first >= 0 && (s64)c->at != first) return 1;
	switch (c->kind) {
	case TI_PAD:
		return tiPressRunsOn(&s_padButton[c->pad][c->a], now);
	case TI_KEY:
		return c->a > 0 && c->a < SDL_NUM_SCANCODES && tiPressRunsOn(&s_key[c->a], now);
	case TI_CLICK:
		return tiPressRunsOn(&s_left, now);
	case TI_RCLICK:
		return tiPressRunsOn(&s_right, now);
	case TI_SHOT:
	case TI_BURST:
		/* the shot before it written first (one is kept at a time) */
		return capturing && waited < 5000;
	case TI_QUIT:
	case TI_RESTART:
	case TI_CRASH:
		/* the shots asked for are written first: a frame shows (and writes) them */
		if (capturing && waited < 10000) return 1;
		if (capturing) sysLogPrintf(LOG_WARNING, "input script: %u ms: no frame wrote the shot in %u ms", now, waited);
		return 0;
	case TI_WAIT: {
		const s32 seen = SDL_AtomicGet(&s_waitText[c->a].seen);
		u32 late;
		if (seen < c->b && !s_waitsOff && waited < TI_WAIT_MS) return 1;
		/* the logs name a wait by its text's number (its order of first use in the script), never
		 * the text: a test counting the game's lines would count these too */
		if (seen < c->b && !s_waitsOff) {
			sysLogPrintf(LOG_WARNING, "input script: %u ms: wait for text %d's line %d timed out after %u ms (%d seen); "
					"the waits after it don't wait", now, c->a + 1, c->b, waited, seen);
			s_waitsOff = 1;
		}
		/* the clock went on while it waited: the commands after it keep their spacing from now */
		late = now > c->at ? now - c->at : 0;
		for (s32 i = s_next; i < s_count; i++) s_cmds[i].at += late;
		sysLogPrintf(LOG_NOTE, "input script: %u ms: waited %u ms for text %d's line %d", now, late, c->a + 1, c->b);
		return 0;
	}
	case TI_PACKREADY: {
		const s32 busy = gevrTexpackBusy();
		u32 late;
		if (busy && !s_waitsOff && waited < TI_WAIT_MS) return 1;
		if (busy && !s_waitsOff) {
			sysLogPrintf(LOG_WARNING, "input script: %u ms: packready timed out after %u ms; "
					"the waits after it don't wait", now, waited);
			s_waitsOff = 1;
		}
		late = now > c->at ? now - c->at : 0;
		for (s32 i = s_next; i < s_count; i++) s_cmds[i].at += late;
		/* held: how long the pack kept it (0: ready the first frame it was due); waited: the shift */
		sysLogPrintf(LOG_NOTE, "input script: %u ms: waited %u ms for the texture pack's pictures (held %u ms)",
				now, late, waited);
		return 0;
	}
	}
	return 0;
}

/*
 * Once a frame from inputUpdate: this frame's scripted mouse motion and
 * buttons replace the real ones. *lock is set to 1 or 0 when the script
 * captures or releases the mouse, and left alone otherwise.
 */
void pcTestInputFrame(s32 *mdx, s32 *mdy, u32 *buttons, s32 *lock)
{
	static u64 last;
	const u64 ticks = SDL_GetTicks64();
	u32 now, stood = 0;

	if (!pcTestInputActive()) return;
	if (!s_started) {
		s_started = 1;
		s_start = last = ticks;
	}
	if (ticks - last > TI_FRAME_MS) stood = (u32)(ticks - last) - TI_FRAME_MS;
	s_start += stood;
	last = ticks;
	now = (u32)(ticks - s_start);
	if (stood >= 1000) sysLogPrintf(LOG_NOTE, "input script: %u ms: the game stood still, %u ms left out", now, stood);
	tiLiveProbe(now);

	for (s64 first = -1; s_next < s_count && s_cmds[s_next].at <= now; ) {
		const struct ticmd *c = &s_cmds[s_next];
		if (tiHold(c, first, now)) {
			/* timed from the first frame it had to wait in, not from each new frame's check */
			if (!s_heldSince && (first < 0 || (s64)c->at == first)) s_heldSince = now + 1;
			break;
		}
		s_heldSince = 0;
		s_next++;
		if (first < 0) first = c->at;
		switch (c->kind) {
		case TI_CAPTURE: *lock = 1; break;
		case TI_RELEASE: *lock = 0; break;
		case TI_CLICK: tiPress(&s_left, c->a, now); s_ownPresses++; break;
		case TI_RCLICK: tiPress(&s_right, c->a, now); break;
		case TI_WHEEL: {
			/* as a mouse sends it: input.c's event loop reads the notches */
			SDL_Event e;
			memset(&e, 0, sizeof(e));
			e.type = SDL_MOUSEWHEEL;
			e.wheel.y = c->a;
			e.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
			SDL_PushEvent(&e);
			break;
		}
		case TI_MOVE: s_moveDx = c->a; s_moveDy = c->b; s_moveFrames = c->c; break;
		case TI_KEY:
#ifdef GEVR_VISIONOS
			/* Vision Pro's keyboard is its window (input.c inputKeyboardShow): Return
			 * there while it is up, a menu's otherwise */
			if (c->a == SDL_SCANCODE_RETURN && inputKeyboardShown()) { vosKeyboardTestType("\n"); break; }
#endif
			if (c->a > 0 && c->a < SDL_NUM_SCANCODES) {
				SDL_Event e;
				tiPress(&s_key[c->a], c->b > 0 ? c->b : 100, now);
				/* and the press as an event, as a keyboard sends it: a text box's Return
				 * and Backspace (input.c inputTextHandler) read the press, not the key held */
				memset(&e, 0, sizeof(e));
				e.type = SDL_KEYDOWN;
				e.key.state = SDL_PRESSED;
				e.key.keysym.scancode = (SDL_Scancode)c->a;
				e.key.keysym.sym = SDL_GetKeyFromScancode((SDL_Scancode)c->a);
				SDL_PushEvent(&e);
			}
			s_ownPresses++;
			break;
		case TI_SHOT: memcpy(s_shotPending, c->name, sizeof(s_shotPending)); break;
		case TI_BURST: memcpy(s_burstPending, c->name, sizeof(s_burstPending)); s_burstCount = c->b; break;
		case TI_WINDOWDUMP: windowDump(c->name); break;
		case TI_WAIT: break;   /* tiHold waited for its line */
		case TI_PACKREADY: break;   /* tiHold waited for the pack */
		case TI_STALL: s_stall = c->a > 0 ? (u32)c->a : 0; break;
		case TI_PAD: tiPress(&s_padButton[c->pad][c->a], c->b, now); break;
		case TI_PADTAP: s_padTap[c->pad] = c->a + 1; break;
		case TI_POINT: s_pointX = c->a; s_pointY = c->b; break;
		case TI_MOUSE: s_mouseX = c->a; s_mouseY = c->b; break;
		case TI_TOUCH: {
			/* as a touch screen sends it: the window's drain hands it to flat_touch.cpp,
			 * input.c's event watch sees it */
			static f32 fx = 0.5f, fy = 0.5f;
			SDL_Event e;
			memset(&e, 0, sizeof(e));
			e.type = c->a == 0 ? SDL_FINGERDOWN : c->a == 1 ? SDL_FINGERMOTION : SDL_FINGERUP;
			e.tfinger.timestamp = SDL_GetTicks();
			e.tfinger.touchId = 1;
			e.tfinger.fingerId = 1;
			if (c->a < 2) {
				const f32 x = (f32)c->b / 1000.0f, y = (f32)c->c / 1000.0f;
				e.tfinger.dx = c->a == 1 ? x - fx : 0.0f;
				e.tfinger.dy = c->a == 1 ? y - fy : 0.0f;
				fx = x;
				fy = y;
			}
			e.tfinger.x = fx;
			e.tfinger.y = fy;
			e.tfinger.pressure = c->a == 2 ? 0.0f : 1.0f;
			s_fingerDown = c->a != 2;
			SDL_PushEvent(&e);
			break;
		}
		case TI_PICK: memcpy(s_pickPending, s_picks[c->a], sizeof(s_pickPending)); s_pickWaiting = 1; break;
		case TI_TEXT: {
			/* as a keyboard types it: SDL's text event (the launcher's keyboardWatch reads it) */
			SDL_Event e;
#ifdef GEVR_VISIONOS
			vosKeyboardTestType(c->name);   /* into the keyboard window's field */
			break;
#endif
			memset(&e, 0, sizeof(e));
			e.type = SDL_TEXTINPUT;
			snprintf(e.text.text, sizeof(e.text.text), "%s", c->name);
			SDL_PushEvent(&e);
			break;
		}
		case TI_WHOLE:
#ifdef GEVR_VISIONOS
			vosKeyboardTestType(s_whole[c->a]);   /* the window's field sends its whole text */
#else
			inputTextReplace(s_whole[c->a], 0);
#endif
			break;
		case TI_AXIS: tiPress(&s_axis[c->pad][c->a], c->b, now); s_axisValue[c->pad][c->a] = c->value; break;
		case TI_UNPLUG: {
			SDL_Joystick *js = s_pad[c->pad];
			s_wantPads &= ~(1 << c->pad);
			if (js) {
				const SDL_JoystickID id = SDL_JoystickInstanceID(js);
				SDL_JoystickClose(js);
				s_pad[c->pad] = NULL;
				for (s32 i = 0; i < SDL_NumJoysticks(); i++) {
					if (SDL_JoystickGetDeviceInstanceID(i) == id) {
						SDL_JoystickDetachVirtual(i);
						break;
					}
				}
				memset(s_padButton[c->pad], 0, sizeof(s_padButton[c->pad]));
				memset(s_axis[c->pad], 0, sizeof(s_axis[c->pad]));
			}
			sysLogPrintf(LOG_NOTE, "input script: virtual gamepad %d unplugged", c->pad + 1);
			break;
		}
		case TI_QUIT:
			sysLogPrintf(LOG_NOTE, "input script: quit");
			exit(0);
		case TI_CRASH:
			sysLogPrintf(LOG_NOTE, "input script: crash");
			*(volatile int *)(uintptr_t)8 = 1;
			break;
		case TI_RESTART: {
			FILE *done = fopen("restart.done", "rb");
			if (done) {
				fclose(done);
				sysLogPrintf(LOG_NOTE, "input script: restart already done");
				break;
			}
			if ((done = fopen("restart.done", "wb")) != NULL) fclose(done);
			sysLogPrintf(LOG_NOTE, "input script: restart");
			extern void gevrRestartToTitle(void);   /* port/vr/vr_menus.cpp */
			gevrRestartToTitle();
			break;
		}
		}
		sysLogPrintf(LOG_NOTE, "input script: %u ms: command %d", now, c->kind);
	}

	for (s32 k = 0; k < TI_PADS; k++) {
#ifdef GEVR_VISIONOS
		break;   /* no SDL virtual pads: the runtime reads the script's (pcTestInputPadState) */
#endif
		if ((s_wantPads & (1 << k)) && !s_pad[k]) {
			/* SDL's virtual game controller, attached once the game has its
			 * controller subsystem: input.c sees it as a pad plugged in, the
			 * script's first ahead of its second (a split screen's players) */
			if (k > 0 && !s_pad[k - 1] && (s_wantPads & (1 << (k - 1)))) break;
			const s32 dev = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,
					SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0);
			s_pad[k] = dev >= 0 ? SDL_JoystickOpen(dev) : NULL;
			sysLogPrintf(s_pad[k] ? LOG_NOTE : LOG_ERROR, "input script: virtual gamepad %d %s (device %d, a game controller: %d, %s)",
					k + 1, s_pad[k] ? "attached" : SDL_GetError(), dev, dev >= 0 ? SDL_IsGameController(dev) : 0,
					dev >= 0 && SDL_GameControllerNameForIndex(dev) ? SDL_GameControllerNameForIndex(dev) : "-");
			if (!s_pad[k]) s_wantPads &= ~(1 << k);
		}
		if (!s_pad[k]) continue;
		for (s32 i = 0; i < SDL_CONTROLLER_BUTTON_MAX; i++) {
			SDL_JoystickSetVirtualButton(s_pad[k], i, (Uint8)tiPoll(&s_padButton[k][i], now));
		}
		for (s32 i = 0; i < SDL_CONTROLLER_AXIS_MAX; i++) {
			const f32 v = tiPoll(&s_axis[k][i], now) ? s_axisValue[k][i] : 0.0f;
			if (i == SDL_CONTROLLER_AXIS_TRIGGERLEFT || i == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
				/* a trigger's whole raw range is 0..1 to the game controller: released is -32768 */
				SDL_JoystickSetVirtualAxis(s_pad[k], i, (Sint16)(v * 65535.0f - 32768.0f));
			} else {
				SDL_JoystickSetVirtualAxis(s_pad[k], i, (Sint16)(v < 0.0f ? v * 32768.0f : v * 32767.0f));
			}
		}
	}

	/* at once: SDL shows a virtual pad's button from its next update on, and the panel, which polls
	 * a second time in the frame (flat_launcher.cpp), had it down and up again between two of them */
	if (s_wantPads) SDL_JoystickUpdate();
	for (s32 k = 0; k < TI_PADS; k++) {
		const s32 tap = s_padTap[k] - 1;
		s_padTap[k] = 0;
		if (tap < 0 || !s_pad[k]) continue;
		for (s32 down = 1; down >= 0; down--) {
			if (tap >= 100) SDL_JoystickSetVirtualAxis(s_pad[k], tap - 100, down ? 32767 : -32768);
			else SDL_JoystickSetVirtualButton(s_pad[k], tap, (Uint8)down);
			SDL_JoystickUpdate();
		}
	}

	*mdx = *mdy = 0;
	if (s_moveFrames > 0) {
		*mdx = s_moveDx;
		*mdy = s_moveDy;
		s_moveFrames--;
	}
	*buttons = 0;
	if (tiPoll(&s_left, now)) *buttons |= SDL_BUTTON_LMASK;
	if (tiPoll(&s_right, now)) *buttons |= SDL_BUTTON_RMASK;
	for (s32 i = 0; i < SDL_NUM_SCANCODES; i++) tiPoll(&s_key[i], now);
	if (s_stall) {
		SDL_Delay(s_stall);
		s_stall = 0;
	}
}

/*
 * The script's key and click presses so far: they set the keyboard's and mouse's
 * state, not SDL events, so input.c counts them as the own controls' presses by
 * this (#393: player 1 on the keyboard, then a pad joining a split screen).
 */
u32 pcTestInputOwnPresses(void)
{
	return s_ownPresses;
}

/*
 * A key the script holds (an SDL scancode), as the last poll set it: not by the
 * clock now. A frame that stood still after its input had a short press run
 * out before the game asked (the Dam boat's E in a 0.6 s frame, 2026-12-27).
 */
s32 pcTestInputKey(s32 scancode)
{
	if (s_active <= 0 || scancode <= 0 || scancode >= SDL_NUM_SCANCODES || !s_started) return 0;
	return s_key[scancode].down;
}

/* The shot the script asked for, once: its name, or NULL. Each frame shown asks; one drawn
 * between two of the game's own is no sign that the game has read its input since. */
const char *pcTestInputTakeShot(void)
{
	static char name[48];

	if (!g_gevrFlatPresentRedraw) s_shown++;
	if (!s_shotPending[0]) return NULL;
	memcpy(name, s_shotPending, sizeof(name));
	s_shotPending[0] = '\0';
	return name;
}

/* The burst the script asked for, once: its frame count with its name in name, or 0. */
s32 pcTestInputTakeBurst(char *name, s32 len)
{
	const s32 count = s_burstCount;

	if (!s_burstPending[0] || count <= 0 || len <= 0) return 0;
	snprintf(name, (size_t)len, "%s", s_burstPending);
	s_burstPending[0] = '\0';
	s_burstBusy = 1;   /* until written: a quit waits for it (tiHold) */
	s_burstCount = 0;
	return count;
}

/* The launcher's scripted pointer (canvas units), 1 once a point command ran. */
s32 pcTestInputPointer(s32 *x, s32 *y)
{
	if (s_pointX < 0) return 0;
	*x = s_pointX;
	*y = s_pointY;
	return 1;
}

/* The game's scripted mouse over its window, 0..1 each way: 1 once a mouse
 * command ran. */
s32 pcTestInputMouse(f32 *fx, f32 *fy)
{
	if (s_mouseX < 0) return 0;
	*fx = (f32)s_mouseX / 1000.0f;
	*fy = (f32)s_mouseY / 1000.0f;
	return 1;
}

/* The script's finger (touch 1, finger 1) is still down: SDL's own touch device
 * has never heard of it, so flat_touch.cpp's sweep for lost fingers asks here. */
s32 pcTestInputFingerDown(s64 touch, s64 finger)
{
	return s_fingerDown && touch == 1 && finger == 1;
}

/* The next file picker's scripted answer, once: 1 with the path in out ("-" is
 * Cancel), 0 when the script left none. */
s32 pcTestInputTakePick(char *out, s32 outLen)
{
	if (!s_pickWaiting || outLen <= 0) return 0;
	snprintf(out, (size_t)outLen, "%s", s_pickPending);
	s_pickWaiting = 0;
	return 1;
}

/* The scripted left button, for the launcher (input.c reads it through pcTestInputFrame). */
s32 pcTestInputLeftDown(void)
{
	return s_started && s_left.down;
}
