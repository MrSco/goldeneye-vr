#include "system.h"
#include <stdlib.h>
#include <os_extension.h>
#include <PR/os.h>
#include "bondview.h"
#include <bondconstants.h>
#include <bondgame.h>
#include "boss.h"
#include "deb.h"
#include "debugmenu.h"
#include "game/dyn.h"
#include "game/game_debug.h"
#include "game/file.h"
#include "game/file2.h"
#include "game/indy_comms.h"
#include "init.h"
#include "joy.h"
#include "game/lv.h"
#include "game/front.h"
#include "mema.h"
#include "memp.h"
#include "music.h"
#include "game/ob.h"
#include "ramrom.h"
#include "random.h"
#include "rmon.h" /*<PR/rmon.h>*/
#include "sched.h"
#include "speed_graph.h"
#include "token.h"
#include "tlb_manage.h"
#include "fr.h"
#include "game/image.h"
#include "vi.h"
#include "game/bg.h"
#include "game/debugmenu_handler.h"
#include "game/lv.h"
#include "game/ramromreplay.h"
#include "game/rsp.h"
#include "game/stan.h"
#include "game/textrelated.h"
#include "game/player.h"
#include "game/chrai.h"
#include "game/frametiming.h"
#include "PR/R4300.h"
#include "gevr_rom_segments.h"
#include "gevr_sched.h"
#ifdef GEVR
#include "gevr_romlayout.h"
#endif

#ifdef GEVR
#include "net_match.h"   /* NET_COOP_RESULT_* (integer-only) */
extern bool netIsActive(void);
extern uint32_t netGetRandomSeed(void);
extern void netPoll(void);
extern void gevrLobbyGameTick(void);
extern void gevrLobbySessionStopped(void);
extern void netDiscoveryUpdate(u32 current_time_ms);
extern void netPlayerSyncBeforeTick(s32 playernum);
extern void netPlayerSyncAfterTick(s32 playernum);
extern u64 sysGetMicroseconds(void);
extern bool netSlotOccupied(int slot);
extern int gevrCouchLoadPlayers(int players, int eligible);   /* a couch match's drop-in seats (net_core.c) */
extern int gevrCouchSeats(void);
extern int gevrSlotInWorld(int slot);
extern int gevrViewsBySeat(void);
extern bool netTakeRoundReset(void);
extern void netStageLoaded(void);
extern void netCoopStageLoaded(void);   /* co-op (#94): a new mission's guards (net_coop.c) */
extern int netCoopActive(void);
extern int netCoopSession(void);
extern int netInMatchLobby(void);   /* the pre-match lobby: the session lasts through its title stage */
extern void netCoopMissionEnded(int result);
extern int netGetLocalSlot(void);
static bool s_net_slot_enabled[MAX_PLAYER_COUNT];
static bool s_net_session_started;

/* couch co-op left from its menus (front.c gevrCouchCoopLeave): the title stage
 * goes on, not reloaded as for a session that dropped */
void bossNetSessionForget(void)
{
    s_net_session_started = FALSE;
}
static bool s_net_config_on_load;   /* a round reset's settings wait for its stage's load */

/* A match joined or hosted from the front end (vr_menus.cpp gevrMpLoadMatch): its
 * stage, and its settings with it, as a round reset loads one (below): the title's
 * frame never runs on the match's globals */
void bossNetLoadRound(void)
{
    extern int netRoundLoadStage(void);
    s_net_config_on_load = TRUE;
    bossSetLoadedStage(netRoundLoadStage());
}
#endif

/**
 * @file boss.c
 * @brief Main game loop and initialization functions.
 * 
 * This file contains the core functions that drive the game loop, manage stages, and handle debug operations.
 */


// #define	OS_CLOCK_RATE		62500000LL
// #define OS_CPU_COUNTER       (OS_CLOCK_RATE * 3 / 4)

#ifdef REFRESH_PAL

    #define CYCLES_PER_FRAME    ((u32) OS_CPU_COUNTER / 50U) // 937,500
    #define INTERVAL_INTER_MATH    (CYCLES_PER_FRAME / 2U) // 468,750

    // this is: frameDelay * 931050 - 465525
    #define MAIN_LOOP_TICK_INTERVAL frameDelay * (CYCLES_PER_FRAME - 6450U) - (INTERVAL_INTER_MATH - 3225U)

#else

    #define CYCLES_PER_FRAME    ((u32) OS_CPU_COUNTER / 60U) // 781,250
    #define INTERVAL_INTER_MATH    (CYCLES_PER_FRAME / 2U) // 390,625

    // note: 3225U * 5/6 = 2687.5
    #define MAIN_LOOP_TICK_INTERVAL (INTERVAL_INTER_MATH - 2688U) // 387,937

#endif

/**
 * Copied from n64devkit\ultra\usr\src\pr\demos_old\simple\gfx.h
 */
typedef union {

    struct {
        short   type;
    } gen;

    struct {
        short   type;
    } done;

    OSScMsg      app;

} GFXMsg;

// forward declarations
void bossMainloop(void);

/* data */
u32 g_BossDebugNoticeEntry = 0;
s32 g_DebugAndUpdateStageFlag = FALSE;
s32 g_StageNum = LEVELID_TITLE;
u32 g_CurentMMallocValue = 0x234800;
#ifdef GEVR
/*
 * The mema heap holds the streamed room geometry (bg.c bgLoadRoomModelData).
 * 300 KB was sized for the cartridge's display lists; the host's converted
 * ones are bigger, and stereo's wider view keeps more rooms visible at once.
 * When a room's load failed it was silently not drawn and the sky showed
 * through (the Dam tunnel in stereo). GEVR PC ships GETV_VR_ROOMHEAP=4096 KB.
 */
#define GEVR_ROOM_HEAP (4096 * 1024)
u32 g_CurentMaMallocValue = GEVR_ROOM_HEAP;
#else
u32 g_CurentMaMallocValue = 0x4B000;
#endif
s32 g_ShowMemUseFlag = FALSE;
s32 g_ShowMemBarsFlag = FALSE;

