#include <ultra64.h>
#include "joy.h"
#include "deb.h"   /* debTryAdd: void, not the implicit int (the browser build traps on that) */
#include <PR/os.h>
#ifdef GEVR
#include <bondconstants.h>
#endif

#define JOY_CLAMP_MIN          0
#define JOY_CLAMP_MAX        120
#define JOY_CLAMP_MAX_F   120.0f
#define JOY_CLAMP_OFFSET      60



struct contdata {
    /* 0x000 */ struct contsample samples[CONTSAMPLE_LEN];
    /* 0x1E0 */ s32 curlast;
    /* 0x1E4 */ s32 curstart;
    /* 0x1E8 */ s32 nextlast;
    /* 0x1EC */ s32 nextsecondlast;
    /* 0x1F0 */ u16 buttonspressed[MAXCONTROLLERS];
    /* 0x1F8 */ s32 playbackcontcount;
};

/**
 * Regular controller data for struct contdata.
 */
#define CONTDATA_REGULAR  0

/**
 * Playback controller data for struct contdata.
 */
#define CONTDATA_PLAYBACK 1

/**
 * Length of struct contdata[].
 */
#define CONTDATA_LEN      2

/**
 * Contains controller data for "regular" and playback.
 */
struct contdata g_ContData[CONTDATA_LEN];

#define CONT_INPUT_BUFFER_LEN                10
#define CONT_DISABLE_POLL_SEND_BUFFER_LEN     1
#define CONT_DISABLE_POLL_RECEIVE_BUFFER_LEN  1
#define CONT_ENABLE_POLL_SEND_BUFFER_LEN      1
#define CONT_ENABLE_POLL_RECEIVE_BUFFER_LEN   1

OSMesg      g_ContInputMessageBuffer[CONT_INPUT_BUFFER_LEN];
OSMesgQueue g_ContInputMessageQueue;

OSMesg      g_ContDisablePollSendMessageBuffer[CONT_DISABLE_POLL_SEND_BUFFER_LEN];
OSMesgQueue g_ContDisablePollSendMessageQueue;

OSMesg      g_ContDisablePollReceiveMessageBuffer[CONT_DISABLE_POLL_RECEIVE_BUFFER_LEN];
OSMesgQueue g_ContDisablePollReceiveMessageQueue;

OSMesg      g_ContEnablePollSendMessageBuffer[CONT_ENABLE_POLL_SEND_BUFFER_LEN];
OSMesgQueue g_ContEnablePollSendMessageQueue;

OSMesg      g_ContEnablePollReceiveMessageBuffer[CONT_ENABLE_POLL_RECEIVE_BUFFER_LEN];
OSMesgQueue g_ContEnablePollReceiveMessageQueue;

OSContStatus g_ContStatus[MAXCONTROLLERS];
OSPfs g_ContPfs[MAXCONTROLLERS];
s32 g_ContDebugData = 0;

struct contdata *g_ContDataPtr = &g_ContData[CONTDATA_REGULAR];
s32 g_ContBusy = 0;
s32 g_ContPollDisableCount = 0;
u8 g_ConnectedControllers = 0;

#ifdef GEVR
/*
 * Online player slots 4..7 (MAX_PLAYER_COUNT) have no controller port: the
 * cartridge's pad samples, and the ramrom demos recorded from them, hold
 * four. A slot's pad is the local headset's controllers when it sits there,
 * or a remote copy's trigger (port/src/input.c inputReadController); these
 * slots' pads are read once a frame, as the four ports' samples are consumed.
 */
#define GEVR_SLOT_PADS (MAX_PLAYER_COUNT - MAXCONTROLLERS)
static OSContPad g_GevrSlotPads[GEVR_SLOT_PADS];
static u16 g_GevrSlotPadsPressed[GEVR_SLOT_PADS];

static void gevrReadSlotPads(void)
{
    extern s32 netIsActive(void);   /* the game's bool */
    extern s32 inputReadController(s32 idx, OSContPad *npad);
    s32 i;

    for (i = 0; i < GEVR_SLOT_PADS; i++)
    {
        OSContPad pad = {0};
        u16 held = g_GevrSlotPads[i].button;

        if (!netIsActive() || inputReadController(MAXCONTROLLERS + i, &pad) < 0)
        {
            OSContPad none = {0};

            pad = none;
        }
        /* no N64 stick reads -128 (port/src/libultra.c osContGetReadData) */
        if (pad.stick_x < -127) pad.stick_x = -127;
        if (pad.stick_y < -127) pad.stick_y = -127;
        g_GevrSlotPads[i] = pad;
        g_GevrSlotPadsPressed[i] = pad.button & ~held;
    }
}

