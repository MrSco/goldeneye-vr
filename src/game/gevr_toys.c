/*
 * The Diorama's copies: what a pluck takes online and while spectating (owner, 2026-12-22: "it
 * should just work just like solo... when you copy it, just copy his same AI and everything over
 * too... little toy matches in the diorama on the side that don't affect the main online game").
 *
 * Solo a plucked figure is the level's own and plays on in the room as himself. Online he stays
 * in the game, and the hand has a character made as the game clones a guard (AI_TRYCloningChr):
 * his body, his guns, his hat. From there on he is solo's figure in every way: vr_mr.cpp's slots,
 * the ragdoll, the room's house, chrTick and the room pass (gevr_house_figures.c).
 *
 * He touches nothing of the game:
 * - His slot is past g_NumChrSlots (initguards.c), so whatever walks the game's guards never
 *   meets him: the network, Horde, the alarms and the AI's own searches, the spawns.
 * - He ticks inside gevrToyEnter/gevrToyLeave. There "Bond" is the figure he fights, a stand-in
 *   for the player's record with that figure's prop, so the game's own guard AI hunts him as it
 *   hunts Bond; what it writes to Bond's records (hits, kills, messages) goes to the stand-in and
 *   is thrown away; and the setup is the room's own, with its paths (gevr_house_setup.c).
 *
 * Who fights whom: guards fight the players' copies; those fight the guards, and each other when
 * no guard is about, as a deathmatch. All of them run the list Horde's guards do. A player's copy
 * cannot run the online bots' own AI: a bot is a whole player, in a seat of the match.
 */
#include <ultra64.h>
#include <bondgame.h>
#include <bondaicommands.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "gevr_toys.h"
#include "gevr_house_level.h"
#include "gevr_ally.h"
#include "bondview.h"
#include "chr.h"
#include "chr_b.h"
#include "chrai.h"
#include "chraction.h"
extern void chrpropActivateThisFrame(PropRecord *prop);
extern void chrpropEnable(PropRecord *prop);
#include "model.h"
#include "objecthandler.h"
#include "player.h"
#include "gun.h"
#include "propobj.h"
#include "system.h"
#include "../../port/vr/vr_mr.h"

extern AIRecord *ailistFindById(s32 id);
extern s32 gevrStoryCharacter(const ChrRecord *chr);
extern void chrlvMergeKneelToStand(ChrRecord *self, f32 mergetime);
extern s32 chrIsNotDeadOrShot(ChrRecord *chr);
extern s32 handles_shot_actors(ChrRecord *self, s32 hitpart, coord3d *vector, s32 weaponid, bool isPlayer);
extern void gevrSoloBondBodyHead(s32 *body, s32 *head);
extern enum PROP getPropForHeldItem(ITEM_IDS item);
extern void gevrHouseOwnSetup(s32 on);   /* gevr_house_setup.c */
extern s32 g_ClockTimer;

#define TOY_CHRNUM       0x7000    /* + slot: no guard's of any level, none of the spawns' */
#define TOY_THINK_TICKS  30
#define TOY_PLAYER_WOUND 20.0f     /* a player's copy takes this much: a guard takes 4 */
#define TOY_ACCURACY     30        /* better shots than a level's guards: a match is over in half a minute, not two */
#define TOY_HELD_FLAG    CHRFLAG_00010000   /* nothing bumps into him (chrUpdateCollisionBounds) */

typedef struct Toy {
    s32 used;
    s32 source;        /* the figure he was copied from (vr_mr.h's entity ids) */
    s32 player;        /* a player's copy: whose; else -1 */
    s32 bondside;      /* a player's, or one of Bond's friends */
    s32 armed;
    s32 live;          /* on his feet in the room, his own AI */
    s32 foe;           /* the slot of the one he fights, -1 none */
    s32 think;
    s32 shotby;        /* the slot whose shot he took last */
    s32 dead;          /* said so */
    unsigned seq;
    PropRecord *gun[2];   /* his guns while he lives: on the floor after, cleared away in a while */
} Toy;

/* the guns of the dead: gone after a while */
#define TOY_LITTER       8
#define TOY_LITTER_TICKS (12 * 60)
static struct { PropRecord *prop; ObjectRecord *obj; s32 ticks; } s_litter[TOY_LITTER];