struct memallocstring memallocstringtable[] = {
{ LEVELID_DAM,          "-ml0 -me0 -mgfx70  -mvtx50 -mt625 -ma275"},
{ LEVELID_FACILITY,     "-ml0 -me0 -mgfx70  -mvtx50 -mt650 -ma160"},
{ LEVELID_RUNWAY,       "-ml0 -me0 -mgfx100 -mvtx50 -mt610 -ma300"},
{ LEVELID_SURFACE,      "-ml0 -me0 -mgfx70  -mvtx50 -mt600 -ma300"},
{ LEVELID_BUNKER1,      "-ml0 -me0 -mgfx100 -mvtx50 -mt700 -ma150"},
{ LEVELID_SILO,         "-ml0 -me0 -mgfx70  -mvtx50 -mt660 -ma150"},
{ LEVELID_FRIGATE,      "-ml0 -me0 -mgfx70  -mvtx50 -mt750 -ma225"},
{ LEVELID_SURFACE2,     "-ml0 -me0 -mgfx100 -mvtx50 -mt550 -ma350"},
{ LEVELID_BUNKER2,      "-ml0 -me0 -mgfx100 -mvtx50 -mt725 -ma150"},
{ LEVELID_STATUE,       "-ml0 -me0 -mgfx70  -mvtx50 -mt750 -ma800"},
{ LEVELID_ARCHIVES,     "-ml0 -me0 -mgfx70  -mvtx50 -mt600 -ma250"},
{ LEVELID_STREETS,      "-ml0 -me0 -mgfx60  -mvtx40 -mt635 -ma290"},
{ LEVELID_DEPOT,        "-ml0 -me0 -mgfx60  -mvtx50 -mt710 -ma300"},
{ LEVELID_TRAIN,        "-ml0 -me0 -mgfx100 -mvtx50 -mt600 -ma200"},
{ LEVELID_JUNGLE,       "-ml0 -me0 -mgfx70  -mvtx50 -mt500 -ma200"},
{ LEVELID_CONTROL,      "-ml0 -me0 -mgfx70  -mvtx50 -mt671 -ma200"},
{ LEVELID_CRADLE,       "-ml0 -me0 -mgfx100 -mvtx50 -mt650 -ma250"},
{ LEVELID_CAVERNS,      "-ml0 -me0 -mgfx100 -mvtx50 -mt530 -ma250"},
{ LEVELID_AZTEC,        "-ml0 -me0 -mgfx60  -mvtx40 -mt855 -ma135"},
{ LEVELID_EGYPT,        "-ml0 -me0 -mgfx100 -mvtx50 -mt600 -ma250"},
{ LEVELID_CITADEL,      "-ml0 -me0 -mgfx100 -mvtx50 -mt650 -ma150"},
{ LEVELID_CUBA,         "-ml0 -me0 -mgfx100 -mvtx50 -mt300 -ma300"},
{ LEVELID_TITLE,        "-ml0 -me0 -mgfx80 -mvtx20 -mt646 -ma001"},
{ 0x5B,                 "-ml0 -me0 -mgfx60 -mvtx20 -mt500 -ma001"},
{ 0x63,                 "-ml0 -me0 -mgfx60 -mvtx20 -mt500 -ma001"},
{ LEVELID_TEMPLE,       "-ml0 -me0 -mgfx130 -mvtx100 -mt390 -ma100"},
{ LEVELID_COMPLEX,      "-ml0 -me0 -mgfx130 -mvtx100 -mt400 -ma100"},
{ LEVELID_LIBRARY,      "-ml0 -me0 -mgfx130 -mvtx100 -mt400 -ma100"},
{ LEVELID_BASEMENT,     "-ml0 -me0 -mgfx130 -mvtx100 -mt400 -ma100"},
{ LEVELID_STACK,        "-ml0 -me0 -mgfx130 -mvtx100 -mt400 -ma100"},
{ LEVELID_CAVES,        "-ml0 -me0 -mgfx130 -mvtx100 -mt400 -ma300"},
{ LEVELID_BUNKER2_MP ,  "-ml0 -me0 -mgfx130 -mvtx100 -mt550 -ma170"},
{ LEVELID_ARCHIVES_MP , "-ml0 -me0 -mgfx80  -mvtx100 -mt550 -ma250"},
{ LEVELID_CAVERNS_MP ,  "-ml0 -me0 -mgfx130 -mvtx100 -mt440 -ma220"},
{ LEVELID_FACILITY_MP , "-ml0 -me0 -mgfx90  -mvtx100 -mt550 -ma230"},
{ LEVELID_EGYPT_MP ,    "-ml0 -me0 -mgfx110 -mvtx100 -mt350 -ma400"},
#ifdef GEVR
/* Statue and Cradle online (#95; Rare cut them from the MP menu, front.c
 * multi_stage_setups): the MP stages' display list buffers, the solo
 * missions' texture and room budgets */
{ LEVELID_STATUE_MP ,   "-ml0 -me0 -mgfx130 -mvtx100 -mt750 -ma800"},
{ LEVELID_CRADLE_MP ,   "-ml0 -me0 -mgfx130 -mvtx100 -mt650 -ma250"},
#endif
{ LEVELID_DEFAULT,      "-ml0 -me0 -mgfx100 -mvtx50 -mt700 -ma400"},
{ 0x0, },
{ 0x0, },
{ 0x0, }
};

s32 g_MainStageNum = LEVELID_NONE;
s32 g_BossIsDebugMenuOpen = FALSE;

OSScMsg g_bossGfxDoneMsg = { OS_SC_DONE_MSG };


// extern declarations
extern struct player *g_CurrentPlayer;

/**
 * 6930    70005D30
 *     ??? - uses "-level_", "-m" strings
 */


void bossInitMainthreadData(void)
{
    OSMesg bossmsg;
    OSTimer bosstimer;
    OSMesgQueue bossmq;
    uintptr_t start;
    u32 unused;
    s32 i;

    debInit();
    romCreateMesgQueue();
    tlbmanageEstablishManagementTable();
    image_entries_load();
    mempInit();
    memaInit();
    bgInit();
    viInit();
    viInitVideoSettings();
    indycommInit();
    g_DebugAndUpdateStageFlag = rmonGetToken();
    obInit();
    rspInit();
    dynInit();
    joyInit();
    osCreateMesgQueue(&bossmq, &bossmsg, 1);

    for (i = 0; i != MAXCONTROLLERS; i++)
    {
        osSetTimer(&bosstimer, OS_USEC_TO_CYCLES(100000), 0, &bossmq, &bossmsg);
        osRecvMesg(&bossmq, &bossmsg, OS_MESG_BLOCK);
        if (i == 1)
        {
            joyCheckStatusThreadSafe();
        }
        else if (i >= 2)
        {
            joyConsumeSamplesWrapper();
        }
    }

    if (tokenFind(1, "-level_") == 0)
    {
        g_DebugAndUpdateStageFlag = 1;
    }

    stanInit();
    gameInit();

    if (g_DebugAndUpdateStageFlag != 0)
    {
        tokenSetString("          -ml0 -me0 -mgfx100 -mvtx50 -mt700 -ma400");
    }

    if (tokenFind(1, "-m") != 0)
    {
        g_CurentMMallocValue = (s32) (strtol(tokenFind(1, "-m"), 0, 0) << 0xa);
    }

#ifdef GEVR
    /*
     * There is no MIPS address segmentation here, and the heap is an ordinary
     * allocation, so its base is already the address to use. Going through
     * PHYS_TO_K0(osVirtualToPhysical(...)) would not: PHYS_TO_K0 is
     * ((u32)(x)|0x80000000) in C, which truncates a 64-bit heap base to its low
     * word. Every pool built from it then pointed into nothing.
     */
    start = (uintptr_t)_bssSegmentEnd;
    mempCheckMemflagTokens(start,
            (s32)((uintptr_t)tlbmanageGetTlbAllocatedBlock() - start));
#else
    start = (PHYS_TO_K0(osVirtualToPhysical(_bssSegmentEnd)));
    mempCheckMemflagTokens(start, ((u32)tlbmanageGetTlbAllocatedBlock() - (u32)start));
#endif
    mempResetBank(MEMPOOL_PERMANENT);
    langInit();
    lvInit();
    bossInit();
    textInit();
    debmenuInit();
    default_player_perspective_and_height();
    store_osgetcount();
    null_init_main_1();
    speedgraphInit();
    set_gu_scale();
    null_init_main_2();
    casingsInit();
    alloc_load_expand_ani_table();
    init_weapon_animation_groups_maybe();
    reset_counter_rand_body_head();
    null_init_main_3();
    init_player_gait_object();
    initGameData();
    fileResetRamRomSave();
    clear_ramrom_block_buffer_heading_ptrs();
}