/* the pad of an online-only slot or of a bot the host runs (gevr_bot.c), or NULL
 * for the four ports (and anything else) */
static OSContPad *gevrSlotPad(s8 contpadnum)
{
    extern OSContPad *gevrBotPad(s32 slot, u16 *pressed);
    OSContPad *bot = gevrBotPad(contpadnum, NULL);

    if (bot != NULL)
    {
        return bot;
    }
    return contpadnum >= MAXCONTROLLERS && contpadnum < MAX_PLAYER_COUNT ? &g_GevrSlotPads[contpadnum - MAXCONTROLLERS] : NULL;
}

static u16 gevrSlotPadPressed(s8 contpadnum)
{
    extern OSContPad *gevrBotPad(s32 slot, u16 *pressed);
    u16 pressed = 0;

    if (gevrBotPad(contpadnum, &pressed) != NULL)
    {
        return pressed;
    }
    return g_GevrSlotPadsPressed[contpadnum - MAXCONTROLLERS];
}
#endif

/**
 * Uses 1 bit per controller.
 */
u8 g_ControllerStates = 0;

typedef enum {
    RUMBLEPAKINITSTATE_ERROR = -1,
    RUMBLEPAKINITSTATE_NOT_READY,
    RUMBLEPAKINITSTATE_READY
} RUMBLEPAKINITSTATE;

typedef enum {
    RUMBLEPAKSTATE_OFF,
    RUMBLEPAKSTATE_ON,
    RUMBLEPAKSTATE_UNKNOWN
} RUMBLEPAKSTATE;

// forward declarations
void joyCheckStatus(void);

//

s32 g_ContRumblePakInitState[MAXCONTROLLERS] = {0};

#define set_rumble_pak_init_state_not_ready(i) do { g_ContRumblePakInitState[i] = RUMBLEPAKINITSTATE_NOT_READY; } while (0)

s32 g_ContRumblePakCurrentState[MAXCONTROLLERS] = {0};
s32 g_ContRumblePakTimer60[MAXCONTROLLERS] = {0};
s32 g_ContRumblePakTargetState[MAXCONTROLLERS] = {0};


s32 g_ContQueuesCreated = 0;
s32 g_ContInitDone = 0;
s32 g_ContCheckStatusTimer60 = 0;

contplaybackfunc g_ContPlaybackFunc = NULL;
contrecordfunc g_ContRecordFunc = NULL;

/**
 * Startup flag, cleared after first call to joyCheckStatus.
 */
s32 g_ContNeedsInit = 1;

u32 g_ContBadReadsStickX[MAXCONTROLLERS] = {0};
u32 g_ContBadReadsStickY[MAXCONTROLLERS] = {0};
u32 g_ContBadReadsButtons[MAXCONTROLLERS] = {0};
u32 g_ContBadReadsButtonsPressed[MAXCONTROLLERS] = {0};

void joyInit(void)
{
    s32 i;
    s32 j;

    debTryAdd(&g_ContDebugData, "joy_c_debug");

    osCreateMesgQueue(&g_ContDisablePollSendMessageQueue, g_ContDisablePollSendMessageBuffer, CONT_DISABLE_POLL_SEND_BUFFER_LEN);
    osCreateMesgQueue(&g_ContDisablePollReceiveMessageQueue, g_ContDisablePollReceiveMessageBuffer, CONT_DISABLE_POLL_RECEIVE_BUFFER_LEN);
    osCreateMesgQueue(&g_ContEnablePollSendMessageQueue, g_ContEnablePollSendMessageBuffer, CONT_ENABLE_POLL_SEND_BUFFER_LEN);
    osCreateMesgQueue(&g_ContEnablePollReceiveMessageQueue, g_ContEnablePollReceiveMessageBuffer, CONT_ENABLE_POLL_RECEIVE_BUFFER_LEN);
    osCreateMesgQueue(&g_ContInputMessageQueue, g_ContInputMessageBuffer, CONT_INPUT_BUFFER_LEN);

    osSetEventMesg(OS_EVENT_SI, &g_ContInputMessageQueue, NULL);

    g_ContQueuesCreated = TRUE;
    g_ContPlaybackFunc = NULL;
    g_ContRecordFunc = NULL;

    for (i = 0; i < CONTDATA_LEN; i++)
    {
        g_ContData[i].curlast = 0;
        g_ContData[i].curstart = 0;
        g_ContData[i].nextlast = 0;
        g_ContData[i].nextsecondlast = 0;
        g_ContData[i].playbackcontcount = -1;

        for (j = 0; j < MAXCONTROLLERS; j++)
        {
            g_ContData[i].samples[0].pads[j].button = 0;
            g_ContData[i].samples[0].pads[j].stick_x = 0;
            g_ContData[i].samples[0].pads[j].stick_y = 0;
            g_ContData[i].samples[0].pads[j].errnum = 0;
        }
    }
}

