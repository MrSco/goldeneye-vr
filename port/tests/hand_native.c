#include "net_game.h"
#include "net_match.h"
#include <ultra64.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include "bondview.h"
#include "gun.h"
#include "bondinv.h"
#include "gevr_bodyslot.h"
#include <string.h>
#include <math.h>
#define false 0
#define true 1
int gevrVrTriggerDown[2];
#define EXPORT __declspec(dllexport)
#define CHECK(x) do { if (!(x)) return __LINE__; } while (0)
#define sysLogPrintf(...) ((void)0)
struct player *g_CurrentPlayer;
static struct player player;
static InvItem pair;
static int online, mode, spectator, remote, pve, downed;
static int gexHands[2];
s32 gevrGexHeld(s32 hand) { return gexHands[hand]; }
int gevrItemAs(int item) { return item; } /* GoldenEye: every item behaves as itself */
s32 get_scenario(void) { return 0; }
bool bondinvIsAliveWithFlag(void) { return 0; }
static int owned[ITEM_IDS_MAX], reserve[ITEM_IDS_MAX];
static int inventoryItems[8], inventoryCount;
static const char *missionName;
s32 g_gevrStereo = 1;
bool netIsActive(void) { return online; }
int netActiveDualWield(void) { return mode; }
int netActiveCopiesPair(void) { return mode && !pve; }   /* deathmatch only (net_core.c) */
int netGetLocalSlot(void) { return 0; }
int gevrNetSlotIsLocalHuman(int slot) { return slot == 0; }
s32 inputFirstSpectates(void) { return 0; }
static const s32 localSlot = 0;
bool inputSlotLocked(s32 player) { (void)player; return spectator || downed; }
s32 get_cur_playernum(void) { return remote; }
s32 getPlayerCount(void) { return online ? 3 : 1; }
s32 gevrSpectating(void) { return spectator; }
int gevrCoopLocalDowned(void) { return downed; }
s32 gevrManualReloadOn(s32 hand) { (void)hand; return 0; }   /* Hand reload (WIP) off: guns reload themselves */
s32 bondinvCountTotalItemsInInv(void) { return inventoryCount; }
s32 bondinvGetTextbyInvIndex(s32 i) { return inventoryItems[i]; }
u16 *bondinvGetNameByIndex(s32 i) { return (u16 *) (i==3 && missionName ? missionName : "Carried item\n"); }
u16 *get_ptr_short_watch_text_for_item(ITEM_IDS item) { return (u16 *) "Weapon\n"; }
bool bondinvItemAvailable(ITEM_IDS item) { return owned[item]; }
/* no hand's model here, and no XBLA models (bondview2.c gevrPauseWatchIsBean's question) */
ModelFileHeader *get_ptr_itemheader_in_hand(GUNHAND hand) { (void)hand; return NULL; }
int gevrBeanDrawsModel(const void *header) { (void)header; return 0; }
/* INSERT_POSED_ITEMS */
static void *gevrItemPoseFind(s32 item) {
    for (unsigned i=0;i<sizeof(posedItems)/sizeof(posedItems[0]);i++)
        if (posedItems[i]==item) return (void *)1;
    return NULL;
}
bool bondinvItemAvailableForHand(s32 right, s32 left) {
    return left == ITEM_UNARMED || (pair.type == INV_ITEM_DUAL
        && right == pair.type_inv_item.type_dual.weapon_right
        && left == pair.type_inv_item.type_dual.weapon_left);
}
ITEM_IDS getCurrentPlayerWeaponId(GUNHAND hand) { return player.hands[hand].weaponnum; }
/* INSERT_NEXT_WEAPON */
ITEM_IDS get_item_in_hand_or_watch_menu(GUNHAND hand) { return getCurrentPlayerWeaponId(hand); }
/* gun.c's GE-X remote mines: the hand stays on them while any are out */
int VrGexGuns;
/* bondview2.c gevrKeepAutoPick: the out-of-ammo pick's keep window on a test clock */
int VrAutoSwitchKeepMs = 800;
static u64 nowUs;
u64 sysGetMicroseconds(void) { return nowUs; }
static int minesOut;
static int reloadCarriesRounds;
s32 gevrReloadCarriesRounds(s32 hand) { return hand == GUNRIGHT && reloadCarriesRounds; }
s32 gevrGexMinesHold(GUNHAND hand) {
    return VrGexGuns && hand == GUNRIGHT && getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_REMOTEMINE
        && bondinvItemAvailable(ITEM_TRIGGER) && minesOut;
}
/* gun.c: GE-X's watch rig (both arms its own) for the watch laser and the watch gadgets */
s32 gevrGexWatchItem(s32 item) {
    return VrGexGuns && (item == ITEM_WATCHLASER || (item >= ITEM_WATCHIDENTIFIER && item <= ITEM_WATCHMAGNETATTRACT));
}
/* each gun its own ammo type (its item number), except the sniper rifle, which
 * shares the KF7's rifle rounds as in the ROM (#234, Dam) */
s32 get_ammo_type_for_weapon(ITEM_IDS item) {
    if (item == ITEM_SNIPERRIFLE) return ITEM_AK47;
    return item > ITEM_KNIFE && item < ITEM_BOMBCASE && item != ITEM_TRIGGER ? item : 0;
}
static int ammoSlot(int item) { return get_ammo_type_for_weapon(item) ? get_ammo_type_for_weapon(item) : item; }
s32 get_ammo_in_hands_magazine(GUNHAND hand) { return player.hands[hand].weapon_ammo_in_magazine; }
s32 get_ammo_in_hands_weapon(GUNHAND hand) { return reserve[ammoSlot(player.hands[hand].weaponnum)]; }
/* gun.c: the reserve; bondwalkItemHasAmmo also wants the ROM's WEAPONSTATBITFLAG_HAS_AMMO,
 * which the remote mines lack (what the out-of-ammo switch may pick) */