/* their guns and hats: from the game's pools (30 and 10) they took a wave's guards' and, those
 * full, had a gun the party shares taken from every screen (review, 2026-12-23) */
static WeaponObjRecord s_guns[GEVR_TOY_SLOTS * 2 + TOY_LITTER];
static HatRecord s_hats[GEVR_TOY_SLOTS * 2];
static s32 s_dressing;

static Toy s_toy[GEVR_TOY_SLOTS];
static unsigned s_seq;
s32 g_gevrToySlot = -1;   /* chr.c init_GUARDdata_with_set_values: the slot being filled */

/* the tick's stand-ins for the player's records */
static struct player s_standin;
static struct player_data s_perm;
static struct player *s_player;
static struct player_data *s_playerPerm;
static s32 s_depth;

static ChrRecord *toyChr(s32 i) { return &g_ChrSlots[g_NumChrSlots + i]; }

s32 gevrToyIs(const ChrRecord *chr)
{
    return g_ChrSlots != NULL && chr >= g_ChrSlots + g_NumChrSlots && chr < g_ChrSlots + g_NumChrSlots + GEVR_TOY_SLOTS;
}

s32 gevrToyEntity(const ChrRecord *chr)
{
    return gevrToyIs(chr) ? VR_MR_TOY_ENTITY + (s32)(chr - g_ChrSlots) - g_NumChrSlots : -1;
}

static s32 toyIndex(s32 entity)
{
    const s32 i = entity - VR_MR_TOY_ENTITY;
    return i >= 0 && i < GEVR_TOY_SLOTS && s_toy[i].used && g_ChrSlots != NULL ? i : -1;
}

ChrRecord *gevrToyChr(s32 entity)
{
    const s32 i = toyIndex(entity);
    ChrRecord *chr = i >= 0 ? toyChr(i) : NULL;
    return chr != NULL && chr->model != NULL && chr->prop != NULL && !(chr->hidden & CHRHIDDEN_REMOVE) ? chr : NULL;
}

s32 gevrToySource(s32 entity)
{
    const s32 i = toyIndex(entity);
    return i >= 0 ? s_toy[i].source : entity;
}

s32 gevrToyPlayer(s32 entity)
{
    const s32 i = toyIndex(entity);
    return i >= 0 ? s_toy[i].player : -1;
}

void gevrToysReset(void)
{
    memset(s_toy, 0, sizeof(s_toy));
    memset(s_litter, 0, sizeof(s_litter));
    memset(s_guns, 0, sizeof(s_guns));   /* their props went with the stage */
    memset(s_hats, 0, sizeof(s_hats));
    s_dressing = FALSE;
    g_gevrToySlot = -1;
    s_depth = 0;
}

/* gone from the room and the hands; his own tick frees him (chr.c chrTick) */
void gevrToyRemove(s32 entity)
{
    const s32 i = toyIndex(entity);
    s32 s;
    if (i < 0) return;
    for (s = 0; s < VR_MR_COPY_SLOTS; s++)
        if (vr_mr_copy_held(s) == entity) vr_mr_copy_release(s);
    for (s = 0; s < VR_MR_ROOM_MAX_ACTORS; s++) {
        GevrMrRoomActor a;
        if (vr_mr_room_get_actor(s, &a) && a.entityId == entity) vr_mr_room_release(s);
    }
    if (toyChr(i)->model != NULL) toyChr(i)->hidden |= CHRHIDDEN_REMOVE;
}

s32 gevrToyDressing(void) { return s_dressing; }

/* a free one, else one lying about */
ObjectRecord *gevrToyObject(s32 hat)
{
    const s32 count = hat ? (s32)ARRAYCOUNT(s_hats) : (s32)ARRAYCOUNT(s_guns);
    s32 i;
    for (i = 0; i < count; i++) {
        ObjectRecord *obj = hat ? (ObjectRecord *)&s_hats[i] : (ObjectRecord *)&s_guns[i];
        if (obj->prop == NULL) return obj;
    }
    for (i = 0; i < count; i++) {
        ObjectRecord *obj = hat ? (ObjectRecord *)&s_hats[i] : (ObjectRecord *)&s_guns[i];
        if (obj->prop->parent != NULL || (obj->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE)) continue;
        objFreePermanently(obj, TRUE);
        return obj;
    }
    return NULL;
}

