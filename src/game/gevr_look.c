/*
 * A player's look: an outfit and a head on top of their character (GE32's
 * FACE page; docs/in-game-launcher.md step 6).
 *
 * The lists are ours, built from the character table (front.c mp_chr_setup)
 * so that every machine has the same ones and a hack campaign's table gives
 * its own:
 * - outfits: each body a multiplayer character wears, in the table's order,
 *   named and pictured as its first character;
 * - heads: each head a character without a head of its own wears, named for
 *   its model ("CheaddaveZ": Dave), pictured as its first character.
 * An outfit that carries its own head (Natalya, Jaws: ChrModelFileRecord
 * hasHead) keeps it, whatever the head. Height and voice follow the outfit's
 * character.
 *
 * GoldenEye's own campaign adds Bond's mission outfits after the table's (#405):
 * the boiler suit, the blue suit, the parka and the jungle fatigues solo play
 * dresses him in (bondview2.c gevrSoloBondBodyHead), each with the Brosnan head
 * the mission gives it. A hack's campaign has its own Bond, so its list is its table's.
 * In solo the look goes over the mission's Bond (gevrLookSoloBond), as Dab's Mod's
 * Customize Character goes over Joanna (player.c playerChooseBodyAndHead).
 *
 * The hands (gevrLookHands): the sleeve the first-person hands wear, Auto (the
 * outfit's, else the mission's: bondview2.c gevrPlayerCuff) or one of the game's.
 */
#include <ultra64.h>
#include <stdio.h>
#include <string.h>
#include <bondconstants.h>
#include <bondtypes.h>
#include "chrobjdata.h"
#include "front.h"
#include "gevr_look.h"
#include "system.h"   /* sysLogPrintf */
#include "net_game.h"
#include "net_match.h"

#define LOOK_MAX 64   /* net_protocol.h NET_LOOK_MAX: the lobby slot's byte */

extern struct MP_selectable_chars mp_chr_setup[];
extern const s32 gevrMpCharRows;
extern int VrMpOutfit[4];
extern int VrMpHead[4];
extern int VrMpHands[4];
extern int gevrNetSlotLook(int slot, int *outfit, int *head);
extern int gevrNetSlotHands(int slot);
extern int gevrRomCampaign(void);
extern bool netIsActive(void);   /* net_core.c; bool is s32 here and there (bondtypes.h) */

/* Bond's mission outfits (#405), as solo dresses him (bondview2.c gevrSoloBondBodyHead) */
static const struct { const char *name; s16 body, head; } s_bondOutfits[] = {
    { "Bond (Boiler Suit)", BODY_Special_Operations_Uniform, HEAD_Male_Brosnan_Boiler },
    { "Bond (Suit)", BODY_Formal_Wear, HEAD_Male_Brosnan_Default },
    { "Bond (Parka)", BODY_Parka, HEAD_Male_Brosnan_Default },
    { "Bond (Jungle)", BODY_Jungle_Fatigues, HEAD_Male_Brosnan_Jungle },
};

static s16 s_outfitChr[LOOK_MAX];   /* each outfit's first character (Bond's outfits: Bond) */
static s16 s_outfitBody[LOOK_MAX];  /* the body it is */
static s16 s_outfitHead[LOOK_MAX];  /* Bond's outfits: the head it goes with, else -1 */
static const char *s_outfitName[LOOK_MAX];   /* Bond's outfits: its name, else NULL (the character's) */
static s16 s_headChr[LOOK_MAX];     /* each head's first character */
static char s_headName[LOOK_MAX][24];
static s32 s_outfits = -1;
static s32 s_heads;
static s32 s_loaded[8];             /* gevrLookKey when the player's body was built */

static s32 lookRows(void)
{
    const s32 n = gevrMpCharRows < netCharacterCount() ? gevrMpCharRows : netCharacterCount();

    return n > 0 ? n : 0;
}

static void lookHeadName(char *out, s32 size, s32 head, s32 chr)
{
    /* the model's own name: "CheadbrosnanboilerZ" is "Brosnan (Boiler)" */
    static const struct { const char *file, *name; } s_named[] = {
        { "brosnanboiler", "Brosnan (Boiler)" }, { "brosnansuit", "Brosnan (Suit)" },
        { "brosnantimber", "Brosnan (Timber)" }, { "brosnansnow", "Brosnan (Snow)" },
        { "steveh", "Steve H" }, { "stevee", "Steve E" }, { "joe2", "Joe 2" }, { "bike", "Biker" },
    };
    const char *file = c_item_entries[head].filename;
    char base[24];
    s32 len;
    u32 i;

    if (file == NULL || strncmp(file, "Chead", 5) != 0)
    {
        snprintf(out, size, "%s", netCharacterName(chr));
        return;
    }
    snprintf(base, sizeof(base), "%s", file + 5);
    len = (s32)strlen(base);
    if (len > 0 && base[len - 1] == 'Z') base[--len] = '\0';
    for (i = 0; i < sizeof(s_named) / sizeof(s_named[0]); i++)
    {
        if (strcmp(base, s_named[i].file) == 0)
        {
            snprintf(out, size, "%s", s_named[i].name);
            return;
        }
    }
    if (base[0] >= 'a' && base[0] <= 'z') base[0] -= 'a' - 'A';
    snprintf(out, size, "%s", base[0] ? base : netCharacterName(chr));
}

