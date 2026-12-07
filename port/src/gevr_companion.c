/*
 * The watch companion's transport (port/include/gevr_companion.h,
 * docs/apple-watch.md).
 *
 * The game's thread gathers at the local player's HUD (gevrCompanionFrame)
 * at most ten times a second and hands the packets on:
 * - to the platform first (iOS: WatchConnectivity to the watch app in the
 *   same bundle, port/ios/ios_watch.mm);
 * - when the platform has no watch (Quest, PC, Apple TV, Vision Pro, an
 *   iPad), to a thread of its own that finds an iPhone running the app on
 *   the LAN and sends them there as UDP. The phone passes them to the watch
 *   and answers with what the watch sent (heart rate, the Action Button).
 *
 * Finding the phone: it advertises _gevr-watch._udp by Bonjour on
 * GEVR_COMPANION_PORT. On Apple platforms the system's dns_sd API browses
 * for it (no multicast socket of our own: that would need Apple's multicast
 * entitlement). Elsewhere one mDNS question goes to 224.0.0.251:5353 from an
 * ordinary socket, which makes it a "legacy unicast" query (RFC 6762 6.7):
 * the phone's responder answers to that socket directly, so no multicast
 * receive, Android MulticastLock or group membership is needed. The answer's
 * source address is the phone.
 *
 * With the setting off nothing is sent and no thread runs.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "gevr_companion.h"

extern int VrWatchCompanion;   /* vr_settings_defaults.c */
#ifdef GEVR_COMPANION_TEST_RELAY_PORT
#define compLog(...) (printf(__VA_ARGS__), printf("\n"))   /* test_companion.py: no game log */
#else
#include <PR/ultratypes.h>
#include "system.h"
#define compLog(...) sysLogPrintf(LOG_NOTE, __VA_ARGS__)   /* the Quest's logcat, the PC's gevr.log */
#endif

#if defined(GEVR_WEB) || defined(GEVR_HEADLESS)
void gevrCompanionFrame(void) {}
void gevrCompanionMenuFrame(void) {}
int gevrCompanionHeartRate(void) { return 0; }
int gevrCompanionTakeCommand(void) { return 0; }
int gevrCompanionTakeGameCommand(int *arg, int *argItem) { (void)arg; (void)argItem; return 0; }
const char *gevrCompanionStatus(void) { return ""; }
void gevrCompanionFromWatch(const void *packet, int size) { (void)packet; (void)size; }
void gevrCompanionFromWatchFor(const void *packet, int size, int forThisGame) { (void)packet; (void)size; (void)forThisGame; }
void gevrCompanionPostModel(int item, const void *data, int size) { (void)item; (void)data; (void)size; }
void gevrCompanionPostMusic(const void *data, int size) { (void)data; (void)size; }
#else

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET comp_socket;
#define COMP_INVALID INVALID_SOCKET
#define comp_close closesocket
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <net/if.h>
#include <ifaddrs.h>
typedef int comp_socket;
#define COMP_INVALID (-1)
#define comp_close close
#endif
#if defined(__APPLE__) && !defined(GEVR_COMPANION_TEST_RELAY_PORT)
#include <dns_sd.h>
#endif

/* test_companion.py's own ports on 127.0.0.1, never a real phone's */
#ifdef GEVR_COMPANION_TEST_RELAY_PORT
#define GEVR_COMPANION_PORT GEVR_COMPANION_TEST_RELAY_PORT
#define COMP_MDNS_ADDR "127.0.0.1"
#define COMP_MDNS_PORT GEVR_COMPANION_TEST_MDNS_PORT
#else
#define GEVR_COMPANION_PORT 27009
#define COMP_MDNS_ADDR "224.0.0.251"
#define COMP_MDNS_PORT 5353
#endif
#define COMP_EVERY_MS      100      /* ten states a second at most */
#define COMP_OBJ_EVERY_MS  5000     /* the objectives and inventory again, for a packet lost on the way */
#define COMP_BRIEF_EVERY_MS 20000   /* and the briefing, which is longer and never changes in a mission */
#define COMP_IDLE_MS       1000     /* no HUD for this long: the menus; say so once a second */
#define COMP_LOST_MS       10000    /* the relay quiet this long: look for it again */
#define COMP_QUERY_MS      3000
#define COMP_HEART_MS      10000

/* iOS and Apple TV define it (port/ios/ios_watch.mm: WatchConnectivity on an
 * iPhone, no on a TV); every other build has no watch of its own. */
#if !defined(GEVR_IOS) || defined(GEVR_VISIONOS)
int gevrCompanionPlatformPost(const void *packet, int size)
{
    (void)packet;
    (void)size;
    return 0;
}
#endif

