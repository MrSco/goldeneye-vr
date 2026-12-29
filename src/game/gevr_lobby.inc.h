/*
 * The pre-match lobby's pages (docs/match-lobby.md), part of mpmenu.c: they are its rows, its
 * screens and its authority, laid out on the front end's folder.
 *
 * An online deathmatch party gathers on the title stage, no map loaded. Each local player has
 * the folder (front.c frontFolderPageBegin), one over the whole screen, two to four in parts of
 * it, and goes through it with their own pad, the first also with the pointer: who is here in a
 * table with the match, the player and the invite over it, then a page to a subject
 * (gevr_mpoptions.h GEVR_LOBBY_*), GoldenEye's own Select Character, Select Stage, Handicap
 * and Teams among them. PREVIOUS goes back a page and on the first asks before leaving; the
 * START tab is the host's START (and cancels its countdown), anyone else's READY. (Owner,
 * 2026-12-28: "we should normalize all the lobbies... we want consistancy like all these was
 * built into the native game and screens"; it was the pause window, and half-screen folders on
 * a split screen.)
 */
enum {
    LOBBY_LINE_MATCH = 100,   /* GEVR_SETUP_* below it, gevr_mpoptions.c's rows */
    LOBBY_LINE_YOU,
    LOBBY_LINE_INVITE,
    LOBBY_LINE_SETTINGS,
    LOBBY_LINE_SOUNDTRACK,
    LOBBY_LINE_RULES,
    LOBBY_LINE_ASK_VOTES,
    LOBBY_LINE_FAV_MAP,
    LOBBY_LINE_FAV_WEAPONS,
    LOBBY_LINE_SOUND,
    LOBBY_LINE_MUTE_OTHERS,
    LOBBY_LINE_FRIEND,
    LOBBY_LINE_BOT_CHARACTER,
    LOBBY_LINE_KICK,
    LOBBY_LINE_YES,
    LOBBY_LINE_NO,
    LOBBY_LINE_PLAY,
    LOBBY_LINE_MIC,
    LOBBY_LINE_TALK,
    LOBBY_LINE_SAYS,          /* + a line that only says something */
    LOBBY_LINE_ROW = 130,     /* + a row of s_funRows, then of s_pauseRows */
    LOBBY_LINE_PLAYER = 200,  /* + a slot */
    LOBBY_LINE_START = 300    /* the START tab */
};
#define LOBBY_LINES 32
#define LOBBY_COPIED_US 2500000ull

typedef struct {
    GevrSetupLine s;
    s8 page;                  /* A opens it (GEVR_LOBBY_*); -1 none */
    void (*act)(s32 slot);    /* A does it */
    const char *hint;         /* at the page's foot; NULL: what the keys do to it */
} GevrLobbyLine;

static struct {
    s32 page;
    s32 who;                          /* the player the Player and Kick pages are on */
    u32 occupant;                     /* and that it is them (netSlotOccupant) */
    s32 line[GEVR_LOBBY_PAGE_COUNT];  /* the cursor's line, by its id */
    s32 at[GEVR_LOBBY_PAGE_COUNT];    /* and its place, should it go */
    u64 copied;                       /* the invite's link, until its line has said so */
} s_lobbyView[MAX_PLAYER_COUNT];
static s32 s_lobbyVoteAsked;          /* netVoteRequested, seen: each player without a vote was taken to it */

static s32 lobbyStarting(void) { return netCountdownSecondsLeft() > 0 || netHostStartRequested(); }

/* ---- the lines ---- */

static GevrLobbyLine *lobbyLine(GevrLobbyLine *out, s32 *n, s32 id, const char *label, void (*value)(char *, s32),
                                void (*step)(s32), s32 editable)
{
    GevrLobbyLine *l = &out[*n < LOBBY_LINES ? (*n)++ : LOBBY_LINES - 1];

    gevrSetupLine(&l->s, id, label, value, step, editable, SETUP_OPEN_NONE);
    l->page = -1;
    l->act = NULL;
    l->hint = NULL;
    return l;
}

static GevrLobbyLine *lobbyPageLine(GevrLobbyLine *out, s32 *n, s32 id, const char *label, s32 page)
{
    GevrLobbyLine *l = lobbyLine(out, n, id, label, NULL, NULL, 1);

    l->page = (s8)page;
    return l;
}

/* the folder's rows of this page, by its own names: a value has its colon */
static void lobbySetupLines(GevrLobbyLine *out, s32 *n, s32 slot, s32 page)
{
    GevrSetupLine rows[SETUP_LINES];
    const s32 count = gevrSetupLines(slot, SETUP_SHEET_MAIN, rows);
    s32 i;

    for (i = 0; i < count; i++)
    {
        GevrLobbyLine *l;
        size_t len;

        if (gevrLobbyRowPage(rows[i].id) != page) continue;
        l = lobbyLine(out, n, rows[i].id, "", NULL, NULL, 0);
        l->s = rows[i];
        if (rows[i].id == GEVR_SETUP_HEALTH && !gevrSetupHostSeat(slot))
        {
            /* the match's, as every other row here; their own is with the player's */
            gevrSetupLine(&l->s, rows[i].id, rows[i].label, rowHealthValue, NULL, 0, SETUP_OPEN_NONE);
        }
        if (rows[i].id == GEVR_SETUP_CHARACTER) snprintf(l->s.label, sizeof(l->s.label), "Character");
        if (rows[i].id == GEVR_SETUP_NEXT_MAP || rows[i].id == GEVR_SETUP_NEXT_WEAPONS)
        {
            /* beside the host's own Level and Weapons, which are played when nobody votes */
            snprintf(l->s.label, sizeof(l->s.label), "%s", rows[i].id == GEVR_SETUP_NEXT_MAP ? "Map Vote:" : "Weapons Vote:");
            if (!netBallotOpen())
            {
                l->s.editable = 0;
                l->s.open = SETUP_OPEN_NONE;
                l->hint = "The votes are in";
            }
        }
        len = strlen(l->s.label);
        if (l->s.value[0] && len > 0 && len + 1 < sizeof(l->s.label) && l->s.label[len - 1] != ':') snprintf(l->s.label + len, sizeof(l->s.label) - len, ":");
        switch (l->s.open)
        {
            case SETUP_OPEN_SCENARIO: l->page = l->s.editable ? GEVR_LOBBY_SCENARIO : -1; break;
            case SETUP_OPEN_CUSTOM: l->page = GEVR_LOBBY_CUSTOM; break;
            case SETUP_OPEN_BOTS: l->page = GEVR_LOBBY_BOTS; break;
            case SETUP_OPEN_LOADOUT: l->page = GEVR_LOBBY_LOADOUT; break;
            default: break;
        }
        if (l->page >= 0) l->s.open = SETUP_OPEN_NONE;
    }
}