static s32 toyDead(const ChrRecord *chr) { return chr->actiontype == ACT_DIE || chr->actiontype == ACT_DEAD; }

/* A gun a guard can fire (chraction.c chrlvFireWeaponRelated's own), as it is; anything else (a
 * launcher, whose blasts the game would report to the others, a mine, a gadget) a player's copy
 * swaps for the KF7. */
static s32 toyGun(s32 item)
{
    switch (item) {
    case ITEM_WPPK: case ITEM_WPPKSIL: case ITEM_TT33: case ITEM_SKORPION: case ITEM_AK47: case ITEM_UZI:
    case ITEM_MP5K: case ITEM_MP5KSIL: case ITEM_SPECTRE: case ITEM_M16: case ITEM_FNP90: case ITEM_RUGER:
    case ITEM_GOLDENGUN: case ITEM_SILVERWPPK: case ITEM_GOLDWPPK: case ITEM_LASER:
    case ITEM_SHOTGUN: case ITEM_AUTOSHOT: case ITEM_SNIPERRIFLE:
        return TRUE;
    default:
        return FALSE;
    }
}

/* his guns, his pair and his hat, as chrai.c AI_TRYCloningChr copies them */
static void toyDress(Toy *t, ChrRecord *chr, ChrRecord *from)
{
    WeaponObjRecord *had[2] = { NULL, NULL }, *has[2] = { NULL, NULL };
    s32 h;
    s_dressing = TRUE;
    for (h = 0; h < 2; h++) {
        PropRecord *prop = chrGetEquippedWeaponProp(from, h);
        PropRecord *made;
        if (prop == NULL || prop->weapon == NULL || !toyGun(prop->weapon->weaponnum)) continue;
        had[h] = prop->weapon;
        made = chrGiveWeapon(chr, had[h]->obj, had[h]->weaponnum, h == GUNLEFT ? PROPFLAG_WEAPON_LEFTHANDED : 0);
        has[h] = made != NULL ? made->weapon : NULL;
    }
    if (had[0] && had[1] && has[0] && has[1] && had[0] == had[1]->dualweapon && had[1] == had[0]->dualweapon)
        propweaponSetDual(has[1], has[0]);
    if (!has[0] && !has[1] && t->player >= 0) {
        PropRecord *made = chrGiveWeapon(chr, PROP_CHRKALASH, ITEM_AK47, 0);
        has[0] = made != NULL ? made->weapon : NULL;
    }
    t->armed = has[0] != NULL || has[1] != NULL;
    if (from->handle_positiondata_hat != NULL && from->handle_positiondata_hat->obj != NULL)
        hatCreateForChr(chr, from->handle_positiondata_hat->obj->obj, 0);
    s_dressing = FALSE;
}

/* somewhere on the room's floor to be while a hand has him */
static s32 toySpot(coord3d *at, StandTile **tile)
{
    const GevrHousePads *pads = gevrHouseLevelPads();
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    s32 i;
    if (!gevrHouseLevelFigures() || pads == NULL || pl == NULL) return FALSE;
    for (i = 0; i < pads->count; i++) {
        const f32 house[3] = { pads->pads[i].x, pads->pads[i].y, pads->pads[i].z };
        *tile = (StandTile *)gevrHouseLevelTile(pads->pads[i].floor, pads->pads[i].tri);
        if (*tile == NULL) continue;
        gevrHouseToWorld(pl, house, at->f);
        return TRUE;
    }
    return FALSE;
}

