/*
 * The achievement rules (port/src/gevr_achievements.c) alone: the list, the
 * campaign from a save and from a completed mission, multiplayer progress,
 * the ini's lines and their merge, the toasts. port/tests/test_achievements.py.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gevr_achievements.h"
#include "gevr_achievements_card.h"

static int s_fail;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); s_fail = 1; } } while (0)

static int s_saves;
static void countSave(void) { s_saves++; }
static long long s_now = 1765000000;
static long long clock_(void) { return s_now; }

static int unlocked(const char *key)
{
    int i;

    for (i = 0; i < gevrAchCount(); i++) {
        if (strcmp(gevrAchDef(i)->key, key) == 0) {
            return gevrAchUnlockedAt(i) != 0;
        }
    }
    fprintf(stderr, "no achievement %s\n", key);
    s_fail = 1;
    return 0;
}

static int idx(const char *key)
{
    int i;

    for (i = 0; i < gevrAchCount(); i++) {
        if (strcmp(gevrAchDef(i)->key, key) == 0) {
            return i;
        }
    }
    return -1;
}

/* the ini, as text */
static char s_ini[8192];
static void emit(void *ctx, const char *line)
{
    (void) ctx;
    strcat(s_ini, line);
    strcat(s_ini, "\n");
}
static void writeIni(void)
{
    s_ini[0] = '\0';
    gevrAchIniWrite(emit, NULL);
}
static void readIni(const char *text)
{
    char buf[8192], *line, *next;

    snprintf(buf, sizeof(buf), "%s", text);
    for (line = buf; line && *line; line = next) {   /* no strtok_r: MinGW's C runtime lacks it */
        next = strchr(line, '\n');
        if (next) {
            *next++ = '\0';
        }
        if (*line) {
            CHECK(gevrAchIniRead(line));
        }
    }
}

static void testList(void)
{
    int i, j, kinds[6] = { 0 };

    /* the Xbox release's 55, then the VR extras */
    for (i = 0; i < gevrAchCount(); i++) {
        const GevrAchDef *d = gevrAchDef(i);

        CHECK(d->key && *d->key && d->name && *d->name && d->desc && *d->desc);
        CHECK(strlen(d->key) < 40);
        CHECK(strchr(d->key, '=') == NULL && strchr(d->key, ' ') == NULL);
        kinds[d->kind]++;
        for (j = 0; j < i; j++) {
            CHECK(strcmp(d->key, gevrAchDef(j)->key) != 0);
            CHECK(strcmp(d->name, gevrAchDef(j)->name) != 0);
        }
        CHECK(gevrAchFind(d->kind, d->arg) == i);
        CHECK(((d->flags & GEVR_ACH_VRONLY) != 0) == (d->kind == GEVR_ACH_VR));
    }
    CHECK(kinds[GEVR_ACH_MISSION] == 20);
    CHECK(kinds[GEVR_ACH_STORY] == 3);
    CHECK(kinds[GEVR_ACH_CHEAT] + kinds[GEVR_ACH_GOLDENGUN] == 21);
    CHECK(kinds[GEVR_ACH_MP] == 11);
    CHECK(gevrAchCount() - kinds[GEVR_ACH_VR] == 55);
    CHECK(gevrAchDef(-1) == NULL && gevrAchDef(gevrAchCount()) == NULL);
}

static void testFromSave(void)
{
    GevrAchSave s;
    int m;

    gevrAchReset();
    memset(&s, 0, sizeof(s));
    CHECK(gevrAchFromSave(&s) == 0);
    CHECK(s_saves == 0);

    /* Dam on 00 Agent: the save marks Secret Agent and Agent too */
    s.completed[0][0] = s.completed[0][1] = s.completed[0][2] = 1;
    s.cheat[1] = 1;   /* Facility's cheat: Invincibility */
    CHECK(gevrAchFromSave(&s) == 2);
    CHECK(unlocked("m.dam") && unlocked("c.invincible") && !unlocked("m.facility"));
    CHECK(s_saves == 1);
    CHECK(gevrAchFromSave(&s) == 0);   /* nothing new: no save */
    CHECK(s_saves == 1);

    /* the story on Secret Agent: Agent's too, not 00's */
    for (m = 0; m < GEVR_ACH_STORY_MISSIONS; m++) {
        s.completed[m][0] = s.completed[m][1] = 1;
    }
    gevrAchFromSave(&s);
    CHECK(unlocked("story.agent") && unlocked("story.secret") && !unlocked("story.00"));
    CHECK(!unlocked("m.aztec") && !unlocked("c.goldengun"));

    /* Egyptian completed: its mission and the Golden Gun */
    s.completed[19][2] = 1;
    gevrAchFromSave(&s);
    CHECK(unlocked("m.egypt") && unlocked("c.goldengun") && !unlocked("c.allguns"));

    /* no toast each: one summary of how many */
    CHECK(gevrAchToastNext() == -1);
    CHECK(gevrAchToastCredited() == gevrAchUnlockedCount());
    CHECK(gevrAchToastCredited() == 0);
    /* play after it toasts again */
    gevrAchVrFeat(GEVR_ACH_VR_MELEE);
    CHECK(gevrAchToastNext() == idx("vr.melee"));
}