/* one of the watch's own rows (its table's capitals), under the folder's name for it. A steps a
 * value forward, and most come round again; one that stops at its ends has the arrows a click
 * steps it by ("< 80% >", front.c frontFolderOptionsDraw), or it only ever went up */
static void lobbyWatchRows(GevrLobbyLine *out, s32 *n, s32 slot, const GevrMenuRow *rows, s32 count, s32 id,
                           const char *const *labels)
{
    s32 i;

    for (i = 0; i < count; i++)
    {
        GevrLobbyLine *l;
        char value[sizeof(l->s.value)];

        if (labels[i] == NULL || !gevrRowVisible(&rows[i])) continue;
        l = lobbyLine(out, n, id + i, labels[i], rows[i].value, rows[i].step, !rows[i].hostonly || gevrSetupHostSeat(slot));
        if (rows[i].step != rowMusicStep && rows[i].step != rowSfxStep && rows[i].step != rowVoiceStep && rows[i].step != rowEqualizationCapStep) continue;
        if (!l->s.editable) continue;
        snprintf(value, sizeof(value), "%s", l->s.value);
        snprintf(l->s.value, sizeof(l->s.value), "< %.*s >", (int)sizeof(value) - 5, value);
    }
}

static void lobbyMatchValue(char *b, s32 n)
{
    snprintf(b, n, "%s, %s", netStageName(netStageIndexOf((u8)gevrNetConfigGet(CFG_STAGE))), netScenarioName(gevrNetConfigGet(CFG_SCENARIO)));
}
static void lobbyYouValue(char *b, s32 n)
{
    const s32 me = menuActingSlot();

    snprintf(b, n, "%s%s%s", netCharacterName(gevrNetSlotChr(me)), lobbyTeams() ? ", " : "", lobbyTeams() ? netTeamName(netGetSlotTeam(me)) : "");
}
static void lobbyInviteValue(char *b, s32 n)
{
    const s32 me = menuActingSlot();
    const s32 copied = s_lobbyView[me].copied != 0 && sysGetMicroseconds() - s_lobbyView[me].copied < LOBBY_COPIED_US;

    const char *code = netGetLobbyCode();

    snprintf(b, n, "%s", code == NULL || !code[0] ? "None" : copied ? "Link copied" : code);
}
/* the match's map and guns in this headset's own lists: "Facility YES" to the watch */
static void lobbyFavMapValue(char *b, s32 n)
{
    const s32 i = lobbyFavStage();

    snprintf(b, n, "%s (%s)", i >= 0 && ((VrMpFavStages >> i) & 1ull) ? "Yes" : "No", netStageName(i));
}
static void lobbyFavSetValue(char *b, s32 n)
{
    const s32 i = lobbyFavSet();

    snprintf(b, n, "%s (%s)", i >= 0 && ((VrMpFavSets >> i) & 1u) ? "Yes" : "No", netWeaponSetName(i));
}
static void lobbyMuteOthersValue(char *b, s32 n) { snprintf(b, n, "%s", netVoiceMuteOthers() ? "On" : "Off"); }
static void lobbyMuteOthersStep(s32 dir) { (void)dir; netVoiceSetMuteOthers(!netVoiceMuteOthers()); }
/* the watch's microphone goes up for on and down for muted; a line's A is one way only */
static void lobbyMicStep(s32 dir) { (void)dir; netVoiceSetMuted(!netVoiceIsMuted()); }
/* Talk, as Options has it (gevr_settings.c) */
extern int VrVoiceTalk;
static void lobbyTalkValue(char *b, s32 n)
{
    static const char *const names[] = { "Open mic", "Push to talk", "Toggle" };

    snprintf(b, n, "%s", names[VrVoiceTalk < 0 || VrVoiceTalk > 2 ? 0 : VrVoiceTalk]);
}
static void lobbyTalkStep(s32 dir)
{
    VrVoiceTalk = gevrCycled(VrVoiceTalk < 0 || VrVoiceTalk > 2 ? 0 : VrVoiceTalk, dir, 3);
    vrSettingsSave();
}
/* a host who watches: START is the match's, so asking to play is a line (a guest's is their START tab) */
static void lobbyPlayValue(char *b, s32 n) { snprintf(b, n, "%s", netSlotReady(menuActingSlot()) ? "Yes" : "No"); }

/*
 * Who is here, the same in the pre-match lobby and on a co-op party's Hosting page
 * (gevr_online.c): the table's cells, and a player's page.
 */
const FrontTableHead g_LobbyTableHead = { { "Player", "Character", "Team", "Device", "State", "Ping" }, 6, 5, 1 };

static s32 lobbyShowsTeams(void) { return gevrInMatchLobby() && lobbyTeams(); }

/* what slot is doing, a word (the pause window's table says the same, gevr_pause_widgets.h) */
static const char *lobbyStateWord(s32 slot)
{
    if (!netSlotLoaded(slot)) return "Loading";
    if (slot == netGetHostSlot()) return !netSlotIsPermanentSpectator(slot) ? "Host" : netSlotReady(slot) ? "Host, will play" : "Host, watching";
    if (gevrNetSlotIsBot(slot)) return "Bot";
    if (netSlotIsPermanentSpectator(slot) && netSlotReady(slot)) return "Will play";
    if (slot == netGetLeadSpectatorSlot()) return "Director";
    if (netSlotIsPermanentSpectator(slot)) return "Watching";
    if (netSlotWantsToWatch(slot)) return "Will watch";
    if (!gevrInMatchLobby()) return "Joined";   /* a co-op party has no ready */
    return netSlotReady(slot) ? "Ready" : netPlayerIsSpectator(slot) ? "Watching" : "Waiting";
}
static const char *lobbyDeviceWord(s32 slot)
{
    const char *device = gevrNetSlotIsBot(slot) ? "Bot" : netGetSlotDeviceName(slot);

    return device != NULL && device[0] ? device : NULL;
}
static void lobbyPingWord(char *b, s32 n, s32 slot, const char *unit)
{
    /* to the host and back: nothing, for who plays on the host's machine */
    const s32 ping = gevrNetSlotIsBot(slot) || netGetSlotOwner(slot) == netGetHostSlot() ? -1 : netGetSlotPing(slot);

    if (ping >= 0) snprintf(b, n, "%d%s", (int)ping, unit);
    else snprintf(b, n, "%s", "-");
}

