/* gevr_look.c against a small character table (test_look.py builds and runs it) */
#include <stdio.h>
#include <string.h>
#include "../../src/game/gevr_look.c"

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

/* the models: two bodies without a head, one with (Natalya's), four heads */
static struct ChrModelFileRecord s_records[] = {
    [0] = { .filename = "CdjbondZ", .hasHead = 0 },
    [1] = { .filename = "CnatalyaZ", .hasHead = 1 },
    [2] = { .filename = "CgreyguardZ", .hasHead = 0 },
    [3] = { .filename = "CheadbrosnanZ", .hasHead = 1 },
    [4] = { .filename = "CheaddaveZ", .hasHead = 1 },
    [5] = { .filename = "CheadbrosnanboilerZ", .hasHead = 1 },
    [6] = { .filename = "CmarioheadZ", .hasHead = 1 },   /* a hack's: not a "Chead" file */
};
struct ChrModelFileRecord *c_item_entries = s_records;
struct MP_selectable_chars mp_chr_setup[] = {
    { 0, 0, 1, 0, 3, 1.0f },    /* Bond: the tuxedo, Brosnan's head */
    { 0, 1, 2, 1, 3, 0.96f },   /* Natalya: her body carries her head (the table's head is a filler) */
    { 0, 0, 0, 2, 4, 1.0f },    /* Scientist: the guard's body, Dave */
    { 0, 0, 0, 2, 5, 1.1f },    /* Guard: the same body, Brosnan's boiler head */
    { 0, 0, 0, 0, 6, 0.9f },    /* Mario: the tuxedo again, a hack's head */
};
const s32 gevrMpCharRows = 5;
static const char *s_names[] = { "Bond", "Natalya", "Scientist", "Guard", "Mario" };
int netCharacterCount(void) { return 5; }
const char *netCharacterName(int idx) { return idx >= 0 && idx < 5 ? s_names[idx] : ""; }
int VrMpOutfit[4], VrMpHead[4], VrMpHands[4];
void sysLogPrintf(s32 level, const char *fmt, ...) { (void)level; (void)fmt; }
static int s_online, s_slotOutfit[8], s_slotHead[8], s_slotHands[8];
static int s_campaign = 1;   /* a hack's first: its table alone, no Bond outfits of GoldenEye's */
bool netIsActive(void) { return s_online; }
int gevrNetSlotLook(int slot, int *outfit, int *head) { *outfit = s_slotOutfit[slot]; *head = s_slotHead[slot]; return 1; }
int gevrNetSlotHands(int slot) { return s_slotHands[slot]; }
int gevrRomIsVariant(void) { return s_campaign != 0; }