s32 gevrToyMake(s32 source, PropRecord *src, s32 player)
{
    ChrRecord *from = src != NULL ? src->chr : NULL, *chr;
    ModelFileHeader *head = NULL;
    ModelNode *neck;
    PropRecord *prop;
    StandTile *tile;
    Model *model;
    coord3d at;
    s32 i, body, headnum, out = 0, oldest = -1, slot = -1, nextid;

    if (from == NULL || from->model == NULL || from->model->obj == NULL || g_ChrSlots == NULL || !toySpot(&at, &tile)) return -1;
    for (i = 0; i < GEVR_TOY_SLOTS; i++) {
        Toy *t = &s_toy[i];
        if (!t->used) { if (slot < 0) slot = i; continue; }
        if (t->source == source) { gevrToyRemove(VR_MR_TOY_ENTITY + i); continue; }   /* one of each (owner) */
        if (gevrToyChr(VR_MR_TOY_ENTITY + i) == NULL) continue;
        out++;
        if (vr_mr_copy_held(0) != VR_MR_TOY_ENTITY + i && vr_mr_copy_held(1) != VR_MR_TOY_ENTITY + i
            && (oldest < 0 || t->seq < s_toy[oldest].seq)) oldest = i;
    }
    if (out >= GEVR_TOYS_OUT && oldest >= 0) gevrToyRemove(VR_MR_TOY_ENTITY + oldest);
    if (slot < 0) return -1;   /* those going are gone next tick */

    /* his own model files, as they are loaded for him: a player's are not the shared ones */
    body = from->bodynum;
    headnum = from->headnum;
    if (player >= 0 && body == 0 && headnum == 0) {
        const s32 cur = get_cur_playernum();   /* a player's body keeps no numbers of its own */
        set_cur_player(player);
        gevrSoloBondBodyHead(&body, &headnum);
        set_cur_player(cur);
    }
    neck = from->model->obj->numSwitches > 4 ? from->model->obj->Switches[4] : NULL;
    if (neck != NULL) head = modelGetNodeRwData(from->model, neck)->HeadPlaceholder.ModelFileHeader;
    model = setup_chr_instance(body, head != NULL ? headnum : -1, from->model->obj, head, 1);
    if (model == NULL) return -1;
    modelSetScale(model, from->model->scale);

    nextid = player1_guardID;
    g_gevrToySlot = slot;
    prop = chrAllocate(model, &at, 0.0f, tile, NULL);
    g_gevrToySlot = -1;
    player1_guardID = nextid;   /* the game's own numbering goes on as if he were never made */
    if (prop == NULL) return -1;
    chrpropActivateThisFrame(prop);
    chrpropEnable(prop);
    chr = prop->chr;
    chr->chrnum = (s16)(TOY_CHRNUM + slot);
    chr->bodynum = body;
    chr->headnum = headnum;
    chr->chrflags |= TOY_HELD_FLAG;
    chr->flags2 |= FLAGS2_DONT_POINT_AT_BOND;
    chr->chrwidth = from->chrwidth;
    chr->chrheight = from->chrheight;
    chr->accuracyrating = from->accuracyrating > TOY_ACCURACY ? from->accuracyrating : TOY_ACCURACY;
    chr->speedrating = from->speedrating;
    chr->arghrating = from->arghrating;
    chr->maxdamage = player >= 0 ? TOY_PLAYER_WOUND : from->maxdamage > 0.0f ? from->maxdamage : chr->maxdamage;
    memset(&s_toy[slot], 0, sizeof(s_toy[slot]));
    s_toy[slot].used = TRUE;
    s_toy[slot].source = source;
    s_toy[slot].player = player;
    s_toy[slot].bondside = player >= 0 || gevrStoryCharacter(from);
    s_toy[slot].foe = -1;
    s_toy[slot].shotby = -1;
    s_toy[slot].seq = ++s_seq;
    chrlvMergeKneelToStand(chr, 0.0f);
    toyDress(&s_toy[slot], chr, from);
    sysLogPrintf(LOG_NOTE, "toys: figure %d's copy is %d (body %d, head %d, %s, %s side)", source, VR_MR_TOY_ENTITY + slot,
                 body, headnum, s_toy[slot].armed ? "armed" : "unarmed", s_toy[slot].bondside ? "Bond's" : "the guards'");
    return VR_MR_TOY_ENTITY + slot;
}

