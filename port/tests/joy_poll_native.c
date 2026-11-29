/*
 * Stage loads and the controller poll (#374). The production
 * joyCheckStatusThreadSafe and the head of joyPoll (its disable and enable
 * requests) run over the port's own message queues (port/src/libultra.c).
 * Whatever the number of polls between two stage loads, the poll must read
 * the controllers again afterwards.
 */
#include <stdio.h>
#include <stdlib.h>

typedef int s32;
typedef signed char s8;
typedef void *OSMesg;
typedef struct {
    OSMesg *msg;
    s32 first, validCount, msgCount;
} OSMesgQueue;
enum { OS_MESG_NOBLOCK = 0, OS_MESG_BLOCK = 1 };

static s32 gevrSchedSend(OSMesgQueue *mq, OSMesg msg) { (void)mq; (void)msg; return 0; }
static s32 gevrSchedBlockedRecv(OSMesgQueue *mq, OSMesg *msg) { (void)mq; (void)msg; return 0; }

/* INSERT_QUEUES */

static OSMesg s_buffers[5][10];
OSMesgQueue g_ContDisablePollSendMessageQueue = { s_buffers[0], 0, 0, 1 };
OSMesgQueue g_ContDisablePollReceiveMessageQueue = { s_buffers[1], 0, 0, 1 };
OSMesgQueue g_ContEnablePollSendMessageQueue = { s_buffers[2], 0, 0, 1 };
OSMesgQueue g_ContEnablePollReceiveMessageQueue = { s_buffers[3], 0, 0, 1 };
OSMesgQueue g_ContInputMessageQueue = { s_buffers[4], 0, 0, 10 };
s32 g_ContQueuesCreated = 1;
s32 g_ContBusy;
s32 g_ContPollDisableCount;

static s32 s_statusChecks, s_reads, s_closeLoads;
static s32 s_gevrPollsSinceLoad = 1000;
enum { LOG_NOTE };
static void sysLogPrintf(s32 level, const char *fmt, ...) { (void)level; (void)fmt; s_closeLoads++; }
void joyCheckStatus(void) { s_statusChecks++; }
static void osContStartReadData(OSMesgQueue *mq) { (void)mq; }

/* INSERT_CHECK */

/* INSERT_POLL */
    s_reads++;   /* where the poll reads the controllers */
}

static void reset(void)
{
    OSMesgQueue *queues[] = { &g_ContDisablePollSendMessageQueue, &g_ContDisablePollReceiveMessageQueue,
                              &g_ContEnablePollSendMessageQueue, &g_ContEnablePollReceiveMessageQueue };
    for (int i = 0; i < 4; i++) queues[i]->first = queues[i]->validCount = 0;
    g_ContBusy = g_ContPollDisableCount = s_statusChecks = s_reads = s_closeLoads = 0;
    s_gevrPollsSinceLoad = 1000;
}

int main(void)
{
    int failed = 0;

    /* two stage loads with 0..5 polls between them, then three loads with every pair of gaps */
    for (int gap = 0; gap <= 5; gap++) {
        reset();
        joyCheckStatusThreadSafe();
        for (int i = 0; i < gap; i++) joyPoll();
        joyCheckStatusThreadSafe();
        for (int i = 0; i < 10; i++) joyPoll();
        if (s_closeLoads != (gap == 1 || gap == 2)) {   /* loads this close are named in the log */
            printf("FAIL: %d polls between two loads: %d close loads logged\n", gap, s_closeLoads);
            failed = 1;
        }
        if (g_ContPollDisableCount != 0 || s_reads < 6 || s_statusChecks != 2) {
            printf("FAIL: %d polls between two loads: disable count %d, %d reads in ten polls, %d status checks\n",
                   gap, g_ContPollDisableCount, s_reads, s_statusChecks);
            failed = 1;
        }
    }
    for (int a = 0; a <= 3; a++) {
        for (int b = 0; b <= 3; b++) {
            reset();
            joyCheckStatusThreadSafe();
            for (int i = 0; i < a; i++) joyPoll();
            joyCheckStatusThreadSafe();
            for (int i = 0; i < b; i++) joyPoll();
            joyCheckStatusThreadSafe();
            for (int i = 0; i < 10; i++) joyPoll();
            if (g_ContPollDisableCount != 0 || s_reads < 6) {
                printf("FAIL: three loads, %d and %d polls between: disable count %d, %d reads in ten polls\n",
                       a, b, g_ContPollDisableCount, s_reads);
                failed = 1;
            }
        }
    }
    if (!failed) printf("joy poll: the controllers are read after every pattern of stage loads\n");
    return failed;
}