#ifdef GEVR
#include "system.h"
static s32 s_gevrPollsSinceLoad = 1000;   /* joyPoll calls since the last stage load's status check */
#endif

void joyCheckStatusThreadSafe(void)
{
    OSMesg  msg;

    if (g_ContQueuesCreated)
    {
#ifdef GEVR
        /*
         * No controller thread here: joyPoll answered the two requests later, one
         * a call. The queues hold one message, so a second stage load after exactly
         * one poll queued its disable request and lost its enable request, and
         * g_ContPollDisableCount stayed at 1: no pad, key or button was read again
         * until the game was restarted, while the mouse still turned the view (the
         * symptoms of #374's third report; what brings two loads that close there is
         * not known, so one is logged). Nothing polls during this call, so the status
         * check needs no pause.
         */
        (void)msg;
        if (s_gevrPollsSinceLoad == 1 || s_gevrPollsSinceLoad == 2)
        {
            /* the pattern that lost the enable request, for a report's log: which loads come this
             * close (not the boot's check, which no poll follows before the first load) */
            sysLogPrintf(LOG_NOTE, "joy: a stage load %d controller polls after the last one", s_gevrPollsSinceLoad);
        }
        s_gevrPollsSinceLoad = 0;
        joyCheckStatus();
#else
        osSendMesg(&g_ContDisablePollSendMessageQueue, &msg, OS_MESG_NOBLOCK);
        osRecvMesg(&g_ContDisablePollReceiveMessageQueue, &msg, OS_MESG_BLOCK);

        joyCheckStatus();

        osSendMesg(&g_ContEnablePollSendMessageQueue, &msg, OS_MESG_NOBLOCK);
        osRecvMesg(&g_ContEnablePollReceiveMessageQueue, &msg, OS_MESG_BLOCK);
#endif
    }
}

/*
 * The controller-pak layer belongs to libultra, and this port supplies it in
 * port/src/libultra.c, which defines the whole osPfs* family together. Keeping
 * this copy as well is a duplicate definition at link time.
 */
#if 0
s32 osPfsChecker(OSPfs *pfs)
{
    return PFS_ERR_INCONSISTENT;
}
#endif

void joyRumblePakInit(s32 index)
{
    s32 ret;

    if (g_ContRumblePakInitState[index] > RUMBLEPAKINITSTATE_ERROR)
    {
        if ((g_ContStatus[index].type & CONT_JOYPORT) && (g_ContStatus[index].status & CONT_CARD_ON))
        {
            ret = osPfsInit(&g_ContInputMessageQueue, &g_ContPfs[index], index);

            if ((ret == PFS_ERR_ID_FATAL) || (ret == PFS_ERR_DEVICE))
            {
                if (osMotorInit(&g_ContInputMessageQueue, &g_ContPfs[index], index) == 0)
                {
                    g_ContRumblePakInitState[index] = RUMBLEPAKINITSTATE_READY;
                }
                else
                {
                    g_ContRumblePakInitState[index] = RUMBLEPAKINITSTATE_ERROR;
                }
            }
        }
    }
}

void joyCheckStatus(void)
{
    s8 i;

    if (g_ContNeedsInit)
    {
        g_ContNeedsInit = FALSE;
        osContInit(&g_ContInputMessageQueue, &g_ConnectedControllers, g_ContStatus);
        g_ContInitDone = TRUE;
    }
    else
    {
        u32 slots = 0xF;
        s32 i;

        // The following three function calls (+for) show up in the same sequence
        // in devkit demos, but there doesn't seem to be much else in common
        // with Rare's implementation.
        // n64devkit\ultra\usr\src\pr\demos\gbpak\siproc.c line 244
        // n64devkit\ultra\usr\src\pr\demos\voice\siproc.c line 89
        osContStartQuery(&g_ContInputMessageQueue);
        osRecvMesg(&g_ContInputMessageQueue, NULL, OS_MESG_BLOCK);
        osContGetQuery(g_ContStatus);
        // end similarity to gbpak\siproc.c

        for (i = 0; i < MAXCONTROLLERS; i++)
        {
            if (g_ContStatus[i].errnum & CONT_NO_RESPONSE_ERROR)
            {
                slots -= 1 << i;
            }
        }
        // end similarity to voice\siproc.c

        g_ConnectedControllers = slots;
    }

    if (0)
    {
        // Removed
    }

    for (i = 0; i < MAXCONTROLLERS; i++)
    {
        // Removed
    }

    for (i = 0; i < MAXCONTROLLERS; i++)
    {
        if ((g_ConnectedControllers & (1 << i))
            && (g_ContStatus[i].type & (CONT_ABSOLUTE | CONT_RELATIVE))
            && !(g_ContStatus[i].errnum))
        {
            // This seems like a typo in the original, doing a bitwise AND
            // between a logical test on the left and a bitshift on the right.
            if ((!(g_ControllerStates) & (1 << i)) || (g_ContRumblePakInitState[i] < RUMBLEPAKINITSTATE_READY))
            {
                joyRumblePakInit(i);
            }

            g_ControllerStates |= (1 << i);
        }
        else if (g_ControllerStates & (1 << i))
        {
            g_ControllerStates ^= (1 << i);
            g_ContRumblePakInitState[i] = RUMBLEPAKINITSTATE_NOT_READY;
        }
    }
}