void gevrLobbyPlayerCells(s32 slot, FrontTableRow *row, char *ping, s32 size)
{
    const char *name = netGetSlotName(slot);

    lobbyPingWord(ping, size, slot, "");
    row->cell[0] = name != NULL ? name : "Player";
    row->cell[1] = netCharacterName(gevrNetSlotChr(slot));
    row->cell[2] = lobbyShowsTeams() ? netTeamName(netGetSlotTeam(slot)) : NULL;
    row->cell[3] = lobbyDeviceWord(slot);
    row->cell[4] = lobbyStateWord(slot);
    row->cell[5] = ping;
}

static GevrPlayerLine *lobbyPlayerLine(GevrPlayerLine *out, s32 *n, s32 does, const char *label, const char *value)
{
    GevrPlayerLine *l = &out[*n];

    if (does == GEVR_PLAYER_SAYS && (value == NULL || !value[0])) return l;
    (*n)++;
    l->label = label;
    snprintf(l->value, sizeof(l->value), "%s", value != NULL ? value : "");
    l->hint = NULL;
    l->does = (s8)does;
    l->usable = 1;
    return l;
}

s32 gevrLobbyPlayerLines(s32 who, s32 mine, s32 host, GevrPlayerLine *out, s32 *first)
{
    static const char *const words[] = { "Add Friend", "Add Friend", "Accept Friend Request", "Friend Request Sent", "A Friend of Yours", "Blocked" };
    const s32 friends = mine && !gevrNetSlotIsBot(who) ? gevrFriendState(who) : GEVR_RELATION_SELF;
    const char *code = netGetSlotFriendCode(who);
    char ping[16];
    s32 n = 0;

    lobbyPingWord(ping, sizeof(ping), who, " ms");
    lobbyPlayerLine(out, &n, GEVR_PLAYER_SAYS, "Character:", netCharacterName(gevrNetSlotChr(who)));
    if (lobbyShowsTeams()) lobbyPlayerLine(out, &n, GEVR_PLAYER_SAYS, "Team:", netTeamName(netGetSlotTeam(who)));
    if (!gevrNetSlotIsBot(who)) lobbyPlayerLine(out, &n, GEVR_PLAYER_SAYS, "Plays on:", lobbyDeviceWord(who));
    if (ping[0] != '-') lobbyPlayerLine(out, &n, GEVR_PLAYER_SAYS, "Ping:", ping);
    lobbyPlayerLine(out, &n, GEVR_PLAYER_SAYS, "State:", lobbyStateWord(who));
    if (friends != GEVR_RELATION_SELF && code != NULL && code[0])
    {
        char full[sizeof(out->value)];

        snprintf(full, sizeof(full), "GE-%s", code);   /* as Friends writes it (vr_friends.cpp gevrFriendCodeText) */
        lobbyPlayerLine(out, &n, GEVR_PLAYER_SAYS, "Friend Code:", full);
    }
    *first = n;
    if (friends != GEVR_RELATION_SELF)
    {
        GevrPlayerLine *l = lobbyPlayerLine(out, &n, GEVR_PLAYER_FRIEND, words[friends], NULL);

        l->usable = friends == GEVR_RELATION_NONE || friends == GEVR_RELATION_REQUEST;
        l->hint = friends == GEVR_RELATION_UNKNOWN ? "No friend code, or Friends is offline" : l->usable ? NULL : "Friends are in Settings and Friends";
    }
    if (host && gevrNetSlotIsBot(who)) lobbyPlayerLine(out, &n, GEVR_PLAYER_BOT_CHARACTER, "Choose its Character", NULL);
    if (host && netHostCanKickPlayer(who)) lobbyPlayerLine(out, &n, GEVR_PLAYER_KICK, "Kick", NULL);
    else if (host && who != netGetHostSlot())
    {
        /* a build from before the host could (net_core.c s_client_can_be_kicked) */
        GevrPlayerLine *l = lobbyPlayerLine(out, &n, GEVR_PLAYER_KICK, "Kick", NULL);

        l->usable = 0;
        l->hint = "They need a newer version of the game for this";
    }
    if (*first == n) *first = 0;   /* nothing to do to them: their lines are read */
    return n;
}

const char *gevrLobbyPlayerHint(s32 slot, s32 mine, s32 host)
{
    const s32 friends = mine && !gevrNetSlotIsBot(slot) && gevrFriendState(slot) != GEVR_RELATION_SELF;
    const s32 kick = host && netHostCanKickPlayer(slot);

    if (gevrNetSlotIsBot(slot)) return host ? "{A}: Its character, or kick" : NULL;
    return friends && kick ? "{A}: Add a friend, or kick" : friends ? "{A}: Add a friend" : kick ? "{A}: Kick" : NULL;
}

static void lobbyGo(s32 slot, s32 page);
static void lobbyInvite(s32 slot)
{
    char link[96];

    gevrInviteLink(netGetLobbyCode(), link, sizeof(link));
    inputCopyText(link);
    s_lobbyView[slot].copied = sysGetMicroseconds();
    sysLogPrintf(LOG_NOTE, "lobby: the invite link copied");
}
static void lobbySettings(s32 slot) { (void)slot; gevrNativePauseOpenPanel(); }
static void lobbyAskVotes(s32 slot) { (void)slot; netHostRequestVotes(); }
static void lobbyFriend(s32 slot) { gevrFriendAsk(s_lobbyView[slot].who); }
static void lobbyPlayStep(s32 dir)
{
    const s32 me = menuActingSlot();

    (void)dir;
    netLobbySetReadySlot(me, !netSlotReady(me));
}
static void lobbyKick(s32 slot)
{
    netHostKickPlayer(s_lobbyView[slot].who);
    lobbyGo(slot, GEVR_LOBBY_ROOT);
}
static void lobbyKeep(s32 slot) { lobbyGo(slot, gevrLobbyPageParent(s_lobbyView[slot].page)); }
static void lobbyLeave(s32 slot)
{
    if (netLocalSeatOfSlot(slot) > 0) netRequestRemoveLocalGuest(slot);
    else gevrLeaveMatch();
}
static void lobbyBotCharacter(s32 slot)
{
    gevrCharSelOpen(slot, 0);
    if (!gevrCharSelIsOpen(slot)) return;
    gevrCharSelShowFor(slot, s_lobbyView[slot].who);
    s_panelToSetup[slot] = 1;
}

static s32 lobbyVoteOwed(s32 slot) { return lobbyBallots() && netVoteRequested() && netGetVote(0, slot) < 0; }