/**
 * 6BF4    70005FF4
 *     1 ->"show mem use" debug memory display [800241B4]; fry AT,T6
 */
void bossEnableShowMemUseFlag(void) {
    g_ShowMemUseFlag=TRUE;
}

/**
 * 6C04    70006004
 *     toggle "show mem bars" [800241B8]; fries V0,T6,T7
 */
void bossMemBarsFlagToggle(void) {
    g_ShowMemBarsFlag = g_ShowMemBarsFlag ^ 1;
}

/**
 * 6C1C    7000601C
 *     loads primary resources and starts main program loop
 *     this is infinite.  Loops unconditionally: JAL 70006060
 */
void bossEntry(void) {
    bossInitMainthreadData();
    rspAllocateBuffers();
    musicSeqPlayerInit();
    while(1){
       bossMainloop();
    }
}

/**
 * Main program loop.
 *
 * 6C60    70006060
 *
 * Seems to have been based on devkit example at one point,
 * n64devkit\ultra\usr\src\pr\demos_old\simple\simple.c
 *
 * loop:
 *         70006090 tests memstring for "-level_##"
 *         700060DC if not title, tests memstring for "-hard#"
 *         70006160 follows...
 *         700061FC test if debug console unconnected [800241A4]
 *         700062EC follows...
 *         700062FC tests memstring for "-ma"
 *         7000633C allocates "-ma" bytes to mem bank 4
 *         7000635C reset player data pointers
 *         70006364 offsets stage number based on number of players unless main menu
 *         700063A0 parses and sets memory allocation, loads stage, etc.
 *         ...
 *         70006708 displays memory usage when active
 *         70006724 displays in-game debugger when active
 *         7000674C writes a full sync, end display list combo
 *         7000676C display mem use when active    [800241B4]
 *         700067A8 display mem bars when active    [800241B8]
 *         700067C0 follows...
 *         700067D8 tests if "u64.taskgrab.#.core" activated and dumps memory
 *         70006854 follows... (700068BC - stop demos)
 */
#ifdef GEVR
/*
 * A level's loading screen (port/vr/gevr_loading.cpp, every platform, every
 * level) and what is loaded behind it (#269). With Bean on: Bean's level and sky (gevr_bean_world.c built them on
 * their first frame, a frozen picture of about 1.3 s at the Dam on a PC and
 * far longer on an Apple TV HD), the level's pictures to the GPU (each first
 * sight stalled a frame through the fly-in), and the watch arm's mesh (the
 * first pause, and the GEVR menu's, loaded it mid-frame). Before netStageLoaded
 * and netCoopStageLoaded, so an online player says it has loaded once it has
 * all of it. The level, sky and arm are CPU work, built on a thread of their
 * own so the screen keeps moving (gevrLoadingBehind); the pictures are GL
 * work, on this thread.
 */
static void gevrStageFrontBuild(void *world)
{
    extern int gevrBeanWorldPrepare(void);
    extern void gevrBeanPrewarm(const char *name);
    *(s32 *)world = gevrBeanWorldPrepare();
    gevrBeanPrewarm("Csuit_lf_handZ");
}

extern void gevrLoadingBegin(void);
extern void gevrLoadingStatus(const char *status, float progress);
extern void gevrLoadingEnd(void);

static void gevrStageFrontLoad(void)
{
    extern int gevrBeanIsEnabled(void);
    extern void gevrBeanLoadingBegin(void);
    extern void gevrBeanLoadingEnd(void);
    extern int gfx_prewarm_bean_textures(void);
    extern void gevrLoadingBehind(void (*work)(void *), void *arg);
    const u64 t0 = sysGetMicroseconds();
    s32 world = 0, uploaded = 0;
    if (gevrBeanIsEnabled()) {
        gevrLoadingStatus("Building level", 0.0f);
        gevrBeanLoadingBegin();
        gevrLoadingBehind(gevrStageFrontBuild, &world);
        gevrLoadingStatus("Loading level textures", 0.8f);
        uploaded = gfx_prewarm_bean_textures();
        gevrBeanLoadingEnd();
    }
    gevrLoadingEnd();
    sysLogPrintf(LOG_NOTE, "stage: front-load %s, %d pictures to the GPU, %llu ms",
                 world ? "built Bean's level" : "no Bean level", uploaded,
                 (unsigned long long)((sysGetMicroseconds() - t0) / 1000));
}
#endif

#ifdef GEVR
/*
 * The launcher (joining or hosting a match) and the dedicated server name the match's
 * stage before the boot (bossSetLoadedStage), and the boot loads g_StageNum, which
 * netApplyMatchConfig already made that stage. The boot's load was then thrown away and
 * the same stage loaded again: a third loading screen on a headset (the boot's, the
 * stage's, the stage's again) and netStageLoaded twice, for every online deathmatch,
 * Horde and lobby launch (owner, 2026-12-02, spectating on Quest). One load does.
 * Here rather than at those callers: co-op had dropped its call for the same reason
 * (#94), and a caller added later is covered too.
 */
static void gevrBootStageOnce(void)
{
    if (g_MainStageNum >= 0 && g_MainStageNum == g_StageNum)
    {
        sysLogPrintf(LOG_NOTE, "stage: the boot loads %d, the match's stage: no second load", g_StageNum);
        g_MainStageNum = LEVELID_NONE;
    }
}
#endif

