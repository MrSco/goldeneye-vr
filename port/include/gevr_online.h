#ifndef GEVR_ONLINE_H
#define GEVR_ONLINE_H

/*
 * The online engine (port/vr/vr_menus.cpp gevrOnlineTick): the lobby
 * service's list, Quick Play, hosting and a join by code, and the ICE
 * exchange until a match is joined. The launcher's Online pages and the
 * game's Online folder (src/game/gevr_online.c, docs/in-game-launcher.md)
 * drive the same one.
 */

#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A lobby's invite link (v0.5.34's Copy Invite Link): the web game opens it and
 * joins that lobby (?join=CODE, port/web/shell), so a friend joins with one click.
 * What the host's share copies, the pause header's code and co-op's Hosting page. */
#define GEVR_INVITE_LINK_BASE "https://play.goldeneyevr.com/?join="
static inline void gevrInviteLink(const char *code, char *out, int size)
{
    snprintf(out, (size_t)size, "%s%s", GEVR_INVITE_LINK_BASE, code ? code : "");
}

/* what the friends list says of another player (port/vr/gevr_add_friend_ui.h gevrFriendRelation) */
enum {
    GEVR_RELATION_UNKNOWN,   /* no friend code (an older build, or a player who can't be found), or Friends is not up */
    GEVR_RELATION_NONE,      /* Add */
    GEVR_RELATION_REQUEST,   /* they asked: Accept */
    GEVR_RELATION_SENT,
    GEVR_RELATION_FRIENDS,
    GEVR_RELATION_BLOCKED,
    GEVR_RELATION_SELF       /* this player: nothing */
};
/* a match slot's player: which of those, and Add friend or Accept sent to them (vr_pause_menu.cpp) */
int gevrFriendState(int slot);
void gevrFriendAsk(int slot);

typedef struct {
    char code[16];
    char name[48];
    char where[64];      /* "Dam - Slappers Only", "Co-op in Goldfinger 64" */
    char mode[16];       /* the scenario in a few letters ("CTF", "DM"), "Co-op", "Horde"; "" not said (an older host) */
    char map[40];        /* the map ("Streets"), a co-op mission, Horde's map */
    char weapons[40];    /* the weapon set, a co-op game's difficulty; "" none */
    char note[72];       /* "(warmup)", ", 2 play flat"... */
    char status[12];     /* the table's: "Lobby", "Warmup", "Playing", "Full", "Watch" (no place to play), "No ROM" */
    int players;
    int maxPlayers;
    int ping;            /* the way to its host and back, ms; -1 not known, -2 nobody says (an older lobby service) */
    int pingAbout;       /* an estimate (the lobby service's), not measured (a LAN game's) */
    int dedicated;
    int canJoin;         /* room for this screen's players, and this campaign */
    int canWatch;        /* room for a spectator, and this campaign */
    int otherCampaign;   /* another campaign's party: its GEVR_CAMPAIGN_* (Restart Game into it); -1 this one's */
    int canSwitch;       /* that campaign installed and online: a join restarts into it (gevrOnlineJoinGame) */
    int watchOnly;       /* the host's rules refuse this player a seat (GEVR_WATCH_ONLY_*): listed to watch (A watches too) */
} GevrOnlineGame;
#define GEVR_WATCH_ONLY_VR          1   /* VR players only, and this player plays flat */
#define GEVR_WATCH_ONLY_HAND_RELOAD 2   /* Hand reload only, and this player reloads with the button */

/* the last word from the service or a join ("Lobby online", "Finding a connection to host...") */
const char *gevrOnlineMessage(void);
/* the open games, the server filter applied; asked again every 8 s while the list is shown (gevrOnlineListTick) */
int gevrOnlineGameCount(void);
int gevrOnlineGameGet(int i, GevrOnlineGame *out);
int gevrOnlineListLoading(void);
void gevrOnlineListTick(void);
void gevrOnlineListRefresh(void);
/* this player plays in stereo VR: Open Games' and LAN Games' "Hide Flat Players" is theirs (MpHideFlat) */
int gevrOnlineLocalPlaysVr(void);
/* the best open game, or a public one hosted with bots for the next player */
void gevrOnlineQuickPlay(void);
/* hosting, into the match: the pre-match lobby, Horde's setup break or co-op's missions */
void gevrOnlineHost(void);
/* Practice: a deathmatch against bots on this machine (the saved choices), into the match; 0 failed */
int gevrOnlinePractice(void);
int gevrOnlineHordeSolo(void);   /* the Multiplayer folder's Horde page: Horde alone, on this machine */
/* a lobby's code, to play or to watch */
void gevrOnlineJoinCode(const char *code, int spectate);
/* a listed game (gevrOnlineGameGet), to play or to watch: its code joined, or for another
 * campaign's party (canSwitch) that campaign chosen and the game restarted into it, the new
 * run joining it at the title (gevr_resume.h "join:CODE") */
void gevrOnlineJoinGame(int i, int spectate);
/* a join under way (looking the code up, the connection); Cancel ends it */
int gevrOnlineJoining(void);
/* the join page's: the game's name, watching or not, how it goes; the seconds it has taken */
int gevrOnlineJoinWhat(char *name, int size, int *watch, const char **status);
void gevrOnlineCancel(void);
/* a join or a Quick Play host the engine began itself (an invite, a link): the folder to show, once */
int gevrOnlineTakeShow(void);
/* such a folder waiting to be taken: the front end opens the folder for it */
int gevrOnlineShowPending(void);
/* hosting, or in a match joined: the lobby, the match or the party's menus have the screen */
int gevrOnlineInSession(void);
/* whether this build can go online at all (the campaign plays co-op, a ROM) */
int gevrOnlineAvailable(void);
/* the LAN games heard on this network (their hosts' beacons; none on the web), to play or watch */
int gevrOnlineLanCount(void);
int gevrOnlineLanGet(int i, GevrOnlineGame *out);
void gevrOnlineLanJoin(int i, int spectate);
/* a server by its address ("host", "host:port", "[IPv6]:port"; a dedicated server, a
 * game on the network), remembered among the recent ones. 0 when it does not parse
 * (gevrOnlineMessage says how to write it) */
int gevrOnlineJoinAddress(const char *address, int spectate);
/* the servers joined by address, newest first (MpCustomServers) */
int gevrOnlineRecentCount(void);
int gevrOnlineRecentGet(int i, char *out, int size);
void gevrOnlineRecentForget(int i);
/* the folder's BOTS page (GE32's, each bot's look and personality): Host Options'
 * Bot Looks row and Practice's Bots row open it (gevr_online.c); 1 when it is open */
int gevrOnlineOpenBotEditor(void);

#ifdef __cplusplus
}
#endif

#endif
