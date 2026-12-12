/*
 * The mod API's weapons and items areas (port/src/gevr_modapi.c) end to
 * end: the real script host (gevr_modscript.c) and Lua, over a fake game
 * standing in for src/game/gevr_modgame.c (two hands, a stats table, an
 * inventory and spare rounds, local or not), driven as the gun code and the
 * stage's setup drive it, so test_modapi.py can check each rule.
 *
 *   modapi_test <command>...
 *     start | prepare <stage> | begin <stage> | title   as modscript_native.c
 *     local <0|1>                  the current player is this machine's human
 *     hold <hand> <item> <rounds>  what a hand holds
 *     fire <hand>                  gunfire.c: ask, then spend a round if not declined
 *     reload <hand> <rounds>       the native reload: asked, then start, the rounds in, end
 *     autoreload <hand> <reserve>  gunfire.c's automatic reload: ASKED unless still declined
 *     draw <hand> <item>           a switch's end
 *     empty <hand>                 the out-of-ammo switch asks: KEPT or SWITCH
 *     look <hand> <0|1|2>          the models the hand's gun is drawn with
 *     show <item>                  the item's stats now
 *     loadedis <hand>              the hand's rounds now
 *     weapon|box <index> <id>      prop.c: a weapon (item) or ammo box (type) about to be placed
 *     crate <index> <t:n,...>      an ammo crate: rounds by type
 *     armour <index> <amount>
 *     took <kind> [id] [rounds]    propPickupByPlayer: weapon <item>, ammo <type> <rounds>,
 *                                  crate <t:n,...>, armour <amount>, key, object
 *     own <item> | inv             an item in the inventory; what's there
 *     ammois <type>                the spare rounds of a type
 *     torso <0|1>                  VR hands in play (the torso's frame) and haptics, or not
 *     handat <hand> <x> <y> <z>    a hand's place in the torso's frame (hand 0 right)
 *     untracked <hand>
 *     grip <ctrl> <anchor> <taken> | release <ctrl> <anchor> | near <ctrl> <anchor>
 *                                  bondview2.c's grip tick, gevr_bodyslots.c's reach (ctrl 1 the gun hand)
 *     spawning <id> <index> <body> <head> <weapon>   expand_09_characters: guard_spawning (-1 none)
 *     addguard <id> <body> <head> <alive> <w> <wl> <health> <max> <x> <y> <z>   a guard in the stage
 *     alerted <id> <how> <player> | killed <id> <how> <item> <player> | retiring <id> <x> <y> <z>
 *     online <active> <host> <dedicated> <slot>   the network as this machine sees it
 *     netrecv <mod> <from> <channel> <text> | netoff <mod> <from> | peerready <slot>
 *     frame                        a frame in play (gevrModScriptFrame: the held messages go out)
 *     slotid|slottaken|slotfreed <kind> <slot>   gevr_modgame.c: a runtime pickup named (SLOTID id),
 *                                  taken by this player, freed (propobj.c objFree)
 *     netpickup <mod> <from> <kind> <hex>   net_core.c: a shared pickup's drop (2), claim (3),
 *                                  award (4) or gone (5)
 *     pickuptry <kind> <slot> <local>   propobj.c propPickupByPlayer's ask (TRY 1: held back)
 *     attachgone <id>              gevr_modattach.c: a guard's attachment gone with its body
 *     netattach <mod> <from> <hex> net_core.c: another player's attachments message (NET_MOD_ATTACH)
 *     left <slot> | back <slot>    that player's connection gone, or there (netLobbySlotConnected)
 *     panel <0|1>                  this build has the in-game screen (input.c gevrPanelAvailable)
 *     ui                           the pages the in-game screen shows now (UIPAGE, UIROW, UIBUTTON, UIASKED)
 *     uiset <page> <row> <value> | uiclick <page> <button> | uiopened   the screen's side
 *     runs <0|1>                   this machine runs the guards (solo, the co-op host) in a stage
 *     gspawned <id>                chrai.c: a guard the game spawned
 *     hurt <target> <id> <amount> <how> <part> <item> <by>    before_damage, then
 *                                  damage_applied with what's left (DAMAGE amount|cancelled)
 *     downed <slot> <0|1> | died <slot>
 *     vitals <health> <armour> <dead> <down>   this machine's player
 *
 * Prints LOG lines, DECLINED/FIRED per shot, SPAWN per pickup placed, and
 * the answers. Run in a
 * folder holding mods/tactical/scripts and save/.
 */
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "system.h"
#include "gevr_modpack.h"
#include "gevr_modscript.h"
#include "gevr_modapi.h"
#include "gevr_modaudio.h"

/* ---- the host's surroundings, as modscript_native.c ---- */
static gevrModInfo s_info;
static unsigned long long s_clock = 1000000;
s32 g_gevrStereo = 1;
int gevrVrReady(void) { return 1; }
unsigned int gevrCoopIntroSeed(void) { return 12345u; }
static int s_online, s_hostNet, s_dedicated, s_slot;
bool netIsActive(void) { return s_online != 0; }
bool netIsHost(void) { return s_hostNet != 0; }
bool netIsDedicated(void) { return s_dedicated != 0; }
int netGetLocalSlot(void) { return s_slot; }
int netGetHostSlot(void) { return 0; }
static int s_gone[8];   /* players whose connection went (all there to start) */
int netLobbySlotConnected(int slot) { return slot >= 0 && slot < 8 && !s_gone[slot]; }
/* input.c: the in-game screen (mod.ui.open and close) */
static int s_panel = 1;
int gevrPanelAvailable(void) { return s_panel; }
void gevrPanelOpenAsk(void) { printf("PANEL open\n"); }
void gevrPanelCloseAsk(void) { printf("PANEL close\n"); }

/* What the in-game screen would draw */
static void showPages(void)
{
    const int n = gevrModUiCount();
    int i, r, c;

    for (i = 0; i < n; i++) {
        const GevrModUiPage *p = gevrModUiPage(i);

        printf("UIPAGE %d %s %s %s|%s\n", i, p->mod, p->id, p->title, p->text);
        for (r = 0; r < p->rows; r++) {
            const GevrModUiRow *w = &p->row[r];

            printf("UIROW %d %d %d %s %s|%d|%d|%d|", i, r, w->kind, w->id, w->label, w->value, w->min, w->max);
            for (c = 0; c < w->count; c++) printf("%s%s", c ? "," : "", w->choices[c]);
            printf("|%s|%s\n", w->blocked, w->tip);
        }
        for (r = 0; r < p->buttons; r++) printf("UIBUTTON %d %d %s %s|%s\n", i, r, p->button[r].id, p->button[r].label, p->button[r].blocked);
    }
    printf("UIASKED %d of %d\n", gevrModUiAsked(), n);
}