/* page's lines for slot (menuActingSlot), and their count; *first: the first the cursor stops at */
static s32 lobbyLines(s32 slot, s32 page, GevrLobbyLine *out, s32 *first)
{
    /* the same order as s_funRows and s_pauseRows; NULL: another page has it */
    static const char *const fun[] = { "DK Mode:", "Paintball:", "Line Mode:", "No Radar:", "No Teleport:", "Hit Immunity:", "Gun Size:", "Movement Speed:" };
    static const char *const talk[] = { "Host Equalization:", "Host Delay Cap:", NULL, NULL, NULL, "Voice Mode:", NULL, NULL };
    static const char *const sound[] = { NULL, NULL, "Music:", "Effects:", "Voices:", NULL, NULL, NULL };
    const s32 host = gevrSetupHostSeat(slot);
    const s32 seated = netLocalSeatOfSlot(slot) <= 0;   /* this machine's own player: its sound, its lists */
    const s32 who = s_lobbyView[slot].who;
    GevrLobbyLine *l;
    s32 n = 0;
    s32 i;

    *first = 0;
    switch (page)
    {
        case GEVR_LOBBY_ROOT:
            l = lobbyPageLine(out, &n, LOBBY_LINE_MATCH, lobbyVoteOwed(slot) ? "Vote for the next map" : "Match:", GEVR_LOBBY_MATCH);
            if (!lobbyVoteOwed(slot)) lobbyMatchValue(l->s.value, sizeof(l->s.value));
            l = lobbyPageLine(out, &n, LOBBY_LINE_YOU, "You:", GEVR_LOBBY_YOU);
            lobbyYouValue(l->s.value, sizeof(l->s.value));
            if (seated)
            {
                const char *code = netGetLobbyCode();
                const s32 known = code != NULL && code[0];

                l = lobbyLine(out, &n, LOBBY_LINE_INVITE, "Invite:", lobbyInviteValue, NULL, known);
                l->act = lobbyInvite;
                l->hint = known ? "{A}: Copy a link that joins this lobby" : "No code: only your network finds this game";
                l = lobbyLine(out, &n, LOBBY_LINE_SETTINGS, "Settings and Friends", NULL, NULL, 1);
                l->act = lobbySettings;
                l->hint = "{A}: Open   {B}: Leave";
            }
            for (i = 0; i < MAX_PLAYER_COUNT; i++)
            {
                if (!netLobbySlotConnected(i)) continue;
                l = lobbyPageLine(out, &n, LOBBY_LINE_PLAYER + i, "", i == slot ? GEVR_LOBBY_YOU : GEVR_LOBBY_PLAYER);
                l->hint = i == slot ? "{A}: Your character, team and guns" : gevrLobbyPlayerHint(i, seated, host);
            }
            return n;
        case GEVR_LOBBY_MATCH:
            lobbySetupLines(out, &n, slot, page);
            lobbyLine(out, &n, LOBBY_LINE_SOUNDTRACK, "Music:", rowSoundtrackValue, rowSoundtrackStep, host);
            lobbyPageLine(out, &n, LOBBY_LINE_RULES, "Rules", GEVR_LOBBY_RULES);
            return n;
        case GEVR_LOBBY_RULES:
            lobbySetupLines(out, &n, slot, page);
            if (host && lobbyBallots() && !netVoteRequested())
            {
                l = lobbyLine(out, &n, LOBBY_LINE_ASK_VOTES, "Ask for Votes Now", NULL, NULL, !lobbyStarting());
                l->act = lobbyAskVotes;
            }
            lobbyWatchRows(out, &n, slot, s_funRows, sizeof(s_funRows) / sizeof(s_funRows[0]), LOBBY_LINE_ROW, fun);
            lobbyWatchRows(out, &n, slot, s_pauseRows, sizeof(s_pauseRows) / sizeof(s_pauseRows[0]), LOBBY_LINE_ROW + 20, talk);
            return n;
        case GEVR_LOBBY_YOU:
            lobbySetupLines(out, &n, slot, page);
            /* after the character, where GoldenEye has it */
            l = lobbyLine(out, &n, GEVR_SETUP_HEALTH, "Health:", rowMyHealthValue, netSlotHandicapEditable(slot) ? rowMyHealthStep : NULL,
                          netSlotHandicapEditable(slot));
            l->s.open = SETUP_OPEN_HANDICAP;
            if (n > 2)
            {
                GevrLobbyLine health = *l;

                for (i = n - 1; i > 1; i--) out[i] = out[i - 1];
                out[1] = health;
            }
            if (host && netPlayerIsPermanentSpectator(slot))
                lobbyLine(out, &n, LOBBY_LINE_PLAY, "Play Next Round:", lobbyPlayValue, lobbyPlayStep, 1)->hint = "{A}: Play again, if there is a place";
            if (seated)
            {
                lobbyLine(out, &n, LOBBY_LINE_FAV_MAP, "Favorite Map:", lobbyFavMapValue, rowFavMapStep, 1)->hint = "{A}: Keep this map for Shuffle and Playlist";
                lobbyLine(out, &n, LOBBY_LINE_FAV_WEAPONS, "Favorite Guns:", lobbyFavSetValue, rowFavSetStep, 1)->hint = "{A}: Keep these guns for Shuffle and Playlist";
                lobbyPageLine(out, &n, LOBBY_LINE_SOUND, "Sound", GEVR_LOBBY_SOUND);
            }
            return n;
        case GEVR_LOBBY_SOUND:
            lobbyWatchRows(out, &n, slot, s_pauseRows, sizeof(s_pauseRows) / sizeof(s_pauseRows[0]), LOBBY_LINE_ROW + 20, sound);
            lobbyLine(out, &n, LOBBY_LINE_MIC, "Microphone:", rowMicValue, lobbyMicStep, 1);
            lobbyLine(out, &n, LOBBY_LINE_TALK, "Talk:", lobbyTalkValue, lobbyTalkStep, 1)->hint = "{A}: Always on, held, or pressed once";
            lobbyLine(out, &n, LOBBY_LINE_MUTE_OTHERS, "Mute Everyone:", lobbyMuteOthersValue, lobbyMuteOthersStep, 1);
            return n;
        case GEVR_LOBBY_PLAYER:
        {
            /* what A does (GEVR_PLAYER_*) */
            static const struct { s16 id; s8 page; void (*act)(s32); } does[] = {
                { LOBBY_LINE_SAYS, -1, NULL }, { LOBBY_LINE_FRIEND, -1, lobbyFriend },
                { LOBBY_LINE_BOT_CHARACTER, -1, lobbyBotCharacter }, { LOBBY_LINE_KICK, GEVR_LOBBY_KICK, NULL },
            };
            GevrPlayerLine has[GEVR_PLAYER_LINES];
            const s32 count = gevrLobbyPlayerLines(who, seated, host, has, first);

            for (i = 0; i < count; i++)
            {
                const s32 d = has[i].does;

                l = lobbyLine(out, &n, does[d].id + (d == GEVR_PLAYER_SAYS ? i : 0), has[i].label, NULL, NULL, has[i].usable);
                snprintf(l->s.value, sizeof(l->s.value), "%s", has[i].value);
                l->hint = has[i].hint;
                l->page = has[i].usable ? does[d].page : -1;
                l->act = does[d].act;
            }
            return n;
        }
        case GEVR_LOBBY_KICK:
            l = lobbyLine(out, &n, LOBBY_LINE_YES, "Kick", NULL, NULL, 1);
            l->act = lobbyKick;
            l = lobbyLine(out, &n, LOBBY_LINE_NO, "Keep Playing", NULL, NULL, 1);
            l->act = lobbyKeep;
            return n;
        case GEVR_LOBBY_LEAVE:
            l = lobbyLine(out, &n, LOBBY_LINE_YES, "Leave", NULL, NULL, 1);
            l->act = lobbyLeave;
            l = lobbyLine(out, &n, LOBBY_LINE_NO, "Stay", NULL, NULL, 1);
            l->act = lobbyKeep;
            return n;
        default:
        {
            GevrSetupLine rows[SETUP_LINES];
            const s32 sheet = page == GEVR_LOBBY_SCENARIO ? SETUP_SHEET_SCENARIO : page == GEVR_LOBBY_CUSTOM ? SETUP_SHEET_CUSTOM
                              : page == GEVR_LOBBY_BOTS ? SETUP_SHEET_BOTS : SETUP_SHEET_LOADOUT;
            const s32 count = gevrSetupLines(slot, sheet, rows);

            for (i = 0; i < count; i++)
            {
                l = lobbyLine(out, &n, rows[i].id, "", NULL, NULL, 0);
                l->s = rows[i];
                if (page == GEVR_LOBBY_SCENARIO && rows[i].id == gevrNetConfigGet(CFG_SCENARIO)) snprintf(l->s.value, sizeof(l->s.value), "*");
            }
            return n;
        }
    }
}