s8 joyGetControllerCount(void)
{
    s32 i;

    if (g_ContDataPtr->playbackcontcount >= 0)
    {
        return g_ContDataPtr->playbackcontcount;
    }

    for (i = 0; i < MAXCONTROLLERS; i++)
    {
        if ((g_ConnectedControllers & (1 << i)) == 0)
        {
            return i;
        }
    }

    return MAXCONTROLLERS;
}

u8 joyGetConnectedControllers(void)
{
    return g_ConnectedControllers;
}

void joyRumblePakTick(void)
{
    s32 i;

    for (i = 0; i < MAXCONTROLLERS; i++)
    {
        if (g_ContRumblePakCurrentState[i] != g_ContRumblePakTargetState[i])
        {
            if (g_ContRumblePakTargetState[i] == RUMBLEPAKSTATE_ON)
            {
                if (0 == osMotorStart(&g_ContPfs[i]))
                {
                    g_ContRumblePakCurrentState[i] = RUMBLEPAKSTATE_ON;
                }
                else
                {
                    set_rumble_pak_init_state_not_ready(i);
                }
#ifdef BUGFIX_R1
            }
            else if (g_ContRumblePakTargetState[i] == RUMBLEPAKSTATE_UNKNOWN)
            {
                if (osMotorInit(&g_ContInputMessageQueue, &g_ContPfs[i], i) != 0)
                {
                    set_rumble_pak_init_state_not_ready(i);
                }

                osMotorStop(&g_ContPfs[i]);
                g_ContRumblePakCurrentState[i] = RUMBLEPAKSTATE_OFF;
                g_ContRumblePakTargetState[i] = RUMBLEPAKSTATE_OFF;
#endif
            }
            else
            {
                if (0 == osMotorStop(&g_ContPfs[i]))
                {
                    g_ContRumblePakCurrentState[i] = RUMBLEPAKSTATE_OFF;
                }
                else
                {
                    set_rumble_pak_init_state_not_ready(i);
                }
            }
        }

        if (g_ContRumblePakTimer60[i] <= 0)
        {
            g_ContRumblePakTimer60[i] = 0;
        }
        else
        {
            g_ContRumblePakTimer60[i]--;

            if (g_ContRumblePakTimer60[i] <= 0)
            {
                g_ContRumblePakTimer60[i] = 0;
                g_ContRumblePakTargetState[i] = 0;
            }
        }
    }
}

void joySetPlaybackFunc(contplaybackfunc func, s32 controllercount)
{
    g_ContPlaybackFunc = func;
    g_ContData[CONTDATA_PLAYBACK].playbackcontcount = controllercount;
}

void joySetRecordFunc(contrecordfunc func)
{
    g_ContRecordFunc = func;
}

void joyConsumeSamples(struct contdata *contdata)
{
    s8 i;
    s32 samplenum;
    u16 buttons1;
    u16 buttons2;

    contdata->curstart = contdata->curlast;
    contdata->curlast = contdata->nextlast;

    for (i = 0; i < MAXCONTROLLERS; i++)
    {
        contdata->buttonspressed[i] = 0;

        if (contdata->curlast != contdata->curstart)
        {
            // Do not remove the following trailing backslash. The "while(true)"
            // needs to be on the same line as previous, otherwise the build breaks.
            // Search for WHILE_ONE_LINE to see other places in code like this.
            samplenum = ((contdata->curstart + 1) % CONTSAMPLE_LEN); \
            while (TRUE)
            {
                buttons1 = contdata->samples[samplenum].pads[i].button;
                buttons2 = contdata->samples[(samplenum + (CONTSAMPLE_LEN-1)) % CONTSAMPLE_LEN].pads[i].button;
                contdata->buttonspressed[i] |= buttons1 & ~buttons2;

                if (samplenum == contdata->curlast)
                {
                    break;
                }

                samplenum = ((samplenum + 1) % CONTSAMPLE_LEN);
            }
        }
    }
}