int netSendModMessage(int kind, int to, const char *mod, const char *channel, const void *data, int len)
{
    int i;

    if (to == s_slot) return 0;
    printf("NETSEND %d %d %s %s %d", kind, to, mod, channel ? channel : "-", len);
    for (i = 0; i < len; i++) printf(" %02x", ((const unsigned char *)data)[i]);
    printf("\n");
    return 1;
}
const gevrModInfo *gevrModActive(void) { return &s_info; }
const char *gevrModsRoot(void) { return "mods"; }
const char *fsFullPath(const char *rel)
{
    static char buf[FS_MAXPATH + 1];

    if (rel[0] == '$' && rel[1] == 'S') {
        snprintf(buf, sizeof(buf), "save%s", rel + 2);
        return buf;
    }
    return rel;
}
u64 sysGetMicroseconds(void) { return s_clock++; }
s32 sysArgCheck(const char *arg) { (void)arg; return 0; }
void sysLogPrintf(s32 level, const char *fmt, ...)
{
    char line[2048];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    for (char *c = line; *c; c++) {
        if (*c == '\n') *c = '|';
    }
    printf("LOG %d %s\n", (int)level, line);
}

/* ---- the fake game (src/game/gevr_modgame.c's part) ---- */
static int s_local = 1;
static int s_held[2] = { 4, 0 }, s_loaded[2] = { 7, 0 };
static GevrModWeaponStats s_stats[GEVR_MODAPI_ITEMS];
static int s_hasStats[GEVR_MODAPI_ITEMS];

int gevrModGameLocal(void) { return s_local; }
int gevrModGamePlayerReady(void) { return 1; }
int gevrModGameHeld(int hand) { return s_held[hand]; }
static int s_look[2];
void gevrModGameScope(int hand, int mode, int item, const float at[3], float radius, float zoomDeg)
{
    printf("SCOPE %d %d %d", hand, mode, item);
    if (mode == GEVR_MODSCOPE_MOD) printf(" %.1f %.1f %.1f %.1f %.1f", at[0], at[1], at[2], radius, zoomDeg);
    printf("\n");
}
int gevrModGameLook(int hand) { return s_look[hand]; }
/* gun.c's pack body as each hand draws it (#335): pack-body.bin, for its item */
static struct { int item, fitted, muzzled, hasParts; char name[64]; float fit[4][4], muzzle[3]; GevrModGunParts parts; } s_gunBody[2];
static int gunModelSet(int hand, int item, const char *name, const float frame[4][4], const float muzzle[3],
                       const GevrModGunParts *parts, int ok)
{
    if (ok && hand >= 0 && hand <= 1) {
        if (name != NULL && !strcmp(name, "pack-body.bin")) {
            s_gunBody[hand].item = item;
            snprintf(s_gunBody[hand].name, sizeof(s_gunBody[hand].name), "%s", name);
            s_gunBody[hand].fitted = frame != NULL;
            if (frame != NULL) memcpy(s_gunBody[hand].fit, frame, sizeof(s_gunBody[hand].fit));
            s_gunBody[hand].muzzled = muzzle != NULL;
            if (muzzle != NULL) memcpy(s_gunBody[hand].muzzle, muzzle, sizeof(s_gunBody[hand].muzzle));
            s_gunBody[hand].hasParts = parts != NULL;
            if (parts != NULL) s_gunBody[hand].parts = *parts;
        } else if (s_gunBody[hand].item == item) {
            memset(&s_gunBody[hand], 0, sizeof(s_gunBody[hand]));
        }
    }
    return ok;
}
int gevrModGameGunBody(int hand, char *name, int cap, int *item, float fit[4][4], int *fitted, float muzzle[3], int *muzzled,
                       GevrModGunParts *parts, int *hasParts)
{
    if (hand < 0 || hand > 1 || !s_gunBody[hand].name[0] || s_held[hand] != s_gunBody[hand].item) return 0;
    snprintf(name, (size_t)cap, "%s", s_gunBody[hand].name);
    *item = s_gunBody[hand].item;
    *fitted = s_gunBody[hand].fitted;
    if (*fitted) memcpy(fit, s_gunBody[hand].fit, sizeof(s_gunBody[hand].fit));
    *muzzled = s_gunBody[hand].muzzled;
    if (*muzzled) memcpy(muzzle, s_gunBody[hand].muzzle, sizeof(s_gunBody[hand].muzzle));
    *hasParts = s_gunBody[hand].hasParts;
    if (*hasParts) *parts = s_gunBody[hand].parts;
    return 1;
}
/* gun.c's per-hand models: a mod's files are the names starting Gtac */
static int gunModel(int hand, int item, const char *name, const float frame[4][4], const float muzzle[3], const float support[3],
                    const GevrModGunParts *parts);
int gevrModGameGunModel(int hand, int item, const char *name, const float frame[4][4], const float muzzle[3], const float support[3],
                        const GevrModGunParts *parts)
{
    return gunModelSet(hand, item, name, frame, muzzle, parts, gunModel(hand, item, name, frame, muzzle, support, parts));
}
static int gunModel(int hand, int item, const char *name, const float frame[4][4], const float muzzle[3], const float support[3],
                    const GevrModGunParts *parts)
{
    printf("GUNMODEL %d %d %s\n", hand, item, name ? name : "-");
    if ((muzzle != NULL || parts != NULL) && (item == 3 || (item >= 26 && item <= 29))) return 0;   /* thrown: input.c gevrIsThrowable */
    if (parts != NULL) {
        printf("GUNPARTS %d %x %.1f %.1f %.1f %x %.1f %.1f %.1f %d %d %d %.2f\n", hand,
               parts->pictures[GEVR_MODPART_ACTION], parts->travel[0][0], parts->travel[0][1], parts->travel[0][2],
               parts->pictures[GEVR_MODPART_HANDLE], parts->travel[1][0], parts->travel[1][1], parts->travel[1][2],
               parts->holdOpen, parts->timing.open, parts->timing.close, parts->timing.ease);
        return name != NULL && strcmp(name, "pack-body.bin") == 0;
    }
    if (frame != NULL) {
        printf("GUNFRAME %d %.1f %.1f %.1f %.1f %.1f\n", hand,
               frame[0][0], frame[1][2], frame[2][1], frame[3][1], frame[3][3]);
    }
    if (muzzle != NULL) printf("GUNMUZZLE %d %.1f %.1f %.1f\n", hand, muzzle[0], muzzle[1], muzzle[2]);
    if (support != NULL) printf("GUNSUPPORT %d %.1f %.1f %.1f\n", hand, support[0], support[1], support[2]);
    if (frame != NULL || muzzle != NULL || support != NULL) return name != NULL && strcmp(name, "pack-body.bin") == 0;
    return name == NULL || strncmp(name, "Gtac", 4) == 0 || strcmp(name, "pack-body.bin") == 0;
}
void gevrModGameGunModelReset(void) { printf("GUNMODEL reset\n"); memset(s_gunBody, 0, sizeof(s_gunBody)); }
/* gevr_modattach.c: models starting Gno won't load, nor a file past the
 * mission's GEVR_MODAPI_ATTACH_MODELS; the offset printed whole (-0 as 0) */