int main(void)
{
    s32 body, head, o, h;

    /* the lists: each body once (the guard's twice in the table), each head of a body without one */
    CHECK(gevrLookOutfitCount() == 3 && gevrLookHeadCount() == 4);
    CHECK(!strcmp(gevrLookOutfitName(1), "Bond") && !strcmp(gevrLookOutfitName(2), "Natalya")
          && !strcmp(gevrLookOutfitName(3), "Scientist") && !strcmp(gevrLookOutfitName(0), "Custom"));
    CHECK(!strcmp(gevrLookHeadName(1), "Brosnan") && !strcmp(gevrLookHeadName(2), "Dave")
          && !strcmp(gevrLookHeadName(3), "Brosnan (Boiler)") && !strcmp(gevrLookHeadName(4), "Mario"));
    CHECK(!strcmp(gevrLookHeadName(5), "Custom") && !strcmp(gevrLookOutfitName(4), "Custom"));
    CHECK(gevrLookOutfitPhoto(2) == 1 && gevrLookHeadPhoto(3) == 3 && gevrLookOutfitPhoto(0) == -1);
    CHECK(gevrLookOutfitHasHead(2) && !gevrLookOutfitHasHead(1) && !gevrLookOutfitHasHead(0));

    /* the models a look gives */
    gevrLookModels(2, 0, 0, &body, &head); CHECK(body == 2 && head == 4);   /* the character's own */
    gevrLookModels(2, 1, 0, &body, &head); CHECK(body == 0 && head == 4);   /* the tuxedo, his own head */
    gevrLookModels(1, 1, 0, &body, &head); CHECK(body == 0 && head == 3);   /* Natalya in the tuxedo: its wearer's head */
    gevrLookModels(2, 0, 3, &body, &head); CHECK(body == 2 && head == 5);   /* a head chosen */
    gevrLookModels(2, 2, 2, &body, &head); CHECK(body == 1);                /* an outfit with its own head keeps it */
    gevrLookModels(9, 0, 0, &body, &head); CHECK(body == 0 && head == 3);   /* no such character: the first */

    /* whether the resolved body takes a separate head (the Head and photo rows, the preview,
     * the portrait, what goes online): Custom is the character's own body, Natalya's has hers */
    CHECK(gevrLookBodyTakesHead(0, 0) && !gevrLookBodyTakesHead(1, 0));      /* Custom: the character's body */
    CHECK(gevrLookBodyTakesHead(1, 1) && !gevrLookBodyTakesHead(0, 2));      /* an outfit: its wearer's body */
    CHECK(gevrLookPhotoShows(0, 0, 0) && !gevrLookPhotoShows(1, 0, 0));      /* Natalya, Custom: no photo */
    CHECK(gevrLookPhotoShows(1, 1, 0) && !gevrLookPhotoShows(0, 1, 2));      /* in the tuxedo: hers; a head chosen: none */

    /* this screen's seats: their saved look, a value past the lists the character's own */
    VrMpOutfit[1] = 2; VrMpHead[1] = 0;
    CHECK(gevrLookBody(1, 0) == 1 && gevrLookHeight(1, 0) == 0.96f && gevrLookGender(1, 0) == 1);
    CHECK(gevrLookLoadedKey(1) == gevrLookKey(1) && gevrLookKey(1) == 2);
    VrMpHead[1] = 2; CHECK(gevrLookLoadedKey(1) != gevrLookKey(1));   /* a change: the body is rebuilt */
    VrMpOutfit[2] = 4; VrMpHead[2] = 99; gevrLookOf(2, &o, &h); CHECK(o == 0 && h == 0);
    CHECK(gevrLookBody(2, 3) == 2 && gevrLookHead(2, 3) == 5 && gevrLookHeight(2, 3) == 1.1f);
    gevrLookOf(7, &o, &h); CHECK(o == 0 && h == 0);   /* no fifth seat offline */

    /* online: the lobby slot's, not this screen's */
    s_online = 1; s_slotOutfit[5] = 1; s_slotHead[5] = 2; VrMpOutfit[1] = 3;
    CHECK(gevrLookBody(5, 3) == 0 && gevrLookHead(5, 3) == 4 && gevrLookHeight(5, 3) == 1.0f);
    gevrLookOf(1, &o, &h); CHECK(o == 0 && h == 0);

    /* the hands (#405): online the slot's, else the seat's; a value past the sleeves is Auto */
    s_slotHands[5] = GEVR_HANDS_JUNGLE; CHECK(gevrLookHands(5) == GEVR_HANDS_JUNGLE);
    s_slotHands[5] = 77; CHECK(gevrLookHands(5) == GEVR_HANDS_AUTO);
    s_online = 0; VrMpHands[1] = GEVR_HANDS_BOILER; CHECK(gevrLookHands(1) == GEVR_HANDS_BOILER);
    VrMpHands[1] = -2; CHECK(gevrLookHands(1) == GEVR_HANDS_AUTO && gevrLookHands(6) == GEVR_HANDS_AUTO);
    CHECK(!strcmp(gevrLookHandsName(GEVR_HANDS_AUTO), "Auto") && !strcmp(gevrLookHandsName(GEVR_HANDS_SNOW), "Parka")
          && !strcmp(gevrLookHandsName(99), "Auto"));

    /* GoldenEye's own campaign: Bond's mission outfits after the table's, each once */
    {
        static struct ChrModelFileRecord big[HEAD_Male_Brosnan_Tuxedo + 1];
        const s32 tux = mp_chr_setup[0].head;

        memcpy(big, s_records, sizeof(s_records));
        c_item_entries = big;
        mp_chr_setup[0].head = HEAD_Male_Brosnan_Tuxedo;   /* Bond's own: one of Brosnan's */
        s_campaign = 0;
        s_outfits = -1;
        CHECK(gevrLookOutfitCount() == 7 && gevrLookHeadCount() == 4);
        CHECK(!strcmp(gevrLookOutfitName(4), "Bond (Boiler Suit)") && !strcmp(gevrLookOutfitName(5), "Bond (Suit)")
              && !strcmp(gevrLookOutfitName(6), "Bond (Parka)") && !strcmp(gevrLookOutfitName(7), "Bond (Jungle)")
              && !strcmp(gevrLookOutfitName(1), "Bond"));
        CHECK(gevrLookOutfitPhoto(4) == 0 && gevrLookHeight(0, 2) == 1.0f);
        CHECK(gevrLookBodyTakesHead(1, 4) && !gevrLookOutfitHasHead(7));
        /* Bond in his boiler suit: the boiler head; a scientist in it: his own; a head chosen: that */
        gevrLookModels(0, 4, 0, &body, &head); CHECK(body == BODY_Special_Operations_Uniform && head == HEAD_Male_Brosnan_Boiler);
        gevrLookModels(0, 7, 0, &body, &head); CHECK(body == BODY_Jungle_Fatigues && head == HEAD_Male_Brosnan_Jungle);
        gevrLookModels(2, 4, 0, &body, &head); CHECK(body == BODY_Special_Operations_Uniform && head == 4);
        gevrLookModels(0, 4, 2, &body, &head); CHECK(head == 4);
        gevrLookModels(1, 6, 0, &body, &head); CHECK(body == BODY_Parka && head == HEAD_Male_Brosnan_Default);   /* Natalya: the tuxedo's wearer's */

        /* solo: the seat's look over the mission's Bond, none chosen nothing changed */
        VrMpOutfit[0] = VrMpHead[0] = 0;
        body = BODY_Parka; head = HEAD_Male_Brosnan_Default;
        CHECK(!gevrLookSoloBond(&body, &head) && body == BODY_Parka && head == HEAD_Male_Brosnan_Default);
        VrMpOutfit[0] = 4;
        CHECK(gevrLookSoloBond(&body, &head) && body == BODY_Special_Operations_Uniform && head == HEAD_Male_Brosnan_Boiler);
        VrMpOutfit[0] = 3; body = BODY_Parka; head = HEAD_Male_Brosnan_Jungle;   /* another's body: the mission's head kept */
        CHECK(gevrLookSoloBond(&body, &head) && body == 2 && head == HEAD_Male_Brosnan_Jungle);
        VrMpOutfit[0] = 2; CHECK(gevrLookSoloBond(&body, &head) && body == 1);   /* Natalya's body, her head built in */
        VrMpOutfit[0] = 0; VrMpHead[0] = 2; body = BODY_Parka; head = HEAD_Male_Brosnan_Default;   /* a head alone */
        CHECK(gevrLookSoloBond(&body, &head) && body == BODY_Parka && head == 4);
        VrMpHead[0] = 0;
        mp_chr_setup[0].head = tux;
    }
    puts("PASS: the look's lists, names, models, seats and slots");
    return 0;
}