s32 get_ammo_count_for_weapon(ITEM_IDS item) { return reserve[ammoSlot(item)]; }
s32 bondwalkItemHasAmmo(ITEM_IDS item) {
    if (item == ITEM_REMOTEMINE) return 0;
    return item == ITEM_FIST || item == ITEM_KNIFE || reserve[ammoSlot(item)] > 0;
}
s32 gevrMissionItemClaimed(s32 hand, s32 item);
/* INSERT_HAND_REQUEST */
/* INSERT_HAND_INVENTORY */
/* INSERT_WATCH_HANDS */
#define BS_LIST 96
#define BS_CHOICES 24
static s32 s_bodyList[2][BS_LIST],s_bodyListN[2];
static char s_bodyNames[2][BS_LIST][48];
/* INSERT_BODY_INVENTORY */
static void settle(void) {
    for (int h = 0; h < 2; h++) {
        player.hands[h].weaponnum = gevrHandSelected(h);
        player.hands[h].weapon_animation_trigger = 0;
        player.hands[h].weapon_current_animation = 0;
        player.hands[h].weapon_action_state = GUN_ANIM_STATE_IDLE;
    }
}
s32 g_gevrFlatScreen;
void gevrCopyPairsReset(void);   /* bondinv.c, at INSERT_PICKUP */
static void reset(void) {
    memset(&player, 0, sizeof(player)); memset(&pair, 0, sizeof(pair));
    memset(owned, 0, sizeof(owned)); memset(reserve, 0, sizeof(reserve));
    gevrVrTriggerDown[0] = gevrVrTriggerDown[1] = 0;
    s_gevrAutoPick[0] = s_gevrAutoPick[1] = -1; VrAutoSwitchKeepMs = 800; nowUs = 1000000;
    g_CurrentPlayer = &player; g_gevrStereo = 1; online = mode = spectator = remote = pve = downed = 0;
    g_gevrFlatScreen = 0; gevrCopyPairsReset();
    player.ptr_hand_weapon_buffer[GUNLEFT] = (void *) 1;
    inventoryCount = 5;
    missionName = NULL;
    inventoryItems[0] = ITEM_WPPK; inventoryItems[1] = ITEM_AK47;
    inventoryItems[2] = ITEM_GRENADE; inventoryItems[3] = ITEM_CAMERA;
    inventoryItems[4] = ITEM_FIST;
    for (int i = 0; i < inventoryCount; i++) owned[inventoryItems[i]] = 1;
    player.hands[GUNRIGHT].weaponnum = ITEM_WPPK;
    player.hands[GUNLEFT].weaponnum = ITEM_GRENADE;
}
EXPORT int test_hand_cycles(void) {
    reset();
    reserve[ITEM_WPPK] = reserve[ITEM_AK47] = reserve[ITEM_GRENADE] = 10;   /* a tap skips empty guns (test_hand_cycle_ammo) */
    int count = gevrWeaponPanelBuild(); CHECK(count == 5);
    for (int i = 0; i < count; i++) CHECK(s_gevrWpList[i].left == ITEM_UNARMED && s_gevrWpList[i].right != ITEM_UNARMED);
    count = gevrWeaponPanelBuildLeft(); CHECK(count == 4);
    for (int i = 0; i < count; i++) CHECK(s_gevrWpList[i].left != ITEM_FIST);
    gevrCycleHandWeapon(GUNRIGHT, 1);
    CHECK(gevrHandSelected(GUNRIGHT) == ITEM_AK47);
    CHECK(gevrHandSelected(GUNLEFT) == ITEM_GRENADE);
    // Repeated taps use the pending gun, even before its animation completes.
    gevrCycleHandWeapon(GUNRIGHT, 1); CHECK(player.hands[GUNRIGHT].weapon_next_weapon == ITEM_GRENADE);
    gevrCycleHandWeapon(GUNRIGHT, -1); CHECK(player.hands[GUNRIGHT].weapon_next_weapon == ITEM_AK47);
    gevrCycleHandWeapon(GUNRIGHT, -1); CHECK(player.hands[GUNRIGHT].weapon_next_weapon == ITEM_WPPK);
    gevrCycleHandWeapon(GUNRIGHT, 1); CHECK(player.hands[GUNRIGHT].weapon_next_weapon == ITEM_AK47);
    settle(); gevrCycleHandWeapon(GUNLEFT, 1);
    CHECK(gevrHandSelected(GUNLEFT) == ITEM_CAMERA);
    settle(); gevrCycleHandWeapon(GUNLEFT, 1);
    CHECK(gevrHandSelected(GUNLEFT) == ITEM_UNARMED);
    settle(); gevrCycleHandWeapon(GUNLEFT, 1);
    CHECK(gevrHandSelected(GUNLEFT) == ITEM_WPPK);
    CHECK(gevrHandSelected(GUNRIGHT) == ITEM_AK47);
    settle(); gevrCycleHandWeapon(GUNLEFT, -1);
    CHECK(gevrHandSelected(GUNLEFT) == ITEM_UNARMED);
    settle(); gevrCycleHandWeapon(GUNLEFT, -1);
    CHECK(gevrHandSelected(GUNLEFT) == ITEM_CAMERA);
    settle(); gevrCycleHandWeapon(GUNLEFT, -1);
    CHECK(gevrHandSelected(GUNLEFT) == ITEM_GRENADE);
    CHECK(player.ptr_inventory_first_in_cycle == NULL);
    // Pair-only weapons become distinct single entries, with no allocation.
    settle();
    pair.type = INV_ITEM_DUAL; pair.next = &pair;
    pair.type_inv_item.type_dual.weapon_right = ITEM_SNIPERRIFLE;
    pair.type_inv_item.type_dual.weapon_left = ITEM_SNIPERRIFLE;
    player.ptr_inventory_first_in_cycle = &pair;
    CHECK(gevrWeaponPanelBuild() == 6); CHECK(gevrWeaponPanelBuildLeft() == 5);
    CHECK(pair.next == &pair); CHECK(pair.type == INV_ITEM_DUAL);
    // Actual selector equip helper only requests the selected hand.
    GevrWpEntry e = {.right = ITEM_CAMERA, .left = ITEM_SNIPERRIFLE};
    settle(); gevrWeaponPanelEquip(GUNLEFT, &e, 1);
    CHECK(gevrHandSelected(GUNLEFT) == ITEM_SNIPERRIFLE);
    CHECK(gevrHandSelected(GUNRIGHT) == ITEM_AK47);
    settle(); gevrWeaponPanelEquip(GUNRIGHT, &e, 1);
    CHECK(gevrHandSelected(GUNLEFT) == ITEM_SNIPERRIFLE);
    // Multiplayer host rules and remote copies retain their restrictions.
    reset(); online = 1; mode = NET_DUAL_OFF;
    CHECK(!gevrLeftPanelAvailable()); gevrCycleHandWeapon(GUNLEFT, 1);
    CHECK(!player.hands[GUNLEFT].weapon_animation_trigger);
    mode = NET_DUAL_ANY; CHECK(gevrLeftPanelAvailable()); CHECK(gevrWeaponPanelBuildLeft() == 4);
    mode = NET_DUAL_DOUBLES; CHECK(gevrWeaponPanelBuildLeft() == 1);
    pair.type = INV_ITEM_DUAL; pair.next = &pair;
    pair.type_inv_item.type_dual.weapon_right = ITEM_WPPK;
    pair.type_inv_item.type_dual.weapon_left = ITEM_WPPK;
    player.ptr_inventory_first_in_cycle = &pair;
    CHECK(gevrWeaponPanelBuildLeft() == 2);
    remote = 1; CHECK(!gevrLeftPanelAvailable()); gevrCycleHandWeapon(GUNRIGHT, 1);
    CHECK(!player.hands[GUNRIGHT].weapon_animation_trigger);
    remote = 0; spectator = 1; gevrCycleHandWeapon(GUNRIGHT, 1);
    CHECK(!player.hands[GUNRIGHT].weapon_animation_trigger);
    /* down in co-op: a headset's tap changes nothing, and does once revived (the review of 0.6.7) */
    reset(); online = 1; reserve[ITEM_WPPK] = reserve[ITEM_AK47] = 10;
    downed = 1; gevrCycleHandWeapon(GUNRIGHT, 1);
    CHECK(!player.hands[GUNRIGHT].weapon_animation_trigger);
    downed = 0; gevrCycleHandWeapon(GUNRIGHT, 1);
    CHECK(player.hands[GUNRIGHT].weapon_animation_trigger);
    return 0;
}
static void tickDepletion(GUNHAND hand);   /* below: gunfire.c's empty-gun branch */
/* Jungle (tester, 2026-11-05): PP7 and rifle dry, two rounds for the launcher. */
static void jungle(int held) {
    const int items[] = { ITEM_FIST, ITEM_WPPK, ITEM_AK47, ITEM_GRENADELAUNCH, ITEM_CAMERA };
    reset();
    inventoryCount = 5;
    for (int i = 0; i < inventoryCount; i++) { inventoryItems[i] = items[i]; owned[items[i]] = 1; }
    reserve[ITEM_GRENADELAUNCH] = 2;
    player.hands[GUNLEFT].weaponnum = ITEM_UNARMED;
    player.hands[GUNRIGHT].weaponnum = held;
}
EXPORT int test_hand_cycle_ammo(void) {
    // A tap steps over guns with nothing to fire, both ways; bare hands and gadgets stay.
    jungle(ITEM_FIST);
    gevrCycleHandWeapon(GUNRIGHT, 1); CHECK(gevrHandSelected(GUNRIGHT) == ITEM_GRENADELAUNCH);
    settle(); gevrCycleHandWeapon(GUNRIGHT, -1); CHECK(gevrHandSelected(GUNRIGHT) == ITEM_FIST);
    settle(); gevrCycleHandWeapon(GUNRIGHT, -1); CHECK(gevrHandSelected(GUNRIGHT) == ITEM_CAMERA);
    // The gun in this hand still counts its own magazine.
    jungle(ITEM_AK47); player.hands[GUNRIGHT].weapon_ammo_in_magazine = 5;
    CHECK(!gevrCycleItemEmpty(GUNRIGHT, ITEM_AK47)); CHECK(gevrCycleItemEmpty(GUNRIGHT, ITEM_WPPK));
    CHECK(gevrCycleItemEmpty(GUNLEFT, ITEM_AK47));
    // The rifle runs dry: the switch picks the launcher, and a habitual tap while
    // it comes up keeps it; the next tap cycles as usual.
    jungle(ITEM_AK47); tickDepletion(GUNRIGHT);
    CHECK(gevrHandSelected(GUNRIGHT) == ITEM_GRENADELAUNCH);
    nowUs += 300000; gevrCycleHandWeapon(GUNRIGHT, 1);
    CHECK(gevrHandSelected(GUNRIGHT) == ITEM_GRENADELAUNCH);
    gevrCycleHandWeapon(GUNRIGHT, 1); CHECK(gevrHandSelected(GUNRIGHT) == ITEM_CAMERA);
    // Late taps, a keep window of 0 and another selection in between all cycle.
    jungle(ITEM_WPPK); tickDepletion(GUNRIGHT); CHECK(gevrHandSelected(GUNRIGHT) == ITEM_GRENADELAUNCH);
    nowUs += 900000; gevrCycleHandWeapon(GUNRIGHT, 1); CHECK(gevrHandSelected(GUNRIGHT) == ITEM_CAMERA);
    jungle(ITEM_AK47); VrAutoSwitchKeepMs = 0; tickDepletion(GUNRIGHT);
    gevrCycleHandWeapon(GUNRIGHT, 1); CHECK(gevrHandSelected(GUNRIGHT) == ITEM_CAMERA);
    jungle(ITEM_AK47); tickDepletion(GUNRIGHT);
    gunRequestHandWeaponChange(GUNRIGHT, ITEM_FIST, 1);
    gevrCycleHandWeapon(GUNRIGHT, 1); CHECK(gevrHandSelected(GUNRIGHT) == ITEM_GRENADELAUNCH);
    // The left hand keeps its own pick; the right hand's tap is not swallowed by it.
    jungle(ITEM_FIST); reserve[ITEM_SKORPION] = 20; owned[ITEM_SKORPION] = 1;
    inventoryItems[4] = ITEM_SKORPION;   /* a one-handed gun with ammo for the left hand */
    player.hands[GUNLEFT].weaponnum = ITEM_WPPK; tickDepletion(GUNLEFT);
    int leftPick = gevrHandSelected(GUNLEFT);
    CHECK(leftPick == ITEM_GRENADELAUNCH || leftPick == ITEM_SKORPION);
    gevrCycleHandWeapon(GUNRIGHT, 1); CHECK(gevrHandSelected(GUNRIGHT) != ITEM_FIST);
    gevrCycleHandWeapon(GUNLEFT, 1); CHECK(gevrHandSelected(GUNLEFT) == leftPick);
    // Out of everything: bare hands, and the next tap cycles at once.
    jungle(ITEM_AK47); reserve[ITEM_GRENADELAUNCH] = 0; tickDepletion(GUNRIGHT);
    CHECK(gevrHandSelected(GUNRIGHT) == ITEM_FIST);
    gevrCycleHandWeapon(GUNRIGHT, 1); CHECK(gevrHandSelected(GUNRIGHT) == ITEM_CAMERA);
    // Remote mines (tester, test.17 Jungle): no HAS_AMMO flag, so the out-of-ammo
    // switch passes them by, but a tap reaches them while any are left, from the
    // level's start and from bare hands once the guns run dry.
    jungle(ITEM_FIST); inventoryItems[4] = ITEM_REMOTEMINE; owned[ITEM_REMOTEMINE] = 1; reserve[ITEM_REMOTEMINE] = 5;
    CHECK(!gevrCycleItemEmpty(GUNRIGHT, ITEM_REMOTEMINE));
    gevrCycleHandWeapon(GUNRIGHT, 1); CHECK(gevrHandSelected(GUNRIGHT) == ITEM_GRENADELAUNCH);
    settle(); gevrCycleHandWeapon(GUNRIGHT, 1); CHECK(gevrHandSelected(GUNRIGHT) == ITEM_REMOTEMINE);
    jungle(ITEM_AK47); inventoryItems[4] = ITEM_REMOTEMINE; owned[ITEM_REMOTEMINE] = 1; reserve[ITEM_REMOTEMINE] = 5;
    reserve[ITEM_GRENADELAUNCH] = 0; tickDepletion(GUNRIGHT);
    CHECK(gevrHandSelected(GUNRIGHT) == ITEM_FIST);   /* the switch never picks a mine */
    gevrCycleHandWeapon(GUNRIGHT, 1); CHECK(gevrHandSelected(GUNRIGHT) == ITEM_REMOTEMINE);
    reserve[ITEM_REMOTEMINE] = 0; CHECK(gevrCycleItemEmpty(GUNRIGHT, ITEM_REMOTEMINE) || getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_REMOTEMINE);
    // Dam (#234): a guard's KF7 holds every rifle round in its magazine, the reserve
    // is 0, and the sniper rifle shares that ammo. The switch puts the KF7's rounds
    // back in the pool, so a tap reaches the sniper; with nothing loaded it does not.
    jungle(ITEM_AK47); inventoryItems[4] = ITEM_SNIPERRIFLE; owned[ITEM_SNIPERRIFLE] = 1;
    reserve[ITEM_GRENADELAUNCH] = 0; player.hands[GUNRIGHT].weapon_ammo_in_magazine = 18;
    CHECK(!gevrCycleItemEmpty(GUNRIGHT, ITEM_SNIPERRIFLE));
    CHECK(gevrCycleItemEmpty(GUNLEFT, ITEM_SNIPERRIFLE));   /* the other hand's switch frees nothing */
    gevrCycleHandWeapon(GUNRIGHT, 1); CHECK(gevrHandSelected(GUNRIGHT) == ITEM_SNIPERRIFLE);
    jungle(ITEM_AK47); inventoryItems[4] = ITEM_SNIPERRIFLE; owned[ITEM_SNIPERRIFLE] = 1;
    reserve[ITEM_GRENADELAUNCH] = 0;
    CHECK(gevrCycleItemEmpty(GUNRIGHT, ITEM_SNIPERRIFLE));
    gevrCycleHandWeapon(GUNRIGHT, 1); CHECK(gevrHandSelected(GUNRIGHT) == ITEM_FIST);
    return 0;
}
EXPORT int test_mission_gadget_slots(void) {
    const s32 gadgets[]={ITEM_BUG,ITEM_CAMERA,ITEM_MICROCAMERA,ITEM_KEYANALYSERCASE,
        ITEM_DOORDECODER,ITEM_DATATHIEF,ITEM_BOMBDEFUSER,ITEM_BOMBCASE,
        ITEM_GOLDENEYEKEY,ITEM_EXPLOSIVEFLOPPY,ITEM_DATTAPE,ITEM_PLASTIQUE};
    for (unsigned i=0;i<sizeof(gadgets)/sizeof(gadgets[0]);i++) {
        reset(); inventoryItems[3]=gadgets[i]; owned[gadgets[i]]=1;
        missionName=gadgets[i]==ITEM_BUG?"Covert modem\n":"Mission gadget\n";
        for(int hand=0;hand<2;hand++) {
            // The bridge preserves the original wheel while copying live names.
            memset(s_gevrWpList,0x5a,sizeof(s_gevrWpList));
            GevrWpEntry original[GEVR_WP_MAX]; memcpy(original,s_gevrWpList,sizeof(original));
            s_bodyListN[hand]=gevrBodyHandList(hand,s_bodyList[hand],s_bodyNames[hand],BS_LIST);
            CHECK(!memcmp(original,s_gevrWpList,sizeof(original)));
            s32 choices[BS_CHOICES];
            int slot=gadgets[i]==ITEM_PLASTIQUE?GEVR_BS_CHEST:GEVR_BS_BELT;
            int count=gevrBodyChoicesFor(slot,hand,choices),found=0;
            for(int j=0;j<count;j++) found+=choices[j]==gadgets[i];
            CHECK(found==1);
            for(int j=0;j<s_bodyListN[hand];j++) if(s_bodyList[hand][j]==gadgets[i])
                CHECK(!strcmp(s_bodyNames[hand][j],missionName));
        }
        // Inventory loss/stage change removes the gadget without granting it.
        inventoryCount=3;
        for(int hand=0;hand<2;hand++) {
            s_bodyListN[hand]=gevrBodyHandList(hand,s_bodyList[hand],s_bodyNames[hand],BS_LIST);
            s32 choices[BS_CHOICES]; CHECK(!gevrBodyChoicesFor(GEVR_BS_BELT,hand,choices));
        }
    }
    // The same bug item receives its current mission's text override.
    reset(); inventoryItems[3]=ITEM_BUG; owned[ITEM_BUG]=1; missionName="Tracker bug\n";
    s_bodyListN[GUNLEFT]=gevrBodyHandList(GUNLEFT,s_bodyList[GUNLEFT],s_bodyNames[GUNLEFT],BS_LIST);
    int named=0; for(int i=0;i<s_bodyListN[GUNLEFT];i++) if(s_bodyList[GUNLEFT][i]==ITEM_BUG)
        named=!strcmp(s_bodyNames[GUNLEFT][i],"Tracker bug\n");
    CHECK(named && gevrLeftGunOk(ITEM_WATCHLASER) && !gevrLeftGunOk(ITEM_TRIGGER));
    CHECK(!gevrLeftGunOk(ITEM_WATCHCOMMUNICATOR) && !gevrLeftGunOk(ITEM_SUIT_LF_HAND));
    return 0;
}
static int wheelAt(int hand, int index, float deg) {
    float a = deg * (M_TAU_F / 360.0f);
    return gevrWheelStep(hand, index, sinf(a), cosf(a));
}
EXPORT int test_weapon_wheel(void) {
    CHECK(gevrWeaponCategory(ITEM_WPPK) == GEVR_WC_PISTOLS && gevrWeaponCategory(ITEM_GOLDENGUN) == GEVR_WC_PISTOLS);
    CHECK(gevrWeaponCategory(ITEM_AK47) == GEVR_WC_RIFLES && gevrWeaponCategory(ITEM_FNP90) == GEVR_WC_RIFLES);
    CHECK(gevrWeaponCategory(ITEM_SNIPERRIFLE) == GEVR_WC_HEAVY && gevrWeaponCategory(ITEM_ROCKETLAUNCH) == GEVR_WC_HEAVY);
    CHECK(gevrWeaponCategory(ITEM_GRENADE) == GEVR_WC_THROWN && gevrWeaponCategory(ITEM_FIST) == GEVR_WC_THROWN);
    CHECK(gevrWeaponCategory(ITEM_UNARMED) == GEVR_WC_THROWN && gevrWeaponCategory(ITEM_REMOTEMINE) == GEVR_WC_THROWN);
    CHECK(gevrWeaponCategory(ITEM_CAMERA) == GEVR_WC_GADGETS && gevrWeaponCategory(ITEM_WATCHLASER) == GEVR_WC_GADGETS);
    CHECK(gevrWeaponCategory(ITEM_TRIGGER) == GEVR_WC_GADGETS);
    // Fixture list: PP7, KF7, grenade, camera, fists. No heavy weapon.
    reset(); memset(&s_gevrWc, 0, sizeof(s_gevrWc));
    int count = gevrWeaponPanelBuild(), idx = 0;
    gevrWheelOpen(GUNRIGHT, count, idx);
    CHECK(s_gevrWc.n[GEVR_WC_PISTOLS] == 1 && s_gevrWc.n[GEVR_WC_RIFLES] == 1 && s_gevrWc.n[GEVR_WC_HEAVY] == 0);
    CHECK(s_gevrWc.n[GEVR_WC_THROWN] == 2 && s_gevrWc.n[GEVR_WC_GADGETS] == 1);
    // The dead zone keeps the highlight.
    CHECK(gevrWheelStep(GUNRIGHT, 3, 0.3f, 0.3f) == 3);
    // Fixed wedges, 72 degrees each: pistols up, rifles 72, heavy 144, gadgets 216, thrown 288.
    CHECK(gevrWpItem(GUNRIGHT, idx = wheelAt(GUNRIGHT, idx, 0.0f)) == ITEM_WPPK);
    CHECK(gevrWpItem(GUNRIGHT, idx = wheelAt(GUNRIGHT, idx, 72.0f)) == ITEM_AK47);
    CHECK(gevrWpItem(GUNRIGHT, idx = wheelAt(GUNRIGHT, idx, 100.0f)) == ITEM_AK47);
    // An empty wedge is dead: the highlight stays where it was.
    CHECK(gevrWpItem(GUNRIGHT, idx = wheelAt(GUNRIGHT, idx, 144.0f)) == ITEM_AK47);
    CHECK(gevrWpItem(GUNRIGHT, idx = wheelAt(GUNRIGHT, idx, 216.0f)) == ITEM_CAMERA);
    // A wedge holds 6 degrees past its edge (gadgets' is 252).
    CHECK(gevrWpItem(GUNRIGHT, idx = wheelAt(GUNRIGHT, idx, 256.0f)) == ITEM_CAMERA);
    CHECK(gevrWpItem(GUNRIGHT, idx = wheelAt(GUNRIGHT, idx, 260.0f)) == ITEM_GRENADE);
    // Within a wedge the stick changes nothing; the triggers step, wrapping.
    CHECK(gevrWpItem(GUNRIGHT, idx = wheelAt(GUNRIGHT, idx, 310.0f)) == ITEM_GRENADE);
    CHECK(gevrWpItem(GUNRIGHT, idx = gevrWheelCycle(GUNRIGHT, idx, 1)) == ITEM_FIST);
    CHECK(gevrWpItem(GUNRIGHT, idx = gevrWheelCycle(GUNRIGHT, idx, 1)) == ITEM_GRENADE);
    CHECK(gevrWpItem(GUNRIGHT, idx = gevrWheelCycle(GUNRIGHT, idx, -1)) == ITEM_FIST);
    // Coming back to a wedge restores its last pick.
    CHECK(gevrWpItem(GUNRIGHT, idx = wheelAt(GUNRIGHT, idx, 72.0f)) == ITEM_AK47);
    CHECK(gevrWpItem(GUNRIGHT, idx = gevrWheelCycle(GUNRIGHT, idx, 1)) == ITEM_AK47); // one gun: nothing to step to
    gevrWheelStep(GUNRIGHT, idx, 0, 0);
    CHECK(gevrWpItem(GUNRIGHT, idx = wheelAt(GUNRIGHT, idx, 288.0f)) == ITEM_FIST);
    CHECK(gevrWpItem(GUNRIGHT, idx = wheelAt(GUNRIGHT, idx, 350.0f)) == ITEM_WPPK);
    // A heavy weapon fills its wedge.
    inventoryItems[inventoryCount++] = ITEM_SNIPERRIFLE; owned[ITEM_SNIPERRIFLE] = 1;
    count = gevrWeaponPanelBuild(); gevrWheelGroup(GUNRIGHT, count);
    CHECK(gevrWpItem(GUNRIGHT, idx = wheelAt(GUNRIGHT, idx, 144.0f)) == ITEM_SNIPERRIFLE);
    // The left hand's wheel: holstered with the thrown, owned handheld gadgets too.
    reset(); memset(&s_gevrWc, 0, sizeof(s_gevrWc));
    count = gevrWeaponPanelBuildLeft(); gevrWheelOpen(GUNLEFT, count, 0);
    CHECK(s_gevrWc.n[GEVR_WC_GADGETS] == 1);
    for (float d = 0.0f; d < 360.0f; d += 5.0f) {
        int item = gevrWpItem(GUNLEFT, wheelAt(GUNLEFT, 0, d));
        CHECK(item != ITEM_FIST);
    }
    gevrWheelStep(GUNLEFT, 0, 0, 0);
    CHECK(gevrWeaponCategory(gevrWpItem(GUNLEFT, wheelAt(GUNLEFT, 0, 288.0f))) == GEVR_WC_THROWN);
    return 0;
}
s32 currentPlayerEquipWeaponWrapper(GUNHAND hand, s32 item) { player.hands[hand].weapon_next_weapon = item; return 0; }
static void validateNativePair(GUNHAND hand) {
    struct hand *handptr = &player.hands[hand];
    struct hand *temp_v1_5 = &player.hands[1 - hand];
    /* INSERT_PAIR_VALIDATION */
}
EXPORT int test_mission_gadget_ownership(void) {
    const s32 gadgets[]={ITEM_BUG,ITEM_CAMERA,ITEM_MICROCAMERA,ITEM_KEYANALYSERCASE,
        ITEM_DOORDECODER,ITEM_DATATHIEF,ITEM_BOMBDEFUSER,ITEM_BOMBCASE,
        ITEM_GOLDENEYEKEY,ITEM_EXPLOSIVEFLOPPY,ITEM_DATTAPE};
    for(unsigned i=0;i<sizeof(gadgets)/sizeof(gadgets[0]);i++) for(int hand=0;hand<2;hand++) {
        reset(); int other=1-hand, item=gadgets[i];
        inventoryItems[3]=item; owned[item]=1;
        gunRequestHandWeaponChange(hand,item,1);
        CHECK(gevrHandSelected(hand)==item);
        CHECK(!gevrHandItemAllowed(other,item));
        // A second request from an already-open wheel cannot duplicate the item.
        gunRequestHandWeaponChange(other,item,1);
        CHECK(gevrHandSelected(other)!=item);
        settle();
        s_bodyListN[other]=gevrBodyHandList(other,s_bodyList[other],s_bodyNames[other],BS_LIST);
        for(int j=0;j<s_bodyListN[other];j++) CHECK(s_bodyList[other][j]!=item);
        CHECK(gevrHandItemAllowed(hand,item));
        gunRequestHandWeaponChange(hand,hand==GUNLEFT?ITEM_UNARMED:ITEM_FIST,1);
        // Still held during lowering, so the other hand must wait for stowing.
        CHECK(!gevrHandItemAllowed(other,item));
        settle(); CHECK(gevrHandItemAllowed(other,item));
        gunRequestHandWeaponChange(other,item,1); settle();
        CHECK(getCurrentPlayerWeaponId(other)==item);
        // Watch-driven or restored pending state also gets checked at swap time.
        player.hands[hand].weapon_next_weapon=item;
        player.hands[hand].weapon_animation_trigger=1;
        validateNativePair(hand);
        CHECK(player.hands[hand].weapon_next_weapon==(hand==GUNLEFT?ITEM_UNARMED:ITEM_FIST));
        CHECK(getCurrentPlayerWeaponId(other)==item);
    }
    reset(); player.hands[GUNRIGHT].weaponnum=ITEM_PLASTIQUE;
    CHECK(gevrHandItemAllowed(GUNLEFT,ITEM_PLASTIQUE));
    reset(); g_gevrStereo=0; player.hands[GUNRIGHT].weaponnum=ITEM_BUG;
    gunRequestHandWeaponChange(GUNLEFT,ITEM_BUG,1);
    CHECK(player.hands[GUNLEFT].weapon_next_weapon==ITEM_BUG);
    return 0;
}
EXPORT int test_watch_laser_slots(void) {
    for(int models=0;models<2;models++) for(int hand=0;hand<2;hand++) {
        reset(); VrGexGuns=models;
        inventoryItems[3]=ITEM_WATCHLASER; owned[ITEM_WATCHLASER]=1;
        for(int h=0;h<2;h++) {
            s_bodyListN[h]=gevrBodyHandList(h,s_bodyList[h],s_bodyNames[h],BS_LIST);
            s32 choices[BS_CHOICES];int n=gevrBodyChoicesFor(GEVR_BS_BELT,h,choices),found=0;
            for(int j=0;j<n;j++) found+=choices[j]==ITEM_WATCHLASER;
            CHECK(found==1);
        }
        // Either belt/wheel hand equips identical watch and firing-hand roles.
        GevrWpEntry pick={.right=ITEM_WATCHLASER,.left=ITEM_WATCHLASER};
        gevrWeaponPanelEquip(hand,&pick,1);
        CHECK(gevrHandSelected(GUNRIGHT)==ITEM_WATCHLASER);
        CHECK(gevrHandSelected(GUNLEFT)==ITEM_UNARMED);
        settle();CHECK(gevrHandItemAllowed(GUNLEFT,ITEM_WATCHLASER));
        gunRequestHandWeaponChange(hand,ITEM_WATCHLASER,1);
        CHECK(gevrHandSelected(GUNRIGHT)==ITEM_WATCHLASER);
        CHECK(gevrHandSelected(GUNLEFT)==ITEM_UNARMED);
        CHECK(!gevrBodyItemKept(ITEM_TRIGGER) && !gevrBodyItemKept(ITEM_WATCHCOMMUNICATOR));
    }
    VrGexGuns=0;
    return 0;
}
EXPORT int test_watch_laser_exit(void) {
    const int items[]={ITEM_WPPK,ITEM_AK47,ITEM_CAMERA};
    for(int models=0;models<2;models++) for(unsigned i=0;i<sizeof(items)/sizeof(items[0]);i++) {
        reset();VrGexGuns=models;
        player.hands[GUNRIGHT].weaponnum=ITEM_WATCHLASER;
        player.hands[GUNLEFT].weaponnum=ITEM_UNARMED;
        int item=items[i];CHECK(gevrHandItemAllowed(GUNLEFT,item));
        s_bodyListN[GUNLEFT]=gevrBodyHandList(GUNLEFT,s_bodyList[GUNLEFT],s_bodyNames[GUNLEFT],BS_LIST);
        s32 choices[BS_CHOICES];
        int n=gevrBodyChoicesFor(gevrBodySlotForItem(item,GUNLEFT),GUNLEFT,choices),found=0;
        for(int j=0;j<n;j++) found+=choices[j]==item;
        CHECK(found==1);
        GevrWpEntry pick={.right=ITEM_WATCHLASER,.left=item};
        gevrWeaponPanelEquip(GUNLEFT,&pick,1);
        CHECK(gevrHandSelected(GUNRIGHT)==ITEM_FIST && gevrHandSelected(GUNLEFT)==item);
        // The watch rig's tick cannot undo the draw while its old model lowers.
        gevrGexWatchHandsTick();CHECK(gevrHandSelected(GUNLEFT)==item);
        player.hands[GUNRIGHT].weapon_animation_trigger=0;
        player.hands[GUNRIGHT].weapon_action_state=GUN_ANIM_STATE_SWITCH_LOWER;
        gevrGexWatchHandsTick();CHECK(gevrHandSelected(GUNLEFT)==item);
        player.hands[GUNRIGHT].weapon_animation_trigger=1;settle();
        CHECK(getCurrentPlayerWeaponId(GUNRIGHT)==ITEM_FIST && getCurrentPlayerWeaponId(GUNLEFT)==item);
    }
    // A queued watch laser is canceled, but a queued replacement gun is kept.
    reset();VrGexGuns=1;gunRequestHandWeaponChange(GUNRIGHT,ITEM_WATCHLASER,1);
    gunRequestHandWeaponChange(GUNLEFT,ITEM_CAMERA,1);
    CHECK(gevrHandSelected(GUNRIGHT)==ITEM_FIST && gevrHandSelected(GUNLEFT)==ITEM_CAMERA);
    reset();player.hands[GUNRIGHT].weaponnum=ITEM_WATCHLASER;
    gunRequestHandWeaponChange(GUNRIGHT,ITEM_AK47,1);
    gunRequestHandWeaponChange(GUNLEFT,ITEM_CAMERA,1);gevrGexWatchHandsTick();
    CHECK(gevrHandSelected(GUNRIGHT)==ITEM_AK47 && gevrHandSelected(GUNLEFT)==ITEM_CAMERA);
    // The original flat watch rig still clears the offhand weapon.
    reset();g_gevrStereo=0;player.hands[GUNRIGHT].weaponnum=ITEM_WATCHLASER;
    gevrGexWatchHandsTick();CHECK(gevrHandSelected(GUNLEFT)==ITEM_UNARMED);
    VrGexGuns=0;
    return 0;
}
static s32 lvlGetControlsLockedFlag(void) { return 0; }
static int D_80032458;
void autoadvance_on_deplete_all_ammo(void) { gevrAutoAdvanceHand(0); gevrAutoAdvanceHand(1); }
static void tickDepletion(GUNHAND hand) {
    struct hand *handptr = &player.hands[hand], *sp1BC;
    int sp1C4 = get_ammo_type_for_weapon(getCurrentPlayerWeaponId(hand));
    int temp_v0_3;
    /* INSERT_DEPLETION */
}
EXPORT int test_hand_depletion(void) {
    reset(); reserve[ITEM_AK47] = 50;
    player.hands[GUNLEFT].weapon_ammo_in_magazine = 1;
    player.trigger_released = 1;
    tickDepletion(GUNRIGHT);
    CHECK(gevrHandSelected(GUNRIGHT) == ITEM_AK47);
    CHECK(player.hands[GUNLEFT].weaponnum == ITEM_GRENADE);
    CHECK(!player.hands[GUNLEFT].weapon_animation_trigger);
    CHECK(player.hands[GUNLEFT].weapon_ammo_in_magazine == 1);
    reset(); reserve[ITEM_WPPK] = 7; player.hands[GUNRIGHT].weapon_ammo_in_magazine = 3;
    pair.type=INV_ITEM_DUAL;pair.type_inv_item.type_dual.weapon_right=pair.type_inv_item.type_dual.weapon_left=ITEM_WPPK;
    player.trigger_released = 0; gevrVrTriggerDown[GUNRIGHT] = 1; tickDepletion(GUNLEFT);
    CHECK(gevrHandSelected(GUNLEFT) == ITEM_WPPK);
    CHECK(!player.hands[GUNRIGHT].weapon_animation_trigger);
    reset(); gevrAutoAdvanceHand(GUNLEFT);
    CHECK(gevrHandSelected(GUNLEFT) == ITEM_UNARMED);
    reset(); player.hands[GUNRIGHT].weaponnum = ITEM_AK47; reloadCarriesRounds = 1;
    gevrAutoAdvanceHand(GUNRIGHT); CHECK(!player.hands[GUNRIGHT].weapon_animation_trigger);
    reloadCarriesRounds = 0;
    reset(); player.hands[GUNLEFT].weapon_ammo_in_magazine = 1;
    gevrAutoAdvanceHand(GUNLEFT); CHECK(!player.hands[GUNLEFT].weapon_animation_trigger);
    player.hands[GUNLEFT].weapon_ammo_in_magazine = 0; reserve[ITEM_GRENADE] = 2;
    gevrAutoAdvanceHand(GUNLEFT); CHECK(!player.hands[GUNLEFT].weapon_animation_trigger);
    reset(); player.hands[GUNRIGHT].weaponnum = ITEM_TANKSHELLS;
    player.hands[GUNRIGHT].weapon_ammo_in_magazine = 5; reserve[ITEM_WPPK] = 7;
    gevrAutoAdvanceHand(GUNRIGHT); CHECK(player.hands[GUNRIGHT].weapon_next_weapon == ITEM_WPPK);
    CHECK(!player.hands[GUNLEFT].weapon_animation_trigger);
    // Native swap validation must not reject a mix or holster its other hand.
    reset(); player.hands[GUNRIGHT].weapon_next_weapon = ITEM_AK47;
    validateNativePair(GUNRIGHT); CHECK(!player.hands[GUNLEFT].weapon_next_weapon);
    player.hands[GUNLEFT].weapon_next_weapon = ITEM_SNIPERRIFLE;
    validateNativePair(GUNLEFT); CHECK(player.hands[GUNLEFT].weapon_next_weapon == ITEM_SNIPERRIFLE);
    g_gevrStereo = 0; validateNativePair(GUNLEFT);
    CHECK(player.hands[GUNLEFT].weapon_next_weapon == ITEM_UNARMED);
    reset(); owned[ITEM_TRIGGER] = 1; player.hands[GUNRIGHT].weaponnum = ITEM_REMOTEMINE;
    gevrAutoAdvanceHand(GUNRIGHT); CHECK(player.hands[GUNRIGHT].weapon_next_weapon == ITEM_TRIGGER);
    CHECK(!player.hands[GUNLEFT].weapon_animation_trigger);
    /* GE-X: the mines detonate from the watch. Out: the hand stays; none out: on, never to the Detonator */
    reset(); VrGexGuns = 1; minesOut = 1; owned[ITEM_TRIGGER] = 1; player.hands[GUNRIGHT].weaponnum = ITEM_REMOTEMINE;
    gevrAutoAdvanceHand(GUNRIGHT); CHECK(!player.hands[GUNRIGHT].weapon_next_weapon);
    minesOut = 0; gevrAutoAdvanceHand(GUNRIGHT); CHECK(player.hands[GUNRIGHT].weapon_next_weapon != ITEM_TRIGGER);
    VrGexGuns = 0;
    return 0;
}