static int s_attachNext = 1, s_attached, s_attachFiles;
static char s_attachFile[GEVR_MODAPI_ATTACH_MODELS][64];
static int attachFileLoads(const char *model)
{
    int i;

    for (i = 0; i < s_attachFiles; i++) {
        if (!strcmp(s_attachFile[i], model)) return 1;
    }
    if (s_attachFiles >= GEVR_MODAPI_ATTACH_MODELS) return 0;
    snprintf(s_attachFile[s_attachFiles++], sizeof(s_attachFile[0]), "%s", model);
    return 1;
}
int gevrModGameAttach(const GevrModAttach *a)
{
    /* Only the fake pack mesh can load without a cartridge header. Guard 99 isn't there. */
    int id = (!a->like[0] && strcmp(a->model, "pack-part.bin"))
           || strncmp(a->model, "Gno", 3) == 0 || (a->on == GEVR_MODATTACH_GUARD && a->where == 99) ? 0
           : s_attached >= GEVR_MODAPI_ATTACH_MAX ? -1
           : !attachFileLoads(a->model) ? 0 : s_attachNext++;
    int i;

    if (id > 0) s_attached++;
    printf("ATTACH %d %d %d %d %s %s", id, a->on, a->where, a->node, a->model, a->like);
    for (i = 0; i < 4; i++) {
        printf(" |%.0f %.0f %.0f %.0f", a->offset[i][0] + 0.0f, a->offset[i][1] + 0.0f, a->offset[i][2] + 0.0f,
               a->offset[i][3] + 0.0f);
    }
    printf("\n");
    return id;
}
int gevrModGameDetach(int id) { printf("DETACH %d\n", id); s_attached--; return 1; }
int gevrModGameAttachShow(int id, int shown) { printf("ATTACHSHOW %d %d\n", id, shown); return 1; }
int gevrModGameAttachAction(int id, const float travel[3], int handle, const GevrModActionTiming *timing)
{
    if (travel == NULL) printf("ATTACHACTION %d -\n", id);
    else if (timing == NULL) printf("ATTACHACTION %d %.0f %.0f %.0f %d\n", id, travel[0], travel[1], travel[2], handle);
    else printf("ATTACHACTION %d %.0f %.0f %.0f %d %d %d %.2f\n", id, travel[0], travel[1], travel[2], handle,
                timing->open, timing->close, timing->ease);
    return id != 2;   /* the second is on a hand */
}
/* gevr_modoptic.c: profiles named Gno won't load; two modes, the second folded */
static int s_opticMode[256], s_opticBound[256];
static char s_opticHousing[256][64];
int gevrModGameOpticBind(int id, const char *profile, const char *folded)
{
    printf("OPTIC %d %s %s\n", id, profile ? profile : "-", folded ? folded : "-");
    if (profile != NULL && !strncmp(profile, "Gno", 3)) return 0;
    if (id >= 0 && id < 256) {
        s_opticMode[id] = 0;
        s_opticBound[id] = profile != NULL;
        snprintf(s_opticHousing[id], sizeof(s_opticHousing[id]), "%s", profile != NULL && folded != NULL ? folded : "");
    }
    return 1;
}
/* gevr_modattach.c: the optic as the others are told it (the second mode folded) */
int gevrModGameAttachOpticState(int id, int *mode, int *folded, char *housing, int cap)
{
    if (id < 0 || id >= 256 || !s_opticBound[id]) return 0;
    *mode = s_opticMode[id];
    *folded = s_opticMode[id] && s_opticHousing[id][0];
    snprintf(housing, (size_t)cap, "%s", s_opticHousing[id]);
    return 1;
}
int gevrModGameOpticInfo(int id, int mode, int *kind, int *folded, float *low, float *high)
{
    if (id < 0 || id >= 256 || !s_opticBound[id] || mode < 0 || mode > 1) return 0;
    *kind = mode ? 1 : 2;
    *folded = mode;
    *low = mode ? 1 : 3;
    *high = mode ? 1 : 6;
    return 1;
}

int gevrModGameOpticGet(int id, int *mode, float *zoom, int *count, int *kind, int *folded)
{
    if (id < 0 || id >= 256) return 0;
    *mode = s_opticMode[id];
    *zoom = *mode ? 1.0f : 3.0f;
    *count = 2;
    *kind = *mode ? 1 : 2;
    *folded = *mode;
    return 1;
}
int gevrModGameOpticSet(int id, int mode, float zoom)
{
    printf("OPTICSET %d %d %.1f\n", id, mode, zoom);
    if (id >= 0 && id < 256) s_opticMode[id] = mode;
    return 1;
}
int gevrModGameAttachPlace(int id, const float offset[4][4])
{
    int i;

    printf("ATTACHPLACE %d", id);
    for (i = 0; i < 4; i++) {
        printf(" |%.0f %.0f %.0f %.0f", offset[i][0] + 0.0f, offset[i][1] + 0.0f, offset[i][2] + 0.0f, offset[i][3] + 0.0f);
    }
    printf("\n");
    return 1;
}
void gevrModGameAttachReset(void)
{
    printf("ATTACH reset\n");
    s_attached = 0;
    s_attachFiles = 0;
    memset(s_opticBound, 0, sizeof(s_opticBound));
}
/* another player's (#335): placed as gevr_modattach.c would, Gno models refused */
int gevrModGameAttachRemote(int slot, int id, const GevrModAttach *a, int shown, const float body[3])
{
    int i;

    printf("REMOTE %d %d %d %d %d %d %s %s", slot, id, a->on, a->where, a->node, shown, a->model, a->like[0] ? a->like : "-");
    for (i = 0; i < 4; i++) {
        printf(" |%.0f %.0f %.0f %.0f", a->offset[i][0] + 0.0f, a->offset[i][1] + 0.0f, a->offset[i][2] + 0.0f,
               a->offset[i][3] + 0.0f);
    }
    printf(" |%.0f %.0f %.0f\n", body[0] + 0.0f, body[1] + 0.0f, body[2] + 0.0f);
    return strncmp(a->model, "Gno", 3) != 0;
}
void gevrModGameAttachRemoteGone(int slot, int id) { printf("REMOTEGONE %d %d\n", slot, id); }
/* its action (mod.attach.action), as told */
int gevrModGameAttachRemoteAction(int slot, int id, const float travel[3], int handle, const GevrModActionTiming *timing)
{
    if (travel == NULL) printf("RACTION %d %d -\n", slot, id);
    else if (timing == NULL) printf("RACTION %d %d %.0f %.0f %.0f %d\n", slot, id, travel[0], travel[1], travel[2], handle);
    else printf("RACTION %d %d %.0f %.0f %.0f %d %d %d %.2f\n", slot, id, travel[0], travel[1], travel[2], handle,
                timing->open, timing->close, timing->ease);
    return 1;
}
/* its optic housing and its pack gun bodies (#335): Gno files refused */
int gevrModGameAttachRemoteOptic(int slot, int id, const char *housing, int mode, int folded)
{
    printf("ROPTIC %d %d %s %d %d\n", slot, id, housing ? housing : "-", mode, folded);
    return housing == NULL || strncmp(housing, "Gno", 3) != 0;
}
int gevrModGameAttachRemoteBody(int slot, int hand, int item, const char *model, const float fit[4][4], const float muzzle[3],
                                const GevrModGunParts *parts)
{
    printf("RBODY %d %d %d %s", slot, hand, item, model ? model : "-");
    if (fit != NULL) printf(" fit %.0f %.0f %.0f %.0f", fit[0][0], fit[3][0], fit[3][1], fit[3][2]);
    if (muzzle != NULL) printf(" muzzle %.0f %.0f %.0f", muzzle[0], muzzle[1], muzzle[2]);
    if (parts != NULL) {
        printf(" parts %x %.0f %.0f %.0f %x %.0f %.0f %.0f %d %d %d %.2f", parts->pictures[GEVR_MODPART_ACTION],
               parts->travel[0][0], parts->travel[0][1], parts->travel[0][2], parts->pictures[GEVR_MODPART_HANDLE],
               parts->travel[1][0], parts->travel[1][1], parts->travel[1][2], parts->holdOpen, parts->timing.open,
               parts->timing.close, parts->timing.ease);
    }
    printf("\n");
    return model == NULL || strncmp(model, "Gno", 3) != 0;
}
/* gevr_bodyslots.c gevrBodySlotAt: the anchor's centre from the eye, cm */
int gevrModGameAttachBodyAt(int where, float out[3])
{
    out[0] = 60.0f + where;
    out[1] = 20.0f;
    out[2] = -10.0f;
    return 1;
}
int gevrModGameLoaded(int hand) { return s_loaded[hand]; }
void gevrModGameSetLoaded(int hand, int rounds) { s_loaded[hand] = rounds; }
int gevrModGameStats(int item, GevrModWeaponStats *out)
{
    if (item < 0 || item >= GEVR_MODAPI_ITEMS || !s_hasStats[item]) return 0;
    *out = s_stats[item];
    return 1;
}
void gevrModGameSetStats(int item, const GevrModWeaponStats *in)
{
    if (item >= 0 && item < GEVR_MODAPI_ITEMS && s_hasStats[item]) s_stats[item] = *in;
}

