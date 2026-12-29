/* The in-match Multiplayer Options folder's rows (src/game/gevr_mpoptions.c), as built: driven by
 * test_mp_options_rows.py. */
#include <stdio.h>
#include <string.h>
#include "gevr_mpoptions.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); failures++; } } while (0)

static unsigned char ids[GEVR_SETUP_ROW_COUNT], hostonly[GEVR_SETUP_ROW_COUNT];
static int n;

static int at(int id)
{
    for (int i = 0; i < n; i++) if (ids[i] == id) return i;
    return -1;
}
static int has(int id) { return at(id) >= 0; }

static GevrSetupState dm(int host)
{
    GevrSetupState s;
    memset(&s, 0, sizeof(s));
    s.mode = GEVR_SETUP_MODE_DEATHMATCH;
    s.host = (unsigned char)host;
    return s;
}

int main(void)
{
    GevrSetupState s;

    /* the host in a free-for-all warmup: the original folder's rows first, in its order */
    s = dm(1);
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(n > 0 && ids[0] == GEVR_SETUP_PLAYERS && ids[1] == GEVR_SETUP_SCENARIO && ids[2] == GEVR_SETUP_LEVEL &&
          ids[3] == GEVR_SETUP_LENGTH && ids[4] == GEVR_SETUP_WEAPONS && ids[5] == GEVR_SETUP_CHARACTER &&
          ids[6] == GEVR_SETUP_HEALTH, "the folder's own order: Players, Scenario, Level, Game Length, Weapons, Characters, Health");
    CHECK(has(GEVR_SETUP_BOTS) && has(GEVR_SETUP_NEXT_ROUND) && has(GEVR_SETUP_DUAL_WIELD) && has(GEVR_SETUP_LOADOUTS) &&
          has(GEVR_SETUP_HANDICAPS) && has(GEVR_SETUP_FACES) && has(GEVR_SETUP_FULL_MENU), "the host's rules and the full menu");
    CHECK(!has(GEVR_SETUP_TEAMS) && !has(GEVR_SETUP_FRIENDLY_FIRE) && !has(GEVR_SETUP_NEXT_MAP) && !has(GEVR_SETUP_NEXT_WEAPONS) &&
          !has(GEVR_SETUP_CUSTOM) && !has(GEVR_SETUP_LOADOUT) && !has(GEVR_SETUP_RETURN) && !has(GEVR_SETUP_DROP_OUT),
          "no teams, votes, custom guns, own loadout, return or drop out unless they apply");
    for (int i = 0; i < n; i++)
    {
        const int id = ids[i];
        const int own = id == GEVR_SETUP_CHARACTER || id == GEVR_SETUP_HEALTH || id == GEVR_SETUP_TEAMS ||
                        id == GEVR_SETUP_LOADOUT || id == GEVR_SETUP_NEXT_MAP || id == GEVR_SETUP_NEXT_WEAPONS ||
                        id == GEVR_SETUP_DROP_OUT || id == GEVR_SETUP_FULL_MENU;
        CHECK(hostonly[i] == !own, "row %d: %s", id, own ? "anyone's" : "the host's");
    }
    for (int i = 0; i < n; i++) for (int k = i + 1; k < n; k++) CHECK(ids[i] != ids[k], "row %d twice", ids[i]);

    /* a joiner sees the host's rows (dimmed: hostonly), no bots, no return */
    s = dm(0);
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(has(GEVR_SETUP_PLAYERS) && hostonly[at(GEVR_SETUP_PLAYERS)] && has(GEVR_SETUP_SCENARIO) && hostonly[at(GEVR_SETUP_SCENARIO)],
          "a joiner sees the host's rows, read-only");
    CHECK(!has(GEVR_SETUP_BOTS) && has(GEVR_SETUP_CHARACTER) && !hostonly[at(GEVR_SETUP_CHARACTER)], "no bots; their own character");
    s.can_return = 1;
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(!has(GEVR_SETUP_RETURN), "RETURN TO LOBBY is the host's alone");

    /* Capture the Flag and Search and Destroy: teams of any size, so the match's is still chosen */
    s = dm(1);
    s.teams = 1;
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(ids[0] == GEVR_SETUP_PLAYERS && has(GEVR_SETUP_TEAMS) && has(GEVR_SETUP_FRIENDLY_FIRE), "teams of any size: Players too");

    /* a team scenario: its own size, teams, friendly fire */
    s = dm(1);
    s.teams = 1;
    s.fixed_size = 1;
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(!has(GEVR_SETUP_PLAYERS) && has(GEVR_SETUP_TEAMS) && !hostonly[at(GEVR_SETUP_TEAMS)] && has(GEVR_SETUP_FRIENDLY_FIRE) &&
          hostonly[at(GEVR_SETUP_FRIENDLY_FIRE)], "teams: no player count, the Teams screen, friendly fire");
    CHECK(at(GEVR_SETUP_TEAMS) > at(GEVR_SETUP_HEALTH), "Teams after Health");

    /* the vote: everyone's map and weapons in place of the host's */
    s = dm(1);
    s.voting = 1;
    s.custom = 1;
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(!has(GEVR_SETUP_LEVEL) && has(GEVR_SETUP_NEXT_MAP) && at(GEVR_SETUP_NEXT_MAP) == at(GEVR_SETUP_SCENARIO) + 1 &&
          !hostonly[at(GEVR_SETUP_NEXT_MAP)], "voting: NEXT MAP where LEVEL was, anyone's");
    CHECK(!has(GEVR_SETUP_WEAPONS) && !has(GEVR_SETUP_CUSTOM) && has(GEVR_SETUP_NEXT_WEAPONS), "voting: NEXT WEAPONS");
    /* the lobby's pages have room for both: the host's map and guns are what is played without a vote */
    s.lobby = 1;
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(has(GEVR_SETUP_LEVEL) && hostonly[at(GEVR_SETUP_LEVEL)] && at(GEVR_SETUP_NEXT_MAP) == at(GEVR_SETUP_LEVEL) + 1 &&
          !hostonly[at(GEVR_SETUP_NEXT_MAP)], "voting in the lobby: the host's Level, then everyone's vote");
    CHECK(has(GEVR_SETUP_WEAPONS) && has(GEVR_SETUP_CUSTOM) && at(GEVR_SETUP_NEXT_WEAPONS) == at(GEVR_SETUP_CUSTOM) + 1, "and the guns");
    s.voting = 0;
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(has(GEVR_SETUP_LEVEL) && !has(GEVR_SETUP_NEXT_MAP) && !has(GEVR_SETUP_NEXT_WEAPONS), "the lobby without votes has none");

    /* scenario rules: the golden gun has its own weapons, YOLT no length; the custom set its sheet */
    s = dm(1);
    s.own_weapons = 1;
    s.yolt = 1;
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(!has(GEVR_SETUP_WEAPONS) && !has(GEVR_SETUP_NEXT_WEAPONS) && !has(GEVR_SETUP_LENGTH), "golden gun / YOLT");
    s = dm(1);
    s.custom = 1;
    s.loadouts = 1;
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(at(GEVR_SETUP_CUSTOM) == at(GEVR_SETUP_WEAPONS) + 1 && has(GEVR_SETUP_LOADOUT) &&
          at(GEVR_SETUP_LOADOUT) == at(GEVR_SETUP_LOADOUTS) + 1, "the custom set's sheet after Weapons, the own loadout after Loadouts");

    /* a round in progress: no bots; the host may return to the lobby */
    s = dm(1);
    s.playing = 1;
    s.can_return = 1;
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(!has(GEVR_SETUP_BOTS) && has(GEVR_SETUP_RETURN) && ids[n - 1] == GEVR_SETUP_FULL_MENU && ids[n - 2] == GEVR_SETUP_RETURN,
          "in a round: no bots, RETURN TO LOBBY before the full menu");

    /* split screen: the guest drops out (no full menu), the first seat keeps the full menu */
    s = dm(0);
    s.split = 1;
    s.guest = 1;
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(has(GEVR_SETUP_DROP_OUT) && !has(GEVR_SETUP_FULL_MENU) && ids[n - 1] == GEVR_SETUP_DROP_OUT, "a guest: DROP OUT last");
    s.guest = 0;
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(!has(GEVR_SETUP_DROP_OUT) && has(GEVR_SETUP_FULL_MENU), "the first seat: FULL MENU");

    /* a dedicated server's player is never the host: every host row read-only */
    s = dm(0);
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    for (int i = 0; i < n; i++) CHECK(ids[i] != GEVR_SETUP_BOTS && ids[i] != GEVR_SETUP_RETURN, "a dedicated server's player");

    /* no folder for co-op (its own menus) */
    s = dm(1);
    s.mode = GEVR_SETUP_MODE_COOP;
    CHECK(gevrMpOptionsRowSet(&s, ids, hostonly) == 0, "co-op: no folder");
    CHECK(gevrMpOptionsRowSet(NULL, ids, hostonly) == 0, "no state");

    /* Horde: the run's map, first wave, friendly fire, drop weapon, faces and AI ally (the host's), the character, then the way out */
    s = dm(1);
    s.mode = GEVR_SETUP_MODE_HORDE;
    s.ally = 1;
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(n == 8 && ids[0] == GEVR_SETUP_HORDE_MAP && ids[1] == GEVR_SETUP_STARTING_WAVE && ids[2] == GEVR_SETUP_FRIENDLY_FIRE &&
          ids[3] == GEVR_SETUP_DROP_WEAPON && ids[4] == GEVR_SETUP_FACES && ids[5] == GEVR_SETUP_AI_ALLY && ids[6] == GEVR_SETUP_CHARACTER && ids[7] == GEVR_SETUP_FULL_MENU,
          "Horde: Map, Starting Wave, Friendly Fire, Drop Weapon, Faces, AI Ally, Character, Full Menu (%d rows)", n);
    for (int i = 0; i < 6; i++) CHECK(hostonly[i], "Horde: row %d is the host's", ids[i]);
    CHECK(!hostonly[6] && !hostonly[7], "Horde: the character and the full menu are anyone's");
    CHECK(!has(GEVR_SETUP_HEALTH) && !has(GEVR_SETUP_HANDICAPS) && !has(GEVR_SETUP_TEAMS) && !has(GEVR_SETUP_BOTS) &&
          !has(GEVR_SETUP_LEVEL) && !has(GEVR_SETUP_RETURN), "Horde: no handicaps, teams, bots, deathmatch map or return");
    s.ally = 0;
    s.host = 0;
    s.split = 1;
    s.guest = 1;
    s.playing = 1;
    s.teams = 1;
    s.voting = 1;
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(n == 7 && !has(GEVR_SETUP_AI_ALLY) && hostonly[at(GEVR_SETUP_HORDE_MAP)] && ids[n - 1] == GEVR_SETUP_DROP_OUT &&
          !has(GEVR_SETUP_FULL_MENU) && !has(GEVR_SETUP_NEXT_MAP), "Horde, a guest: no ally offered, the host's rows read-only, DROP OUT");

    /* a player's Watch Next Round: their own row, the host's seat too (#396), never a split screen's */
    s = dm(0);
    s.watch = 1;
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(has(GEVR_SETUP_WATCH) && !hostonly[at(GEVR_SETUP_WATCH)], "a player may ask to watch from the next round");
    s.host = 1;
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(has(GEVR_SETUP_WATCH) && !hostonly[at(GEVR_SETUP_WATCH)], "the host's seat may watch a round too (#396)");
    s.host = 0;
    s.split = 1;
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(!has(GEVR_SETUP_WATCH), "a split screen watches only by leaving");
    s = dm(0);
    n = gevrMpOptionsRowSet(&s, ids, hostonly);
    CHECK(!has(GEVR_SETUP_WATCH), "no row unless the seat may ask");

    /* every combination stays within the table and lists no row twice */
    for (int bits = 0; bits < (1 << 12); bits++)
    {
        s = dm(bits & 1);
        s.playing = (bits >> 1) & 1; s.teams = (bits >> 2) & 1; s.voting = (bits >> 3) & 1; s.own_weapons = (bits >> 4) & 1;
        s.yolt = (bits >> 5) & 1; s.custom = (bits >> 6) & 1; s.loadouts = (bits >> 7) & 1; s.can_return = (bits >> 8) & 1;
        s.split = s.guest = (bits >> 9) & 1;
        s.fixed_size = (bits >> 10) & 1; s.lobby = (bits >> 11) & 1;
        n = gevrMpOptionsRowSet(&s, ids, hostonly);
        CHECK(n > 0 && n <= GEVR_SETUP_ROW_COUNT, "combination %d: %d rows", bits, n);
        for (int i = 0; i < n; i++) for (int k = i + 1; k < n; k++) CHECK(ids[i] != ids[k], "combination %d: row %d twice", bits, ids[i]);
        CHECK(has(GEVR_SETUP_CHARACTER) && has(GEVR_SETUP_HEALTH) && has(GEVR_SETUP_SCENARIO), "combination %d: the folder's core", bits);
        /* the pre-match lobby shows every row on one of its pages, but the three it has as something else */
        for (int i = 0; i < n; i++)
        {
            const int page = gevrLobbyRowPage(ids[i]);
            const int other = ids[i] == GEVR_SETUP_DROP_OUT || ids[i] == GEVR_SETUP_RETURN || ids[i] == GEVR_SETUP_FULL_MENU;
            CHECK(other ? page == -1 : page == GEVR_LOBBY_MATCH || page == GEVR_LOBBY_RULES || page == GEVR_LOBBY_YOU,
                  "combination %d: row %d is on no page of the lobby (%d)", bits, ids[i], page);
            if (page == GEVR_LOBBY_YOU) CHECK(!hostonly[i], "combination %d: row %d, the host's, is with a player's own", bits, ids[i]);
        }
    }

    /* PREVIOUS from every page of it leads back to the first, whose own asks to leave */
    for (int page = 0; page < GEVR_LOBBY_PAGE_COUNT; page++)
    {
        int at_page = page, steps = 0;
        while (gevrLobbyPageParent(at_page) >= 0 && steps++ < GEVR_LOBBY_PAGE_COUNT) at_page = gevrLobbyPageParent(at_page);
        CHECK(at_page == GEVR_LOBBY_ROOT, "page %d leads back to %d, not the first", page, at_page);
    }

    /* each local player's page: 4:3, in the screen, over no other's, and as large as that lets it be */
    {
        static const float shapes[] = { 4.0f / 3.0f, 16.0f / 10.0f, 16.0f / 9.0f, 19.5f / 9.0f, 21.0f / 9.0f, 32.0f / 9.0f };
        int box[4][4];
        CHECK(!gevrLobbyPageBox(0, 1, 16.0f / 9.0f, 3600, box[0]) && box[0][2] == 3600 && box[0][3] == 3600, "one player: the whole screen");
        for (int a = 0; a < 6; a++) for (int players = 2; players <= 4; players++)
        {
            for (int k = 0; k < players; k++)
            {
                const int *b = box[k];
                float shape;
                CHECK(gevrLobbyPageBox(k, players, shapes[a], 3600, box[k]), "a part of the screen");
                shape = shapes[a] * b[2] / b[3];
                CHECK(shape > 1.32f && shape < 1.35f, "%d of %d at %.2f: the page is %.3f wide for its height", k + 1, players, shapes[a], shape);
                CHECK(b[0] >= 0 && b[1] >= 0 && b[0] + b[2] <= 3600 && b[1] + b[3] <= 3600, "%d of %d at %.2f: off the screen", k + 1, players, shapes[a]);
                CHECK(b[2] >= 1799 || b[3] >= (players > 2 ? 1799 : 3599), "%d of %d at %.2f: smaller than it could be", k + 1, players, shapes[a]);
                for (int j = 0; j < k; j++)
                    CHECK(box[j][0] + box[j][2] <= b[0] || b[0] + b[2] <= box[j][0] || box[j][1] + box[j][3] <= b[1] || b[1] + b[3] <= box[j][1],
                          "%d of %d at %.2f: over player %d's", k + 1, players, shapes[a], j + 1);
            }
        }
    }

    if (failures) { printf("%d failures\n", failures); return 1; }
    printf("PASS: the Multiplayer Options folder's rows per mode, seat, phase, scenario and vote; each on a page of the pre-match lobby; the players' pages 4:3 beside each other\n");
    return 0;
}