void bossMainloop(void)
{
    // declarations

    s32 done;
    const unsigned char *tokenFindLevel;
    GFXMsg *localGfxFrameMsg; // sp 468
    OSScMsg localGfxDoneMsg; // sp 436
    s32 stringIndex;
    s32 toggleFlag; // sp 428
    Gfx *gdl; // sp424
    Gfx *firstGdl;
    u32 nowCount;
    s32 i;
    s32 count;
    s8 joyStickXPos;
    s8 joyStickYPos;
    u16 joyButtons;
    struct player *localPlayer;
    s32 localSelectedNumPlayers;
    u32 pendingGfx = 0;
    s32 freeGfx;
    s32 mainTickElapsed;
    uintptr_t rspReplyMsg; /* an address; as s32 it lost its top half and the reply landed nowhere */

    u32 unused_stackpadding_[56];

    // end declarations

    done = 0;
    reset_mem_bank_5();

    if (tokenFind(1, "-level_") != NULL)
    {
        tokenFindLevel = (const unsigned char *)tokenFind(1, "-level_");

        // quick hack strltolon, converts the two digit ASCII level to 32bit int
        // eg, "09" = 48*10 + 57 - 528 = 9
        g_StageNum = (((s32)(tokenFindLevel[0] * 10) + (s32)tokenFindLevel[1]) - 0x210);
    }

    if (g_StageNum != LEVELID_TITLE)
    {
        if (gamemode != GAMEMODE_MULTI)
        {
            fileValidateSaves();
            fileSetCurrentFolder(FOLDER1);
            set_selected_difficulty(DIFFICULTY_AGENT);
            set_solo_and_ptr_briefing(g_StageNum);

            if (tokenFind(1, "-hard"))
            {
                // convert ASCII difficulty value to int in set difficulty calls eg '1' = 49, 49-48 = 1
                set_selected_difficulty(*(const unsigned char*)tokenFind(1, "-hard") - '0');
                lvlSetSelectedDifficulty(*(const unsigned char*)tokenFind(1, "-hard") - '0');
            }
        }
#ifdef GEVR
        else
        {
            /*
             * An online match boots here from the launcher, past the legal
             * screen that reads the saves (front.c). Unread, saves[] was all
             * zeros, folder 1 matched its first slot, and every stage start
             * (init_watch_at_start_of_stage) set the music and effects volume
             * from it: 0, a silent match (#62). Read as the menus do; the
             * match then takes folder 1's settings, as a menu launch with no
             * folder chosen would.
             */
            fileValidateSaves();
        }
#endif
    }

    nowCount = osGetCount();
#ifdef GEVR
    if (netIsActive()) {
        randomSetSeed(netGetRandomSeed());
    } else {
        randomSetSeed(nowCount);
    }
#else
    randomSetSeed(nowCount);
#endif
#ifdef GEVR
    gevrBootStageOnce();
#endif

    // 'done' value never changes, and control never breaks -- infinite loop
    while (!done)
    {
        localGfxFrameMsg = NULL;
        localGfxDoneMsg = g_bossGfxDoneMsg;
        toggleFlag = 0;
        pendingGfx = 0;

#ifdef GEVR
        if (g_StageNum != LEVELID_TITLE) gevrLoadingBegin();
#endif
        test_if_recording_demos_this_stage_load(g_StageNum, lvlGetSelectedDifficulty());
        if (g_DebugAndUpdateStageFlag)
        {
            stringIndex = -1;

#ifdef GEVR
            /* an online co-op mission takes its solo memory split (#94) */
            if (g_StageNum != LEVELID_TITLE && get_selected_num_players() >= 2 && !gevrCoopActive())
#else
            if (g_StageNum != LEVELID_TITLE && get_selected_num_players() >= 2)
#endif
            {
                stringIndex = 0;

                while(memallocstringtable[stringIndex].id)
                {
                    if (memallocstringtable[stringIndex].id == (g_StageNum + 400))
                    {
                        break;
                    }

                    stringIndex++;
                }

                if (memallocstringtable[stringIndex].id == 0)
                {
                    stringIndex = -1;
                }
            }

            if (stringIndex)
            {
                // empty
            }

            if (stringIndex < 0)
            {
                stringIndex = 0;

                while(memallocstringtable[stringIndex].id)
                {
                    if (memallocstringtable[stringIndex].id == g_StageNum)
                    {
                        break;
                    }

                    stringIndex++;
                }
            }

#ifdef GEVR
            {
                /* a hack campaign's own split (gevr_romcampaign.c installMemStrings) */
                const char *hack = gevrRomStageMemString(g_StageNum,
                        g_StageNum != LEVELID_TITLE && get_selected_num_players() >= 2 && !gevrCoopActive());

                tokenSetString(hack ? hack : memallocstringtable[stringIndex].string);
            }
#else
            tokenSetString(memallocstringtable[stringIndex].string);
#endif
        }

        mempResetBank(MEMPOOL_STAGE);
#ifdef GEVR
        /*
         * Title does not load a background, so this pointer would keep
         * addressing the stage just freed. Sound-path setup walks it after
         * the bank is reused (Quest 2 crash 65a366e6, Statue back to title).
         * A real stage sets it again in load_bg_file.
         */
        g_BgPortals = NULL;
        {
            /* the Diorama's plucked figures belong to the stage just freed, a restart of the
             * same one too (gevrMrRoomTick only sees a stage number change) */
            extern void gevrMrStageReset(void);
            gevrMrStageReset();
            /* the new stage loads its own fog and near and far planes (bgfog.c) */
            extern void gevrFogStageReset(void);
            gevrFogStageReset();
        }
#endif
        obBlankResourcesLoadedInBank(MEMPOOL_STAGE);
        if (tokenFind(1, "-ma"))
        {
            g_CurentMaMallocValue = (s32) (strtol(tokenFind(1, "-ma"), NULL, 0) * 1024);
        }
#ifdef GEVR
        /*
         * Stage -ma tokens size the cartridge's room heap, even in retail
         * GoldenEye. Converted display lists and stereo need the 4 MB floor
         * GEVR PC ships (ROOMHEAP=4096) after these tokens are parsed. Keep
         * larger explicit heaps for campaigns that request them.
         */
        if (g_CurentMaMallocValue < GEVR_ROOM_HEAP)
        {
            g_CurentMaMallocValue = GEVR_ROOM_HEAP;
        }
#endif

        memaReset(mempAllocBytesInBank(g_CurentMaMallocValue, MEMPOOL_STAGE), g_CurentMaMallocValue);
        reset_play_data_ptrs();

        localSelectedNumPlayers = 0;
        if (g_StageNum != LEVELID_TITLE)
        {
            localSelectedNumPlayers = 1;
            if (get_selected_num_players() >= 2)
            {
                localSelectedNumPlayers = get_selected_num_players();
            }
        }
#ifdef GEVR
        {
            /* a couch match of two or three loads four: a pad can drop in (net_core.c) */
            s32 couch = FALSE;
#ifdef GEVR_FLAT
            extern s32 g_gevrStereo;
            extern s32 gevrCouchRoomForDropIns(s32 seated);   /* front.c: the scenario's size, no 2.x styles */
            couch = g_StageNum != LEVELID_TITLE && !g_gevrStereo && !get_is_ramrom_flag() && !gevrCoopActive()
                && gevrCouchRoomForDropIns(localSelectedNumPlayers);
#endif
            localSelectedNumPlayers = gevrCouchLoadPlayers(localSelectedNumPlayers, couch);
            if (gevrCouchSeats() > 0)
            {
                extern void gevrCouchPrepareSeats(s32 seated);
                gevrCouchPrepareSeats(gevrCouchSeats());
                sysLogPrintf(LOG_NOTE, "couch: %d seated, four loaded for drop-ins", gevrCouchSeats());
            }
        }
#endif

        init_player_data_ptrs_construct_viewports(localSelectedNumPlayers);
        dynInitMemory();
        joyCheckStatusThreadSafe();
        lvlStageLoad(g_StageNum);
#ifdef GEVR
        if (g_StageNum != LEVELID_TITLE) {
            gevrStageFrontLoad();
        } else {
            gevrLoadingEnd();
        }
        /* a co-op party's menus are the title stage: the session goes on (#94) */
        /* and so is the pre-match lobby (docs/match-lobby.md) */
        if (s_net_session_started && g_StageNum == LEVELID_TITLE && !netCoopSession() && !netInMatchLobby())
            gevrLobbySessionStopped();
        for (int slot = 0; slot < MAX_PLAYER_COUNT; slot++) s_net_slot_enabled[slot] = TRUE;
        s_net_session_started = netIsActive() && (g_StageNum != LEVELID_TITLE || netCoopSession() || netInMatchLobby());
        netCoopStageLoaded();   /* a load, which netStageLoaded's other calls are not */
        {
            extern void gevrBotStageLoaded(void);
            extern void gevrSndPathStageLoaded(void);
            gevrBotStageLoaded();   /* the bots' props, routes and players were the last stage's */
            gevrSndPathStageLoaded();   /* how sound travels between this stage's rooms */
        }
        netStageLoaded();
#endif
        sysLogPrintf(LOG_NOTE, "stage: loading: lvlStageLoad done (stage pool %d bytes left)", mempGetBankSizeLeft(MEMPOOL_STAGE));
        viInitBuffers();
        debmenuRefresh();
        {
            /* a test's: the load ends with no retrace since the last tick (frametiming.c) */
            static s32 stall = -1;
            if (stall < 0) { const char *e = getenv("GEVR_TEST_STALL_LOAD_WAIT"); stall = e && e[0] == '1'; }
            if (stall) {
                sysSleep(200000);   /* 20 ms: the clock's 16 ms inside a frame is used up */
                copy_of_osgetcount_value_1 = osGetCount();
                sysLogPrintf(LOG_NOTE, "stage: loading: test stall before the first frame");
            }
        }
        waitForNextFrame();
        sysLogPrintf(LOG_NOTE, "stage: loading: first frame waited");
        speedgraphMarkerCommit();

        if(1); // regalloc
        if(1);

        while (osRecvMesg(&gfxFrameMsgQ, (OSMesg *)&localGfxFrameMsg, OS_MESG_NOBLOCK) == 0)
        {
           // empty
        }

        if(1); // regalloc
        if(1);

        while (g_MainStageNum < 0 || pendingGfx != 0)
        {
            osRecvMesg(&gfxFrameMsgQ, (OSMesg *)&localGfxFrameMsg, OS_MESG_BLOCK);

            switch (localGfxFrameMsg->gen.type)
            {
                case (OS_SC_RETRACE_MSG):
                {
#ifdef DEBUG
    /* debug logging from simple.c, I think this requires #include <ultralog.h>
    * //    if (logging)
    * //        osLogEvent(log, LOG_RETRACE, 1, pendingGfx);
    */
#endif

                    mainTickElapsed = (u32) (osGetCount() - copy_of_osgetcount_value_1);
                    if (mainTickElapsed < MAIN_LOOP_TICK_INTERVAL)
                    {
                        // nothing to do.
                    }
                    else
                    {
                        if (g_MainStageNum < 0 && pendingGfx < 2U)
                        {
                            if (get_is_ramrom_flag())
                            {
                                iterate_ramrom_entries_handle_camera_out();
                            }
                            else
                            {
                                waitForNextFrame();
                            }

                            speedgraphRenderGraph();
                            speedgraphMarkerCommit();
                            speedgraphMarkerHandler(0x20000);
                            joyConsumeSamplesWrapper();
                            permit_stderr(0);

                            gdl = firstGdl = dynGetMasterDisplayList();

#ifdef DEBUGMENU
                            //ported from pd beta, official way to open debug menu
			                // If menu is open (?) or player has pressed C down + C up
			                if (g_BossIsDebugMenuOpen || joyGetButtons(0, U_CBUTTONS | D_CBUTTONS) == (U_CBUTTONS | D_CBUTTONS)) {
			                	joyStickXPos = joyGetStickX(0);
			                	joyStickYPos = joyGetStickY(0);
			                	joyButtons = joyGetButtons(0, ANY_BUTTON);
			                	g_BossIsDebugMenuOpen = debug_menu_processor(joyStickXPos, joyStickYPos, joyButtons, joyGetButtonsPressedThisFrame(0, ANY_BUTTON));
			                } else if (joyGetButtons(0, START_BUTTON) == 0) {
                                g_DebugMode = g_DebugHighlightedOption;
			                } else
#endif
#ifndef DEBUGMENU
                            if (g_BossIsDebugMenuOpen)
#endif
                            {
			                	joyStickXPos = joyGetStickX(0);
			                	joyStickYPos = joyGetStickY(0);
			                	joyButtons = joyGetButtons(0, ANY_BUTTON);
			                	g_BossIsDebugMenuOpen = debug_menu_processor(joyStickXPos, joyStickYPos, joyButtons, joyGetButtonsPressedThisFrame(0, ANY_BUTTON));
			                }
#ifdef GEVR
                            {
                                netPoll();
                                gevrLobbyGameTick();
                                netDiscoveryUpdate((u32)(sysGetMicroseconds() / 1000));
                                if (s_net_session_started && !netIsActive())
                                    bossSetLoadedStage(LEVELID_TITLE);
                                if (netTakeRoundReset()) {
                                    /*
                                     * The next round's stage, the vote's map among them
                                     * (net_core.c). Its settings apply as it loads (below):
                                     * this frame finishes the stage it began, and a co-op
                                     * party's menus (the title stage) and missions must not
                                     * see each other's globals (#94).
                                     */
                                    extern int netRoundLoadStage(void);
                                    s_net_config_on_load = TRUE;
                                    bossSetLoadedStage(netRoundLoadStage());
                                }
                                if (gevrViewsBySeat()) {   /* online, or a couch match's empty seats */
                                    for (i = 0; i < getPlayerCount(); i++) {
                                        if (g_playerPointers[i] && g_playerPointers[i]->prop) {
                                            bool occupied = gevrSlotInWorld(i);
                                            if (occupied != s_net_slot_enabled[i]) {
                                                if (occupied) chrpropEnable(g_playerPointers[i]->prop);
                                                else chrpropDisable(g_playerPointers[i]->prop);
                                                s_net_slot_enabled[i] = occupied;
                                            }
                                        }
                                    }
                                }
                            }
#endif
                            gevrSchedTraceMenu(get_currentmenu(), 0);
                            lvlManageMpGame();
                            gevrSchedTraceMenu(get_currentmenu(), 1);
                            shuffle_player_ids();

                            if (g_StageNum != LEVELID_TITLE)
                            {
                                for (i = 0; i < getPlayerCount(); i++)
                                {
                                    s32 playernum = get_nth_player_from_shuffled(i);
                                    if (!gevrSlotInWorld(playernum)) continue;
                                    set_cur_player(playernum);

                                    localPlayer = g_CurrentPlayer;
                                    viSetViewSize(localPlayer->viewx, localPlayer->viewy);

                                    localPlayer = g_CurrentPlayer;
                                    viSetViewPosition(localPlayer->viewleft, localPlayer->viewtop);

#ifdef GEVR
                                    {
                                        /* a character chosen in the match: this player's body (bondview2.c) */
                                        extern void gevrNetBodyFollowsCharacter(void);
                                        gevrNetBodyFollowsCharacter();
                                    }
                                    netPlayerSyncBeforeTick(playernum);
                                    {
                                        /* the host's bot: its AI fills the pad the tick reads (gevr_bot.c) */
                                        extern s32 gevrBotTickBegin(s32 slot);
                                        extern void gevrBotTickEnd(s32 slot, s32 began);
                                        s32 bot = gevrBotTickBegin(playernum);

                                        lvlViewMoveTick();
                                        gevrBotTickEnd(playernum, bot);
                                    }
#else
                                    lvlViewMoveTick();
#endif
#ifdef GEVR
                                    netPlayerSyncAfterTick(playernum);
#endif
                                }
#ifdef GEVR
                                {
                                    /* the restart key or chord (#280): this stage again, after the ticks */
                                    extern void gevrSpeedrunRestartTick(void);
                                    gevrSpeedrunRestartTick();
                                }
                                {
                                    /* mods' scripts (gevr_modscript.c): tick(dt) once the players have
                                     * ticked, and a stopped or paused mod's note on this player's screen */
                                    extern void gevrModScriptFrame(int ticks);
                                    extern const char *gevrModScriptTakeNote(void);
                                    extern int netGetLocalSlot(void);
                                    const char *modNote;

                                    gevrModScriptFrame(speedgraphframes);
                                    modNote = gevrModScriptTakeNote();
                                    if (modNote) {
                                        const s32 local = netIsActive() ? netGetLocalSlot() : 0;
                                        const s32 was = get_cur_playernum();

                                        if (local >= 0 && local < getPlayerCount() && g_playerPointers[local]) {
                                            set_cur_player(local);
                                            hudmsgBottomShow((char *)modNote);
                                            set_cur_player(was);
                                        }
                                    }
                                }
#endif
                            }

                            gdl = lvlRender(gdl);

                            // Lets Visualise the Coverage Value used for Scilohete Anti-Ailising (edges)
                            // (done on the VI), also produces a cool looking linemode - providing AA is working.
#ifndef GEVR /* GEVR draws Line mode world edges in OpenGL (gfx_opengl.cpp). */
                            if (get_debug_VisCVG_flag())
                            {
                                gDPPipeSync(gdl++); // 0xe7000000, 0x00000000
                                gDPSetCycleType(gdl++, G_CYC_1CYCLE); // 0xba001402, 0x00000000
                                gDPSetBlendColor(gdl++, 0xff, 0xff, 0xff, 0xff); // 0xf9000000, 0xffffffff
                                gDPSetPrimDepth(gdl++, 0xffff, 0xffff); // 0xee000000, 0xffffffff
                                gDPSetDepthSource(gdl++, G_ZS_PRIM); // 0xb9000201, 0x00000004
                                gDPSetRenderMode(gdl++, G_RM_VISCVG, G_RM_VISCVG2); // 0xb900031d, 0x0fa54040
                                gDPFillRectangle(gdl++, 0, 0, viGetX() - 1, viGetY() - 1);
                            }
#endif

                            gdl = debmenuDraw(gdl);

                            if (get_memusage_display_flag())
                            {
                                gdl = speedgraphDisplayMetrics(gdl);
                            }

                            if (g_BossIsDebugMenuOpen)
                            {
                                debugmenuUpdate();
                                gdl = debugmenuRender(gdl);
                            }

                            gDPFullSync(gdl++); // 0xe9000000, 0x00000000
                            gSPEndDisplayList(gdl++); // 0xb8000000, 0x00000000

                            if (g_ShowMemUseFlag)
                            {
                                nulled_mempLoopAllMemBanks();
                                memaDumpPrePostMerge();
                                dynRemovedFunc(gdl);
                                nullsub_41(0);
                                g_ShowMemUseFlag = 0;
                            }

                            if (g_ShowMemBarsFlag)
                            {
                                dynDrawMembars(gdl);
                            }

                            /* GEVR also validates the completed master list here,
                             * before its active buffer changes or the task runs. */
                            freeGfx = dynGetFreeGfx2(gdl);
                            dynSwapBuffers();
                            video_related_8();

                            if ((get_debug_taskgrab_val())
                                && (joyGetButtonsPressedThisFrame(0, (A_BUTTON | B_BUTTON)))
                                && (joyGetButtons(0, (A_BUTTON | B_BUTTON)) == (A_BUTTON | B_BUTTON)))
                            {
                                static s32 taskgrab_ramdump_num = 1;
                                u8 taskGrabBuffer[28];
                                s32 taskGrabFileSize;

                                while (1)
                                {
                                    s32 unusedSprintf = sprintf(taskGrabBuffer, "u64.taskgrab.%d.core", taskgrab_ramdump_num);

                                    if (indycommHostCheckFileExists(taskGrabBuffer, &taskGrabFileSize) != NULL)
                                    {
                                        taskgrab_ramdump_num++;
                                        continue;
                                    }

                                    break;
                                }

                                indycommHostSendDump(taskGrabBuffer, (u8*)0x80000000, 0x400000);
                            }

                            rspReplyMsg = (uintptr_t)(&localGfxDoneMsg);
                            rspGfxTaskStart(firstGdl, gdl, 0, (s32*)rspReplyMsg);

                            pendingGfx++;
                            memaSingleDefragPass();
#ifdef VERSION_EU
                            eu_sub_7f0c00a4();
#endif
                            toggleFlag ^= 1;

                            speedgraphMarkerHandler(0x10000);
                            if(1);
                        }
                    }
                }
                break;

                case (OS_SC_DONE_MSG):
                    pendingGfx--;
                    break;

                case OS_SC_PRE_NMI_MSG: // message when the console's power is being cut off
                    pendingGfx = 4U;    // this stops any further graphics processing
                    break;
            }
        }

        lvlUnloadStageTextData();
        sysLogPrintf(LOG_NOTE, "stage: unloaded stage text data");
        stop_demo_playback();
        mempNullNextEntryInBank(MEMPOOL_STAGE);
        obBlankResourcesLoadedInBank(MEMPOOL_STAGE);

#if defined(VERSION_EU)
        if(1);
#endif

        g_StageNum = g_MainStageNum;
        g_MainStageNum = LEVELID_NONE;
#ifdef GEVR
        /* a round reset's settings, now that its stage is the one to load (above) */
        if (s_net_config_on_load)
        {
            extern void netApplyMatchConfig(void);
            s_net_config_on_load = FALSE;
            if (netIsActive())
            {
                netApplyMatchConfig();
            }
        }
#endif
        sysLogPrintf(LOG_NOTE, "stage: switching to %d", g_StageNum);
    }

    // if(gdl) also works here.
    if (!gdl)
        // removed ... or ido?
    ;

    sub_GAME_7F0D1A7C();
}