/* the items area: guns and thrown weapons as gevr_modgame.c lists them for
 * GoldenEye (ITEM_KNIFE to ITEM_ROCKETLAUNCH but the watch laser, the
 * grenade and the mines); gun.c's ammo_related maxima */
static int s_inv[GEVR_MODAPI_ITEMS];
static int s_ammo[GEVR_MODAPI_AMMO_TYPES + 1];
static const int s_ammoMax[GEVR_MODAPI_AMMO_TYPES + 1] = { 0, 800, 200, 400, 100, 12, 3, 10, 10, 10, 10, 12, 200, 100 };

int gevrModGameSwappable(int item) { return (item >= 2 && item <= 25 && item != 23) || (item >= 26 && item <= 29); }
int gevrModGameHas(int item) { return s_inv[item]; }
int gevrModGameGive(int item)
{
    const int given = !s_inv[item];

    s_inv[item] = 1;
    if (item == 29) s_inv[30] = 1;   /* remote mines bring the detonator */
    return given;
}
int gevrModGameTake(int item)
{
    const int had = s_inv[item];

    s_inv[item] = 0;
    if (s_held[0] == item) s_held[0] = 1;   /* the gun hand to its fist */
    if (s_held[1] == item) s_held[1] = 0;
    return had;
}
int gevrModGameAmmo(int type) { return s_ammo[type]; }
/* the game's drops: a weapon slot's id or a box slot's (as gevr_modgame.c
 * names them), none from guard 999 */
static int s_dropWeapons, s_dropBoxes;
static int s_dropArmour;
int gevrModGameDrop(int item, int ammo, float armour, int from)
{
    printf("DROP %d %d %.2f %d\n", item, ammo, armour, from);
    if (from == 999) return -1;
    return item ? gevrModApiPickupSlotId(GEVR_MODAPI_PICKUP_WEAPON, s_dropWeapons++)
         : ammo ? gevrModApiPickupSlotId(GEVR_MODAPI_PICKUP_BOX, s_dropBoxes++)
         : gevrModApiPickupSlotId(GEVR_MODAPI_PICKUP_ARMOUR, s_dropArmour++);
}
void gevrModGameDropsClear(void) { s_dropArmour = 0; }
int gevrModGamePickupRemove(int kind, int slot)
{
    printf("REMOVE %d %d\n", kind, slot);
    gevrModApiPickupSlotFreed(kind, slot);   /* as objFree tells it */
    return 1;
}
/* the game's own pickup of an awarded one: asks first, as propPickupByPlayer does, then taken and freed */
int gevrModGamePickupGrant(int kind, int slot)
{
    const int held = gevrModApiPickupTry(kind, slot, 1);

    printf("GRANTED %d %d %d\n", kind, slot, held);
    if (held) return 0;
    gevrModApiPickupSlotTaken(kind, slot);
    gevrModApiPickupSlotFreed(kind, slot);
    return 1;
}
void gevrModGameSetAmmo(int type, int rounds) { s_ammo[type] = rounds; }
int gevrModGameAmmoMax(int type) { return type >= 1 && type <= GEVR_MODAPI_AMMO_TYPES ? s_ammoMax[type] : 0; }

/* the hands area: the torso's frame, two hands, the six anchors */
static int s_torso = 1, s_tracked[2] = { 1, 1 };
static float s_handAt[2][3];
static const float s_anchorAt[GEVR_MODAPI_ANCHORS][4] = {
    { 18, -55, 5, 12 }, { -18, -55, 5, 12 }, { 15, -5, -20, 15 }, { -15, -5, -20, 15 }, { 0, -30, 15, 14 }, { -10, -60, 15, 10 },
};

int gevrModGameHandAt(int hand, float out[3], float orientation[6])
{
    static const float axes[2][6] = { { 1, 0, 0, 0, 0, -1 }, { 0, 0, 1, -1, 0, 0 } };
    if (!s_torso || !s_tracked[hand]) return 0;
    memcpy(out, s_handAt[hand], sizeof(s_handAt[hand]));
    if (orientation) memcpy(orientation, axes[hand], sizeof(axes[hand]));
    return 1;
}
int gevrModGameGrip(int hand, int *taken)
{
    *taken = hand == 0;
    return hand == 0;
}
int gevrModGameAnchorAt(int anchor, float out[3], float *radius)
{
    if (!s_torso) return 0;
    memcpy(out, s_anchorAt[anchor], 3 * sizeof(float));
    *radius = s_anchorAt[anchor][3];
    return 1;
}
int gevrModGameHaptic(int hand, float amplitude, float seconds)
{
    if (!s_torso) return 0;
    printf("HAPTIC %d %.2f %.2f\n", hand, amplitude, seconds);
    return 1;
}