void joyConsumeSamplesWrapper(void)
{
    if (g_ContPlaybackFunc)
    {
        g_ContData[CONTDATA_PLAYBACK].nextlast = g_ContPlaybackFunc(g_ContData[CONTDATA_PLAYBACK].samples, g_ContData[CONTDATA_PLAYBACK].curlast);
        joyConsumeSamples(&g_ContData[CONTDATA_PLAYBACK]);
    }

    joyConsumeSamples(&g_ContData[CONTDATA_REGULAR]);
#ifdef GEVR
    gevrReadSlotPads();
    {
        extern void inputSamplesTaken(void);   /* port/src/input.c: a tap is kept until here */

        inputSamplesTaken();
    }
#endif

    if (g_ContRecordFunc)
    {
        g_ContRecordFunc(g_ContData[CONTDATA_REGULAR].samples, g_ContData[CONTDATA_REGULAR].curstart, g_ContData[CONTDATA_REGULAR].curlast);
    }
}


void joyPoll(void)
{
    OSMesg msg;
    s8 i_s8;
    s32 i;
    s32 index;
    s32 padding[2];

#ifdef GEVR
    if (s_gevrPollsSinceLoad < 1000)
    {
        s_gevrPollsSinceLoad++;
    }
#endif
    // Check if there are any disable requests
    if (osRecvMesg(&g_ContDisablePollSendMessageQueue, &msg, 0) == 0)
    {
        if (g_ContBusy)
        {
            osRecvMesg(&g_ContInputMessageQueue, &msg, 1);
            g_ContBusy = 0;
        }

        osSendMesg(&g_ContDisablePollReceiveMessageQueue, &msg, 0);
        g_ContPollDisableCount++;
        return;
    }

    // Check if there are any enable requests
    if (osRecvMesg(&g_ContEnablePollSendMessageQueue, &msg, 0) == 0)
    {
        osContStartReadData(&g_ContInputMessageQueue);
        g_ContBusy = 1;
        osSendMesg(&g_ContEnablePollReceiveMessageQueue, &msg, 0);
        g_ContPollDisableCount--;
        return;
    }

    if (g_ContPollDisableCount)
    {
        return;
    }

    // Poll controller input from SI
    if (g_ContInitDone && osRecvMesg(&g_ContInputMessageQueue, &msg, 0) == 0)
    {
        static s32 count = 0;

        g_ContBusy = 0;

        index = (g_ContData[0].nextlast + 1) % 20;

        if (index == g_ContData[0].curstart)
        {
            index = g_ContData[0].nextlast;
        }

        osContGetReadData(g_ContData[0].samples[index].pads);
        g_ContData[0].nextlast = index;
        g_ContData[0].nextsecondlast = (g_ContData[0].nextlast + 19) % 20;

        g_ContCheckStatusTimer60++;

        if ((g_ContCheckStatusTimer60 % 120) == 0)
        {
            joyCheckStatus();
        }

        for (i_s8 = 0; i_s8 < 4; i_s8++)
        {
            if (((g_ContData[0].samples[g_ContData[0].nextlast].pads[i_s8].errnum == 0) &&
                 (g_ContData[0].samples[g_ContData[0].nextsecondlast].pads[i_s8].errnum != 0)) ||
                ((g_ContData[0].samples[g_ContData[0].nextlast].pads[i_s8].errnum != 0) &&
                 (g_ContData[0].samples[g_ContData[0].nextsecondlast].pads[i_s8].errnum == 0)))
            {
                joyCheckStatus();
                break;
            }
        }

        joyRumblePakTick();
        osContStartReadData(&g_ContInputMessageQueue);

        g_ContBusy = 1;
        count++;

        if (count >= 60)
        {
            for (i = 0; i < 4; i++)
            {
                if (g_ContBadReadsStickX[i] != 0
                        || g_ContBadReadsStickY[i] != 0
                        || g_ContBadReadsButtons[i] != 0
                        || g_ContBadReadsButtonsPressed[i] != 0)
                {
                    // These empty checks are required for matching.
                    if (g_ContBadReadsStickX[i]);
                    if (g_ContBadReadsStickY[i]);
                    if (g_ContBadReadsButtons[i]);
                    if (g_ContBadReadsButtonsPressed[i]);

                    g_ContBadReadsStickX[i] = 0;
                    g_ContBadReadsStickY[i] = 0;
                    g_ContBadReadsButtons[i] = 0;
                    g_ContBadReadsButtonsPressed[i] = 0;
                }
            }

            count = 0;
        }
    }
}