static void testMissionComplete(void)
{
    GevrAchSave s;
    int m;

    gevrAchReset();
    s_saves = 0;
    memset(&s, 0, sizeof(s));
    s.completed[3][1] = s.completed[3][0] = 1;
    gevrAchMissionComplete(&s, 3, 1, 0);
    CHECK(unlocked("m.surface1") && !unlocked("c.2xgl"));
    CHECK(s_saves == 1);
    gevrAchMissionComplete(&s, 3, 1, 1);
    CHECK(unlocked("c.2xgl"));
    CHECK(s_saves == 2);
    gevrAchMissionComplete(&s, 3, 1, 1);   /* again: nothing new, nothing saved */
    CHECK(s_saves == 2);

    /* Cradle on 00 Agent finishing the story on 00 (and so on the easier ones) */
    for (m = 0; m < GEVR_ACH_STORY_MISSIONS; m++) {
        s.completed[m][0] = s.completed[m][1] = s.completed[m][2] = 1;
    }
    gevrAchMissionComplete(&s, 17, 2, 0);
    CHECK(unlocked("story.00") && unlocked("story.secret") && unlocked("story.agent"));

    /* an Agent completion never gives a harder story */
    gevrAchReset();
    memset(&s, 0, sizeof(s));
    for (m = 0; m < GEVR_ACH_STORY_MISSIONS; m++) {
        s.completed[m][0] = 1;
    }
    gevrAchMissionComplete(&s, 17, 0, 0);
    CHECK(unlocked("story.agent") && !unlocked("story.secret"));

    gevrAchMissionComplete(&s, 19, 2, 0);
    CHECK(unlocked("c.goldengun") && unlocked("m.egypt"));

    /* out of range: nothing */
    gevrAchReset();
    gevrAchMissionComplete(&s, 20, 0, 1);
    gevrAchMissionComplete(&s, 0, 3, 1);
    gevrAchMissionComplete(&s, -1, 0, 1);
    CHECK(gevrAchUnlockedCount() == 0);
}

static GevrAchMatch match(int map, int scenario, int weapons)
{
    GevrAchMatch m;

    memset(&m, 0, sizeof(m));
    m.map = map;
    m.mapCount = 3;
    m.scenario = scenario;
    m.scenarioCount = 2;
    m.weaponSet = weapons;
    m.weaponSetCount = 2;
    return m;
}

static void testMultiplayer(void)
{
    GevrAchMatch m;
    int have, need, i;

    gevrAchReset();
    m = match(0, 0, 0);
    m.kills = 60;
    gevrAchMatchEnd(&m);
    gevrAchProgress(idx("mp.maps"), &have, &need);
    CHECK(have == 1 && need == 3);
    m = match(1, 1, 1);
    m.kills = 39;
    gevrAchMatchEnd(&m);
    CHECK(unlocked("mp.scenarios") && unlocked("mp.weapons") && !unlocked("mp.maps"));
    CHECK(!unlocked("mp.kills"));
    gevrAchProgress(idx("mp.kills"), &have, &need);
    CHECK(have == 99 && need == 100);
    m = match(1, 1, 1);
    m.kills = 1;
    gevrAchMatchEnd(&m);
    CHECK(unlocked("mp.kills") && !unlocked("mp.maps"));
    m = match(2, 0, 0);
    gevrAchMatchEnd(&m);
    CHECK(unlocked("mp.maps"));

    /* five in a row; a break starts the count again */
    CHECK(!unlocked("mp.streak"));
    gevrAchMatchStreakBreak();
    for (i = 0; i < 4; i++) {
        m = match(0, 0, 0);
        gevrAchMatchEnd(&m);
    }
    CHECK(!unlocked("mp.streak"));
    gevrAchMatchStreakBreak();
    for (i = 0; i < 5; i++) {
        m = match(0, 0, 0);
        gevrAchMatchEnd(&m);
    }
    CHECK(unlocked("mp.streak"));
    CHECK(unlocked("mp.matches"));   /* 4 + 4 + 5 = 13 */

    /* the special matches, only together */
    gevrAchReset();
    m = match(0, 0, 0);
    m.complex = 1;
    m.slappersOnly = 1;
    gevrAchMatchEnd(&m);
    CHECK(!unlocked("mp.slappers") && !unlocked("mp.mines"));
    m.licenceToKill = 1;
    gevrAchMatchEnd(&m);
    CHECK(unlocked("mp.slappers"));
    m.slappersOnly = 0;
    m.remoteMines = 1;
    m.complex = 0;
    gevrAchMatchEnd(&m);
    CHECK(!unlocked("mp.mines"));
    m.complex = 1;
    m.oddjob = 1;
    m.mostHarmless = 1;
    gevrAchMatchEnd(&m);
    CHECK(unlocked("mp.mines") && unlocked("mp.oddjob") && unlocked("mp.harmless"));

    gevrAchMpKill(0);
    CHECK(!unlocked("mp.unarmed"));
    gevrAchMpKill(1);
    CHECK(unlocked("mp.unarmed"));

    /* indexes past the sets' room are ignored, not written past */
    m = match(GEVR_ACH_MP_SET_MAX + 5, -1, 99);
    m.mapCount = GEVR_ACH_MP_SET_MAX + 9;
    gevrAchMatchEnd(&m);
}