#ifdef GEVR_WEB
/*
 * Non-blocking browser entry/step pair driven by emscripten_set_main_loop
 * (port/src/main.c). Keeps the exact same stage load, tick, render, and stage
 * unload sequence as bossMainloop() without blocking on osRecvMesg().
 */
static s32 s_webStageLoaded;
static s32 s_webToggleFlag;
static u32 s_webPendingGfx;
static OSScMsg s_webGfxDoneMsg;

void bossWebInit(void)
{
    const unsigned char *tokenFindLevel;
    u32 nowCount;

    bossInitMainthreadData();
    rspAllocateBuffers();
    musicSeqPlayerInit();

    reset_mem_bank_5();
    if (tokenFind(1, "-level_") != NULL) {
        tokenFindLevel = (const unsigned char *)tokenFind(1, "-level_");
        g_StageNum = (((s32)(tokenFindLevel[0] * 10) + (s32)tokenFindLevel[1]) - 0x210);
    }
    if (g_StageNum != LEVELID_TITLE) {
        if (gamemode != GAMEMODE_MULTI) {
            fileValidateSaves();
            fileSetCurrentFolder(FOLDER1);
            set_selected_difficulty(DIFFICULTY_AGENT);
            set_solo_and_ptr_briefing(g_StageNum);
            if (tokenFind(1, "-hard")) {
                set_selected_difficulty(*(const unsigned char *)tokenFind(1, "-hard") - '0');
                lvlSetSelectedDifficulty(*(const unsigned char *)tokenFind(1, "-hard") - '0');
            }
        } else {
            fileValidateSaves();
        }
    }
    nowCount = osGetCount();
    if (netIsActive()) {
        randomSetSeed(netGetRandomSeed());
    } else {
        randomSetSeed(nowCount);
    }
    gevrBootStageOnce();
    if (g_StageNum != LEVELID_TITLE) gevrLoadingBegin();
    s_webStageLoaded = 0;
    s_webToggleFlag = 0;
    s_webPendingGfx = 0;
    s_webGfxDoneMsg = g_bossGfxDoneMsg;
}