/* the nearest one he fights, on his feet in the room */
static s32 toyFoe(s32 i)
{
    const PropRecord *me = toyChr(i)->prop;
    s32 best = -1, pass, k;
    f32 bestd = 0.0f;
    if (!s_toy[i].armed) return -1;
    /* the other side; a player's copy with no guard about takes on another's */
    for (pass = 0; pass < (s_toy[i].player >= 0 ? 2 : 1) && best < 0; pass++) {
        for (k = 0; k < GEVR_TOY_SLOTS; k++) {
            const ChrRecord *chr = k != i ? gevrToyChr(VR_MR_TOY_ENTITY + k) : NULL;
            f32 dx, dy, dz, d;
            if (chr == NULL || !s_toy[k].live || toyDead(chr) || chr->prop->stan == NULL) continue;
            if (pass == 0 ? s_toy[k].bondside == s_toy[i].bondside : s_toy[k].player < 0) continue;
            dx = chr->prop->pos.x - me->pos.x; dy = chr->prop->pos.y - me->pos.y; dz = chr->prop->pos.z - me->pos.z;
            d = dx * dx + 4.0f * dy * dy + dz * dz;
            if (best < 0 || d < bestd) { best = k; bestd = d; }
        }
    }
    return best;
}

static void toyLitterAdd(PropRecord *prop)
{
    s32 i, at = 0;
    if (prop == NULL) return;
    for (i = 0; i < TOY_LITTER; i++) {
        if (s_litter[i].prop == NULL) { at = i; break; }
        if (s_litter[i].ticks < s_litter[at].ticks) at = i;
    }
    s_litter[at].prop = prop;
    s_litter[at].obj = prop->obj;
    s_litter[at].ticks = TOY_LITTER_TICKS;
}

static void toyLitterTick(void)
{
    s32 i;
    for (i = 0; i < TOY_LITTER; i++) {
        PropRecord *prop = s_litter[i].prop;
        if (prop == NULL || (s_litter[i].ticks -= g_ClockTimer) > 0) continue;
        s_litter[i].prop = NULL;
        /* still that gun, let go, on the room's floor */
        if (prop->type == PROP_TYPE_WEAPON && prop->obj == s_litter[i].obj && prop->parent == NULL && gevrHouseLevelIsRoom(prop->rooms[0]))
            prop->obj->runtime_bitflags |= RUNTIMEBITFLAG_REMOVE;
    }
}

void gevrToysTick(void)
{
    s32 i, s;
    if (g_ChrSlots == NULL) return;
    toyLitterTick();
    for (i = 0; i < GEVR_TOY_SLOTS; i++) {
        Toy *t = &s_toy[i];
        ChrRecord *chr = toyChr(i);
        const s32 entity = VR_MR_TOY_ENTITY + i;
        s32 kept = 0, live;
        if (!t->used) continue;
        if (chr->model == NULL) { t->used = FALSE; continue; }   /* his tick has freed him */
        for (s = 0; s < VR_MR_COPY_SLOTS; s++) kept |= vr_mr_copy_held(s) == entity;
        for (s = 0; s < VR_MR_ROOM_MAX_ACTORS; s++) {
            GevrMrRoomActor a;
            kept |= vr_mr_room_get_actor(s, &a) && a.entityId == entity;
        }
        if (!kept) {
            if (!(chr->hidden & CHRHIDDEN_REMOVE)) sysLogPrintf(LOG_NOTE, "toys: copy %d goes", entity);
            chr->hidden |= CHRHIDDEN_REMOVE;
            t->live = FALSE;
            continue;
        }
        for (s = 0; s < 2; s++) {
            if (!toyDead(chr)) t->gun[s] = chr->weapons_held[s];
            else if (t->gun[s] != NULL) { toyLitterAdd(t->gun[s]); t->gun[s] = NULL; }
        }
        if (toyDead(chr) && !t->dead) {   /* here, not at the shot: some fall a moment after it */
            t->dead = TRUE;
            if (t->shotby >= 0) sysLogPrintf(LOG_NOTE, "toys: copy %d is killed by %d", entity, VR_MR_TOY_ENTITY + t->shotby);
        }
        live = vr_mr_room_actor_live(entity) && !toyDead(chr);
        if (live != t->live) {
            t->live = live;
            t->foe = -1;
            t->think = 0;
            if (live) {
                chr->chrflags &= ~TOY_HELD_FLAG;
                chr->ailist = NULL;
                chr->aioffset = 0;
                sysLogPrintf(LOG_NOTE, "toys: copy %d plays in the room", entity);
            } else if (!toyDead(chr)) {
                chr->chrflags |= TOY_HELD_FLAG;
                chrlvMergeKneelToStand(chr, 0.0f);   /* picked up: his guns quiet */
            }
        }
        if (!live) continue;
        t->think -= g_ClockTimer;
        if (t->think <= 0 || (t->foe >= 0 && (!s_toy[t->foe].live || gevrToyChr(VR_MR_TOY_ENTITY + t->foe) == NULL))) {
            const s32 foe = toyFoe(i);
            t->think = TOY_THINK_TICKS;
            if (foe != t->foe) {
                sysLogPrintf(LOG_NOTE, foe >= 0 ? "toys: copy %d fights %d" : "toys: copy %d has nobody to fight", entity,
                             VR_MR_TOY_ENTITY + foe);
                t->foe = foe;
                if (foe >= 0 && chr->ailist == NULL) {
                    chr->ailist = ailistFindById(GAILIST_GEVR_HORDE_CHASE);
                    chr->aioffset = 0;
                    chr->alertness = 255;
                }
            }
        }
    }
}