/* The packets beside the state: each sent when its hash (in the state) changes,
 * and again every so often for one lost on the way or a phone that came later. */
enum { COMP_SIDE_OBJECTIVES, COMP_SIDE_INVENTORY, COMP_SIDE_BRIEFING, COMP_SIDES };
static GevrCompanionObjectives s_gatherObjectives;
static GevrCompanionInventory s_gatherInventory;
static GevrCompanionBriefing s_gatherBriefing;
static struct {
    int kind;
    void *gathered;                 /* the game's thread's copy */
    int every;                      /* ms between resends */
    uint16_t sentHash;              /* the game's thread */
    Uint32 sentAt;
} s_side[COMP_SIDES] = {
    { GEVR_COMP_OBJECTIVES, &s_gatherObjectives, COMP_OBJ_EVERY_MS, 0, 0 },
    { GEVR_COMP_INVENTORY, &s_gatherInventory, COMP_OBJ_EVERY_MS, 0, 0 },
    { GEVR_COMP_BRIEFING, &s_gatherBriefing, COMP_BRIEF_EVERY_MS, 0, 0 },
};

/* a side packet's size: the briefing only up to its text's end */
static int compSideSize(int side, const void *packet)
{
    switch (side)
    {
        case COMP_SIDE_OBJECTIVES: return (int)sizeof(GevrCompanionObjectives);
        case COMP_SIDE_INVENTORY: return (int)sizeof(GevrCompanionInventory);
        default:
        {
            const GevrCompanionBriefing *b = (const GevrCompanionBriefing *)packet;
            int size = b->size > GEVR_COMP_BRIEFING_TEXT ? GEVR_COMP_BRIEFING_TEXT : b->size;
            return (int)offsetof(GevrCompanionBriefing, text) + size;
        }
    }
}

static uint16_t compSideHash(int side, const GevrCompanionState *s)
{
    return side == COMP_SIDE_OBJECTIVES ? s->objectivesHash
         : side == COMP_SIDE_INVENTORY ? s->inventoryHash : s->briefingHash;
}

static SDL_mutex *s_lock;
/* under s_lock */
static int s_enabled;
static GevrCompanionState s_state;
static int s_stateFresh;            /* a state the thread has not sent */
static GevrCompanionObjectives s_objectives;
static GevrCompanionInventory s_inventory;
static GevrCompanionBriefing s_briefing;
static void *const s_sideOut[COMP_SIDES] = { &s_objectives, &s_inventory, &s_briefing };
static int s_sideFresh[COMP_SIDES];
static Uint32 s_lastFrameAt;
static int s_heartRate;
static Uint32 s_heartAt;
static int s_command;
static int s_gameCommand, s_gameArg, s_gameArgItem;
static Uint32 s_gameCommandAt;      /* when it came: a command the game's tick doesn't take soon is dropped */
#define COMP_GAME_COMMAND_MS 1000
static int s_lastCommandSeq = -1;
static char s_status[96];
/* the game's thread */
static Uint32 s_lastGather;
static uint16_t s_seq;
static int s_platformHasWatch;      /* the platform took the last packet */
/* an item's 3D model in parts (GEVR_COMP_MODEL): the newest, for the LAN thread, under s_lock */
#define COMP_MODEL_PARTS (GEVR_COMP_MODEL_MAX / GEVR_COMP_MODEL_PART)
static GevrCompanionModel s_modelOut[COMP_MODEL_PARTS];
static int s_modelOutParts;         /* parts not yet sent, 0: none */
/* the watch music, for the LAN thread, under s_lock: the game keeps the data */
static const uint8_t *s_musicOut;
static int s_musicOutSize;

static int compWorker(void *arg);

static void compConfigure(void)
{
    if (!VrWatchCompanion && s_lock == NULL)
        return;
    if (s_lock == NULL)
    {
        SDL_Thread *thread;

        s_lock = SDL_CreateMutex();
        if (s_lock == NULL)
            return;
        thread = SDL_CreateThread(compWorker, "watchcompanion", NULL);
        if (thread != NULL)
            SDL_DetachThread(thread);
    }
    SDL_LockMutex(s_lock);
    s_enabled = VrWatchCompanion != 0;
    SDL_UnlockMutex(s_lock);
}

static void compHeader(GevrCompanionHeader *h, int kind)
{
    h->magic = GEVR_COMPANION_MAGIC;   /* every target is little-endian */
    h->version = GEVR_COMPANION_VERSION;
    h->kind = (uint8_t)kind;
    h->seq = ++s_seq;
}

#define COMP_MODEL_HEAD ((int)offsetof(GevrCompanionModel, data))