static void bossWebLoadStage(void)
{
    GFXMsg *localGfxFrameMsg = NULL;
    s32 stringIndex;
    s32 localSelectedNumPlayers;

    s_webGfxDoneMsg = g_bossGfxDoneMsg;
    s_webToggleFlag = 0;
    s_webPendingGfx = 0;

    test_if_recording_demos_this_stage_load(g_StageNum, lvlGetSelectedDifficulty());
    if (g_DebugAndUpdateStageFlag) {
        stringIndex = -1;
        if (g_StageNum != LEVELID_TITLE && get_selected_num_players() >= 2 && !gevrCoopActive()) {
            stringIndex = 0;
            while (memallocstringtable[stringIndex].id) {
                if (memallocstringtable[stringIndex].id == (g_StageNum + 400)) break;
                stringIndex++;
            }
            if (memallocstringtable[stringIndex].id == 0) stringIndex = -1;
        }
        if (stringIndex < 0) {
            stringIndex = 0;
            while (memallocstringtable[stringIndex].id) {
                if (memallocstringtable[stringIndex].id == g_StageNum) break;
                stringIndex++;
            }
        }
        {
            const char *hack = gevrRomStageMemString(g_StageNum,
                    g_StageNum != LEVELID_TITLE && get_selected_num_players() >= 2 && !gevrCoopActive());
            tokenSetString(hack ? hack : memallocstringtable[stringIndex].string);
        }
    }

    mempResetBank(MEMPOOL_STAGE);
    g_BgPortals = NULL;
    obBlankResourcesLoadedInBank(MEMPOOL_STAGE);
    if (tokenFind(1, "-ma")) {
        g_CurentMaMallocValue = (s32)(strtol(tokenFind(1, "-ma"), NULL, 0) * 1024);
    }
    if (g_CurentMaMallocValue < GEVR_ROOM_HEAP) {
        g_CurentMaMallocValue = GEVR_ROOM_HEAP;
    }
    memaReset(mempAllocBytesInBank(g_CurentMaMallocValue, MEMPOOL_STAGE), g_CurentMaMallocValue);
    reset_play_data_ptrs();

    localSelectedNumPlayers = 0;
    if (g_StageNum != LEVELID_TITLE) {
        localSelectedNumPlayers = 1;
        if (get_selected_num_players() >= 2) {
            localSelectedNumPlayers = get_selected_num_players();
        }
    }
    {
        s32 couch = FALSE;
        extern s32 g_gevrStereo;
        extern s32 gevrCouchRoomForDropIns(s32 seated);
        couch = g_StageNum != LEVELID_TITLE && !g_gevrStereo && !get_is_ramrom_flag() && !gevrCoopActive()
            && gevrCouchRoomForDropIns(localSelectedNumPlayers);
        localSelectedNumPlayers = gevrCouchLoadPlayers(localSelectedNumPlayers, couch);
        if (gevrCouchSeats() > 0) {
            extern void gevrCouchPrepareSeats(s32 seated);
            gevrCouchPrepareSeats(gevrCouchSeats());
        }
    }

    init_player_data_ptrs_construct_viewports(localSelectedNumPlayers);
    dynInitMemory();
    joyCheckStatusThreadSafe();
    lvlStageLoad(g_StageNum);
    if (g_StageNum != LEVELID_TITLE) {
        gevrStageFrontLoad();
    } else {
        gevrLoadingEnd();
    }
    if (s_net_session_started && g_StageNum == LEVELID_TITLE && !netCoopSession() && !netInMatchLobby())
        gevrLobbySessionStopped();
    for (int slot = 0; slot < MAX_PLAYER_COUNT; slot++) s_net_slot_enabled[slot] = TRUE;
    s_net_session_started = netIsActive() && (g_StageNum != LEVELID_TITLE || netCoopSession() || netInMatchLobby());
    netCoopStageLoaded();
    {
        extern void gevrBotStageLoaded(void);
        extern void gevrSndPathStageLoaded(void);
        gevrBotStageLoaded();
        gevrSndPathStageLoaded();
    }
    netStageLoaded();
    sysLogPrintf(LOG_NOTE, "stage: loading: lvlStageLoad done (stage pool %d bytes left)", mempGetBankSizeLeft(MEMPOOL_STAGE));
    viInitBuffers();
    debmenuRefresh();
    waitForNextFrame();
    speedgraphMarkerCommit();
    while (osRecvMesg(&gfxFrameMsgQ, (OSMesg *)&localGfxFrameMsg, OS_MESG_NOBLOCK) == 0) {}
    s_webStageLoaded = 1;
}