s32 gevrToyThinks(void) { return s_depth > 0; }

void gevrToyEnter(ChrRecord *chr)
{
    const s32 i = (s32)(chr - g_ChrSlots) - g_NumChrSlots;
    PropRecord *foe = chr->prop;   /* nobody: he looks at himself */
    if (s_depth++ > 0) return;
    if (s_toy[i].foe >= 0 && gevrToyChr(VR_MR_TOY_ENTITY + s_toy[i].foe) != NULL) foe = toyChr(s_toy[i].foe)->prop;
    s_player = g_CurrentPlayer;
    s_playerPerm = g_playerPerm;
    s_standin = *g_CurrentPlayer;
    if (g_playerPerm != NULL) s_perm = *g_playerPerm;
    s_standin.prop = foe;
    s_standin.field_488.collision_position = foe->pos;
    s_standin.field_488.current_tile_ptr = foe->stan;
    s_standin.vv_theta = 360.0f - getsubroty(foe->chr->model) * (180.0f / M_PI_F);
    if (s_standin.vv_theta >= 360.0f) s_standin.vv_theta -= 360.0f;
    s_standin.bonddead = FALSE;
    s_standin.damageshowtime = -1;
    g_CurrentPlayer = &s_standin;
    g_playerPerm = &s_perm;
    gevrHouseOwnSetup(TRUE);
}

void gevrToyLeave(void)
{
    if (--s_depth > 0) return;
    s_depth = 0;
    gevrHouseOwnSetup(FALSE);
    g_CurrentPlayer = s_player;
    g_playerPerm = s_playerPerm;
}

s32 gevrToyThink(ChrRecord *chr)
{
    const Toy *t;
    if (!gevrToyIs(chr)) return FALSE;
    t = &s_toy[(s32)(chr - g_ChrSlots) - g_NumChrSlots];
    if (t->foe >= 0) return FALSE;
    if (chr->ailist != NULL && !toyDead(chr) && chrIsNotDeadOrShot(chr)) {
        chr->ailist = NULL;
        chr->aioffset = 0;
        chrlvMergeKneelToStand(chr, 16.0f);
    }
    return TRUE;
}

s32 gevrToyShot(ChrRecord *chr, ITEM_IDS item)
{
    ChrRecord *foe;
    coord3d dir;
    f32 l;
    s32 i;
    if (!gevrToyIs(chr)) return FALSE;
    i = (s32)(chr - g_ChrSlots) - g_NumChrSlots;
    foe = s_toy[i].foe >= 0 ? gevrToyChr(VR_MR_TOY_ENTITY + s_toy[i].foe) : NULL;
    if (foe == NULL || toyDead(foe)) return TRUE;
    dir.x = foe->prop->pos.x - chr->prop->pos.x;
    dir.y = foe->prop->pos.y - chr->prop->pos.y;
    dir.z = foe->prop->pos.z - chr->prop->pos.z;
    l = sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (l > 0.0f) { dir.x /= l; dir.y /= l; dir.z /= l; }
    s_toy[s_toy[i].foe].shotby = i;
    handles_shot_actors(foe, HIT_CHEST, &dir, item, FALSE);
    return TRUE;
}