/* ---- a page, and the way between them ---- */

static void lobbyGo(s32 slot, s32 page)
{
    static const char *const names[GEVR_LOBBY_PAGE_COUNT] = { "Lobby", "Match", "Rules", "You", "Sound", "Player", "Kick", "Leave", "Scenario", "Custom", "Bots", "Loadout" };

    s_lobbyView[slot].page = page;
    /* a question comes up on its No; a list on what is chosen */
    if (page == GEVR_LOBBY_KICK || page == GEVR_LOBBY_LEAVE) s_lobbyView[slot].line[page] = LOBBY_LINE_NO;
    if (page == GEVR_LOBBY_SCENARIO) s_lobbyView[slot].line[page] = gevrNetConfigGet(CFG_SCENARIO);
    if (page == GEVR_LOBBY_PLAYER) s_lobbyView[slot].line[page] = s_lobbyView[slot].at[page] = -1;
    s_setupArmed[slot] = 0;   /* the press that opened it is not the next choice */
    frontPanelPadReset(slot);
    frontPointerHold(slot);
    sysLogPrintf(LOG_NOTE, "lobby: slot %d on %s", (int)slot, names[page]);
}

/* the cursor's place among the page's lines (count: the START tab); a line gone, the one now in its place */
static s32 lobbyCursor(s32 slot, const GevrLobbyLine *l, s32 count, s32 first, s32 tab)
{
    const s32 page = s_lobbyView[slot].page;
    s32 at = s_lobbyView[slot].at[page];
    s32 i;

    if (tab && s_lobbyView[slot].line[page] == LOBBY_LINE_START) return count;
    for (i = first; i < count; i++)
    {
        if (l[i].s.id == s_lobbyView[slot].line[page]) return i;
    }
    if (at >= count) at = count - 1;
    return at < first ? first : at;
}

static void lobbyKeepCursor(s32 slot, const GevrLobbyLine *l, s32 count, s32 cursor)
{
    const s32 page = s_lobbyView[slot].page;

    s_lobbyView[slot].at[page] = cursor;
    s_lobbyView[slot].line[page] = cursor < count ? l[cursor].s.id : LOBBY_LINE_START;
}

/* a line of the page as front.h's number: a player's is that player's */
static u32 lobbyLineKey(s32 page, const GevrLobbyLine *l)
{
    const u32 key = frontRowsKey(frontRowsKey(0, page, NULL), l->s.id, l->s.label);

    return l->s.id >= LOBBY_LINE_PLAYER ? frontRowsKey(key, (s32)netSlotOccupant(l->s.id - LOBBY_LINE_PLAYER), NULL) : key;
}

/* START, the pad's or the tab, is the lobby's on every page of it but its questions */
static s32 lobbyHasTab(s32 page) { return page != GEVR_LOBBY_KICK && page != GEVR_LOBBY_LEAVE; }

static const char *lobbyStartTab(s32 slot, s32 *usable)
{
    if (gevrSetupHostSeat(slot) && lobbyStarting())
    {
        *usable = 1;
        return "CANCEL";
    }
    if (!gevrSetupHostSeat(slot) && !netPlayerIsPermanentSpectator(slot) && netSlotReady(slot))
    {
        *usable = 1;
        return "NOT READY|UNREADY";
    }
    return gevrSetupStartTab(slot, usable);
}

static void lobbyStartPress(s32 slot)
{
    if (gevrSetupHostSeat(slot) && lobbyStarting())
    {
        mpwatchPlayBeep();
        rowReturnStep(0);   /* the lobby's return is its countdown's cancel (net_core.c netHostReturnToLobby) */
        return;
    }
    gevrSetupStartPress(slot);
}

static void lobbyBack(s32 slot)
{
    const s32 parent = gevrLobbyPageParent(s_lobbyView[slot].page);

    mpwatchPlayBeep();
    if (parent >= 0) lobbyGo(slot, parent);
    else if (gevrSetupHostSeat(slot) && lobbyStarting()) rowReturnStep(0);
    else lobbyGo(slot, GEVR_LOBBY_LEAVE);
}