static void lookBuild(void)
{
    const s32 rows = lookRows();
    s32 i;

    if (s_outfits >= 0) return;
    s_outfits = 0;
    s_heads = 0;
    for (i = 0; i < rows; i++)
    {
        const s32 body = mp_chr_setup[i].body;
        const s32 head = mp_chr_setup[i].head;
        s32 k;

        for (k = 0; k < s_outfits && s_outfitBody[k] != body; k++) { }
        if (k == s_outfits && s_outfits < LOOK_MAX)
        {
            s_outfitChr[s_outfits] = (s16)i;
            s_outfitBody[s_outfits] = (s16)body;
            s_outfitHead[s_outfits] = -1;
            s_outfitName[s_outfits++] = NULL;
        }
        if (c_item_entries[body].hasHead || head < 0) continue;
        for (k = 0; k < s_heads && mp_chr_setup[s_headChr[k]].head != head; k++) { }
        if (k == s_heads && s_heads < LOOK_MAX)
        {
            lookHeadName(s_headName[s_heads], sizeof(s_headName[0]), head, i);
            s_headChr[s_heads++] = (s16)i;
        }
    }
    if (gevrRomCampaign() != 0 || rows == 0) return;
    for (i = 0; i < (s32)(sizeof(s_bondOutfits) / sizeof(s_bondOutfits[0])); i++)
    {
        s32 k;

        for (k = 0; k < s_outfits && s_outfitBody[k] != s_bondOutfits[i].body; k++) { }
        if (k < s_outfits || s_outfits >= LOOK_MAX) continue;
        s_outfitChr[s_outfits] = 0;   /* Bond's row: his portrait, height and voice */
        s_outfitBody[s_outfits] = s_bondOutfits[i].body;
        s_outfitHead[s_outfits] = s_bondOutfits[i].head;
        s_outfitName[s_outfits++] = s_bondOutfits[i].name;
        /* test_look_sync.py: the outfit's number on every machine */
        sysLogPrintf(LOG_NOTE, "look: outfit %d is %s, body %d", (int)s_outfits, s_bondOutfits[i].name, (int)s_bondOutfits[i].body);
    }
}

/* one of Brosnan's heads: the one an outfit of Bond's swaps for its own */
static s32 lookBrosnanHead(s32 head)
{
    return head >= HEAD_Male_Brosnan_Boiler && head <= HEAD_Male_Brosnan_Tuxedo;
}

s32 gevrLookOutfitCount(void)
{
    lookBuild();
    return s_outfits;
}

s32 gevrLookHeadCount(void)
{
    lookBuild();
    return s_heads;
}

const char *gevrLookOutfitName(s32 outfit)
{
    lookBuild();
    if (outfit < 1 || outfit > s_outfits) return "Custom";
    return s_outfitName[outfit - 1] ? s_outfitName[outfit - 1] : netCharacterName(s_outfitChr[outfit - 1]);
}

const char *gevrLookHeadName(s32 head)
{
    lookBuild();
    return head >= 1 && head <= s_heads ? s_headName[head - 1] : "Custom";
}

s32 gevrLookOutfitPhoto(s32 outfit)
{
    lookBuild();
    return outfit >= 1 && outfit <= s_outfits ? s_outfitChr[outfit - 1] : -1;
}

s32 gevrLookHeadPhoto(s32 head)
{
    lookBuild();
    return head >= 1 && head <= s_heads ? s_headChr[head - 1] : -1;
}

s32 gevrLookOutfitHasHead(s32 outfit)
{
    lookBuild();
    return outfit >= 1 && outfit <= s_outfits && c_item_entries[s_outfitBody[outfit - 1]].hasHead;
}

s32 gevrLookBodyTakesHead(s32 chr, s32 outfit)
{
    lookBuild();
    if (chr < 0 || chr >= lookRows()) chr = 0;
    /* as gevrLookModels: the outfit's body, else chr's own (Custom on Jaws is
     * Jaws's body, his head built in) */
    return !c_item_entries[outfit >= 1 && outfit <= s_outfits ? s_outfitBody[outfit - 1] : mp_chr_setup[chr].body].hasHead;
}

s32 gevrLookPhotoShows(s32 chr, s32 outfit, s32 head)
{
    lookBuild();
    if (head >= 1 && head <= s_heads) return 0;
    return gevrLookBodyTakesHead(chr, outfit);
}