static u32 inputTime;
static int aDown, xDown, rightGrip, leftGrip, rightTrigger, leftTrigger;
static unsigned padExtra;
s32 gevrWeaponPanelOpen, gevrWeaponPanelLeft, gevrWeaponPanelRelease, gevrWeaponPanelStep;
static int gevrReturnPrompt, gevrSwallowX, gevrSwallowA;
static bool s_vrWheelDropped;   /* input.c (#409): a wheel Drop, its release chooses nothing */
#define GEVR_WEAPON_PANEL_HOLD_MS 350
#define LOGI(...) ((void) 0)
static u32 SDL_GetTicks(void) { return inputTime; }
static int get_button_state(int hand, const char *name) {
    if (!strcmp(name, "a")) return aDown;
    if (!strcmp(name, "x")) return xDown;
    if (!strcmp(name, "trigger")) return hand ? rightTrigger : leftTrigger;
    return hand ? rightGrip : leftGrip;
}
static unsigned tickInput(int stereoplay, int fitting) {
    struct { unsigned button; } pad = {.button = A_BUTTON | padExtra}, *npad = &pad;
    /* INSERT_CYCLING_INPUT */
    return pad.button;
}
EXPORT int test_hand_input(void) {
    reset(); inputTime = 1000;
    reserve[ITEM_WPPK] = reserve[ITEM_AK47] = reserve[ITEM_GRENADE] = 10;   /* a tap skips empty guns (test_hand_cycle_ammo) */
    aDown = xDown = rightGrip = leftGrip = 0; tickInput(0, 0);
    aDown = 1; CHECK(!(tickInput(1, 0) & A_BUTTON));
    inputTime += 80; aDown = 0; CHECK(!(tickInput(1, 0) & A_BUTTON));
    CHECK(gevrHandSelected(GUNRIGHT) == ITEM_AK47);
    CHECK(gevrHandSelected(GUNLEFT) == ITEM_GRENADE);
    settle(); rightGrip = 1; inputTime += 80; aDown = 1; tickInput(1, 0);
    inputTime += 80; aDown = 0;
    CHECK(!(tickInput(1, 0) & (A_BUTTON | Z_TRIG)));
    CHECK(gevrHandSelected(GUNRIGHT) == ITEM_WPPK);
    settle(); rightGrip = 0;
    xDown = 1; inputTime += 80; tickInput(1, 0);
    inputTime += 80; xDown = 0; tickInput(1, 0);
    CHECK(gevrHandSelected(GUNLEFT) == ITEM_CAMERA);
    CHECK(gevrHandSelected(GUNRIGHT) == ITEM_WPPK);
    settle(); leftGrip = 1; xDown = 1; inputTime += 80; tickInput(1, 0);
    inputTime += 80; xDown = 0; tickInput(1, 0);
    CHECK(gevrHandSelected(GUNLEFT) == ITEM_GRENADE);
    settle(); leftGrip = 0;
    aDown = 1; inputTime += 80; tickInput(1, 0);
    inputTime += 351; tickInput(1, 0);
    CHECK(gevrWeaponPanelOpen && !gevrWeaponPanelLeft);
    aDown = 0; tickInput(1, 0);
    CHECK(gevrWeaponPanelRelease && !gevrWeaponPanelOpen);
    CHECK(!player.hands[GUNRIGHT].weapon_animation_trigger);
    gevrWeaponPanelRelease = 0;
    xDown = 1; inputTime += 80; tickInput(1, 0);
    inputTime += 351; tickInput(1, 0);
    CHECK(gevrWeaponPanelOpen && gevrWeaponPanelLeft);
    xDown = 0; tickInput(1, 0);
    CHECK(gevrWeaponPanelRelease && !gevrWeaponPanelOpen);
    CHECK(!player.hands[GUNLEFT].weapon_animation_trigger);
    // A wheel Drop (#409: input.c closes the wheel and sets s_vrWheelDropped): letting go of
    // its button chooses nothing, and the next wheel chooses again.
    gevrWeaponPanelRelease = 0;
    aDown = 1; inputTime += 80; tickInput(1, 0);
    inputTime += 351; tickInput(1, 0); CHECK(gevrWeaponPanelOpen && !s_vrWheelDropped);
    gevrWeaponPanelOpen = 0; s_vrWheelDropped = true;
    aDown = 0; tickInput(1, 0);
    CHECK(!gevrWeaponPanelRelease && !gevrWeaponPanelOpen && !s_vrWheelDropped);
    aDown = 1; inputTime += 80; tickInput(1, 0);
    inputTime += 351; tickInput(1, 0); CHECK(gevrWeaponPanelOpen);
    aDown = 0; tickInput(1, 0); CHECK(gevrWeaponPanelRelease && !gevrWeaponPanelOpen);
    // The wheel's triggers step its category instead of firing: the button hand's forward.
    gevrWeaponPanelRelease = 0; gevrWeaponPanelStep = 0; padExtra = Z_TRIG | R_TRIG;
    aDown = 1; inputTime += 80; tickInput(1, 0);
    inputTime += 351; tickInput(1, 0); CHECK(gevrWeaponPanelOpen);
    rightTrigger = 1; gevrVrTriggerDown[0] = 1;
    CHECK(!(tickInput(1, 0) & (Z_TRIG | R_TRIG))); CHECK(gevrWeaponPanelStep == 1 && !gevrVrTriggerDown[0]);
    tickInput(1, 0); CHECK(gevrWeaponPanelStep == 1);   // held, not repeated
    rightTrigger = 0; tickInput(1, 0); leftTrigger = 1; tickInput(1, 0);
    CHECK(gevrWeaponPanelStep == 0);                     // the other hand's steps back
    leftTrigger = 0; rightTrigger = 1; tickInput(1, 0); CHECK(gevrWeaponPanelStep == 1);
    rightGrip = 1; CHECK(tickInput(1, 0) & R_TRIG); rightGrip = 0;   // the grip still aims
    // Let go of A with the trigger held: still no shot until it is released.
    aDown = 0; CHECK(!(tickInput(1, 0) & Z_TRIG)); CHECK(!gevrWeaponPanelOpen);
    CHECK(!(tickInput(1, 0) & Z_TRIG));
    rightTrigger = 0; tickInput(1, 0);
    rightTrigger = 1; CHECK(tickInput(1, 0) & Z_TRIG);
    rightTrigger = 0; padExtra = 0; gevrWeaponPanelRelease = 0; gevrWeaponPanelStep = 0;
    // Disabled off hand never falls back to native A or changes the right hand.
    reset(); online = 1; mode = NET_DUAL_OFF;
    xDown = 1; inputTime += 80; tickInput(1, 0);
    inputTime += 80; xDown = 0; CHECK(!(tickInput(1, 0) & A_BUTTON));
    CHECK(!player.hands[GUNRIGHT].weapon_animation_trigger);
    CHECK(!player.hands[GUNLEFT].weapon_animation_trigger);
    CHECK(tickInput(0, 0) & A_BUTTON); // Menus/flat play retain the native button.
    CHECK(tickInput(1, 1) & A_BUTTON); // Gun fitting retains its controls.
    return 0;
}