void gevrCompanionPostModel(int item, const void *data, int size)
{
    static GevrCompanionModel parts[COMP_MODEL_PARTS];
    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t hash = 2166136261u;
    int count;

    if (size <= 0 || size > GEVR_COMP_MODEL_MAX)
        return;
    for (int i = 0; i < size; i++)
        hash = (hash ^ bytes[i]) * 16777619u;
    count = (size + GEVR_COMP_MODEL_PART - 1) / GEVR_COMP_MODEL_PART;
    for (int i = 0; i < count; i++)
    {
        GevrCompanionModel *m = &parts[i];
        const int at = i * GEVR_COMP_MODEL_PART;
        const int n = size - at < GEVR_COMP_MODEL_PART ? size - at : GEVR_COMP_MODEL_PART;

        compHeader(&m->h, GEVR_COMP_MODEL);
        m->item = (uint8_t)item;
        m->part = (uint8_t)i;
        m->parts = (uint8_t)count;
        m->reserved = 0;
        m->hash = (uint16_t)(hash ^ (hash >> 16));
        m->size = (uint16_t)n;
        memcpy(m->data, bytes + at, (size_t)n);
    }
    compLog("watch model: item %d to the watch, %d bytes in %d parts", item, size, count);
    /* the platform's own watch first (an iPhone), the LAN otherwise */
    if (s_platformHasWatch)
    {
        for (int i = 0; i < count; i++)
            gevrCompanionPlatformPost(&parts[i], COMP_MODEL_HEAD + parts[i].size);
        return;
    }
    if (s_lock == NULL)
        return;
    SDL_LockMutex(s_lock);
    memcpy(s_modelOut, parts, sizeof(parts[0]) * (size_t)count);
    s_modelOutParts = count;
    SDL_UnlockMutex(s_lock);
}

/* the music's part i, as gevrCompanionPostModel builds a model's */
static int compMusicPart(GevrCompanionModel *m, const uint8_t *data, int size, uint16_t hash, int i)
{
    const int count = (size + GEVR_COMP_MODEL_PART - 1) / GEVR_COMP_MODEL_PART;
    const int at = i * GEVR_COMP_MODEL_PART;
    const int n = size - at < GEVR_COMP_MODEL_PART ? size - at : GEVR_COMP_MODEL_PART;

    compHeader(&m->h, GEVR_COMP_MODEL);
    m->item = GEVR_COMP_MODEL_MUSIC;
    m->part = (uint8_t)i;
    m->parts = (uint8_t)count;
    m->reserved = 0;
    m->hash = hash;
    m->size = (uint16_t)n;
    memcpy(m->data, data + at, (size_t)n);
    return COMP_MODEL_HEAD + n;
}

static uint16_t compMusicHash(const uint8_t *data, int size)
{
    uint32_t hash = 2166136261u;

    for (int i = 0; i < size; i++)
        hash = (hash ^ data[i]) * 16777619u;
    return (uint16_t)(hash ^ (hash >> 16));
}

void gevrCompanionPostMusic(const void *data, int size)
{
    static GevrCompanionModel part;
    const uint8_t *bytes = (const uint8_t *)data;

    if (size <= 0 || size > GEVR_COMP_MUSIC_MAX)
        return;
    compLog("watch music: to the watch, %d bytes in %d parts", size, (size + GEVR_COMP_MODEL_PART - 1) / GEVR_COMP_MODEL_PART);
    if (s_platformHasWatch)
    {
        const uint16_t hash = compMusicHash(bytes, size);
        for (int i = 0; i * GEVR_COMP_MODEL_PART < size; i++)
            gevrCompanionPlatformPost(&part, compMusicPart(&part, bytes, size, hash, i));
        return;
    }
    if (s_lock == NULL)
        return;
    SDL_LockMutex(s_lock);
    s_musicOut = bytes;
    s_musicOutSize = size;
    SDL_UnlockMutex(s_lock);
}

/* an item's model the renderer captured for the watch (gfx_pc.cpp), sent */
static void compPostCaptured(void)
{
#ifndef GEVR_COMPANION_TEST_RELAY_PORT
    extern int gfx_watch_model_take(int *item, uint8_t *out, int cap);
    static uint8_t model[GEVR_COMP_MODEL_MAX];
    int item = 0;
    const int size = gfx_watch_model_take(&item, model, (int)sizeof(model));

    if (size > 0)
        gevrCompanionPostModel(item, model, size);
#endif
}

void gevrCompanionMenuFrame(void)
{
    if (!VrWatchCompanion)
        return;
    compConfigure();
    compPostCaptured();
}

