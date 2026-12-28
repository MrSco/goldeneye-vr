#ifndef GEVR_MENUSOUND_H
#define GEVR_MENUSOUND_H

/*
 * Menu sounds (goldeneye-vr.ini MenuSounds, gevr_settings.c): off silences every sound the
 * menus make, the original's and ours: the folder's clicks and page turns, the match's and
 * the watch's beeps (issue #447). A file that draws menus includes this, and all its
 * sndPlaySfx calls ask, a new one too. A sound of its own that is no menu's (the Rare
 * logo's) is played past it: (sndPlaySfx)(...).
 */
#include <snd.h>
extern int VrMenuSounds;

#define sndPlaySfx(bank, id, state) (VrMenuSounds ? (sndPlaySfx)(bank, id, state) : NULL)

#endif