void gevrLookOf(s32 player, s32 *outfit, s32 *head)
{
    int o = 0;
    int h = 0;

    lookBuild();
    if (netIsActive()) gevrNetSlotLook(player, &o, &h);
    else if (player >= 0 && player < 4)
    {
        o = VrMpOutfit[player];
        h = VrMpHead[player];
    }
    *outfit = o >= 1 && o <= s_outfits ? o : 0;
    *head = h >= 1 && h <= s_heads ? h : 0;
}

void gevrLookModels(s32 chr, s32 outfit, s32 head, s32 *body, s32 *headmodel)
{
    s32 wearer;

    lookBuild();
    if (chr < 0 || chr >= lookRows()) chr = 0;
    /* the outfit's character wears it: its body, and (no head chosen) its head
     * when the character's own body carried theirs (Natalya in a tuxedo: Bond's
     * head, the one the tuxedo's character wears) */
    wearer = outfit >= 1 && outfit <= s_outfits ? s_outfitChr[outfit - 1] : chr;
    *body = outfit >= 1 && outfit <= s_outfits ? s_outfitBody[outfit - 1] : mp_chr_setup[chr].body;
    if (head >= 1 && head <= s_heads) *headmodel = mp_chr_setup[s_headChr[head - 1]].head;
    else if (!c_item_entries[mp_chr_setup[chr].body].hasHead) *headmodel = mp_chr_setup[chr].head;
    else *headmodel = mp_chr_setup[wearer].head;
    /* Bond's outfits: Brosnan's head is the one the mission gives it (the boiler suit's
     * collar, the jungle's hair); anyone else's own head stays */
    if (outfit >= 1 && outfit <= s_outfits && s_outfitHead[outfit - 1] >= 0 && !(head >= 1 && head <= s_heads)
        && lookBrosnanHead(*headmodel))
        *headmodel = s_outfitHead[outfit - 1];
}

s32 gevrLookSoloBond(s32 *body, s32 *head)
{
    s32 outfit;
    s32 look;
    s32 b;
    s32 h;

    gevrLookOf(0, &outfit, &look);
    if (outfit == 0 && look == 0) return 0;
    if (outfit >= 1)
    {
        /* over Bond (the table's first row), his mission head kept where the outfit's
         * own Brosnan head does not take its place */
        gevrLookModels(0, outfit, look, &b, &h);
        *body = b;
        if (look >= 1 || s_outfitHead[outfit - 1] >= 0 || !lookBrosnanHead(h)) *head = h;
        return 1;
    }
    /* a head alone, on the mission's body when it takes one */
    if (*body >= 0 && !c_item_entries[*body].hasHead) *head = mp_chr_setup[s_headChr[look - 1]].head;
    return 1;
}

s32 gevrLookHands(s32 player)
{
    s32 hands = 0;

    if (netIsActive()) hands = gevrNetSlotHands(player);
    else if (player >= 0 && player < 4) hands = VrMpHands[player];
    return hands >= 0 && hands < GEVR_HANDS_COUNT ? hands : GEVR_HANDS_AUTO;
}

const char *gevrLookHandsName(s32 hands)
{
    static const char *const s_names[GEVR_HANDS_COUNT] = { "Auto", "Tuxedo", "Blue Suit", "Boiler Suit", "Jungle", "Parka" };

    return hands >= 0 && hands < GEVR_HANDS_COUNT ? s_names[hands] : s_names[0];
}

static s32 lookWearer(s32 player, s32 chr)
{
    s32 outfit;
    s32 head;

    gevrLookOf(player, &outfit, &head);
    return outfit >= 1 ? s_outfitChr[outfit - 1] : chr;
}

s32 gevrLookKey(s32 player)
{
    s32 outfit;
    s32 head;

    gevrLookOf(player, &outfit, &head);
    return outfit | head << 8;
}

s32 gevrLookLoadedKey(s32 player)
{
    return player >= 0 && player < 8 ? s_loaded[player] : 0;
}

s32 gevrLookBody(s32 player, s32 chr)
{
    s32 outfit;
    s32 head;
    s32 body;
    s32 headmodel;

    gevrLookOf(player, &outfit, &head);
    gevrLookModels(chr, outfit, head, &body, &headmodel);
    if (player >= 0 && player < 8) s_loaded[player] = outfit | head << 8;
    return body;
}

s32 gevrLookHead(s32 player, s32 chr)
{
    s32 outfit;
    s32 head;
    s32 body;
    s32 headmodel;

    gevrLookOf(player, &outfit, &head);
    gevrLookModels(chr, outfit, head, &body, &headmodel);
    return headmodel;
}

f32 gevrLookHeight(s32 player, s32 chr)
{
    return mp_chr_setup[lookWearer(player, chr)].pov;
}

s32 gevrLookGender(s32 player, s32 chr)
{
    return mp_chr_setup[lookWearer(player, chr)].gender;
}