int bondinvHasInvItem(ITEM_IDS item) { return owned[item]; }
bool bondinvHasDualWeapon(ITEM_IDS right,ITEM_IDS left) { return bondinvItemAvailableForHand(right,left); }
int bondinvAddInvItem(ITEM_IDS item) { if(owned[item])return 0;owned[item]=1;inventoryItems[inventoryCount++]=item;return 1; }
int bondinvAddDoublesInvItem(ITEM_IDS right,ITEM_IDS left) {
    if(bondinvHasDualWeapon(right,left))return 0;
    pair.type=INV_ITEM_DUAL;pair.next=&pair;
    pair.type_inv_item.type_dual.weapon_right=right;pair.type_inv_item.type_dual.weapon_left=left;
    player.ptr_inventory_first_in_cycle=&pair;return 1;
}
u32 bondwalkItemCheckBitflags(ITEM_IDS item,u32 flags) { (void)flags;return item==ITEM_WPPK; }
InvItem *bondinvGetDualWeapon(ITEM_IDS right,ITEM_IDS left) { return bondinvHasDualWeapon(right,left)?&pair:NULL; }
void bondinvRemoveItem(InvItem *item) { memset(item,0,sizeof(*item));player.ptr_inventory_first_in_cycle=NULL; }
/* INSERT_PICKUP */
static int pickup(int item) {
    WeaponObjRecord weapon={0};PropRecord prop={0};
    prop.type=PROP_TYPE_WEAPON;prop.obj=(ObjectRecord*)&weapon;
    weapon.type=PROPDEF_COLLECTABLE;weapon.weaponnum=item;weapon.LinkedWeaponType=-1;
    int before=gevrWeaponOwned(item),added=bondinvAddWeaponByProp(&prop);
    reserve[item]+=7;gevrWeaponPickedUp(item,before);return added;
}
/* the second gun of a setup's pair, or of a guard's two (propweaponSetDual) */
static int pickupLinked(int item) {
    WeaponObjRecord weapon={0};PropRecord prop={0};
    prop.type=PROP_TYPE_WEAPON;prop.obj=(ObjectRecord*)&weapon;
    weapon.type=PROPDEF_COLLECTABLE;weapon.weaponnum=item;weapon.LinkedWeaponType=item;
    return bondinvAddWeaponByProp(&prop);
}
EXPORT int test_pickup_ownership(void) {
    reset();CHECK(!gevrHandItemAllowed(GUNLEFT,ITEM_WPPK));
    CHECK(pickup(ITEM_WPPK));CHECK(gevrHandItemAllowed(GUNLEFT,ITEM_WPPK));
    CHECK(!player.hands[GUNRIGHT].weapon_animation_trigger && !player.hands[GUNLEFT].weapon_animation_trigger);
    CHECK(!pickup(ITEM_WPPK)); // Two is the maximum; extra copies only grant ammo.
    reset();player.hands[GUNRIGHT].weaponnum=ITEM_AK47;player.hands[GUNLEFT].weaponnum=ITEM_GRENADE;
    CHECK(!gevrHandItemAllowed(GUNLEFT,ITEM_AK47));CHECK(pickup(ITEM_AK47));
    CHECK(gevrHandItemAllowed(GUNLEFT,ITEM_AK47));CHECK(!player.hands[GUNRIGHT].weapon_animation_trigger);
    CHECK(!player.hands[GUNLEFT].weapon_animation_trigger);
    gunRequestHandWeaponChange(GUNRIGHT,ITEM_WPPK,1);CHECK(!pickup(ITEM_AK47));
    CHECK(gevrHandSelected(GUNRIGHT)==ITEM_WPPK); // Pending manual selection also survives a pickup.
    reset();memset(owned,0,sizeof(owned));owned[ITEM_FIST]=1;inventoryCount=1;inventoryItems[0]=ITEM_FIST;
    player.hands[GUNRIGHT].weaponnum=ITEM_FIST;
    CHECK(pickup(ITEM_WPPK));CHECK(gevrHandSelected(GUNRIGHT)==ITEM_WPPK);
    CHECK(!player.hands[GUNLEFT].weapon_animation_trigger);CHECK(!gevrHandItemAllowed(GUNLEFT,ITEM_WPPK));
    CHECK(pickup(ITEM_WPPK));CHECK(gevrHandItemAllowed(GUNLEFT,ITEM_WPPK));
    CHECK(gevrHandSelected(GUNLEFT)==ITEM_GRENADE);
    settle();gunRequestHandWeaponChange(GUNRIGHT,ITEM_FIST,1);settle();
    CHECK(pickup(ITEM_AK47));CHECK(gevrHandSelected(GUNRIGHT)==ITEM_FIST); // Deliberately selected fists.
    reset();player.hands[GUNRIGHT].weaponnum=ITEM_FIST;reserve[ITEM_WPPK]=1;
    CHECK(pickup(ITEM_AK47));CHECK(!player.hands[GUNRIGHT].weapon_animation_trigger);
    reset();owned[ITEM_SNIPERRIFLE]=0;CHECK(pickup(ITEM_SNIPERRIFLE));CHECK(!player.hands[GUNRIGHT].weapon_animation_trigger);
    reset();online=1;mode=NET_DUAL_OFF;CHECK(pickup(ITEM_WPPK));CHECK(!gevrLeftPanelAvailable());
    mode=NET_DUAL_DOUBLES;CHECK(gevrHandItemAllowed(GUNLEFT,ITEM_WPPK));CHECK(!gevrHandItemAllowed(GUNLEFT,ITEM_AK47));
    mode=NET_DUAL_ANY;CHECK(gevrHandItemAllowed(GUNLEFT,ITEM_AK47));
    // A flat screen. Deathmatch's Dual wield rule: a second copy makes the pair, in both hands.
    reset();g_gevrStereo=0;online=1;mode=NET_DUAL_DOUBLES;CHECK(pickup(ITEM_WPPK));
    CHECK(pair.type==INV_ITEM_DUAL && gevrHandSelected(GUNLEFT)==ITEM_WPPK);
    // Co-op and Horde keep the original's (#365): a second copy is ammo, the hands stay,
    reset();g_gevrStereo=0;online=1;mode=NET_DUAL_ANY;pve=1;CHECK(!pickup(ITEM_WPPK));
    CHECK(pair.type!=INV_ITEM_DUAL && gevrHandSelected(GUNLEFT)==ITEM_GRENADE);
    // and linked guns still make their pair.
    CHECK(pickupLinked(ITEM_WPPK) && pair.type==INV_ITEM_DUAL);
    // Solo on a flat screen, the same.
    reset();g_gevrStereo=0;CHECK(!pickup(ITEM_WPPK));CHECK(pair.type!=INV_ITEM_DUAL);
    CHECK(pickupLinked(ITEM_WPPK) && pair.type==INV_ITEM_DUAL);
    // A headset in co-op has solo's hands: a second copy pairs, and the left takes any gun carried.
    reset();online=1;mode=NET_DUAL_ANY;pve=1;CHECK(gevrHandItemAllowed(GUNLEFT,ITEM_AK47));
    CHECK(!gevrHandItemAllowed(GUNLEFT,ITEM_WPPK));CHECK(pickup(ITEM_WPPK));
    CHECK(pair.type==INV_ITEM_DUAL && gevrHandItemAllowed(GUNLEFT,ITEM_WPPK));
    CHECK(!player.hands[GUNLEFT].weapon_animation_trigger);
    // The headset's screen mode (the play mode switch): a copy pair is put away with the left hand's gun,
    reset();CHECK(pickup(ITEM_WPPK));gunRequestHandWeaponChange(GUNLEFT,ITEM_WPPK,1);settle();
    CHECK(getCurrentPlayerWeaponId(GUNLEFT)==ITEM_WPPK);
    g_gevrStereo=0;g_gevrFlatScreen=1;gevrCopyPairsTick();
    CHECK(pair.type!=INV_ITEM_DUAL && gevrHandSelected(GUNLEFT)==ITEM_UNARMED);settle();
    CHECK(!pickup(ITEM_WPPK) && pair.type!=INV_ITEM_DUAL);   // and a further copy there is ammo
    // and comes back in the headset, to the hand that held it.
    g_gevrStereo=1;g_gevrFlatScreen=0;gevrCopyPairsTick();
    CHECK(pair.type==INV_ITEM_DUAL && gevrHandSelected(GUNLEFT)==ITEM_WPPK);settle();
    // A pause or a cutscene leaves stereo, not the headset: nothing is put away.
    g_gevrStereo=0;gevrCopyPairsTick();CHECK(pair.type==INV_ITEM_DUAL && gevrHandSelected(GUNLEFT)==ITEM_WPPK);
    // Linked guns' pair is the game's own: it stays on a flat screen, also once a copy pair.
    reset();pickupLinked(ITEM_WPPK);CHECK(pair.type==INV_ITEM_DUAL);g_gevrStereo=0;g_gevrFlatScreen=1;gevrCopyPairsTick();CHECK(pair.type==INV_ITEM_DUAL);
    reset();CHECK(pickup(ITEM_WPPK));pickupLinked(ITEM_WPPK);g_gevrStereo=0;g_gevrFlatScreen=1;gevrCopyPairsTick();
    CHECK(pair.type==INV_ITEM_DUAL);
    // Co-op and Horde put a headset's copy pair away as solo does; deathmatch's rule keeps a flat screen's.
    reset();online=1;mode=NET_DUAL_ANY;pve=1;CHECK(pickup(ITEM_WPPK));
    g_gevrStereo=0;g_gevrFlatScreen=1;gevrCopyPairsTick();CHECK(pair.type!=INV_ITEM_DUAL);
    reset();g_gevrStereo=0;g_gevrFlatScreen=1;online=1;mode=NET_DUAL_DOUBLES;CHECK(pickup(ITEM_WPPK));
    gevrCopyPairsTick();CHECK(pair.type==INV_ITEM_DUAL);
    // Another player's copy on this machine is not ours to put away.
    reset();online=1;mode=NET_DUAL_ANY;pve=1;remote=1;bondinvAddDoublesInvItem(ITEM_WPPK,ITEM_WPPK);
    gevrCopyPairRow()[ITEM_WPPK]=GEVR_COPYPAIR_HELD;g_gevrStereo=0;g_gevrFlatScreen=1;gevrCopyPairsTick();
    CHECK(pair.type==INV_ITEM_DUAL);
    // A new life's inventory has nothing put away.
    reset();CHECK(pickup(ITEM_WPPK));g_gevrStereo=0;g_gevrFlatScreen=1;gevrCopyPairsTick();CHECK(pair.type!=INV_ITEM_DUAL);
    gevrCopyPairsReset();g_gevrStereo=1;g_gevrFlatScreen=0;gevrCopyPairsTick();CHECK(pair.type!=INV_ITEM_DUAL);
    CHECK(!gevrWeaponUsesCopies(ITEM_GRENADE));CHECK(!gevrWeaponUsesCopies(ITEM_CAMERA));
    CHECK(gevrWeaponUsesCopies(ITEM_AK47));CHECK(gevrWeaponUsesCopies(ITEM_WPPK));
    reset();player.hands[GUNRIGHT].weaponnum=ITEM_FIST;owned[ITEM_SNIPERRIFLE]=1;
    gevrWeaponPickedUp(ITEM_SNIPERRIFLE,0);CHECK(!player.hands[GUNRIGHT].weapon_animation_trigger); // Dry weapon.
    return 0;
}
static ModelNode cuff_nodes[6];
static union ModelRwData cuff_data[6];
static int character_body;
u16 get_player_mp_char_body(s32 slot) { (void)slot;return character_body; }
s32 fileGetBondForCurrentFolder(void) { return 0; }
union ModelRwData *modelGetNodeRwData(Model *model,ModelNode *node) {
    (void)model;return &cuff_data[node-cuff_nodes];
}
static int coop, hands_choice, solo_body=-1, spectating=-1;
int gevrCoopActive(void) { return coop; }
int netSpectatorTarget(void) { return spectating; }
s32 gevrLookHands(s32 slot) { (void)slot;return hands_choice; }
s32 gevrLookSoloBond(s32 *body,s32 *head) { (void)head;if(solo_body<0)return 0;*body=solo_body;return 1; }
#include "gevr_look.h"
/* INSERT_CUFF */
/* INSERT_SELECT_CUFF */
static int worn(void) {
    Model model={0};ModelFileHeader header={0};ModelNode *switches[9]={0};
    for(int i=0;i<6;i++){switches[i+3]=&cuff_nodes[i];cuff_nodes[i].Opcode=MODELNODE_OPCODE_SWITCH;}
    header.Switches=switches;header.numSwitches=9;memset(cuff_data,0,sizeof(cuff_data));
    bondviewSelectCuff(&model,&header,3);
    int on=-1;for(int i=0;i<6;i++)if(*(s32*)&cuff_data[i]){if(on>=0)return -2;on=i;}
    return on;   /* 0 boiler, 1 tuxedo, 2 Connery, 3 blue, 4 jungle, 5 snow */
}
EXPORT int test_character_sleeves(void) {
    /* #405: Dab's Mod's table (gewatch.c watchCuffForChr) and ours on top; -1 none */
    CHECK(gevrBodyCuff(BODY_Brosnan_Tuxedo)==CUFF_BROSNAN);
    CHECK(gevrBodyCuff(BODY_Jungle_Commando)==CUFF_JUNGLE);
    CHECK(gevrBodyCuff(BODY_Parka)==CUFF_SNOW);
    CHECK(gevrBodyCuff(BODY_Siberian_Guard_1_Mishkin)==CUFF_SNOW);   /* Dab's: Mishkin's winter coat */
    CHECK(gevrBodyCuff(BODY_Siberian_Special_Forces)==CUFF_SNOW);
    CHECK(gevrBodyCuff(BODY_Special_Operations_Uniform)==CUFF_BOILER);
    CHECK(gevrBodyCuff(BODY_Formal_Wear)==CUFF_BLUE);                /* as solo pairs them */
    CHECK(gevrBodyCuff(BODY_Scientist_1_Male)==CUFF_BOILER);         /* ours, kept */
    CHECK(gevrBodyCuff(BODY_Trevelyan_006)==CUFF_BOILER && gevrBodyCuff(BODY_Ourumov)==CUFF_JUNGLE
          && gevrBodyCuff(BODY_Baron_Samedi)==CUFF_SNOW);
    CHECK(gevrBodyCuff(BODY_Male_Mishkin)==-1 && gevrBodyCuff(BODY_Xenia)==-1);
    /* a match without a sleeve of its own: the blue suit; co-op: the mission's; flat the same as VR */
    reset();online=1;coop=0;hands_choice=0;solo_body=-1;spectating=-1;player.bondtype=CUFF_JUNGLE;
    character_body=BODY_Xenia;CHECK(worn()==3);
    g_gevrStereo=0;CHECK(worn()==3);character_body=BODY_Parka;CHECK(worn()==5);g_gevrStereo=1;
    coop=1;character_body=BODY_Xenia;CHECK(worn()==4);character_body=BODY_Parka;CHECK(worn()==5);coop=0;
    /* the Hands setting beats the outfit, in a match and solo */
    hands_choice=GEVR_HANDS_BOILER;CHECK(worn()==0);hands_choice=GEVR_HANDS_TUXEDO;CHECK(worn()==1);
    online=0;CHECK(worn()==1);hands_choice=0;online=1;
    /* a spectator in a player's eyes: theirs (gevrLookHands asks the followed slot) */
    spectating=2;character_body=BODY_Jungle_Commando;CHECK(worn()==4);spectating=-1;
    /* solo: no look, the mission's outright; a look's body with a sleeve, that; else the mission's */
    online=0;player.bondtype=CUFF_BLUE;CHECK(worn()==3);player.bondtype=CUFF_BOILER;CHECK(worn()==0);
    solo_body=BODY_Jungle_Fatigues;CHECK(worn()==4);solo_body=BODY_Xenia;CHECK(worn()==0);
    solo_body=-1;player.bondtype=CUFF_JUNGLE;
    reset();online=1;player.bondtype=CUFF_JUNGLE;
    Model model={0};ModelFileHeader header={0};ModelNode *switches[9]={0};
    for(int i=0;i<6;i++){switches[i+3]=&cuff_nodes[i];cuff_nodes[i].Opcode=MODELNODE_OPCODE_SWITCH;}
    header.Switches=switches;header.numSwitches=9;
    int bodies[]={BODY_Brosnan_Tuxedo,BODY_Scientist_1_Male,BODY_Parka,BODY_Male_Mishkin,BODY_Jungle_Commando};
    int indices[]={1,0,5,3,4};
    for(int b=0;b<5;b++) {
        character_body=bodies[b];memset(cuff_data,0,sizeof(cuff_data));bondviewSelectCuff(&model,&header,3);
        for(int i=0;i<6;i++)CHECK(*(s32*)&cuff_data[i]==(i==indices[b]));
        CHECK(player.bondtype==CUFF_JUNGLE); // No mutation of single-player stage state.
    }
    online=0;character_body=BODY_Parka;bondviewSelectCuff(&model,&header,3);
    CHECK(*(s32*)&cuff_data[4] && !*(s32*)&cuff_data[5]);   /* solo, no look: the mission's, not the body's */
    // A partial table must not dereference bytes after its last switch.
    ModelNode *shortTable[2]={&cuff_nodes[0],(ModelNode *)0xc1e};
    header.Switches=shortTable;header.numSwitches=1;
    player.bondtype=CUFF_BOILER;bondviewSelectCuff(&model,&header,0);
    CHECK(*(s32*)&cuff_data[0]);
    bondviewSelectCuff(&model,&header,1);bondviewSelectCuff(&model,&header,-1);
    header.Switches=NULL;bondviewSelectCuff(&model,&header,0);
    // Exact GE-X shotgun layout: 28 original slots + absent/held payload.
    // Texture data follows slot 29; original cuff selection must touch neither.
    ModelNode *shotgun[31]={0};shotgun[29]=&cuff_nodes[0];shotgun[30]=(ModelNode *)0xc1e;
    for(int hand=0;hand<2;hand++) {
        ModelFileHeader *gex=&player.copy_of_body_obj_header[hand];
        gex->Switches=shotgun;gex->numSwitches=30;gexHands[hand]=1;
        *(s32*)&cuff_data[0]=7;bondviewSelectCuff(&model,gex,29);
        CHECK(*(s32*)&cuff_data[0]==7);gexHands[hand]=0;
    }
    return 0;
}
