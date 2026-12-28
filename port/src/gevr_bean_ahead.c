/*
 * The release's files (Bean, the XBLA art), read before play asks for them.
 *
 * A level's own models and pictures load behind its loading screen, but the first sight of a
 * monitor's programme, a bullet hole or an ammunition icon, and the first draw of a gun the level
 * did not have, opened and read its file in the middle of that frame, on the game's thread. A
 * drive that is busy or asleep answers in 50 ms to seconds, and the picture and sound stood still
 * with it (2026-12-27; test_game_thread_files.py plays with one). Now a thread of its own has
 * the file in memory by then: gevrBeanAhead names it, gevrBeanReadFile (gevr_bean_logic.c) is
 * the reader that takes it from here. One that is still on its way is waited for, read next, no
 * longer than reading it took. Without a thread (the browser: its files are in memory) nothing is
 * ever held, and each reader reads for itself.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "gevr_bean_logic.h"

#define FILES 160
enum { FREE, ASKED, READING, DONE };

/* one file and the places it may be in, the first that has it is the one */
static struct ahead {
	char path[GEVR_BEAN_PLACES][192];
	int n, found;        /* found: the place it is in; n: nowhere */
	int state, keep;     /* keep: read again and again (a picture); else its first reader has it */
	uint8_t *bytes;      /* NULL once that reader took it: from then on the disk's again */
	long size;
} s_files[FILES];
static int s_count;
static struct ahead *s_first;   /* what the game's thread waits for: read next */
static SDL_mutex *s_lock;
static SDL_cond *s_change;

static uint8_t *wholeFile(const char *path, long *size)
{
	FILE *f = fopen(path, "rb");
	uint8_t *bytes = NULL;

	if (!f) return NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (*size = ftell(f)) > 0 && *size <= 64 * 1024 * 1024) {
		rewind(f);
		bytes = malloc((size_t)*size);
		if (bytes && fread(bytes, 1, (size_t)*size, f) != (size_t)*size) {
			free(bytes);
			bytes = NULL;
		}
	}
	fclose(f);
	return bytes;
}

static int SDLCALL aheadThread(void *arg)
{
	(void)arg;
	SDL_LockMutex(s_lock);
	for (;;) {
		struct ahead *a = s_first && s_first->state == ASKED ? s_first : NULL;
		uint8_t *bytes = NULL;
		long size = 0;
		int at = 0;

		for (int i = 0; i < s_count && !a; i++) if (s_files[i].state == ASKED) a = &s_files[i];
		if (!a) {
			SDL_CondWait(s_change, s_lock);
			continue;
		}
		a->state = READING;   /* its places are nobody else's to change until it is DONE */
		SDL_UnlockMutex(s_lock);
		while (at < a->n && !(bytes = wholeFile(a->path[at], &size))) at++;
		SDL_LockMutex(s_lock);
		a->bytes = bytes;
		a->size = size;
		a->found = at;
		a->state = DONE;
		SDL_CondBroadcast(s_change);
	}
	return 0;
}

/* gevrBeanHeldFile: 1 when this knows (with *bytes a copy or NULL: the file is not there), 0 when only the disk does */
static int aheadHeld(const char *path, uint8_t **bytes, long *size)
{
	int known = 0;

	if (bytes) *bytes = NULL;
	SDL_LockMutex(s_lock);
	for (int i = 0; i < s_count && !known; i++) {
		struct ahead *a = &s_files[i];
		int k = 0;

		if (a->state == FREE) continue;
		while (k < a->n && strcmp(a->path[k], path) != 0) k++;
		if (k == a->n) continue;
		while (a->state != DONE) {
			s_first = a;
			SDL_CondBroadcast(s_change);
			SDL_CondWait(s_change, s_lock);
		}
		s_first = NULL;
		if (k < a->found) known = 1;                     /* looked for there already: not there */
		else if (k == a->found && !bytes) known = 2;     /* there */
		else if (k == a->found && a->bytes) {
			known = 1;
			*size = a->size;
			if (a->keep) {
				if ((*bytes = malloc((size_t)a->size)) != NULL) memcpy(*bytes, a->bytes, (size_t)a->size);
				else known = 0;
			} else {
				*bytes = a->bytes;
				a->bytes = NULL;
			}
		}
	}
	SDL_UnlockMutex(s_lock);
	return known;
}

int gevrBeanAheadReady(const char *place)
{
	int ready = 1;

	if (!gevrBeanHeldFile) return 1;
	SDL_LockMutex(s_lock);
	for (int i = 0; i < s_count; i++) if (strcmp(s_files[i].path[0], place) == 0) ready = s_files[i].state == DONE;
	SDL_UnlockMutex(s_lock);
	return ready;
}

void gevrBeanAheadForget(void)
{
	if (!gevrBeanHeldFile) return;
	SDL_LockMutex(s_lock);
	for (int i = 0; i < s_count; i++) {
		while (s_files[i].state == READING) SDL_CondWait(s_change, s_lock);
		free(s_files[i].bytes);
		memset(&s_files[i], 0, sizeof(s_files[i]));
	}
	s_count = 0;
	SDL_UnlockMutex(s_lock);
}

void gevrBeanAheadFile(char (*places)[192], int n, int keep)
{
#ifndef __EMSCRIPTEN__
	struct ahead *a = NULL;

	if (n <= 0) return;
	if (!s_lock) {
		SDL_Thread *thread;
		s_lock = SDL_CreateMutex();
		s_change = SDL_CreateCond();
		thread = s_lock && s_change ? SDL_CreateThread(aheadThread, "read ahead", NULL) : NULL;
		if (!thread) return;
		SDL_DetachThread(thread);
		gevrBeanHeldFile = aheadHeld;
	}
	if (!gevrBeanHeldFile) return;
	SDL_LockMutex(s_lock);
	for (int i = 0; i < s_count && !a; i++) if (s_files[i].state != FREE && strcmp(s_files[i].path[0], places[0]) == 0) a = &s_files[i];
	if (a ? a->state == DONE && !a->bytes && a->found < a->n : s_count < FILES) {
		if (!a) {
			a = &s_files[s_count++];
			a->n = n < GEVR_BEAN_PLACES ? n : GEVR_BEAN_PLACES;
			memcpy(a->path, places, (size_t)a->n * sizeof(a->path[0]));
			a->keep = keep;
		}
		a->state = ASKED;   /* new, or taken before and wanted again */
		SDL_CondBroadcast(s_change);
	}
	SDL_UnlockMutex(s_lock);
#else
	(void)places;
	(void)n;
	(void)keep;
#endif
}
