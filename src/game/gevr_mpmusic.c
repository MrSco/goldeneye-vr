/*
 * The match's music: GE32's Music row ("Level's own", "Random", a track by
 * name), Perfect Dark's Soundtrack (Dab's Mod mplayer.c mpChooseTrack: one
 * track, or a random one that is never the last one again).
 *
 * The tracks are GoldenEye's own multiplayer pool, the 43 of random_tracks
 * (music_0D2720.c), which a stage with no theme of its own draws from; here in
 * the missions' order, each level's theme before its X track, with GE32's
 * names. The host's choice rides in the match config (NetMatchConfig.music),
 * so every machine plays the same. Random's track for each round is chosen by
 * net_core.c netActiveMusicTrack from what every machine shares (the launch's
 * seed, the round's epoch): every track once before any comes again.
 *
 * Only an online deathmatch's stage changes (Practice is one); co-op and Horde
 * keep the missions' music, and the pre-match lobby the title's.
 */
#include <ultra64.h>
#include <stdio.h>
#include <bondconstants.h>
#include "gevr_mpmusic.h"
#include "net_game.h"
#include "net_rules.h"
#include "system.h"

static const struct
{
    s16 track;
    const char *name;
} s_tracks[] = {
    { M_DAM, "Dam" },                 { M_DAMX, "Dam X" },
    { M_FACILITY, "Facility" },       { M_FACILITYX, "Facility X" },
    { M_RUNWAY, "Runway" },           { M_RUNWAYX, "Runway X" },
    { M_SURFACE1, "Surface I" },
    { M_BUNKER1, "Bunker I" },        { M_BUNKER1X, "Bunker I X" },
    { M_SILO, "Silo" },               { M_SILOX, "Silo X" },
    { M_FRIGATE, "Frigate" },         { M_FRIGATEX, "Frigate X" },
    { M_SURFACE2, "Surface II" },
    { M_BUNKER2, "Bunker II" },       { M_BUNKER2X, "Bunker II X" },
    { M_STATUE, "Statue" },           { M_STATUEX, "Statue X" },
    { M_ARCHIVES, "Archives" },       { M_ARCHIVESX, "Archives X" },
    { M_STREETS, "Streets" },         { M_STREETSX, "Streets X" },
    { M_DEPOT, "Depot" },             { M_DEPOTX, "Depot X" },
    { M_TRAIN, "Train" },             { M_TRAINX, "Train X" },
    { M_JUNGLEX, "Jungle X" },
    { M_CONTROL, "Control" },         { M_CONTROLX, "Control X" },     { M_ELEVATOR_CONTROL, "Control Lift" },
    { M_WATERCAVERNS, "Caverns" },    { M_WATERCAVERNSX, "Caverns X" }, { M_ELEVATOR_WC, "Caverns Lift" },
    { M_CRADLE, "Cradle" },           { M_CRADLEX, "Cradle X" },
    { M_AZTEC, "Aztec" },             { M_AZTECX, "Aztec X" },
    { M_EGYPTIAN, "Egyptian" },       { M_EGYPTX, "Egyptian X" },
    { M_CITADEL, "Citadel" },
    { M_MPTHEME, "Multiplayer 1" },   { M_MPTHEME2, "Multiplayer 2" }, { M_MPTHEME3, "Multiplayer 3" },
};

_Static_assert(sizeof(s_tracks) / sizeof(s_tracks[0]) == NET_MUSIC_TRACKS, "net_rules.h NET_MUSIC_TRACKS counts these");

s32 gevrMpMusicCount(void)
{
    return NET_MUSIC_CHOICES;
}

const char *gevrMpMusicName(s32 choice)
{
    if (choice == NET_MUSIC_RANDOM) return "Random";
    if (choice >= NET_MUSIC_FIRST_TRACK && choice < NET_MUSIC_CHOICES) return s_tracks[choice - NET_MUSIC_FIRST_TRACK].name;
    return "Level's own";
}

s32 gevrMpMusicTrack(s32 stage)
{
    const s32 i = netActiveMusicTrack();

    if (i < 0 || i >= NET_MUSIC_TRACKS || stage < 0 || stage > 0xFF || netStageIndexOf((u8)stage) < 0) return 0;
    sysLogPrintf(LOG_NOTE, "mpmusic: stage %d plays %s (track %d, %s)", stage, s_tracks[i].name, s_tracks[i].track,
                 netActiveMusic() == NET_MUSIC_RANDOM ? "random" : "chosen");
    return s_tracks[i].track;
}