static void bossWebUnloadStage(void)
{
    lvlUnloadStageTextData();
    sysLogPrintf(LOG_NOTE, "stage: unloaded stage text data");
    stop_demo_playback();
    mempNullNextEntryInBank(MEMPOOL_STAGE);
    obBlankResourcesLoadedInBank(MEMPOOL_STAGE);

    g_StageNum = g_MainStageNum;
    g_MainStageNum = LEVELID_NONE;
    if (s_net_config_on_load) {
        extern void netApplyMatchConfig(void);
        s_net_config_on_load = FALSE;
        if (netIsActive()) {
            netApplyMatchConfig();
        }
    }
    sysLogPrintf(LOG_NOTE, "stage: switching to %d", g_StageNum);
    if (g_StageNum != LEVELID_TITLE) gevrLoadingBegin();
    s_webStageLoaded = 0;
}

void bossWebStep(void)
{
    extern s32 gevrSchedWebBeginTick(void);
    extern void gevrSchedWebPresent(void);
    GFXMsg *localGfxFrameMsg = NULL;

    if (!s_webStageLoaded) {
        bossWebLoadStage();
        return;
    }

    while (osRecvMesg(&gfxFrameMsgQ, (OSMesg *)&localGfxFrameMsg, OS_MESG_NOBLOCK) == 0) {
        if (localGfxFrameMsg && localGfxFrameMsg->gen.type == OS_SC_DONE_MSG && s_webPendingGfx > 0) {
            s_webPendingGfx--;
        }
    }

    if (g_MainStageNum >= 0 && s_webPendingGfx == 0) {
        bossWebUnloadStage();
        return;
    }

    if (!gevrSchedWebBeginTick()) {
        return;
    }

    if (g_MainStageNum < 0 && s_webPendingGfx < 2U) {
        Gfx *gdl, *firstGdl;
        s32 i;
        struct player *localPlayer;
        uintptr_t rspReplyMsg;

        if (get_is_ramrom_flag()) {
            iterate_ramrom_entries_handle_camera_out();
        } else {
            waitForNextFrame();
        }

        speedgraphRenderGraph();
        speedgraphMarkerCommit();
        speedgraphMarkerHandler(0x20000);
        joyConsumeSamplesWrapper();
        permit_stderr(0);

        gdl = firstGdl = dynGetMasterDisplayList();

        if (g_BossIsDebugMenuOpen) {
            s8 joyStickXPos = joyGetStickX(0);
            s8 joyStickYPos = joyGetStickY(0);
            u16 joyButtons = joyGetButtons(0, ANY_BUTTON);
            g_BossIsDebugMenuOpen = debug_menu_processor(joyStickXPos, joyStickYPos, joyButtons, joyGetButtonsPressedThisFrame(0, ANY_BUTTON));
        }

        netPoll();
        gevrLobbyGameTick();
        netDiscoveryUpdate((u32)(sysGetMicroseconds() / 1000));
        if (s_net_session_started && !netIsActive())
            bossSetLoadedStage(LEVELID_TITLE);
        if (netTakeRoundReset()) {
            extern int netRoundLoadStage(void);
            s_net_config_on_load = TRUE;
            bossSetLoadedStage(netRoundLoadStage());
        }
        if (gevrViewsBySeat()) {
            for (i = 0; i < getPlayerCount(); i++) {
                if (g_playerPointers[i] && g_playerPointers[i]->prop) {
                    bool occupied = gevrSlotInWorld(i);
                    if (occupied != s_net_slot_enabled[i]) {
                        if (occupied) chrpropEnable(g_playerPointers[i]->prop);
                        else chrpropDisable(g_playerPointers[i]->prop);
                        s_net_slot_enabled[i] = occupied;
                    }
                }
            }
        }

        gevrSchedTraceMenu(get_currentmenu(), 0);
        lvlManageMpGame();
        gevrSchedTraceMenu(get_currentmenu(), 1);
        shuffle_player_ids();

        if (g_StageNum != LEVELID_TITLE) {
            for (i = 0; i < getPlayerCount(); i++) {
                s32 playernum = get_nth_player_from_shuffled(i);
                if (!gevrSlotInWorld(playernum)) continue;
                set_cur_player(playernum);

                localPlayer = g_CurrentPlayer;
                viSetViewSize(localPlayer->viewx, localPlayer->viewy);
                viSetViewPosition(localPlayer->viewleft, localPlayer->viewtop);

                {
                    extern void gevrNetBodyFollowsCharacter(void);
                    gevrNetBodyFollowsCharacter();
                }
                netPlayerSyncBeforeTick(playernum);
                {
                    extern s32 gevrBotTickBegin(s32 slot);
                    extern void gevrBotTickEnd(s32 slot, s32 began);
                    s32 bot = gevrBotTickBegin(playernum);
                    lvlViewMoveTick();
                    gevrBotTickEnd(playernum, bot);
                }
                netPlayerSyncAfterTick(playernum);
            }
            {
                extern void gevrSpeedrunRestartTick(void);
                gevrSpeedrunRestartTick();
            }
        }

        gdl = lvlRender(gdl);
        gdl = debmenuDraw(gdl);
        if (get_memusage_display_flag()) {
            gdl = speedgraphDisplayMetrics(gdl);
        }
        if (g_BossIsDebugMenuOpen) {
            debugmenuUpdate();
            gdl = debugmenuRender(gdl);
        }
        gDPFullSync(gdl++);
        gSPEndDisplayList(gdl++);
        if (g_ShowMemBarsFlag) {
            dynDrawMembars(gdl);
        }

        (void)dynGetFreeGfx2(gdl);
        dynSwapBuffers();
        video_related_8();

        rspReplyMsg = (uintptr_t)(&s_webGfxDoneMsg);
        rspGfxTaskStart(firstGdl, gdl, 0, (s32 *)rspReplyMsg);
        s_webPendingGfx++;
        memaSingleDefragPass();
        s_webToggleFlag ^= 1;
        speedgraphMarkerHandler(0x10000);
    }

    while (osRecvMesg(&gfxFrameMsgQ, (OSMesg *)&localGfxFrameMsg, OS_MESG_NOBLOCK) == 0) {
        if (localGfxFrameMsg && localGfxFrameMsg->gen.type == OS_SC_DONE_MSG && s_webPendingGfx > 0) {
            s_webPendingGfx--;
        }
    }

    gevrSchedWebPresent();
}
#endif