/* the guards area: GoldenEye's split of the body table (bodies, then heads
 * 46 to 87, the last row a body); bodies 5 and 6 have their own heads */
static GevrModGuardState s_guards[8];
static int s_guardCount;

int gevrModGameBodyOk(int body)
{
    if (body < 0 || body > 88 || body == 45 || (body >= 46 && body != 88)) return 0;
    return body == 5 || body == 6 ? 2 : 1;
}
int gevrModGameHeadOk(int head) { return head >= 46 && head < 88; }
int gevrModGameGuardGun(int item) { return item >= 4 && item <= 25 && item != 23; }

/* sound and smoke: a bank of 120; guard 99 isn't there */
static uint16_t sampleVolume = 32767;
uint16_t sndGetSfxSlotFirstNaturalVolume(void) { return sampleVolume; }
int gevrModGameSoundCount(void) { return 120; }
void gevrModGameSetSpeed(float scale) { printf("SPEED %.2f\n", scale); }
int gevrModGamePlaySound(int id, float volume, const float *pos)
{
    if (pos) printf("SOUND %d %.2f %g %g %g\n", id, volume, pos[0], pos[1], pos[2]);
    else printf("SOUND %d %.2f -\n", id, volume);
    return 1;
}
int gevrModGameBlood(const GevrModBloodConfig *config)
{
    if (config) {
        printf("BLOOD %d", config->headBurst);
        for (int body = 0; body < GEVR_MOD_BLOOD_BODIES; ++body)
            if (config->bodies[body]) printf(" %d", body);
        printf("\n");
    }
    return 1;
}

int gevrModGameSmoke(int type, int at, int which)
{
    if (at == GEVR_MODAT_GUARD && which == 99) return 0;
    printf("SMOKE %d %d %d\n", type, at, which);
    return 1;
}

/* the damage and player area: this machine's player */
static float s_health = 1.0f, s_armour = 0.0f;
static int s_dead, s_down;

int gevrModGamePlayerHealth(float *health, float *armour)
{
    *health = s_health;
    *armour = s_armour;
    return 1;
}
int gevrModGameSetPlayerHealth(float health)
{
    if (s_dead || s_down) return 0;
    s_health = health;
    return 1;
}
int gevrModGameSetPlayerArmour(float armour)
{
    if (s_dead || s_down) return 0;
    s_armour = armour;
    return 1;
}

/* guards part 2: spawns take the next id; pad 999 has no room; paths 3 and 4 */
static int s_runsGuards = 1, s_nextGuard = 5000;

int gevrModGameRunsGuards(void) { return s_runsGuards; }
int gevrModGameAiListOk(int id) { return id == 2 || id == 5 || id == 7 || id == 13 || id == 1025; }
int gevrModGameSpawnGuard(const GevrModGuardOrder *o)
{
    GevrModGuardState *g;

    if (!s_runsGuards || o->pad == 999 || s_guardCount >= 8) return -1;
    printf("SPAWNGUARD pad %d body %d head %d ai %d weapons %d %d\n", o->pad, o->body, o->head, o->ai, o->weapon[0],
           o->weapon[1]);
    g = &s_guards[s_guardCount++];
    memset(g, 0, sizeof(*g));
    g->id = s_nextGuard;
    g->body = o->body;
    g->head = o->head;
    g->alive = 1;
    g->weapon[0] = o->weapon[0];
    g->weapon[1] = o->weapon[1];
    g->maxHealth = g->health = 1;
    return s_nextGuard++;
}
int gevrModGameGiveGuardWeapon(int id, int item, int hand)
{
    int i;

    for (i = 0; i < s_guardCount; i++) {
        if (s_guards[i].id == id && s_guards[i].alive) {
            s_guards[i].weapon[hand] = item;
            printf("GIVEGUARD %d %d %d\n", id, item, hand);
            return 1;
        }
    }
    return 0;
}
int gevrModGamePatrol(int id, int path)
{
    int i;

    for (i = 0; i < s_guardCount; i++) {
        if (s_guards[i].id == id) return s_guards[i].alive && (path == 3 || path == 4);
    }
    return 0;
}
/* three pads and a bound one: pad i at (100 i, 0, -10 i) in room 5 + i, bound 10000 at (999, 1, 2) in no room */
int gevrModGamePadCount(int *bound)
{
    *bound = 1;
    return 3;
}
int gevrModGamePad(int pad, GevrModPad *out)
{
    if (pad == 10000) {
        out->pos[0] = 999; out->pos[1] = 1; out->pos[2] = 2; out->room = -1;
    } else if (pad >= 0 && pad < 3) {
        out->pos[0] = 100.0f * pad; out->pos[1] = 0; out->pos[2] = -10.0f * pad; out->room = 5 + pad;
    } else {
        return 0;
    }
    out->look[0] = 0; out->look[1] = 0; out->look[2] = 1;
    return 1;
}
static int guardAlive(int id)
{
    int i;

    for (i = 0; i < s_guardCount; i++) {
        if (s_guards[i].id == id) return s_guards[i].alive;
    }
    return 0;
}
int gevrModGameGoTo(int id, int pad, int speed)
{
    printf("GOTO %d %d %d\n", id, pad, speed);
    return guardAlive(id) && (pad < 3 || pad == 10000);
}
int gevrModGameDifficulty(void) { return 2; }   /* 00 Agent */
int gevrModGameFolder(void) { return 3; }       /* the fourth folder */
static int s_modCampaign = 1;
int gevrModGameComplete(int mission, int difficulty, int seconds)
{
    printf("COMPLETE %d %d %d\n", mission, difficulty, seconds);
    return s_modCampaign;
}
int gevrModGameGiveHat(int id, int hat)
{
    printf("HAT %d %d\n", id, hat);
    return guardAlive(id);
}
int gevrModGameFace(int id, int pad)
{
    printf("FACE %d %d\n", id, pad);
    return guardAlive(id) && (pad < 3 || pad == 10000);
}
int gevrModGamePaths(int *ids, int max)
{
    if (max < 2) return 0;
    ids[0] = 3;
    ids[1] = 4;
    return 2;
}
int gevrModGameGuards(int *ids, int max)
{
    int i;

    for (i = 0; i < s_guardCount && i < max; i++) ids[i] = s_guards[i].id;
    return i;
}
int gevrModGameGuard(int id, GevrModGuardState *out)
{
    int i;

    for (i = 0; i < s_guardCount; i++) {
        if (s_guards[i].id == id) {
            *out = s_guards[i];
            return 1;
        }
    }
    return 0;
}