s8 joyGetStickX(s8 contpadnum)
{
#ifdef GEVR
    if (gevrSlotPad(contpadnum) != NULL)
    {
        return gevrSlotPad(contpadnum)->stick_x;
    }
#endif
    //this assert is on ALL stick functions below
#ifdef DEBUG
    assert(contpadnum > 0); //j
#endif

    /*
     * PORT: a pad number outside 0..3 came from a player with no controller
     * assigned. The cartridge let the bad-read counter below index straight
     * past its array; here that write landed on the controller callback
     * slots that follow it. Such a pad simply reads as nothing.
     */
    if (contpadnum < 0 || contpadnum >= MAXCONTROLLERS)
    {
        return 0;
    }

    if ((g_ContDataPtr->playbackcontcount < 0) && ((g_ConnectedControllers >> contpadnum & 1) == 0))
    {
        g_ContBadReadsStickX[contpadnum]++;
        return 0;
    }

    return g_ContDataPtr->samples[g_ContDataPtr->curlast].pads[contpadnum].stick_x;
}
//duplicate?
s8 joy7000C174(s8 contpadnum)
{
#ifdef GEVR
    if (gevrSlotPad(contpadnum) != NULL)
    {
        return gevrSlotPad(contpadnum)->stick_x;
    }
#endif
    /*
     * PORT: a pad number outside 0..3 came from a player with no controller
     * assigned. The cartridge let the bad-read counter below index straight
     * past its array; here that write landed on the controller callback
     * slots that follow it. Such a pad simply reads as nothing.
     */
    if (contpadnum < 0 || contpadnum >= MAXCONTROLLERS)
    {
        return 0;
    }

    if ((g_ContDataPtr->playbackcontcount < 0) && ((g_ConnectedControllers >> contpadnum & 1) == 0))
    {
        g_ContBadReadsStickX[contpadnum]++;
        return 0;
    }

    return g_ContDataPtr->samples[g_ContDataPtr->curstart].pads[contpadnum].stick_x;
}

s8 joyGetStickY(s8 contpadnum)
{
#ifdef GEVR
    if (gevrSlotPad(contpadnum) != NULL)
    {
        return gevrSlotPad(contpadnum)->stick_y;
    }
#endif
    /*
     * PORT: a pad number outside 0..3 came from a player with no controller
     * assigned. The cartridge let the bad-read counter below index straight
     * past its array; here that write landed on the controller callback
     * slots that follow it. Such a pad simply reads as nothing.
     */
    if (contpadnum < 0 || contpadnum >= MAXCONTROLLERS)
    {
        return 0;
    }

    if ((g_ContDataPtr->playbackcontcount < 0) && ((g_ConnectedControllers >> contpadnum & 1) == 0))
    {
        g_ContBadReadsStickY[contpadnum]++;
        return 0;
    }

    return g_ContDataPtr->samples[g_ContDataPtr->curlast].pads[contpadnum].stick_y;
}

s8 joy7000C284(s8 contpadnum)
{
#ifdef GEVR
    if (gevrSlotPad(contpadnum) != NULL)
    {
        return gevrSlotPad(contpadnum)->stick_y;
    }
#endif
    /*
     * PORT: a pad number outside 0..3 came from a player with no controller
     * assigned. The cartridge let the bad-read counter below index straight
     * past its array; here that write landed on the controller callback
     * slots that follow it. Such a pad simply reads as nothing.
     */
    if (contpadnum < 0 || contpadnum >= MAXCONTROLLERS)
    {
        return 0;
    }

    if ((g_ContDataPtr->playbackcontcount < 0) && ((g_ConnectedControllers >> contpadnum & 1) == 0))
    {
        g_ContBadReadsStickY[contpadnum]++;
        return 0;
    }

    return g_ContDataPtr->samples[g_ContDataPtr->curstart].pads[contpadnum].stick_y;
}

u16 joyGetButtons(s8 contpadnum, u16 mask)
{
#ifdef GEVR
    if (gevrSlotPad(contpadnum) != NULL)
    {
        return gevrSlotPad(contpadnum)->button & mask;
    }
#endif
    /*
     * PORT: a pad number outside 0..3 came from a player with no controller
     * assigned. The cartridge let the bad-read counter below index straight
     * past its array; here that write landed on the controller callback
     * slots that follow it. Such a pad simply reads as nothing.
     */
    if (contpadnum < 0 || contpadnum >= MAXCONTROLLERS)
    {
        return 0;
    }

    if ((g_ContDataPtr->playbackcontcount < 0) && ((g_ConnectedControllers >> contpadnum & 1) == 0))
    {
        g_ContBadReadsButtons[contpadnum]++;
        return 0;
    }

    return g_ContDataPtr->samples[g_ContDataPtr->curlast].pads[contpadnum].button & mask;
}