static void testIni(void)
{
    GevrAchMatch m;
    int have, need;
    char deviceA[8192];

    gevrAchReset();
    s_now = 1765000100;
    gevrAchVrFeat(GEVR_ACH_VR_DISARM);
    m = match(2, 1, 0);
    m.kills = 7;
    gevrAchMatchEnd(&m);
    gevrAchSetScanned();
    writeIni();
    CHECK(strstr(s_ini, "AchScanned=1\n") != NULL);
    CHECK(strstr(s_ini, "Ach.vr.disarm=1765000100\n") != NULL);
    CHECK(strstr(s_ini, "AchP.kills=7\n") != NULL);
    CHECK(strstr(s_ini, "AchP.matches=1\n") != NULL);
    CHECK(strstr(s_ini, "AchP.map.2=1\n") != NULL);
    CHECK(strstr(s_ini, "AchP.mapCount=3\n") != NULL);
    CHECK(strstr(s_ini, "AchP.scenario.1=1\n") != NULL);
    snprintf(deviceA, sizeof(deviceA), "%s", s_ini);

    /* read back: the same */
    gevrAchReset();
    readIni(deviceA);
    CHECK(gevrAchScanned());
    CHECK(gevrAchUnlockedAt(idx("vr.disarm")) == 1765000100);
    gevrAchProgress(idx("mp.maps"), &have, &need);
    CHECK(have == 1 && need == 3);
    writeIni();
    CHECK(strcmp(s_ini, deviceA) == 0);
    CHECK(gevrAchToastNext() == -1);   /* a read is no unlock */

    /* the sync's merge, key by key: another device's lines added to these */
    readIni("Ach.m.dam=1765000050\nAch.vr.disarm=1765000000\nAchP.map.0=1\nAch.from.a.newer.version=1\n");
    CHECK(unlocked("m.dam"));
    CHECK(gevrAchUnlockedAt(idx("vr.disarm")) == 1765000000);   /* the earlier stamp */
    gevrAchProgress(idx("mp.maps"), &have, &need);
    CHECK(have == 2);

    /* not ours, and malformed ones of ours: taken or not, never a crash */
    CHECK(!gevrAchIniRead("FrameRate=90"));
    CHECK(!gevrAchIniRead("Achieve=1"));
    CHECK(gevrAchIniRead("Ach.=5"));
    CHECK(gevrAchIniRead("Ach.m.facility"));
    CHECK(gevrAchIniRead("Ach.m.facility=0"));
    CHECK(gevrAchIniRead("Ach.m.facility=abc"));
    CHECK(gevrAchIniRead("AchP.map.99=1"));
    CHECK(gevrAchIniRead("AchP.map.-3=1"));
    CHECK(gevrAchIniRead("AchP.mapCount=9999"));
    CHECK(gevrAchIniRead("AchP.a.very.long.name.that.does.not.fit.in.the.buffer.at.all.no=1"));
    CHECK(!unlocked("m.facility"));

    /* PR #424 review: a set's index must be a whole number ("abc" is not map 0), a value
     * a whole number ("12x" is none), and a counter can't wrap past an int */
    gevrAchReset();
    readIni("AchP.mapCount=13\nAchP.map.abc=1\nAchP.map.1x=1\nAchP.kills=12x\n");
    gevrAchProgress(idx("mp.maps"), &have, &need);
    CHECK(have == 0 && need == 13);
    gevrAchProgress(idx("mp.kills"), &have, &need);
    CHECK(have == 0);
    readIni("AchP.matches=2147483647\nAchP.kills=99999999999\n");
    gevrAchProgress(idx("mp.matches"), &have, &need);
    CHECK(have == need);
    {
        GevrAchMatch m;
        memset(&m, 0, sizeof(m));
        m.map = m.scenario = m.weaponSet = -1;
        m.kills = 2147483647;
        gevrAchMatchEnd(&m);   /* no signed overflow (UBSan) */
        gevrAchMatchEnd(&m);
    }
    gevrAchProgress(idx("mp.kills"), &have, &need);
    CHECK(have == need);
    writeIni();
    CHECK(strstr(s_ini, "AchP.matches=10\n") != NULL);
    CHECK(strstr(s_ini, "AchP.kills=100\n") != NULL);
}