static void crateArg(GevrModPickup *p, const char *list)
{
    while (*list) {
        int t = 0, n = 0, used = 0;

        if (sscanf(list, "%d:%d%n", &t, &n, &used) != 2) break;
        if (t >= 1 && t <= GEVR_MODAPI_AMMO_TYPES) p->crate[t] = n;
        list += used;
        if (*list == ',') list++;
    }
}

static void spawned(const GevrModPickup *p)
{
    int t;

    if (p->none) {
        printf("SPAWN %d none\n", p->index);
        return;
    }
    switch (p->kind) {
    case GEVR_MODPICKUP_WEAPON: printf("SPAWN %d weapon %d\n", p->index, p->item); break;
    case GEVR_MODPICKUP_AMMO: printf("SPAWN %d ammo %d\n", p->index, p->ammo); break;
    case GEVR_MODPICKUP_ARMOUR: printf("SPAWN %d armour %.2f\n", p->index, p->armour); break;
    default:
        printf("SPAWN %d crate", p->index);
        for (t = 1; t <= GEVR_MODAPI_AMMO_TYPES; t++) {
            if (p->crate[t]) printf(" %d:%d", t, p->crate[t]);
        }
        printf("\n");
    }
}

static void stats(int item, int magazine, int rate, float damage)
{
    s_hasStats[item] = 1;
    s_stats[item].magazine = magazine;
    s_stats[item].fireRate = rate;
    s_stats[item].damage = damage;
    s_stats[item].automatic = rate >= 0;
}