u16 joyGetButtonsPressedThisFrame(s8 contpadnum, u16 mask)
{
#ifdef GEVR
    if (gevrSlotPad(contpadnum) != NULL)
    {
        return gevrSlotPadPressed(contpadnum) & mask;
    }
#endif
    /*
     * PORT: a pad number outside 0..3 came from a player with no controller
     * assigned. The cartridge let the bad-read counter below index straight
     * past its array; here that write landed on the controller callback
     * slots that follow it. Such a pad simply reads as nothing.
     */
    if (contpadnum < 0 || contpadnum >= MAXCONTROLLERS)
    {
        return 0;
    }

    if ((g_ContDataPtr->playbackcontcount < 0) && ((g_ConnectedControllers >> contpadnum & 1) == 0))
    {
        g_ContBadReadsButtonsPressed[contpadnum]++;
        return 0;
    }

    return g_ContDataPtr->buttonspressed[contpadnum] & mask;
}

void joy7000C430(s8 *bytes, u16 bitfield)
{
    s32 i;
    for (i = 15; i >= 0; i--)
    {
        *bytes++ = (((((bitfield >> i) & 1) > 0) * 17) + 32);
    }
}

void joy7000C470(void)
{
    s32 i = 0;
    for (i = 0; i < joyGetControllerCount(); i++)
    {
        // Removed
    }
}

/**
 * Reads controller joystick x value. JOY_CLAMP_OFFSET is first
 * added to the raw value, then it is clamped between JOY_CLAMP_MIN
 * and JOY_CLAMP_MAX. The value is then normalized against supplied range parameters.
 *
 * @param contpadnum controller to read.
 * @param rangemin min value of range to normalize against.
 * @param rangemax max value of range to normalize against.
 *
 * @return returns normalized value between range, as an s32.
 */
s32 joyGetStickXInRange(s8 contpadnum, s32 rangemin, s32 rangemax)
{
    s32 range;
    s32 stick_x = joyGetStickX(contpadnum) + JOY_CLAMP_OFFSET;

    if (stick_x > JOY_CLAMP_MAX)
    {
        stick_x = JOY_CLAMP_MAX;
    }

    if (stick_x < JOY_CLAMP_MIN)
    {
        stick_x = JOY_CLAMP_MIN;
    }

    range = (rangemax - rangemin);
    return (((stick_x * range) / JOY_CLAMP_MAX) + rangemin);
}

/**
 * Reads controller joystick y value. JOY_CLAMP_OFFSET is first
 * added to the raw value, then it is clamped between JOY_CLAMP_MIN
 * and JOY_CLAMP_MAX. The value is then normalized against supplied range parameters.
 *
 * @param contpadnum controller to read.
 * @param rangemin min value of range to normalize against.
 * @param rangemax max value of range to normalize against.
 *
 * @return returns normalized value between range, as an s32.
 */
s32 joyGetStickYInRange(s8 contpadnum, s32 rangemin, s32 rangemax)
{
    s32 range;
    s32 stick_y = joyGetStickY(contpadnum) + JOY_CLAMP_OFFSET;

    if (stick_y > JOY_CLAMP_MAX)
    {
        stick_y = JOY_CLAMP_MAX;
    }

    if (stick_y < JOY_CLAMP_MIN)
    {
        stick_y = JOY_CLAMP_MIN;
    }

    range = (rangemax - rangemin);
    return (((stick_y * range) / JOY_CLAMP_MAX) + rangemin);
}

/**
 * Reads controller joystick x value. JOY_CLAMP_OFFSET is first
 * added to the raw value, then it is clamped between JOY_CLAMP_MIN
 * and JOY_CLAMP_MAX. The value is then normalized against supplied range parameters.
 *
 * @param contpadnum controller to read.
 * @param rangemin min value of range to normalize against.
 * @param rangemax max value of range to normalize against.
 *
 * @return returns normalized value between range, as a float.
 */
f32 joyGetStickXInRangef(s8 contpadnum, f32 rangemin, f32 rangemax)
{
    f32 range;
    s32 stick_x = joyGetStickX(contpadnum) + JOY_CLAMP_OFFSET;

    if (stick_x > JOY_CLAMP_MAX)
    {
        stick_x = JOY_CLAMP_MAX;
    }

    if (stick_x < JOY_CLAMP_MIN)
    {
        stick_x = JOY_CLAMP_MIN;
    }

    range = (rangemax - rangemin);
    return (((stick_x / JOY_CLAMP_MAX_F) * range) + rangemin);
}

