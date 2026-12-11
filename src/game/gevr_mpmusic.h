#ifndef GEVR_MPMUSIC_H
#define GEVR_MPMUSIC_H
#include <ultra64.h>

/* The match's music (gevr_mpmusic.c): the choices' names (net_rules.h NET_MUSIC_*) */
s32 gevrMpMusicCount(void);
const char *gevrMpMusicName(s32 choice);
/* the track an online deathmatch's stage plays instead of its own, 0 for its own (music_0D2720.c) */
s32 gevrMpMusicTrack(s32 stage);

#endif