int main(int argc, char **argv)
{
    int i;

    snprintf(s_info.m.id, sizeof(s_info.m.id), "tactical");
    snprintf(s_info.m.title, sizeof(s_info.m.title), "Tactical");
    snprintf(s_info.m.version, sizeof(s_info.m.version), "1.0.0");
    s_info.m.kind = GEVR_MOD_CAMPAIGN;
    stats(4, 7, -1, 1.0f);     /* wppk: single shot */
    stats(8, 30, 3, 1.5f);     /* ak47: automatic */
    stats(26, 1, -1, 4.0f);    /* grenade */
    s_stats[26].throwSpeed = 16.666666f;   /* thrown: the game's own speed and lift, the tracer's look */
    s_stats[26].throwLift = 5.0f;
    s_stats[26].guideLength = GEVR_MODAPI_GUIDE_LENGTH;
    s_stats[26].guideWidth = GEVR_MODAPI_GUIDE_WIDTH;
    s_stats[26].guideColour[0] = s_stats[26].guideColour[1] = s_stats[26].guideColour[2] = 255;
    for (i = 1; i < argc; i++) {
        const char *cmd = argv[i];

        if (!strcmp(cmd, "start")) {
            gevrModScriptStart();
        } else if (!strcmp(cmd, "prepare") && i + 1 < argc) {
            gevrModScriptStageLoad(atoi(argv[++i]), 1, 0);
        } else if (!strcmp(cmd, "begin") && i + 1 < argc) {
            gevrModScriptStageLoad(atoi(argv[++i]), 1, 1);
        } else if (!strcmp(cmd, "mix") && i + 1 < argc) {
            int16_t stereo[4] = { 100, -100, 0, 0 };
            sampleVolume = atoi(argv[++i]);
            gevrModAudioMix(stereo, 2);
            printf("MIX %d %d %d %d\n", stereo[0], stereo[1], stereo[2], stereo[3]);
        } else if (!strcmp(cmd, "title")) {
            gevrModScriptStageLoad(0, 0, 0);
        } else if (!strcmp(cmd, "local") && i + 1 < argc) {
            s_local = atoi(argv[++i]);
        } else if (!strcmp(cmd, "hold") && i + 3 < argc) {
            const int hand = atoi(argv[i + 1]);

            s_held[hand] = atoi(argv[i + 2]);
            s_loaded[hand] = atoi(argv[i + 3]);
            i += 3;
        } else if (!strcmp(cmd, "fire") && i + 1 < argc) {
            /* gunfire.c: ask before anything is spent; declined, it clicks dry */
            const int hand = atoi(argv[++i]);

            if (gevrModApiFireAttempt(hand, s_held[hand])) {
                printf("DECLINED %d\n", s_loaded[hand]);
            } else {
                s_loaded[hand] -= 1;
                gevrModApiFired(hand, s_held[hand]);
                printf("FIRED %d\n", s_loaded[hand]);
            }
        } else if (!strcmp(cmd, "reload") && i + 2 < argc) {
            const int hand = atoi(argv[i + 1]);

            if (gevrModApiReloadAttempt(hand, s_held[hand], 30)) {
                printf("RELOAD DECLINED %d\n", s_loaded[hand]);
            } else {
                gevrModApiReloadStart(hand, s_held[hand]);
                s_loaded[hand] = atoi(argv[i + 2]);
                gevrModApiReloadEnd(hand, s_held[hand]);
            }
            i += 2;
        } else if (!strcmp(cmd, "autoreload") && i + 2 < argc) {
            /* gunfire.c: an empty gun asks each tick, unless the last answer still holds */
            const int hand = atoi(argv[i + 1]);
            const int reserve = atoi(argv[i + 2]);

            if (gevrModApiReloadDeclined(hand, s_held[hand], reserve)) {
                printf("AUTO HELD\n");
            } else {
                printf("AUTO %s\n", gevrModApiReloadAttempt(hand, s_held[hand], reserve) ? "DECLINED" : "RELOADS");
            }
            i += 2;
        } else if (!strcmp(cmd, "look") && i + 2 < argc) {
            s_look[atoi(argv[i + 1])] = atoi(argv[i + 2]);
            i += 2;
        } else if (!strcmp(cmd, "empty") && i + 1 < argc) {
            const int hand = atoi(argv[++i]);

            printf("%s\n", gevrModApiOutOfAmmo(hand, s_held[hand]) ? "KEPT" : "SWITCH");
        } else if (!strcmp(cmd, "draw") && i + 2 < argc) {
            const int hand = atoi(argv[i + 1]);

            s_held[hand] = atoi(argv[i + 2]);
            gevrModApiDrawn(hand, s_held[hand]);
            i += 2;
        } else if (!strcmp(cmd, "show") && i + 1 < argc) {
            const int item = atoi(argv[++i]);

            printf("STATS %d %d %d %.2f\n", item, s_stats[item].magazine, s_stats[item].fireRate, s_stats[item].damage);
        } else if (!strcmp(cmd, "show3") && i + 1 < argc) {
            const GevrModWeaponStats *s = &s_stats[atoi(argv[++i])];

            printf("STATS3 %.2f %.2f %d %.1f %.1f %d %d %d %d\n", s->throwSpeed, s->throwLift, s->throwGuide,
                   s->guideLength, s->guideWidth, s->guideColour[0], s->guideColour[1], s->guideColour[2], s->guideFade);
        } else if (!strcmp(cmd, "show2") && i + 1 < argc) {
            const GevrModWeaponStats *s = &s_stats[atoi(argv[++i])];

            printf("STATS2 %.2f %.2f %.2f %d %.2f %.2f %d %d\n", s->inaccuracy, s->recoilBack, s->recoilUp, s->sound,
                   s->loudnessMin, s->loudnessMax, s->automatic, s->fireRate);
        } else if (!strcmp(cmd, "loadedis") && i + 1 < argc) {
            printf("LOADED %d\n", s_loaded[atoi(argv[++i])]);
        } else if ((!strcmp(cmd, "weapon") || !strcmp(cmd, "box") || !strcmp(cmd, "crate") || !strcmp(cmd, "armour"))
                   && i + 2 < argc) {
            /* prop.c: a pickup's record about to be placed */
            GevrModPickup p;

            memset(&p, 0, sizeof(p));
            p.index = atoi(argv[i + 1]);
            if (cmd[0] == 'w') {
                p.kind = GEVR_MODPICKUP_WEAPON;
                p.item = atoi(argv[i + 2]);
            } else if (cmd[0] == 'b') {
                p.kind = GEVR_MODPICKUP_AMMO;
                p.ammo = atoi(argv[i + 2]);
            } else if (cmd[0] == 'c') {
                p.kind = GEVR_MODPICKUP_CRATE;
                crateArg(&p, argv[i + 2]);
            } else {
                p.kind = GEVR_MODPICKUP_ARMOUR;
                p.armour = (float)atof(argv[i + 2]);
            }
            i += 2;
            gevrModApiPickupSpawning(&p);
            spawned(&p);
        } else if (!strcmp(cmd, "took") && i + 1 < argc) {
            /* propPickupByPlayer: the local player took it */
            GevrModPickup got;
            const char *kind = argv[++i];

            memset(&got, 0, sizeof(got));
            got.pickup = 77;   /* the pickup's id, passed through as item_pickup's fourth */
            if (!strcmp(kind, "weapon") && i + 1 < argc) {
                got.kind = GEVR_MODPICKUP_WEAPON;
                got.item = atoi(argv[++i]);
            } else if (!strcmp(kind, "ammo") && i + 2 < argc) {
                got.kind = GEVR_MODPICKUP_AMMO;
                got.ammo = atoi(argv[i + 1]);
                got.rounds = atoi(argv[i + 2]);
                i += 2;
            } else if (!strcmp(kind, "crate") && i + 1 < argc) {
                got.kind = GEVR_MODPICKUP_CRATE;
                crateArg(&got, argv[++i]);
            } else if (!strcmp(kind, "armour") && i + 1 < argc) {
                got.kind = GEVR_MODPICKUP_ARMOUR;
                got.armour = (float)atof(argv[++i]);
            } else {
                got.kind = !strcmp(kind, "key") ? GEVR_MODPICKUP_KEY : GEVR_MODPICKUP_OBJECT;
            }
            gevrModApiItemPickup(&got);
        } else if (!strcmp(cmd, "campaign") && i + 1 < argc) {
            s_modCampaign = atoi(argv[++i]);   /* a mod campaign runs (its own save) */
        } else if (!strcmp(cmd, "attachgone") && i + 1 < argc) {
            gevrModApiAttachGone(atoi(argv[++i]));
        } else if (!strcmp(cmd, "netattach") && i + 3 < argc) {
            static unsigned char bytes[2048];
            int len = 0;
            const char *hex = argv[i + 3];

            while (hex[0] && hex[1] && len < (int)sizeof(bytes)) {
                unsigned v;

                sscanf(hex, "%2x", &v);
                bytes[len++] = (unsigned char)v;
                hex += 2;
            }
            gevrModNetAttach(argv[i + 1], atoi(argv[i + 2]), bytes, len);
            i += 3;
        } else if ((!strcmp(cmd, "left") || !strcmp(cmd, "back")) && i + 1 < argc) {
            s_gone[atoi(argv[i + 1]) & 7] = cmd[0] == 'l';
            i += 1;
        } else if (!strcmp(cmd, "pickuptry") && i + 3 < argc) {
            printf("TRY %d\n", gevrModApiPickupTry(atoi(argv[i + 1]), atoi(argv[i + 2]), atoi(argv[i + 3])));
            i += 3;
        } else if (!strcmp(cmd, "netpickup") && i + 4 < argc) {
            unsigned char bytes[64];
            int len = 0;
            const char *hex = argv[i + 4];

            while (hex[0] && hex[1] && len < (int)sizeof(bytes)) {
                unsigned v;

                sscanf(hex, "%2x", &v);
                bytes[len++] = (unsigned char)v;
                hex += 2;
            }
            gevrModNetPickup(argv[i + 1], atoi(argv[i + 2]), atoi(argv[i + 3]), bytes, len);
            i += 4;
        } else if (!strcmp(cmd, "slotid") && i + 2 < argc) {
            printf("SLOTID %d\n", gevrModApiPickupSlotId(atoi(argv[i + 1]), atoi(argv[i + 2])));
            i += 2;
        } else if (!strcmp(cmd, "slottaken") && i + 2 < argc) {
            gevrModApiPickupSlotTaken(atoi(argv[i + 1]), atoi(argv[i + 2]));
            i += 2;
        } else if (!strcmp(cmd, "slotfreed") && i + 2 < argc) {
            gevrModApiPickupSlotFreed(atoi(argv[i + 1]), atoi(argv[i + 2]));
            i += 2;
        } else if (!strcmp(cmd, "dropped") && i + 3 < argc) {
            /* propobjSetDropped: a chr's weapon falls */
            gevrModApiWeaponDropped(atoi(argv[i + 1]), atoi(argv[i + 2]), atoi(argv[i + 3]));
            i += 3;
        } else if (!strcmp(cmd, "own") && i + 1 < argc) {
            s_inv[atoi(argv[++i])] = 1;
        } else if (!strcmp(cmd, "inv")) {
            int k;

            printf("INV");
            for (k = 0; k < GEVR_MODAPI_ITEMS; k++) {
                if (s_inv[k]) printf(" %d", k);
            }
            printf(" held %d %d\n", s_held[0], s_held[1]);
        } else if (!strcmp(cmd, "torso") && i + 1 < argc) {
            s_torso = atoi(argv[++i]);
        } else if (!strcmp(cmd, "handat") && i + 4 < argc) {
            const int hand = atoi(argv[i + 1]);

            s_tracked[hand] = 1;
            s_handAt[hand][0] = (float)atof(argv[i + 2]);
            s_handAt[hand][1] = (float)atof(argv[i + 3]);
            s_handAt[hand][2] = (float)atof(argv[i + 4]);
            i += 4;
        } else if (!strcmp(cmd, "untracked") && i + 1 < argc) {
            s_tracked[atoi(argv[++i])] = 0;
        } else if (!strcmp(cmd, "grip") && i + 3 < argc) {
            gevrModApiGrip(atoi(argv[i + 1]), atoi(argv[i + 2]), atoi(argv[i + 3]));
            i += 3;
        } else if (!strcmp(cmd, "release") && i + 2 < argc) {
            gevrModApiRelease(atoi(argv[i + 1]), atoi(argv[i + 2]));
            i += 2;
        } else if (!strcmp(cmd, "near") && i + 2 < argc) {
            gevrModApiHandNear(atoi(argv[i + 1]), atoi(argv[i + 2]));
            i += 2;
        } else if (!strcmp(cmd, "spawning") && i + 5 < argc) {
            GevrModGuardSpawn g;

            g.id = atoi(argv[i + 1]);
            g.index = atoi(argv[i + 2]);
            g.body = atoi(argv[i + 3]);
            g.head = atoi(argv[i + 4]);
            g.weapon = atoi(argv[i + 5]);
            i += 5;
            gevrModApiGuardSpawning(&g);
            printf("GUARD %d body %d head %d weapon %d\n", g.id, g.body, g.head, g.weapon);
        } else if (!strcmp(cmd, "addguard") && i + 11 < argc && s_guardCount < 8) {
            GevrModGuardState *g = &s_guards[s_guardCount++];

            g->id = atoi(argv[i + 1]);
            g->body = atoi(argv[i + 2]);
            g->head = atoi(argv[i + 3]);
            g->alive = atoi(argv[i + 4]);
            g->alerted = !g->alive;
            g->seenAge = g->alive ? -1 : 0;
            g->heardAge = g->alive ? -1 : 42;
            g->weapon[0] = atoi(argv[i + 5]);
            g->weapon[1] = atoi(argv[i + 6]);
            g->health = (float)atof(argv[i + 7]);
            g->maxHealth = (float)atof(argv[i + 8]);
            g->pos[0] = (float)atof(argv[i + 9]);
            g->pos[1] = (float)atof(argv[i + 10]);
            g->pos[2] = (float)atof(argv[i + 11]);
            i += 11;
        } else if (!strcmp(cmd, "alerted") && i + 3 < argc) {
            gevrModApiGuardAlerted(atoi(argv[i + 1]), atoi(argv[i + 2]), atoi(argv[i + 3]));
            i += 3;
        } else if (!strcmp(cmd, "killed") && i + 4 < argc) {
            gevrModApiGuardKilled(atoi(argv[i + 1]), atoi(argv[i + 2]), atoi(argv[i + 3]), atoi(argv[i + 4]));
            i += 4;
        } else if (!strcmp(cmd, "hurt") && i + 7 < argc) {
            GevrModDamage d;

            memset(&d, 0, sizeof(d));
            d.target = atoi(argv[i + 1]);
            d.id = atoi(argv[i + 2]);
            d.amount = (float)atof(argv[i + 3]);
            d.how = atoi(argv[i + 4]);
            d.part = atoi(argv[i + 5]);
            d.item = atoi(argv[i + 6]);
            d.by = atoi(argv[i + 7]);
            i += 7;
            gevrModApiBeforeDamage(&d);
            if (d.cancelled) {
                printf("DAMAGE cancelled\n");
            } else {
                printf("DAMAGE %.2f\n", d.amount);
                d.health = 3.0f - d.amount;
                d.armour = 0.25f;
                gevrModApiDamageApplied(&d);
            }
        } else if (!strcmp(cmd, "downed") && i + 2 < argc) {
            gevrModApiPlayerDowned(atoi(argv[i + 1]), atoi(argv[i + 2]));
            i += 2;
        } else if (!strcmp(cmd, "died") && i + 1 < argc) {
            gevrModApiPlayerDied(atoi(argv[++i]));
        } else if (!strcmp(cmd, "vitals") && i + 4 < argc) {
            s_health = (float)atof(argv[i + 1]);
            s_armour = (float)atof(argv[i + 2]);
            s_dead = atoi(argv[i + 3]);
            s_down = atoi(argv[i + 4]);
            i += 4;
        } else if (!strcmp(cmd, "online") && i + 4 < argc) {
            s_online = atoi(argv[i + 1]);
            s_hostNet = atoi(argv[i + 2]);
            s_dedicated = atoi(argv[i + 3]);
            s_slot = atoi(argv[i + 4]);
            i += 4;
        } else if (!strcmp(cmd, "netrecv") && i + 4 < argc) {
            /* the text, \0 standing for a NUL */
            char data[1100];
            int len = 0;
            const char *t = argv[i + 4];

            while (*t && len < (int)sizeof(data)) {
                if (t[0] == '\\' && t[1] == '0') {
                    data[len++] = 0;
                    t += 2;
                } else {
                    data[len++] = *t++;
                }
            }
            gevrModNetReceive(argv[i + 1], atoi(argv[i + 2]), argv[i + 3], data, len);
            i += 4;
        } else if (!strcmp(cmd, "netoff") && i + 2 < argc) {
            gevrModNetStopped(argv[i + 1], atoi(argv[i + 2]));
            i += 2;
        } else if (!strcmp(cmd, "peerready") && i + 1 < argc) {
            gevrModApiPeerReady(atoi(argv[++i]));
        } else if (!strcmp(cmd, "panel") && i + 1 < argc) {
            s_panel = atoi(argv[++i]);
        } else if (!strcmp(cmd, "ui")) {
            showPages();
        } else if (!strcmp(cmd, "uiset") && i + 3 < argc) {
            gevrModUiSet(atoi(argv[i + 1]), atoi(argv[i + 2]), atoi(argv[i + 3]));
            i += 3;
        } else if (!strcmp(cmd, "uiclick") && i + 2 < argc) {
            gevrModUiClick(atoi(argv[i + 1]), atoi(argv[i + 2]));
            i += 2;
        } else if (!strcmp(cmd, "uiopened")) {
            gevrModUiOpened();
        } else if (!strcmp(cmd, "frame")) {
            gevrModScriptFrame(1);
        } else if (!strcmp(cmd, "runs") && i + 1 < argc) {
            s_runsGuards = atoi(argv[++i]);
        } else if (!strcmp(cmd, "gspawned") && i + 1 < argc) {
            gevrModApiGuardSpawned(atoi(argv[++i]));
        } else if (!strcmp(cmd, "retiring") && i + 4 < argc) {
            const float pos[3] = { (float)atof(argv[i + 2]), (float)atof(argv[i + 3]), (float)atof(argv[i + 4]) };

            gevrModApiCorpseRetiring(atoi(argv[i + 1]), pos);
            i += 4;
        } else if (!strcmp(cmd, "ammois") && i + 1 < argc) {
            const int type = atoi(argv[++i]);

            printf("AMMO %d %d\n", type, s_ammo[type]);
        } else {
            fprintf(stderr, "unknown command %s\n", cmd);
            return 2;
        }
        fflush(stdout);
    }
    gevrModScriptShutdown();
    return 0;
}