void gevrCompanionFrame(void)
{
    static GevrCompanionState state;
    Uint32 now;
    int send[COMP_SIDES];

    if (!VrWatchCompanion)
        return;
    compConfigure();
    compPostCaptured();
    now = SDL_GetTicks();
    if (s_lastGather && now - s_lastGather < COMP_EVERY_MS)
        return;
    memset(&state, 0, sizeof(state));
    memset(&s_gatherObjectives, 0, sizeof(s_gatherObjectives));
    memset(&s_gatherInventory, 0, sizeof(s_gatherInventory));
    memset(&s_gatherBriefing, 0, offsetof(GevrCompanionBriefing, text) + 1);   /* the text is the game's to fill */
    state.watchPage = GEVR_COMP_PAGE_DOWN;
    if (!gevrCompanionGather(&state, &s_gatherObjectives, &s_gatherInventory, &s_gatherBriefing))
        return;   /* the title, or another split-screen view's pass: the slot stays for ours */
    s_lastGather = now;
    compHeader(&state.h, GEVR_COMP_STATE);
    for (int i = 0; i < COMP_SIDES; i++)
    {
        const uint16_t hash = compSideHash(i, &state);

        send[i] = hash != 0 && (hash != s_side[i].sentHash || now - s_side[i].sentAt >= (Uint32)s_side[i].every);
        if (send[i])
        {
            compHeader((GevrCompanionHeader *)s_side[i].gathered, s_side[i].kind);
            s_side[i].sentHash = hash;
            s_side[i].sentAt = now;
        }
    }
    /* the platform's own watch first (an iPhone), the LAN otherwise */
    s_platformHasWatch = gevrCompanionPlatformPost(&state, sizeof(state));
    if (s_platformHasWatch)
        for (int i = 0; i < COMP_SIDES; i++)
            if (send[i])
                gevrCompanionPlatformPost(s_side[i].gathered, compSideSize(i, s_side[i].gathered));
    if (s_lock == NULL)
        return;
    SDL_LockMutex(s_lock);
    s_lastFrameAt = now;
    if (!s_platformHasWatch)
    {
        s_state = state;
        s_stateFresh = 1;
        for (int i = 0; i < COMP_SIDES; i++)
        {
            if (!send[i])
                continue;
            memcpy(s_sideOut[i], s_side[i].gathered, (size_t)compSideSize(i, s_side[i].gathered));
            s_sideFresh[i] = 1;
        }
    }
    SDL_UnlockMutex(s_lock);
}

void gevrCompanionFromWatch(const void *packet, int size)
{
    gevrCompanionFromWatchFor(packet, size, 1);
}

/* a new relay, or one found again: its watch's last press is old news (the
 * first word from it sets the count, as at the start) */
static void compForgetPresses(void)
{
    if (s_lock == NULL)
        return;
    SDL_LockMutex(s_lock);
    s_lastCommandSeq = -1;
    SDL_UnlockMutex(s_lock);
}

void gevrCompanionFromWatchFor(const void *packet, int size, int forThisGame)
{
    const GevrCompanionFromWatch *in = (const GevrCompanionFromWatch *)packet;

    if (size < (int)GEVR_COMP_FROM_WATCH_MIN || in->h.magic != GEVR_COMPANION_MAGIC || in->h.kind != GEVR_COMP_FROM_WATCH)
        return;
    if (s_lock == NULL)
        return;
    SDL_LockMutex(s_lock);
    if (in->heartRate)
    {
        s_heartRate = in->heartRate;
        s_heartAt = SDL_GetTicks();
    }
    /* a press is a new commandSeq; the relay resends its last one with each answer */
    if (in->command != GEVR_COMP_CMD_NONE && in->commandSeq != s_lastCommandSeq)
    {
        if (s_lastCommandSeq >= 0 && forThisGame)
        {
            /* the Action Button for the input's START (input.c); the pages, the
             * equip and the abort for the game's own tick (gevr_companion_game.c) */
            if (in->command == GEVR_COMP_CMD_WATCH)
            {
                s_command = in->command;
            }
            else
            {
                s_gameCommand = in->command;
                s_gameArg = in->arg;
                s_gameArgItem = size >= (int)sizeof(*in) ? in->argItem : 0;
                s_gameCommandAt = SDL_GetTicks();
            }
        }
        s_lastCommandSeq = in->commandSeq;
    }
    else if (in->command == GEVR_COMP_CMD_NONE)
    {
        /* no press yet from this watch app: the first word from a relay, or an
         * app started again with its count back at 0 (a press with the count
         * we had last would be lost) */
        s_lastCommandSeq = in->commandSeq;
    }
    SDL_UnlockMutex(s_lock);
}

