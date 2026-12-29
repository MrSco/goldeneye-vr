#ifndef GEVR_MPOPTIONS_H
#define GEVR_MPOPTIONS_H
/*
 * The in-match Multiplayer Options folder's rows (online, mpmenu.c MENU_SETUP):
 * which rows a seat sees, in what order, and which are the host's. No game
 * headers, so port/tests compiles it as written (mpoptions_rows_native.c).
 */
enum {
    GEVR_SETUP_PLAYERS,        /* the match's player count (not local pads) */
    GEVR_SETUP_SCENARIO,       /* opens the Scenario list */
    GEVR_SETUP_LEVEL,          /* opens the stage photos */
    GEVR_SETUP_NEXT_MAP,       /* the vote's map: everyone, opens the photos to vote */
    GEVR_SETUP_LENGTH,
    GEVR_SETUP_WEAPONS,
    GEVR_SETUP_CUSTOM,         /* the custom set's four guns: a sheet */
    GEVR_SETUP_NEXT_WEAPONS,   /* the vote's weapons */
    GEVR_SETUP_CHARACTER,      /* opens Select Character */
    GEVR_SETUP_HEALTH,         /* opens the Handicap screen; the host's value is the match's health */
    GEVR_SETUP_HANDICAPS,      /* the host's rule: players pick their own health */
    GEVR_SETUP_TEAMS,          /* opens the Teams screen */
    GEVR_SETUP_DUAL_WIELD,
    GEVR_SETUP_LOADOUTS,       /* the host's rule: players spawn with their own four guns */
    GEVR_SETUP_LOADOUT,        /* this seat's four guns: a sheet */
    GEVR_SETUP_BOTS,           /* bots, their count and difficulty: a sheet */
    GEVR_SETUP_NEXT_ROUND,
    GEVR_SETUP_FRIENDLY_FIRE,
    GEVR_SETUP_RETURN,         /* RETURN TO LOBBY: the host, during a countdown or a round */
    GEVR_SETUP_DROP_OUT,       /* a split screen's guest leaves the match */
    GEVR_SETUP_FULL_MENU,      /* the pause window (one player) or the full panel (split screen) */
    /* Horde's own (the host's, pending until START WAVE or Retry Horde: docs/horde-mode.md) */
    GEVR_SETUP_HORDE_MAP,      /* the run's map: opens the stage photos filtered to Horde's maps */
    GEVR_SETUP_STARTING_WAVE,  /* the run's first wave, 1..50 */
    GEVR_SETUP_AI_ALLY,        /* the host's AI ally (GoldenEye's campaign only) */
    /* the pre-match lobby (docs/match-lobby.md) */
    GEVR_SETUP_LOBBY,          /* the host's Lobby rule: the lobby before each match */
    GEVR_SETUP_WARMUP,         /* the host's Warmup rule: the practice after the lobby's START */
    GEVR_SETUP_WATCH,          /* a player's Watch Next Round: a spectator from the next round (docs/spectator.md) */
    GEVR_SETUP_FACES,          /* the host's Faces rule: players' photo faces drawn in the room (live) */
    GEVR_SETUP_DROP_WEAPON,    /* the host's Drop Weapon rule: Co-op & Horde (live, #409) */
    GEVR_SETUP_ROW_COUNT
};
enum { GEVR_SETUP_MODE_DEATHMATCH, GEVR_SETUP_MODE_COOP, GEVR_SETUP_MODE_HORDE };

typedef struct {
    unsigned char mode;        /* GEVR_SETUP_MODE_* */
    unsigned char host;        /* this seat is the host's own (never on a dedicated server) */
    unsigned char playing;     /* a round in progress (else the warmup, or between rounds) */
    unsigned char teams;       /* a team scenario */
    unsigned char fixed_size;  /* one that takes its own number of players (2 v 2: net_rules.h netScenarioFixedTeams) */
    unsigned char lobby;       /* the pre-match lobby's pages: room for the host's map and guns beside the vote's */
    unsigned char voting;      /* the next round is voted */
    unsigned char own_weapons; /* a scenario with its own weapons (the Golden Gun, Gun Game): no weapons rows */
    unsigned char yolt;        /* You Only Live Twice: no game length */
    unsigned char custom;      /* the custom weapon set */
    unsigned char loadouts;    /* the host's LOADOUTS rule is on */
    unsigned char can_return;  /* the host may RETURN TO LOBBY now */
    unsigned char split;       /* more than one player at this machine */
    unsigned char guest;       /* this seat is a split screen's guest (not the machine's first) */
    unsigned char ally;        /* Horde: the AI ally is on offer (GoldenEye's campaign) */
    unsigned char lobby_rule;  /* the host's Lobby rule is on */
    unsigned char watch;       /* this seat may ask to watch from the next round (net_core.c netSlotMayWatch) */
} GevrSetupState;

/* The rows for s, top to bottom, into ids (room for GEVR_SETUP_ROW_COUNT);
 * hostonly[i]: the host's row, read-only (dimmed) at any other seat. The
 * count: 0 is no folder (co-op plays its own menus). */
int gevrMpOptionsRowSet(const GevrSetupState *s, unsigned char *ids, unsigned char *hostonly);

/*
 * The pre-match lobby (docs/match-lobby.md): each local player's folder pages, those rows and
 * the rest of the lobby laid out as GoldenEye's own menus are, a page to a subject.
 */
enum {
    GEVR_LOBBY_ROOT,       /* the match, this player, the invite, and the table of who is here */
    GEVR_LOBBY_MATCH,      /* GoldenEye's Multiplayer Options: what the next match is */
    GEVR_LOBBY_RULES,      /* the host's other rules */
    GEVR_LOBBY_YOU,        /* this player's own: character, team, health, guns */
    GEVR_LOBBY_SOUND,
    GEVR_LOBBY_PLAYER,     /* a player chosen in the table */
    GEVR_LOBBY_KICK,       /* asked before a player is put out */
    GEVR_LOBBY_LEAVE,      /* asked before leaving */
    GEVR_LOBBY_SCENARIO,   /* the lists a row of the match opens */
    GEVR_LOBBY_CUSTOM,
    GEVR_LOBBY_BOTS,
    GEVR_LOBBY_LOADOUT,
    GEVR_LOBBY_PAGE_COUNT
};
/* the page PREVIOUS goes back to from page; -1 from the first (leaving is asked) */
int gevrLobbyPageParent(int page);
/* the page a row of gevrMpOptionsRowSet is on; -1: the lobby has it elsewhere (Drop Out is
 * PREVIOUS on the first page, Return to Lobby the START tab cancelling the countdown, and Full
 * Menu the first page's Settings and Friends) */
int gevrLobbyRowPage(int id);
/* the part of an aspect-wide screen (width over height) the page of the k-th of n local players
 * is in: x y w h in units to the width and to the height. Two are side by side, three and four
 * in the quarters, each 4:3 (no screen shape is narrower: gevr_screen_shape_aspect);
 * whether it is less than the screen (one player: all of it) */
int gevrLobbyPageBox(int k, int n, float aspect, int units, int box[4]);
#endif