/**
 * 7530    70006930
 *     run title [0x5A->loaded stage#]; fry AT
 *     redirect to 70006950: A0=0x5A
 */
void bossRunTitleStage(void) {
    bossSetLoadedStage(LEVELID_TITLE);
}

#ifdef GEVR
/*
 * net_core.c netCoopApplyEnd, on every headset: the co-op mission's end, as
 * the host saw it. A completion goes to this player's own save (the solo
 * mission's unlock and time, file.c end_of_mission_briefing); the players
 * stop where they are until the host loads the party's menus, where the
 * debrief reads the end as solo's would: killed in action when every player
 * went down, aborted when the host aborted (front.c).
 */
void gevrCoopMissionEndLocal(s32 result)
{
    extern void mpwatchSetStopPlayFlag(void);
    s32 success = result == NET_COOP_RESULT_COMPLETE;
    s32 i;

    if (result == NET_COOP_RESULT_ALL_DOWN)
    {
        g_isBondKIA = TRUE;
    }
    else if (result == NET_COOP_RESULT_ABORTED)
    {
        mission_failed_or_aborted = TRUE;
    }
    if (success && bossGetStageNum() != LEVELID_CUBA)
    {
        end_of_mission_briefing();
    }
    mpwatchSetStopPlayFlag();
    for (i = 0; i < getPlayerCount(); i++)
    {
        extern int gevrNetSlotIsLocalHuman(int slot);
        if (g_playerPointers[i] && gevrNetSlotIsLocalHuman(i))   /* every seat on this screen (split screen) */
        {
            s32 prev = get_cur_playernum();
            set_cur_player(i);
            hudmsgTopShow(success ? "MISSION COMPLETE" : "MISSION FAILED");
            set_cur_player(prev);
        }
    }
}
#endif

/**
 * 7550    70006950
 *     A0->loaded stage# [800242FC]; fry AT
 *     0x5A jumps to folder select
 *     0x5B
 *     0x63
 */
void bossSetLoadedStage(LEVELID stage){
    g_MainStageNum = stage;
}

/**
 * 755C    7000695C
 *     V0= stage# [800241A8]
 */
LEVELID bossGetStageNum() {
    return g_StageNum;
}

/**
 * 7568    70006968
 *     return to title screen from stage
 */
void bossReturnTitleStage(void) {
#ifdef BUGFIX_R1
    display_objective_status_text_on_status_change();
    objectivestatusDisableStatusDisplay();
#endif
#ifdef GEVR
    /*
     * An online co-op mission (#94): the title screen would end the session.
     * The mission's end goes to the host instead, which ends it on every
     * headset (gevrCoopMissionEndLocal) and takes the party to its debrief.
     */
    { extern int netHordeActive(void); extern void gevrHordeDefeat(void);
      if (netHordeActive()) {gevrHordeDefeat();return;} }
    if (netCoopActive())
    {
        netCoopMissionEnded(objectiveIsAllComplete() != 0 && !g_isBondKIA ? NET_COOP_RESULT_COMPLETE : NET_COOP_RESULT_FAILED);
        return;
    }
#endif
    if ((bossGetStageNum() != LEVELID_CUBA) && (objectiveIsAllComplete() != 0x0)) {
        end_of_mission_briefing();
    }
    bossRunTitleStage();
}

/**
 * 75B4    700069B4
 *     V0=state of debug menu (1:on; 0:off) [80024300]
 */
s32 bossGetDebugParseFlag(void) {
    return g_BossIsDebugMenuOpen;
}


/**
 * 75C0    700069C0
 *     V0= p->debug.notice.list entry for boss_c_debug using data at 800241A0
 */
void bossInit(void) {
    debTryAdd(&g_BossDebugNoticeEntry, "boss_c_debug");
}