int gevrCompanionHeartRate(void)
{
    int bpm = 0;

    if (s_lock == NULL)
        return 0;
    SDL_LockMutex(s_lock);
    if (s_heartRate && SDL_GetTicks() - s_heartAt < COMP_HEART_MS)
        bpm = s_heartRate;
    SDL_UnlockMutex(s_lock);
    return bpm;
}

int gevrCompanionTakeCommand(void)
{
    int command;

    if (s_lock == NULL)
        return 0;
    SDL_LockMutex(s_lock);
    command = s_command;
    s_command = 0;
    SDL_UnlockMutex(s_lock);
    return command;
}

int gevrCompanionTakeGameCommand(int *arg, int *argItem)
{
    int command;

    if (s_lock == NULL)
        return 0;
    SDL_LockMutex(s_lock);
    command = s_gameCommand;
    *arg = s_gameArg;
    *argItem = s_gameArgItem;
    s_gameCommand = 0;
    /* the game's tick takes commands only in play (gevr_companion_game.c): one that
     * waited through a cutscene, the debrief and the menus (an Abort as a mission
     * ended) must not act on the next mission's first frame */
    if (command && SDL_GetTicks() - s_gameCommandAt > COMP_GAME_COMMAND_MS)
    {
        compLog("watch: command %d from the Apple Watch dropped, %u ms old", command,
                (unsigned)(SDL_GetTicks() - s_gameCommandAt));
        command = 0;
    }
    SDL_UnlockMutex(s_lock);
    return command;
}

const char *gevrCompanionStatus(void)
{
    static char out[sizeof(s_status)];

    compConfigure();
    if (!VrWatchCompanion)
        return "";
    if (s_platformHasWatch)
        return "Connected to the watch";
    if (s_lock == NULL)
        return "";
    SDL_LockMutex(s_lock);
    memcpy(out, s_status, sizeof(out));
    SDL_UnlockMutex(s_lock);
    return out;
}

/* ---- the LAN thread ---- */

static void compSetStatus(const char *text)
{
    int changed;

    SDL_LockMutex(s_lock);
    changed = strcmp(s_status, text) != 0;
    snprintf(s_status, sizeof(s_status), "%s", text);
    SDL_UnlockMutex(s_lock);
    if (changed && text[0])
        compLog("watch: %s", text);
}

#if defined(__APPLE__) && !defined(GEVR_COMPANION_TEST_RELAY_PORT)
/* dns_sd: browse for the service, resolve the first one, look its host up. */
struct compFound {
    int found;
    char host[256];
    uint16_t port;
    char name[64];
};

static void DNSSD_API compResolved(DNSServiceRef ref, DNSServiceFlags flags, uint32_t iface, DNSServiceErrorType err,
                                   const char *fullname, const char *host, uint16_t port, uint16_t txtLen,
                                   const unsigned char *txt, void *context)
{
    struct compFound *f = (struct compFound *)context;

    (void)ref; (void)flags; (void)iface; (void)fullname; (void)txtLen; (void)txt;
    if (err != kDNSServiceErr_NoError)
        return;
    snprintf(f->host, sizeof(f->host), "%s", host);
    f->port = ntohs(port);
    f->found = 2;
}

static void DNSSD_API compBrowsed(DNSServiceRef ref, DNSServiceFlags flags, uint32_t iface, DNSServiceErrorType err,
                                  const char *name, const char *type, const char *domain, void *context)
{
    struct compFound *f = (struct compFound *)context;
    DNSServiceRef resolve = NULL;

    (void)ref;
    if (err != kDNSServiceErr_NoError || !(flags & kDNSServiceFlagsAdd) || f->found)
        return;
    snprintf(f->name, sizeof(f->name), "%s", name);
    if (DNSServiceResolve(&resolve, 0, iface, name, type, domain, compResolved, f) != kDNSServiceErr_NoError)
        return;
    f->found = 1;
    /* the answer comes within a second or two on a LAN */
    for (int i = 0; i < 30 && f->found == 1; i++)
    {
        int fd = DNSServiceRefSockFD(resolve);
        fd_set rd;
        struct timeval tv = { 0, 100000 };

        FD_ZERO(&rd);
        FD_SET(fd, &rd);
        if (select(fd + 1, &rd, NULL, NULL, &tv) > 0)
            DNSServiceProcessResult(resolve);
    }
    DNSServiceRefDeallocate(resolve);
    if (f->found == 1)
        f->found = 0;
}