/* A on a line */
static void lobbyChoose(s32 slot, const GevrLobbyLine *l)
{
    if (l->page >= 0)
    {
        if (l->s.id >= LOBBY_LINE_PLAYER)
        {
            s_lobbyView[slot].who = l->s.id - LOBBY_LINE_PLAYER;
            s_lobbyView[slot].occupant = netSlotOccupant(s_lobbyView[slot].who);
        }
        frontPanelChosenSound();
        lobbyGo(slot, l->page);
    }
    else if (l->s.open != SETUP_OPEN_NONE && l->s.open != SETUP_OPEN_ACTION)
    {
        /* one of GoldenEye's own screens; it comes back here */
        if (gevrSetupOpen(slot, &l->s))
        {
            frontPanelChosenSound();
            frontPointerHold(slot);
        }
        else mpwatchPlayBeep();
    }
    else if (!l->s.editable) mpwatchPlayBeep();
    else if (l->act != NULL)
    {
        frontPanelChosenSound();
        s_setupArmed[slot] = 0;
        l->act(slot);
    }
    else if (s_lobbyView[slot].page == GEVR_LOBBY_SCENARIO)
    {
        gevrNetConfigSet(CFG_SCENARIO, l->s.id);
        frontPanelChosenSound();
        lobbyGo(slot, GEVR_LOBBY_MATCH);
    }
    else
    {
        if (l->s.step != NULL) l->s.step(1);   /* a value forward, as the folder's A does */
        mpwatchPlayBeep();
    }
}

static void lobbyPageTick(s32 slot)
{
    GevrLobbyLine lines[LOBBY_LINES];
    GevrSetupInput in;
    s32 page = s_lobbyView[slot].page;
    s32 count;
    s32 first;
    s32 lit;

    /* the player whose page it is left (another may be in their place); the bots went */
    if ((page == GEVR_LOBBY_PLAYER || page == GEVR_LOBBY_KICK) && (netSlotOccupant(s_lobbyView[slot].who) != s_lobbyView[slot].occupant
                                                                   || (page == GEVR_LOBBY_KICK && !netHostCanKickPlayer(s_lobbyView[slot].who))))
        lobbyGo(slot, page = GEVR_LOBBY_ROOT);
    count = lobbyLines(slot, page, lines, &first);
    if (count == 0)
    {
        lobbyGo(slot, page = gevrLobbyPageParent(page));
        count = lobbyLines(slot, page, lines, &first);
    }
    if (!s_setupArmed[slot])
    {
        if (gevrPanelHeld(slot)) return;
        s_setupArmed[slot] = 1;
        frontPanelPadReset(slot);
    }
    if (lobbyHasTab(page) && joyGetButtonsPressedThisFrame(slot, START_BUTTON))
    {
        lobbyStartPress(slot);
        return;
    }
    in.cursor = lit = lobbyCursor(slot, lines, count, first, lobbyHasTab(page));
    in.first = first;
    in.count = count;
    in.tab = lobbyHasTab(page);
    in.pages = 1;
    frontFolderFor(slot);
    gevrSetupInput(slot, &in);
    frontFolderFor(0);
    if ((in.result > 0 || in.dx != 0) && in.cursor < count
        && frontRowUnseen(slot, in.pointed ? in.cursor : -1, lobbyLineKey(page, &lines[in.cursor])))
    {
        in.cursor = lit;
        in.result = in.dx = 0;
    }
    lobbyKeepCursor(slot, lines, count, in.cursor);
    if (in.dx != 0 && in.cursor < count)
    {
        const GevrLobbyLine *l = &lines[in.cursor];

        if (l->s.editable && l->s.step != NULL) l->s.step(in.dx);
        if (l->s.step != NULL) mpwatchPlayBeep();
    }
    if (in.result < 0) lobbyBack(slot);
    else if (in.result > 0 && in.cursor >= count) lobbyStartPress(slot);
    else if (in.result > 0) lobbyChoose(slot, &lines[in.cursor]);
}

/* ---- the drawing ---- */

/* what is waited for, and who is ready */
static void lobbyStatus(s32 slot, char *b, s32 n)
{
    const s32 host = gevrSetupHostSeat(slot);
    const s32 secs = netCountdownSecondsLeft();
    const char *say;
    char start[48];
    s32 humans = 0;
    const s32 ready = netLobbyReadyCount(&humans);
    s32 usable;

    if (secs > 0)
    {
        snprintf(start, sizeof(start), "The match starts in %d", (int)secs);
        say = start;
    }
    else if (netHostStartRequested())
    {
        /* what the host's START waits on (net_core.c) */
        const s32 wait = host ? netHostStartWaitReason() : NET_START_WAIT_READY;

        say = wait == NET_START_WAIT_TEAMS ? "A team is short or has too many"
              : wait == NET_START_WAIT_LOADING ? "Waiting for players to load"
              : wait == NET_START_WAIT_CLOCKS ? "Waiting for players' connections"
              : host || netSlotReady(slot) ? "Waiting for everyone to be ready" : "The host waits. {START}: Ready";
    }
    else if (host) say = netGetContenderCount() == 1 ? "{START}: Practice on the map" : netRoundRosterReady() ? "{START}: Begin the match" : "{START}: Ask everyone to be ready";
    else if (netPlayerIsPermanentSpectator(slot)) say = netSlotReady(slot) ? "You play if there is a place" : "You are watching";
    else if (netSlotWantsToWatch(slot)) say = "You watch the next match";
    else if (netSlotReady(slot)) say = "Ready. Waiting for the host";
    else
    {
        gevrSetupStartTab(slot, &usable);
        say = usable ? "{START}: Ready" : "Choose a team, then ready up";
    }
    say = gevrHintKeys(slot, say);
    if (humans > 1 && secs <= 0) snprintf(b, n, "%s   %d of %d ready", say, (int)ready, (int)humans);
    else snprintf(b, n, "%s", say);
}

/* the lit line's hint: its own, or what the keys do to it */
static void lobbyHint(s32 slot, char *b, s32 n, const GevrLobbyLine *l)
{
    const char *back = s_lobbyView[slot].page != GEVR_LOBBY_ROOT ? "Back" : gevrSetupHostSeat(slot) && lobbyStarting() ? "Cancel" : "Leave";
    const char *does = l == NULL ? NULL
                       : l->page >= 0 || l->s.open != SETUP_OPEN_NONE ? "Open"
                       : l->act != NULL ? "Choose" : l->s.step != NULL ? "Change" : NULL;   /* a line that is read */
    char say[96];

    if (l != NULL && l->hint != NULL) snprintf(say, sizeof(say), "%s", l->hint);
    else if (l != NULL && !l->s.editable && l->page < 0) snprintf(say, sizeof(say), "%s", "The host sets this");
    else if (does != NULL) snprintf(say, sizeof(say), "{A}: %s   {B}: %s", does, back);
    else snprintf(say, sizeof(say), "{B}: %s", back);
    snprintf(b, n, "%s", gevrHintKeys(slot, say));
}