/**
 * Reads controller joystick y value. JOY_CLAMP_OFFSET is first
 * added to the raw value, then it is clamped between JOY_CLAMP_MIN
 * and JOY_CLAMP_MAX. The value is then normalized against supplied range parameters.
 *
 * @param contpadnum controller to read.
 * @param rangemin min value of range to normalize against.
 * @param rangemax max value of range to normalize against.
 *
 * @return returns normalized value between range, as a float.
 */
f32 joyGetStickYInRangef(s8 contpadnum, f32 rangemin, f32 rangemax)
{
    f32 range;
    s32 stick_y = joyGetStickY(contpadnum) + JOY_CLAMP_OFFSET;

    if (stick_y > JOY_CLAMP_MAX)
    {
        stick_y = JOY_CLAMP_MAX;
    }

    if (stick_y < JOY_CLAMP_MIN)
    {
        stick_y = JOY_CLAMP_MIN;
    }

    range = (rangemax - rangemin);
    return (((stick_y / JOY_CLAMP_MAX_F) * range) + rangemin);
}

/**
 * Disables os message polling.
 */
void joyDisablePoll(void)
{
    OSMesg msg;

    osSendMesg(&g_ContDisablePollSendMessageQueue, &msg, OS_MESG_NOBLOCK);
    osRecvMesg(&g_ContDisablePollReceiveMessageQueue, &msg, OS_MESG_BLOCK);
}

/**
 * Enables os message polling.
 */
void joyEnablePoll(void)
{
    OSMesg msg;

    osSendMesg(&g_ContEnablePollSendMessageQueue, &msg, OS_MESG_NOBLOCK);
    osRecvMesg(&g_ContEnablePollReceiveMessageQueue, &msg, OS_MESG_BLOCK);
}

s32 joyGamePakProbe(void)
{
    s32 type;

    joyDisablePoll();
    type = osEepromProbe(&g_ContInputMessageQueue);
    joyEnablePoll();

    return type;
}

s32 joyGamePakRead(u8 address, u8 *buffer)
{
    s32 ret;

    joyDisablePoll();
    ret = osEepromRead(&g_ContInputMessageQueue, address, buffer);
    joyEnablePoll();

    return ret;
}

s32 joyGamePakWrite(u8 address, u8 *buffer)
{
    s32 ret;

    joyDisablePoll();
    ret = osEepromWrite(&g_ContInputMessageQueue, address, buffer);
    joyEnablePoll();

    return ret;
}

s32 joyGamePakLongRead(u8 address, u8 *buffer, s32 nbytes)
{
    s32 ret;

    joyDisablePoll();
    ret = osEepromLongRead(&g_ContInputMessageQueue, address, buffer, nbytes);
    joyEnablePoll();

    return ret;
}

s32 joyGamePakLongWrite(u8 address, u8 *buffer, s32 nbytes)
{
    s32 ret;

    joyDisablePoll();
    ret = osEepromLongWrite(&g_ContInputMessageQueue, address, buffer, nbytes);
    joyEnablePoll();

    return ret;
}

void joyRumblePakStart(s32 controller, f32 duration)
{
    s32 duration60 = (duration * 60.0f);

    if ((g_ContPlaybackFunc == NULL) && (g_ContRumblePakInitState[controller] > RUMBLEPAKINITSTATE_NOT_READY))
    {
        if (g_ContRumblePakTimer60[controller] < duration60)
        {
            g_ContRumblePakTimer60[controller] = duration60;
        }
        if (g_ContRumblePakCurrentState[controller] == RUMBLEPAKSTATE_OFF)
        {
            g_ContRumblePakTargetState[controller] = RUMBLEPAKSTATE_ON;
        }
    }
}

void joyRumblePakStop(void)
{
    s32 i;

    for (i = 0; i < MAXCONTROLLERS; i++)
    {
#if defined(BUGFIX_R0)
        g_ContRumblePakCurrentState[i] = RUMBLEPAKSTATE_ON;
        g_ContRumblePakTargetState[i] = RUMBLEPAKSTATE_OFF;
#else
        g_ContRumblePakTargetState[i] = RUMBLEPAKSTATE_UNKNOWN;
#endif
    }
}

void joySetContDataIndex(s32 index)
{
    g_ContDataPtr = &g_ContData[index];
}

s32 joyGetContDataIndex(void)
{
    return (g_ContDataPtr - g_ContData);
}