/* fills *to with the phone's address; 1 when found */
static int compDiscover(comp_socket s, struct sockaddr_in *to)
{
    struct compFound f;
    DNSServiceRef browse = NULL;
    struct addrinfo hints, *res = NULL;
    char port[8];
    int ok = 0;

    (void)s;
    memset(&f, 0, sizeof(f));
    if (DNSServiceBrowse(&browse, 0, 0, GEVR_COMPANION_SERVICE, NULL, compBrowsed, &f) != kDNSServiceErr_NoError)
        return 0;
    for (int i = 0; i < 20 && f.found != 2; i++)
    {
        int fd = DNSServiceRefSockFD(browse);
        fd_set rd;
        struct timeval tv = { 0, 100000 };

        FD_ZERO(&rd);
        FD_SET(fd, &rd);
        if (select(fd + 1, &rd, NULL, NULL, &tv) > 0)
            DNSServiceProcessResult(browse);
    }
    DNSServiceRefDeallocate(browse);
    if (f.found != 2)
        return 0;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    snprintf(port, sizeof(port), "%u", (unsigned)f.port);
    if (getaddrinfo(f.host, port, &hints, &res) == 0 && res)
    {
        memcpy(to, res->ai_addr, sizeof(*to));
        ok = 1;
    }
    if (res)
        freeaddrinfo(res);
    return ok;
}

static int compIsDiscoveryAnswer(const unsigned char *buf, int n, const struct sockaddr_in *from)
{
    (void)buf; (void)n; (void)from;
    return 0;
}
#else
#ifndef GEVR_COMPANION_TEST_RELAY_PORT
/* The question on each IPv4 interface that is up and multicasts. Left to the
 * routing table, a PC with Hyper-V or a VPN adapter sends it out of one of
 * those (or loopback) and the LAN never hears it; a Quest has one interface. */
static void compAskEveryInterface(comp_socket s, const unsigned char *q, int n, const struct sockaddr_in *group)
{
    struct in_addr any;
    int sent = 0;

#ifdef _WIN32
    INTERFACE_INFO list[32];
    DWORD bytes = 0;

    if (WSAIoctl(s, SIO_GET_INTERFACE_LIST, NULL, 0, list, sizeof(list), &bytes, NULL, NULL) == 0)
    {
        for (DWORD i = 0; i < bytes / sizeof(INTERFACE_INFO); i++)
        {
            u_long flags = list[i].iiFlags;
            struct in_addr a = list[i].iiAddress.AddressIn.sin_addr;

            if (!(flags & IFF_UP) || (flags & IFF_LOOPBACK) || !(flags & IFF_MULTICAST))
                continue;
            if (setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, (const char *)&a, sizeof(a)) == 0 &&
                sendto(s, (const char *)q, n, 0, (const struct sockaddr *)group, sizeof(*group)) == n)
                sent++;
        }
    }
#else
    struct ifaddrs *list = NULL;

    if (getifaddrs(&list) == 0)
    {
        for (struct ifaddrs *i = list; i; i = i->ifa_next)
        {
            struct in_addr a;

            if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET)
                continue;
            if (!(i->ifa_flags & IFF_UP) || (i->ifa_flags & IFF_LOOPBACK) || !(i->ifa_flags & IFF_MULTICAST))
                continue;
            a = ((const struct sockaddr_in *)i->ifa_addr)->sin_addr;
            if (setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, (const char *)&a, sizeof(a)) == 0 &&
                sendto(s, (const char *)q, n, 0, (const struct sockaddr *)group, sizeof(*group)) == n)
                sent++;
        }
        freeifaddrs(list);
    }
#endif
    any.s_addr = htonl(INADDR_ANY);
    setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, (const char *)&any, sizeof(any));
    if (!sent)   /* no list: the routing table's pick */
        sendto(s, (const char *)q, n, 0, (const struct sockaddr *)group, sizeof(*group));
}
#endif

/* one PTR question for _gevr-watch._udp.local, sent from our own socket */
#define COMP_QUERY_ID 0x4757u
static int compDiscover(comp_socket s, struct sockaddr_in *to)
{
    unsigned char q[64];
    int n = 0;
    const char *labels[] = { "_gevr-watch", "_udp", "local" };
    struct sockaddr_in group;

    (void)to;
    memset(q, 0, 12);
    q[0] = COMP_QUERY_ID >> 8;
    q[1] = COMP_QUERY_ID & 0xff;
    q[5] = 1;   /* one question */
    n = 12;
    for (int i = 0; i < 3; i++)
    {
        size_t len = strlen(labels[i]);
        q[n++] = (unsigned char)len;
        memcpy(q + n, labels[i], len);
        n += (int)len;
    }
    q[n++] = 0;
    q[n++] = 0; q[n++] = 12;   /* PTR */
    q[n++] = 0; q[n++] = 1;    /* IN, QU bit clear: legacy unicast answers us directly anyway */
    memset(&group, 0, sizeof(group));
    group.sin_family = AF_INET;
    group.sin_port = htons(COMP_MDNS_PORT);
    group.sin_addr.s_addr = inet_addr(COMP_MDNS_ADDR);
#ifdef GEVR_COMPANION_TEST_RELAY_PORT
    sendto(s, (const char *)q, n, 0, (struct sockaddr *)&group, sizeof(group));
#else
    compAskEveryInterface(s, q, n, &group);
#endif
    return 0;   /* the answer arrives on the socket (compIsDiscoveryAnswer) */
}