/* what a page says, once a change (the tests read it: test_lobby_pages_play.py) */
static void lobbyLogPage(s32 slot, const char *title, const GevrLobbyLine *lines, const FrontTableRow *cells, s32 count, s32 cursor,
                         const char *start, const char *status, const char *hint)
{
    static char s_said[MAX_PLAYER_COUNT][768];
    char say[768];
    s32 n = snprintf(say, sizeof(say), "\"%s\"%s%s:", title, start != NULL ? " tab " : "", start != NULL ? start : "");
    s32 i;
    s32 c;

    for (i = 0; i < count && n < (s32)sizeof(say); i++)
    {
        n += snprintf(say + n, sizeof(say) - n, "%s%s%s%s%s", i > 0 ? "; " : " ", i == cursor ? "> " : "", lines[i].s.label,
                      lines[i].s.value[0] ? " " : "", lines[i].s.value);
        for (c = 0; c < FRONT_TABLE_COLS && n < (s32)sizeof(say); c++)
        {
            if (cells[i].cell[c] != NULL && c != g_LobbyTableHead.numbers) n += snprintf(say + n, sizeof(say) - n, "%s%s", c > 0 ? ", " : "", cells[i].cell[c]);
        }
        if (!lines[i].s.editable && n < (s32)sizeof(say)) n += snprintf(say + n, sizeof(say) - n, " (dim)");
    }
    if (n < (s32)sizeof(say)) snprintf(say + n, sizeof(say) - n, "%s | %s | %s", cursor >= count ? "; > the tab" : "", status, hint);
    for (i = 0, c = 0; say[i] != '\0'; i++) if (say[i] != '\n') say[c++] = say[i];     /* the game's own words end their line */
    say[c] = '\0';
    if (!strcmp(say, s_said[slot])) return;
    snprintf(s_said[slot], sizeof(s_said[slot]), "%s", say);
    sysLogPrintf(LOG_NOTE, "lobby: slot %d sees %s", (int)slot, say);
}

/* how many are here, of how many, and who only watches */
static void lobbyTitle(char *b, s32 n)
{
    const s32 watching = netGetSpectatorCount();
    s32 here = 0;
    s32 i;

    for (i = 0; i < MAX_PLAYER_COUNT; i++) here += netLobbySlotConnected(i) != 0;
    if (watching > 0) snprintf(b, n, "Lobby (%d of %d, %d watching)", (int)(here - watching), netGetMaxPlayers(), (int)watching);
    else snprintf(b, n, "Lobby (%d of %d)", (int)here, netGetMaxPlayers());
}

static Gfx *lobbyPageDraw(Gfx *gdl, s32 slot)
{
    static const char *const titles[GEVR_LOBBY_PAGE_COUNT] = {
        [GEVR_LOBBY_ROOT] = "Lobby", [GEVR_LOBBY_MATCH] = "Multiplayer Options", [GEVR_LOBBY_SCENARIO] = "Scenario", [GEVR_LOBBY_RULES] = "Rules",
        [GEVR_LOBBY_YOU] = "Player Options", [GEVR_LOBBY_SOUND] = "Sound",
        [GEVR_LOBBY_LEAVE] = "Leave the Match?", [GEVR_LOBBY_CUSTOM] = "Custom Weapons", [GEVR_LOBBY_BOTS] = "Bots", [GEVR_LOBBY_LOADOUT] = "Your Loadout",
    };
    GevrLobbyLine lines[LOBBY_LINES];
    FrontOptionRow rows[LOBBY_LINES];
    FrontTableRow cells[LOBBY_LINES];
    char pings[MAX_PLAYER_COUNT][12];
    char title[64];
    char status[96];
    char hint[96];
    const char *start = NULL;
    const s32 page = s_lobbyView[slot].page;
    const char *name = netGetSlotName(s_lobbyView[slot].who);
    s32 usable = 1;
    s32 first;
    const s32 count = lobbyLines(slot, page, lines, &first);
    const s32 cursor = lobbyCursor(slot, lines, count, first, lobbyHasTab(page));
    const GevrLobbyLine *lit = cursor < count ? &lines[cursor] : NULL;
    s32 pinned = 0;
    s32 i;

    if (page == GEVR_LOBBY_PLAYER) snprintf(title, sizeof(title), "%s", name != NULL ? name : "Player");
    else if (page == GEVR_LOBBY_KICK) snprintf(title, sizeof(title), "Kick %s?", name != NULL ? name : "Player");
    else if (page == GEVR_LOBBY_ROOT) lobbyTitle(title, sizeof(title));
    else snprintf(title, sizeof(title), "%s", titles[page]);
    if (lobbyHasTab(page)) start = lobbyStartTab(slot, &usable);
    lobbyStatus(slot, status, sizeof(status));
    lobbyHint(slot, hint, sizeof(hint), lit);
    memset(cells, 0, sizeof(cells));
    for (i = 0; i < count; i++)
    {
        const s32 who = lines[i].s.id - LOBBY_LINE_PLAYER;

        rows[i].label = lines[i].s.label;
        rows[i].value = lines[i].s.value;
        rows[i].dim = !lines[i].s.editable;
        rows[i].more = lines[i].page >= 0 || lines[i].s.open != SETUP_OPEN_NONE;
        if (page != GEVR_LOBBY_ROOT) continue;
        if (who < 0)
        {
            pinned++;
            continue;
        }
        gevrLobbyPlayerCells(who, &cells[i], pings[who], sizeof(pings[who]));
    }
    frontRowsBegin(slot);
    for (i = 0; i < count; i++) frontRowDrawn(slot, lobbyLineKey(page, &lines[i]));
    lobbyLogPage(slot, title, lines, cells, count, cursor, start, status, hint);
    if (page == GEVR_LOBBY_ROOT)
    {
        frontFolderInfoAbove(status);
        return frontFolderTableDraw(gdl, title, &g_LobbyTableHead, rows, cells, count, pinned, cursor, start, !usable, hint);
    }
    /* the status over the hint, where the page has the room for both */
    if (count < 10 && (lobbyHasTab(page) || netCountdownSecondsLeft() > 0)) frontFolderInfoAbove(status);
    if (page == GEVR_LOBBY_PLAYER) frontFolderUnnumbered();
    return frontFolderOptionsDraw(gdl, title, rows, count, cursor, start, !usable,
                                  count >= 10 && (page == GEVR_LOBBY_MATCH || netCountdownSecondsLeft() > 0) ? status : hint);
}