static void testToasts(void)
{
    int i, a, b;

    gevrAchReset();
    CHECK(gevrAchToastNext() == -1 && gevrAchLatest() == -1);
    a = idx("vr.catch");
    b = idx("vr.melee");
    gevrAchUnlock(a);
    gevrAchUnlock(a);
    gevrAchUnlock(b);
    CHECK(gevrAchLatest() == b);
    CHECK(gevrAchToastNext() == a);
    CHECK(gevrAchToastNext() == b);
    CHECK(gevrAchToastNext() == -1);

    /* many at once (a first run's credit): the ring keeps the first ones, never overflows */
    gevrAchReset();
    for (i = 0; i < gevrAchCount(); i++) {
        gevrAchUnlock(i);
    }
    for (i = 0; i < 100 && gevrAchToastNext() >= 0; i++) {
    }
    CHECK(i > 0 && i < 100);
    CHECK(gevrAchUnlockedCount() == gevrAchCount());

    /* a peek leaves it queued (the top message had no room) */
    gevrAchReset();
    gevrAchUnlock(a);
    CHECK(gevrAchToastPeek() == a);
    CHECK(gevrAchToastPeek() == a);
    CHECK(gevrAchToastNext() == a);
    CHECK(gevrAchToastPeek() == -1);

    /* the session's order, for a mission's debrief: the unlocks past its start's count,
     * toasted already or not; the first run's credit is none of them */
    {
        GevrAchSave save;
        int start;

        gevrAchReset();
        memset(&save, 0, sizeof(save));
        save.completed[0][0] = 1;
        gevrAchFromSave(&save);
        CHECK(gevrAchSeq() == 0 && gevrAchSeqOf(idx("m.dam")) == 0);
        start = gevrAchSeq();
        gevrAchUnlock(a);
        (void) gevrAchToastNext();
        gevrAchUnlock(b);
        CHECK(gevrAchSeqOf(a) > start && gevrAchSeqOf(b) > gevrAchSeqOf(a));
        start = gevrAchSeq();
        CHECK(gevrAchSeqOf(a) <= start && gevrAchSeqOf(b) <= start);   /* the next mission lists neither */
    }
}

static void testCard(void)
{
    static unsigned char px[GEVR_ACH_CARD_W * GEVR_ACH_CARD_H * 4];
    const unsigned char *first, *second;
    const char *raw = getenv("GEVR_ACH_CARD_RAW");

    gevrAchReset();
    s_now = 1765000000;
    gevrAchUnlock(0);
    s_now++;
    gevrAchUnlock(idx("vr.catch"));
    gevrAchCardDraw(px, "Mr. Player With A Very Long Name Indeed");
    /* the squares: the first unlocked (gold), the second not */
    first = px + ((size_t) 250 * GEVR_ACH_CARD_W + 60) * 4;
    second = px + ((size_t) 250 * GEVR_ACH_CARD_W + 60 + 64) * 4;
    CHECK(first[0] == 0xE0 && first[1] == 0xB0 && first[3] == 0xFF);
    CHECK(second[0] == 0x34);
    if (raw) {
        FILE *f = fopen(raw, "wb");
        if (f) {
            fwrite(px, 1, sizeof(px), f);
            fclose(f);
        }
    }
}

int main(void)
{
    gevrAchSetSaver(countSave);
    gevrAchSetClock(clock_);
    testList();
    testFromSave();
    testMissionComplete();
    testMultiplayer();
    testIni();
    testToasts();
    testCard();
    if (s_fail) {
        return 1;
    }
    printf("achievements: %d listed, rules, ini and toasts OK\n", gevrAchCount());
    return 0;
}