/* an answer to our question with a record in it: the sender is the phone */
static int compIsDiscoveryAnswer(const unsigned char *buf, int n, const struct sockaddr_in *from)
{
    if (n < 12 || ntohs(from->sin_port) != COMP_MDNS_PORT)
        return 0;
    if (((buf[0] << 8) | buf[1]) != COMP_QUERY_ID || !(buf[2] & 0x80))
        return 0;
    return ((buf[6] << 8) | buf[7]) > 0;   /* answers */
}
#endif

static comp_socket compOpenSocket(void)
{
    comp_socket s = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in any;

    if (s == COMP_INVALID)
        return s;
    memset(&any, 0, sizeof(any));
    any.sin_family = AF_INET;
    any.sin_port = 0;
    any.sin_addr.s_addr = htonl(INADDR_ANY);
    bind(s, (struct sockaddr *)&any, sizeof(any));
#ifdef _WIN32
    {
        u_long nb = 1;
        ioctlsocket(s, FIONBIO, &nb);
    }
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    return s;
}

#ifndef GEVR_COMPANION_TEST_RELAY_PORT
/* GEVR_WATCH_RELAY=127.0.0.1:27009: a relay at that address, no mDNS (the
 * real-game test, test_companion_pause.py, plays the phone on loopback) */
static int compRelayFromEnv(struct sockaddr_in *to)
{
    const char *env = getenv("GEVR_WATCH_RELAY");
    char host[64];
    const char *colon;

    if (env == NULL || (colon = strchr(env, ':')) == NULL || colon - env >= (int)sizeof(host))
        return 0;
    memcpy(host, env, (size_t)(colon - env));
    host[colon - env] = 0;
    memset(to, 0, sizeof(*to));
    to->sin_family = AF_INET;
    to->sin_port = htons((unsigned short)atoi(colon + 1));
    to->sin_addr.s_addr = inet_addr(host);
    return to->sin_port != 0;
}
#else
static int compRelayFromEnv(struct sockaddr_in *to) { (void)to; return 0; }
#endif