/* one of GoldenEye's own screens, or the page */
static Gfx *lobbySeatDraw(Gfx *gdl, s32 slot, const s32 *box)
{
    const s32 grid = gevrStageSelIsOpen(slot);
    const s32 chars = gevrCharSelIsOpen(slot);

    gdl = frontFolderPageBegin(gdl, slot, box, chars ? FRONT_PAPER_BLANK : grid ? FRONT_PAPER_PHOTOS : FRONT_PAPER_PAGE);
    if (chars)
    {
        frontCharSelectOnFolder();
        gdl = frontCharSelectDraw(gdl, slot, netCharacterCount(), 0, 0, viGetX(), viGetY());
    }
    else if (grid)
    {
        frontStageSelectOnFolder();
        gdl = gevrStageSelDraw(gdl, slot);
    }
    else if (gevrHandicapIsOpen(slot))
    {
        FrontHandicapEntry e[MAX_PLAYER_COUNT];
        s32 at;
        const s32 n = gevrHandicapEntries(slot, e, &at);

        gdl = frontFolderHandicapDraw(gdl, e, n, at, gevrHandicapMayChange(slot, s_hcapCursor[slot]) ? gevrHintKeys(slot, "{A}: OK   {B}: Back")
                                      : gevrNetConfigGet(CFG_HANDICAPS) ? "The host set yours" : "The host sets health");
    }
    else if (gevrTeamSelIsOpen(slot))
    {
        FrontTeamEntry e[MAX_PLAYER_COUNT];
        const s32 n = gevrTeamSelEntries(slot, e);
        const s32 scenario = gevrNetConfigGet(CFG_SCENARIO);
        const s32 most = gevrNetConfigGet(CFG_MAX_PLAYERS);
        const s32 pick = s_teamSelPick[slot];
        const s32 closed = pick != netGetSlotTeam(slot) ? gevrTeamSelFull(slot, pick) : NET_SIDE_OK;

        gdl = frontFolderTeamsDraw(gdl, e, n, pick, netTeamCapacity(scenario, most, NET_TEAM_RED), netTeamCapacity(scenario, most, NET_TEAM_BLUE),
                                   closed == NET_SIDE_FULL ? "That team is full" : closed == NET_SIDE_UNEVEN ? "The teams would be uneven"
                                   : gevrTeamSelOver(NET_TEAM_RED) || gevrTeamSelOver(NET_TEAM_BLUE) ? "Too many on a team"
                                   : gevrHintKeys(slot, "{A}: OK   {B}: Back"));
    }
    else gdl = lobbyPageDraw(gdl, slot);
    return frontFolderPageEnd(gdl);
}

/* ---- front.c MENU_MP_LOBBY ---- */

void gevrLobbyStageReset(void)
{
    s32 i;

    memset(s_lobbyView, 0, sizeof(s_lobbyView));
    s_lobbyVoteAsked = 0;
    for (i = 0; i < MAX_PLAYER_COUNT; i++)
    {
        s_lobbySeat[i].on = 0;
        s_lobbySeat[i].mode = MENU_SETUP;
        s_lobbyView[i].line[GEVR_LOBBY_ROOT] = LOBBY_LINE_MATCH;
        s_setupOwed[i] = 0;   /* the match's own openings are not the lobby's */
        s_panelToSetup[i] = 0;
        s_setupArmed[i] = 0;
    }
    /* back in a stage after the lobby: no opening owed for arriving (the lobby was the arrival) */
    s_setupSession = netSessionCount();
    s_setupReturns = netLobbyReturnCount();
    s_setupVote = netVoteRequested();
}

/* a split screen's new player: Select Character first, then the lobby on their own line */
static void lobbyDropIn(s32 slot)
{
    gevrSeatShow(slot, MENU_SETUP);
    lobbyGo(slot, GEVR_LOBBY_ROOT);
    s_lobbyView[slot].line[GEVR_LOBBY_ROOT] = LOBBY_LINE_YOU;
    gevrCharSelOpen(slot, 0);
    if (gevrCharSelIsOpen(slot)) s_panelToSetup[slot] = 1;
}

void gevrLobbyStageTick(void)
{
    const s32 seats = gevrLobbySeatCount();
    s32 asked;
    s32 k;
    s32 i;

    if (!gevrInMatchLobby()) return;
    /* the openings the match would owe on arriving: the lobby was the arrival */
    s_setupSession = netSessionCount();
    s_setupReturns = netLobbyReturnCount();
    for (i = 0; i < MAX_PLAYER_COUNT; i++)
    {
        s_setupOwed[i] = 0;
        if (gevrNetSlotIsLocalHuman(i)) continue;
        s_lobbySeat[i].on = 0;   /* a guest who dropped out */
        s_lobbyView[i].page = GEVR_LOBBY_ROOT;
    }
    asked = netVoteRequested() && !s_lobbyVoteAsked;
    s_lobbyVoteAsked = netVoteRequested();
    for (k = 0; k < seats; k++)
    {
        const s32 slot = netSlotOfLocalSeat(k);

        if (slot < 0 || slot >= MAX_PLAYER_COUNT || !gevrNetSlotIsLocalHuman(slot)) continue;
        s_lobbyActing = slot;
        if (!gevrMenuPanelIsOpen(slot)) gevrSeatShow(slot, MENU_SETUP);
        /* the host asks for the next map's votes, or the party came back from a match to one */
        if (asked && lobbyVoteOwed(slot) && s_lobbyView[slot].page == GEVR_LOBBY_ROOT)
        {
            lobbyGo(slot, GEVR_LOBBY_MATCH);
            s_lobbyView[slot].line[GEVR_LOBBY_MATCH] = GEVR_SETUP_NEXT_MAP;
        }
        if (k == 0 && gevrNativePauseOpen()) s_setupArmed[slot] = 0;   /* Settings and Friends over it */
        else if (!gevrCharSelTick(slot) && !gevrStageSelTick(slot) && !gevrHandicapTick(slot) && !gevrTeamSelTick(slot)) lobbyPageTick(slot);
        s_lobbyActing = -1;
    }
}

Gfx *gevrLobbyStageDraw(Gfx *gdl)
{
    const s32 seats = gevrLobbySeatCount();
    s32 k;

    if (!gevrInMatchLobby()) return gdl;
    for (k = 0; k < seats; k++)
    {
        const s32 slot = netSlotOfLocalSeat(k);
        int box[4];
        const s32 part = gevrLobbyPageBox(k, seats, portNativeAspect(), GE_PAGE_BOX_UNITS, box);

        if (slot < 0 || slot >= MAX_PLAYER_COUNT || !gevrNetSlotIsLocalHuman(slot)) continue;
        s_lobbyActing = slot;
        gdl = lobbySeatDraw(gdl, slot, part ? box : NULL);
        s_lobbyActing = -1;
    }
    return gdl;
}