static int compWorker(void *arg)
{
    comp_socket s = COMP_INVALID;
    struct sockaddr_in relay;
    int haveRelay = 0;
    int pending[COMP_SIDES] = { 0 };    /* the newest side packets, not yet sent anywhere */
    int have[COMP_SIDES] = { 0 };       /* bytes of the newest of each, 0: none yet */
    Uint32 relayHeardAt = 0, queriedAt = 0, idleSentAt = 0;
    static GevrCompanionState state;
    static GevrCompanionObjectives objectives;
    static GevrCompanionInventory inventory;
    static GevrCompanionBriefing briefing;
    static GevrCompanionModel model[COMP_MODEL_PARTS];
    int modelParts = 0;
    static GevrCompanionModel musicPart;
    const uint8_t *music = NULL;
    int musicSize = 0;
    void *const side[COMP_SIDES] = { &objectives, &inventory, &briefing };
    unsigned char buf[1500];

    (void)arg;
#ifdef _WIN32
    {
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
    }
#endif
    memset(&relay, 0, sizeof(relay));
    for (;;)
    {
        int enabled, sendState = 0, platform;
        Uint32 now = SDL_GetTicks(), lastFrame;

        SDL_LockMutex(s_lock);
        enabled = s_enabled;
        lastFrame = s_lastFrameAt;
        if (s_stateFresh)
        {
            state = s_state;
            s_stateFresh = 0;
            sendState = 1;
        }
        for (int i = 0; i < COMP_SIDES; i++)
        {
            if (!s_sideFresh[i])
                continue;
            have[i] = compSideSize(i, s_sideOut[i]);
            memcpy(side[i], s_sideOut[i], (size_t)have[i]);
            s_sideFresh[i] = 0;
            pending[i] = 1;
        }
        if (s_modelOutParts)
        {
            modelParts = s_modelOutParts;
            memcpy(model, s_modelOut, sizeof(model[0]) * (size_t)modelParts);
            s_modelOutParts = 0;
        }
        if (s_musicOut)
        {
            music = s_musicOut;
            musicSize = s_musicOutSize;
            s_musicOut = NULL;
        }
        SDL_UnlockMutex(s_lock);
        platform = s_platformHasWatch;

        if (!enabled)
        {
            if (s != COMP_INVALID)
            {
                comp_close(s);
                s = COMP_INVALID;
            }
            haveRelay = 0;
            compSetStatus("");
            SDL_Delay(250);
            continue;
        }
        /* the menus: no HUD for a second; tell the watch once a second */
        if (!sendState && (!lastFrame || now - lastFrame >= COMP_IDLE_MS) && now - idleSentAt >= COMP_IDLE_MS)
        {
            memset(&state, 0, sizeof(state));
            compHeader(&state.h, GEVR_COMP_STATE);
            state.mode = GEVR_COMP_MODE_IDLE;
            sendState = 1;
            idleSentAt = now;
            s_platformHasWatch = gevrCompanionPlatformPost(&state, sizeof(state));
            if (s_platformHasWatch)
                sendState = 0;
        }
        if (platform)
        {
            SDL_Delay(50);
            continue;
        }
        if (s == COMP_INVALID)
        {
            s = compOpenSocket();
            if (s == COMP_INVALID)
            {
                compSetStatus("No network");
                SDL_Delay(1000);
                continue;
            }
        }
        if (haveRelay && now - relayHeardAt > COMP_LOST_MS)
        {
            haveRelay = 0;
            compSetStatus("Looking for the iPhone app");
        }
        if (!haveRelay && (!queriedAt || now - queriedAt >= COMP_QUERY_MS))
        {
            queriedAt = now;
            if (compRelayFromEnv(&relay) || compDiscover(s, &relay))
            {
                haveRelay = 1;
                relayHeardAt = now;
                for (int i = 0; i < COMP_SIDES; i++)
                    pending[i] = have[i] != 0;   /* a new phone has none yet */
            }
            else
            {
                compSetStatus("Looking for the iPhone app");
            }
        }
        if (haveRelay)
        {
            if (sendState)
                sendto(s, (const char *)&state, sizeof(state), 0, (struct sockaddr *)&relay, sizeof(relay));
            for (int i = 0; i < COMP_SIDES; i++)
            {
                if (!pending[i])
                    continue;
                sendto(s, (const char *)side[i], have[i], 0, (struct sockaddr *)&relay, sizeof(relay));
                pending[i] = 0;
            }
            /* a model the watch asked for: asked for again if a part is lost.
             * Paced, a millisecond a part: the Touch pair is 23 parts, 134 KB,
             * more than a receiver's buffer (Windows' 64 KB) takes at once */
            for (int i = 0; i < modelParts; i++)
            {
                if (i > 0)
                    SDL_Delay(1);
                sendto(s, (const char *)&model[i], COMP_MODEL_HEAD + model[i].size, 0, (struct sockaddr *)&relay, sizeof(relay));
            }
            modelParts = 0;
            /* the watch music, ~60 parts: two milliseconds a part, for the
             * phone's socket and its relay to the watch */
            if (music)
            {
                const uint16_t hash = compMusicHash(music, musicSize);
                for (int i = 0; i * GEVR_COMP_MODEL_PART < musicSize; i++)
                {
                    const int n = compMusicPart(&musicPart, music, musicSize, hash, i);
                    if (i > 0)
                        SDL_Delay(2);
                    sendto(s, (const char *)&musicPart, n, 0, (struct sockaddr *)&relay, sizeof(relay));
                }
                music = NULL;
            }
        }
        /* answers: the phone's mDNS answer, the relay's word from the watch */
        for (;;)
        {
            struct sockaddr_in from;
            socklen_t len = sizeof(from);
            int n = (int)recvfrom(s, (char *)buf, sizeof(buf), 0, (struct sockaddr *)&from, &len);

            if (n <= 0)
                break;
            if (compIsDiscoveryAnswer(buf, n, &from))
            {
                if (!haveRelay || relay.sin_addr.s_addr != from.sin_addr.s_addr)
                {
                    compForgetPresses();
                    for (int i = 0; i < COMP_SIDES; i++)
                        pending[i] = have[i] != 0;   /* a new phone has none yet */
                    relay = from;
                    relay.sin_port = htons(GEVR_COMPANION_PORT);
                }
                haveRelay = 1;
                relayHeardAt = now;
                continue;
            }
            if (n >= (int)GEVR_COMP_FROM_WATCH_MIN && haveRelay &&
                from.sin_addr.s_addr == relay.sin_addr.s_addr)
            {
                char text[64];

                relayHeardAt = now;
                gevrCompanionFromWatch(buf, n);
                snprintf(text, sizeof(text), "iPhone at %s", inet_ntoa(from.sin_addr));
                compSetStatus(text);
            }
        }
        SDL_Delay(20);
    }
    return 0;
}
#endif
