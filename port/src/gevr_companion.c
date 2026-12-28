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
#include <math.h>
#include <stdatomic.h>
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
void gevrCompanionMenuFrame(uint16_t musicHash) { (void)musicHash; }
int gevrCompanionHeartRate(void) { return 0; }
int gevrCompanionTakeCommand(void) { return 0; }
int gevrCompanionTakeGameCommand(int *arg, int *argItem) { (void)arg; (void)argItem; return 0; }
const char *gevrCompanionStatus(void) { return ""; }
void gevrCompanionFromWatch(const void *packet, int size) { (void)packet; (void)size; }
void gevrCompanionFromWatchFor(const void *packet, int size, int forThisGame) { (void)packet; (void)size; (void)forThisGame; }
void gevrCompanionPostModel(int item, const void *data, int size) { (void)item; (void)data; (void)size; }
void gevrCompanionPostMusic(const void *data, int size) { (void)data; (void)size; }
void gevrCompanionFontMetrics(int font, const GevrCompanionFontMetrics *m) { (void)font; (void)m; }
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
#include "gevr_udp.h"
#if defined(__APPLE__) && !defined(GEVR_COMPANION_TEST_RELAY_PORT)
#include <dns_sd.h>
#include <poll.h>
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
enum { COMP_SIDE_OBJECTIVES, COMP_SIDE_INVENTORY, COMP_SIDE_BRIEFING, COMP_SIDE_SCORES, COMP_SIDES };
static GevrCompanionObjectives s_gatherObjectives;
static GevrCompanionInventory s_gatherInventory;
static GevrCompanionBriefing s_gatherBriefing;
static GevrCompanionScores s_gatherScores;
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
    { GEVR_COMP_SCORES, &s_gatherScores, COMP_OBJ_EVERY_MS, 0, 0 },
};

/* a side packet's size: the briefing only up to its text's end */
static int compSideSize(int side, const void *packet)
{
    switch (side)
    {
        case COMP_SIDE_OBJECTIVES: return (int)sizeof(GevrCompanionObjectives);
        case COMP_SIDE_INVENTORY: return (int)sizeof(GevrCompanionInventory);
        case COMP_SIDE_SCORES: return (int)sizeof(GevrCompanionScores);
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
         : side == COMP_SIDE_INVENTORY ? s->inventoryHash
         : side == COMP_SIDE_SCORES ? s->scoresHash : s->briefingHash;
}

static SDL_mutex *s_lock;
/* under s_lock */
static int s_enabled;
static GevrCompanionState s_state;
static int s_stateFresh;            /* a state the thread has not sent */
static GevrCompanionObjectives s_objectives;
static GevrCompanionInventory s_inventory;
static GevrCompanionBriefing s_briefing;
static GevrCompanionScores s_scores;
static void *const s_sideOut[COMP_SIDES] = { &s_objectives, &s_inventory, &s_briefing, &s_scores };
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
/* both threads: the game's packets and the LAN thread's (its standby state, the music's
 * parts) take a number and post to the platform; atomic, so no number is given twice */
static _Atomic uint16_t s_seq;
static _Atomic int s_platformHasWatch;      /* the platform took the last packet */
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
        m->reserved = (uint8_t)(item >> 8);   /* the ask's kind (GEVR_COMP_ASK_*) */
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

/* ---- the game's fonts as TrueType fonts for the watch (GEVR_COMP_ASK_FONT) ----
 *
 * The game draws a font's glyphs for the watch (gevr_companion_game.c
 * companionFontDraw); the capture keeps each glyph's picture as coverage
 * (gfx_pc.cpp gevr_capture_font) and the game gives its metrics
 * (gevrCompanionFontMetrics). The outline is the picture's edge, traced
 * along its texels' sides: the cartridge's letters come out pixel for pixel;
 * a bigger picture (the HD pack's, XBLA's) is traced finer and its stairs
 * straightened. The pen steps as textRender's does (width + 1, less the
 * kerning of the pair, before the next glyph); the 'kern' table has the
 * pairs. Glyph 0 is .notdef, 1 the space, 2 + i the character 0x21 + i.
 */
static GevrCompanionFontMetrics s_fontMetrics[2];
static int s_fontHave[2];

void gevrCompanionFontMetrics(int font, const GevrCompanionFontMetrics *m)
{
    if (font < 0 || font > 1 || m == NULL)
        return;
    s_fontMetrics[font] = *m;
    s_fontHave[font] = 1;
}

typedef struct { uint8_t *p; size_t n, cap; } CompBuf;

static void cbPut(CompBuf *b, const void *data, size_t n)
{
    if (b->n + n > b->cap)
    {
        size_t cap = b->cap ? b->cap * 2 : 4096;
        uint8_t *p;

        while (cap < b->n + n)
            cap *= 2;
        p = (uint8_t *)realloc(b->p, cap);
        if (p == NULL)
            return;
        b->p = p;
        b->cap = cap;
    }
    memcpy(b->p + b->n, data, n);
    b->n += n;
}
static void cbU8(CompBuf *b, unsigned v) { uint8_t x = (uint8_t)v; cbPut(b, &x, 1); }
static void cbU16(CompBuf *b, unsigned v) { uint8_t x[2] = { (uint8_t)(v >> 8), (uint8_t)v }; cbPut(b, x, 2); }
static void cbU32(CompBuf *b, uint32_t v) { cbU16(b, v >> 16); cbU16(b, v & 0xFFFF); }
static void cbAlign(CompBuf *b) { while (b->n & 3) cbU8(b, 0); }

typedef struct { int x, y; } CompPt;

/* the outline of the coverage's ink (>= cut): closed loops along the texels'
 * sides, ink on the right going round (TrueType's outer loops clockwise), in
 * texels, y down; corners only. pts gets every loop, ends each loop's last index. */
static int compTrace(const uint8_t *cov, int w, int h, int cut, CompPt *pts, int maxPts, int *ends, int maxLoops,
                     int *loops)
{
    const int vw = w + 1, nv = (w + 1) * (h + 1);
    /* each corner's outgoing sides: up to two (where two texels meet at a point) */
    int *out = (int *)malloc(sizeof(int) * (size_t)nv * 2);
    uint8_t *used = (uint8_t *)calloc((size_t)nv * 2, 1);
    int n = 0, count = 0;
#define INK(x, y) ((x) >= 0 && (y) >= 0 && (x) < w && (y) < h && cov[(y) * w + (x)] >= cut)

    *loops = 0;
    if (out == NULL || used == NULL)
    {
        free(out);
        free(used);
        return 0;
    }
    for (int i = 0; i < nv * 2; i++)
        out[i] = -1;
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            int from[4], to[4], k = 0;

            if (!INK(x, y))
                continue;
            if (!INK(x, y - 1)) { from[k] = y * vw + x; to[k++] = y * vw + x + 1; }                    /* top, right */
            if (!INK(x + 1, y)) { from[k] = y * vw + x + 1; to[k++] = (y + 1) * vw + x + 1; }          /* right, down */
            if (!INK(x, y + 1)) { from[k] = (y + 1) * vw + x + 1; to[k++] = (y + 1) * vw + x; }        /* bottom, left */
            if (!INK(x - 1, y)) { from[k] = (y + 1) * vw + x; to[k++] = y * vw + x; }                  /* left, up */
            for (int i = 0; i < k; i++)
                out[from[i] * 2 + (out[from[i] * 2] < 0 ? 0 : 1)] = to[i];
        }
    }
#undef INK
    for (int start = 0; start < nv * 2; start++)
    {
        int v, d = -1, d0, first = n;

        if (out[start] < 0 || used[start])
            continue;
        v = start / 2;
        used[start] = 1;
        {
            int at = out[start];
            const int dx = at % vw - v % vw, dy = at / vw - v / vw;

            d = dx > 0 ? 0 : dy > 0 ? 1 : dx < 0 ? 2 : 3;
            v = at;
        }
        d0 = d;
        for (;;)
        {
            int pick = -1, nd = -1;

            if (v == start / 2)
            {
                /* round: the corner it began at, if it is one (left out, a loop lost a corner to a slant) */
                if (d != d0 && n < maxPts)
                    pts[n++] = (CompPt){ v % vw, v / vw };
                break;
            }

            /* the way on: where two leave a corner, the right turn (the texels meeting there stay apart) */
            for (int s = 0; s < 2; s++)
            {
                const int at = out[v * 2 + s];
                int dx, dy, dd;

                if (at < 0 || used[v * 2 + s])
                    continue;
                dx = at % vw - v % vw;
                dy = at / vw - v / vw;
                dd = dx > 0 ? 0 : dy > 0 ? 1 : dx < 0 ? 2 : 3;
                if (pick < 0 || dd == (d + 1) % 4)
                {
                    pick = s;
                    nd = dd;
                }
            }
            if (pick < 0)
                break;   /* a dead end: never on a closed outline */
            if (nd != d && n < maxPts)
                pts[n++] = (CompPt){ v % vw, v / vw };   /* a corner */
            used[v * 2 + pick] = 1;
            d = nd;
            v = out[v * 2 + pick];
        }
        if (n - first >= 3 && count < maxLoops)
            ends[count++] = n - 1;
        else
            n = first;
    }
    free(out);
    free(used);
    *loops = count;
    return n;
}

/* a loop's stairs straightened (a bigger picture's): points nearer than tol
 * to the line between their neighbours kept away (Douglas-Peucker, closed) */
static void compSimplify(const CompPt *in, int n, double tol, uint8_t *keep)
{
    int stack[512][2], top = 0, farthest = 0;
    double best = -1;

    for (int i = 0; i < n; i++)
        keep[i] = 0;
    if (n < 4)
    {
        for (int i = 0; i < n; i++)
            keep[i] = 1;
        return;
    }
    for (int i = 1; i < n; i++)
    {
        const double dx = in[i].x - in[0].x, dy = in[i].y - in[0].y, d = dx * dx + dy * dy;

        if (d > best) { best = d; farthest = i; }
    }
    keep[0] = keep[farthest] = 1;
    stack[top][0] = 0; stack[top++][1] = farthest;
    stack[top][0] = farthest; stack[top++][1] = n;   /* n: back to 0 */
    while (top > 0)
    {
        const int a = stack[top - 1][0], b = stack[top - 1][1];
        const CompPt pa = in[a], pb = in[b % n];
        const double lx = pb.x - pa.x, ly = pb.y - pa.y, len = sqrt(lx * lx + ly * ly);
        double worst = 0;
        int at = -1;

        top--;
        for (int i = a + 1; i < b; i++)
        {
            const double dist = len > 0 ? fabs((in[i].x - pa.x) * ly - (in[i].y - pa.y) * lx) / len
                                        : sqrt((double)(in[i].x - pa.x) * (in[i].x - pa.x) + (double)(in[i].y - pa.y) * (in[i].y - pa.y));
            if (dist > worst) { worst = dist; at = i; }
        }
        if (at >= 0 && worst > tol && top + 2 <= 512)
        {
            keep[at] = 1;
            stack[top][0] = a; stack[top++][1] = at;
            stack[top][0] = at; stack[top++][1] = b;
        }
    }
}

static uint32_t compSum(const uint8_t *p, size_t n)
{
    uint32_t sum = 0;

    for (size_t i = 0; i < n; i += 4)
    {
        uint32_t v = 0;

        for (size_t k = 0; k < 4; k++)
            v = (v << 8) | (i + k < n ? p[i + k] : 0);
        sum += v;
    }
    return sum;
}

/* the font's name, ASCII, in both the Mac's and Windows' records */
static void compName(CompBuf *b, const char *names[6])
{
    CompBuf strings = { 0 };
    int records = 0;

    for (int i = 0; i < 6; i++)
        records += names[i] != NULL ? 2 : 0;
    cbU16(b, 0);
    cbU16(b, (unsigned)records);
    cbU16(b, 6 + 12 * (unsigned)records);
    for (int platform = 0; platform < 2; platform++)
    {
        for (int id = 0; id < 6; id++)
        {
            const char *s = names[id];
            const size_t len = s != NULL ? strlen(s) : 0;

            if (s == NULL)
                continue;
            cbU16(b, platform == 0 ? 1 : 3);       /* Macintosh, Roman / Windows, Unicode BMP */
            cbU16(b, platform == 0 ? 0 : 1);
            cbU16(b, platform == 0 ? 0 : 0x409);
            cbU16(b, (unsigned)id);
            cbU16(b, (unsigned)(platform == 0 ? len : len * 2));
            cbU16(b, (unsigned)strings.n);
            for (size_t k = 0; k < len; k++)
            {
                if (platform == 1)
                    cbU8(&strings, 0);
                cbU8(&strings, (uint8_t)s[k]);
            }
        }
    }
    cbPut(b, strings.p, strings.n);
    free(strings.p);
}

/* the TrueType font from a font capture (gfx_pc.cpp's layout) and the metrics; NULL if it can't */
enum { COMP_FONT_BUILD = 2 };   /* raised whenever the same capture builds other outlines */

static uint8_t *compFontBuild(int font, const uint8_t *cap, int capSize, int *outSize)
{
    enum { GLYPHS = 2 + 94, UPM = 2048, MAXPTS = 6000, MAXLOOPS = 64 };
    const GevrCompanionFontMetrics *m = &s_fontMetrics[font];
    const uint8_t *glyphAt[94] = { 0 };
    int gw[94] = { 0 }, gh[94] = { 0 };
    CompBuf glyf = { 0 }, loca = { 0 }, hmtx = { 0 }, kern = { 0 }, out = { 0 };
    CompPt *pts = (CompPt *)malloc(sizeof(CompPt) * MAXPTS);
    uint8_t *keep = (uint8_t *)malloc(MAXPTS);
    int ends[MAXLOOPS];
    int maxPoints = 0, maxContours = 0, advanceMax = 0, xMinAll = 0x7FFF, yMinAll = 0x7FFF, xMaxAll = -0x7FFF,
        yMaxAll = -0x7FFF;
    double unit;
    int baseline, at = 4;
    uint32_t hash = 2166136261u;
    char family[32], full[40], post[40];

    *outSize = 0;
    if (pts == NULL || keep == NULL || capSize < 4 || cap[0] != 'F' || m->lineHeight == 0)
    {
        free(pts);
        free(keep);
        return NULL;
    }
    for (int g = 0; g < cap[2] && at + 6 <= capSize; g++)
    {
        const int ch = cap[at], w = cap[at + 2] | cap[at + 3] << 8, h = cap[at + 4] | cap[at + 5] << 8;

        at += 6;
        if (at + w * h > capSize)
            break;
        if (ch >= 0x21 && ch <= 0x7E)
        {
            glyphAt[ch - 0x21] = cap + at;
            gw[ch - 0x21] = w;
            gh[ch - 0x21] = h;
        }
        at += w * h;
    }
    /* the name's hash: the capture's, and this builder's version, so a font built
     * anew from the same letters (the N64's lower cut) is never taken for the copy
     * a watch already registered under that name */
    hash = (hash ^ COMP_FONT_BUILD) * 16777619u;
    for (int i = 0; i < capSize; i++)
        hash = (hash ^ cap[i]) * 16777619u;
    unit = (double)UPM / m->lineHeight;
    baseline = m->top['H' - 0x21] + m->height['H' - 0x21];   /* where the capitals stand, below the line's top */

    /* glyf, loca and hmtx: .notdef and the space are empty */
    for (int g = 0; g < GLYPHS; g++)
    {
        const int c = g - 2;
        const int advance = g == 0 ? m->space + 1 : g == 1 ? m->space + 1 : m->width[c] + 1;
        int n = 0, loops = 0, xmin = 0, ymin = 0, xmax = 0, ymax = 0;

        cbU32(&loca, (uint32_t)glyf.n);
        if (c >= 0 && glyphAt[c] != NULL && gw[c] > 0 && gh[c] > 0 && m->width[c] > 0 && m->height[c] > 0)
        {
            /* the glyph as the screen shows it, filtered: enlarged (bilinear) to 32 rows or
             * more before the cut, or an N64 glyph of 8 rows, mostly edge, cuts to blobs
             * (Bank Gothic's 4 lost its hole). A small font's cut is lower than half
             * cover: its one-texel strokes (the slash of Bank Gothic's %, the 4's notch)
             * reach only 100 to 135 of the font's 238, and were lost */
            const int up = gh[c] >= 32 ? 1 : gh[c] >= 16 ? 2 : 4, uw = gw[c] * up, uh = gh[c] * up;
            const int cut = gh['H' - 0x21] > 0 && gh['H' - 0x21] < 16 ? 100 : 128;
            const double sx = (double)m->width[c] / uw, sy = (double)m->height[c] / uh;
            uint8_t *big = (uint8_t *)malloc((size_t)uw * uh);
            int kept = 0, start = 0;
            CompBuf flags = { 0 }, xs = { 0 }, ys = { 0 };
            int px = 0, py = 0;

            if (big == NULL)
                n = 0, loops = 0;
            else
            {
                const uint8_t *g = glyphAt[c];
#define COV(x, y) ((x) < 0 || (y) < 0 || (x) >= gw[c] || (y) >= gh[c] ? 0.0 : (double)g[(y) * gw[c] + (x)])
                for (int y = 0; y < uh; y++)
                {
                    for (int x = 0; x < uw; x++)
                    {
                        const double u = (x + 0.5) / up - 0.5, v = (y + 0.5) / up - 0.5;
                        const int x0 = (int)floor(u), y0 = (int)floor(v);
                        const double fx = u - x0, fy = v - y0;

                        big[y * uw + x] = (uint8_t)lround((COV(x0, y0) * (1 - fx) + COV(x0 + 1, y0) * fx) * (1 - fy) +
                                                          (COV(x0, y0 + 1) * (1 - fx) + COV(x0 + 1, y0 + 1) * fx) * fy);
                    }
                }
#undef COV
                n = compTrace(big, uw, uh, cut, pts, MAXPTS, ends, MAXLOOPS, &loops);
                free(big);
            }
            /* the loops in font units (y up from the baseline), the stairs straightened;
             * written over the traced list, never ahead of the reading */
            for (int l = 0; l < loops; l++)
            {
                const int end = ends[l], len = end - start + 1;

                compSimplify(pts + start, len, 0.75, keep + start);
                for (int i = start; i <= end; i++)
                {
                    if (!keep[i])
                        continue;
                    pts[kept].x = (int)lround(pts[i].x * sx * unit);
                    pts[kept].y = (int)lround((baseline - m->top[c] - pts[i].y * sy) * unit);
                    kept++;
                }
                ends[l] = kept - 1;
                start = end + 1;
            }
            n = kept;
            if (n > 0)
            {
                xmin = xmax = pts[0].x;
                ymin = ymax = pts[0].y;
                for (int i = 1; i < n; i++)
                {
                    if (pts[i].x < xmin) xmin = pts[i].x;
                    if (pts[i].x > xmax) xmax = pts[i].x;
                    if (pts[i].y < ymin) ymin = pts[i].y;
                    if (pts[i].y > ymax) ymax = pts[i].y;
                }
                cbU16(&glyf, (unsigned)loops);
                cbU16(&glyf, (uint16_t)(int16_t)xmin);
                cbU16(&glyf, (uint16_t)(int16_t)ymin);
                cbU16(&glyf, (uint16_t)(int16_t)xmax);
                cbU16(&glyf, (uint16_t)(int16_t)ymax);
                for (int l = 0; l < loops; l++)
                    cbU16(&glyf, (unsigned)ends[l]);
                cbU16(&glyf, 0);   /* no instructions */
                for (int i = 0; i < n; i++)
                {
                    const int dx = pts[i].x - px, dy = pts[i].y - py;
                    unsigned f = 0x01;   /* on the curve */

                    if (dx == 0) f |= 0x10;
                    else if (dx > -256 && dx < 256) { f |= 0x02 | (dx > 0 ? 0x10 : 0); cbU8(&xs, (unsigned)abs(dx)); }
                    else cbU16(&xs, (uint16_t)(int16_t)dx);
                    if (dy == 0) f |= 0x20;
                    else if (dy > -256 && dy < 256) { f |= 0x04 | (dy > 0 ? 0x20 : 0); cbU8(&ys, (unsigned)abs(dy)); }
                    else cbU16(&ys, (uint16_t)(int16_t)dy);
                    cbU8(&flags, f);
                    px = pts[i].x;
                    py = pts[i].y;
                }
                cbPut(&glyf, flags.p, flags.n);
                cbPut(&glyf, xs.p, xs.n);
                cbPut(&glyf, ys.p, ys.n);
                cbAlign(&glyf);
                if (n > maxPoints) maxPoints = n;
                if (loops > maxContours) maxContours = loops;
                if (xmin < xMinAll) xMinAll = xmin;
                if (ymin < yMinAll) yMinAll = ymin;
                if (xmax > xMaxAll) xMaxAll = xmax;
                if (ymax > yMaxAll) yMaxAll = ymax;
            }
            free(flags.p);
            free(xs.p);
            free(ys.p);
        }
        {
            const int adv = (int)lround(advance * unit);

            cbU16(&hmtx, (unsigned)adv);
            cbU16(&hmtx, (uint16_t)(int16_t)(n > 0 ? xmin : 0));
            if (adv > advanceMax) advanceMax = adv;
        }
    }
    cbU32(&loca, (uint32_t)glyf.n);
    free(pts);
    free(keep);
    if (xMinAll > xMaxAll) { xMinAll = yMinAll = 0; xMaxAll = yMaxAll = 1; }

    /* kern: every pair the game's step changes (prev, cur): textRender takes
     * kerning off before cur, gives back 1 (in the advance); after a space the
     * pair is the space's with 'H's class, before one the 1 comes back off */
    {
        int pairs = 0, range = 1, selector = 0;
        CompBuf list = { 0 };

        for (int a = 1; a < GLYPHS; a++)
        {
            for (int b = 1; b < GLYPHS; b++)
            {
                int k;

                if (b == 1)
                    k = a == 1 ? 0 : 1;   /* a glyph then a space: no +1 */
                else
                {
                    const int ka = a == 1 ? m->kerningClass['H' - 0x21] : m->kerningClass[a - 2];
                    const int kb = m->kerningClass[b - 2];

                    k = ka < 13 && kb < 13 ? m->kerning[ka * 13 + kb] + m->spacing : 0;
                }
                if (k == 0)
                    continue;
                cbU16(&list, (unsigned)a);
                cbU16(&list, (unsigned)b);
                cbU16(&list, (uint16_t)(int16_t)lround(-k * unit));
                pairs++;
            }
        }
        while (range * 2 <= pairs) { range *= 2; selector++; }
        if (pairs > 0 && 14 + 6 * pairs <= 0xFFFF)
        {
            cbU16(&kern, 0);                 /* version */
            cbU16(&kern, 1);                 /* tables */
            cbU16(&kern, 0);                 /* subtable version */
            cbU16(&kern, (unsigned)(14 + 6 * pairs));
            cbU16(&kern, 0x0001);            /* horizontal, format 0 */
            cbU16(&kern, (unsigned)pairs);
            cbU16(&kern, (unsigned)(range * 6));
            cbU16(&kern, (unsigned)selector);
            cbU16(&kern, (unsigned)(pairs * 6 - range * 6));
            cbPut(&kern, list.p, list.n);
        }
        free(list.p);
    }

    {
        const int ascent = (int)lround(baseline * unit), descent = (int)lround((m->lineHeight - baseline) * unit);
        const char *names[6];
        CompBuf head = { 0 }, hhea = { 0 }, maxp = { 0 }, os2 = { 0 }, cmap = { 0 }, name = { 0 }, postT = { 0 };
        struct { const char *tag; CompBuf *b; } tables[11];
        int count = 0;
        size_t offset;
        uint32_t whole;

        snprintf(family, sizeof(family), "GEVR %s %04X", font == 0 ? "Title" : "Text", (unsigned)(hash & 0xFFFF));
        snprintf(full, sizeof(full), "%s", family);
        snprintf(post, sizeof(post), "GEVR%s-%04X", font == 0 ? "Title" : "Text", (unsigned)(hash & 0xFFFF));
        names[0] = NULL;
        names[1] = family;
        names[2] = "Regular";
        names[3] = post;
        names[4] = full;
        names[5] = NULL;

        cbU32(&head, 0x00010000); cbU32(&head, 0x00010000); cbU32(&head, 0); cbU32(&head, 0x5F0F3CF5);
        cbU16(&head, 0x000B); cbU16(&head, UPM);
        for (int i = 0; i < 4; i++) cbU32(&head, 0);   /* created, modified */
        cbU16(&head, (uint16_t)(int16_t)xMinAll); cbU16(&head, (uint16_t)(int16_t)yMinAll);
        cbU16(&head, (uint16_t)(int16_t)xMaxAll); cbU16(&head, (uint16_t)(int16_t)yMaxAll);
        cbU16(&head, 0); cbU16(&head, 6); cbU16(&head, 2); cbU16(&head, 1); cbU16(&head, 0);

        cbU32(&hhea, 0x00010000);
        cbU16(&hhea, (unsigned)ascent); cbU16(&hhea, (uint16_t)(int16_t)-descent); cbU16(&hhea, 0);
        cbU16(&hhea, (unsigned)advanceMax); cbU16(&hhea, (uint16_t)(int16_t)xMinAll); cbU16(&hhea, 0);
        cbU16(&hhea, (uint16_t)(int16_t)xMaxAll); cbU16(&hhea, 1); cbU16(&hhea, 0); cbU16(&hhea, 0);
        for (int i = 0; i < 4; i++) cbU16(&hhea, 0);
        cbU16(&hhea, 0); cbU16(&hhea, GLYPHS);

        cbU32(&maxp, 0x00010000); cbU16(&maxp, GLYPHS); cbU16(&maxp, (unsigned)maxPoints);
        cbU16(&maxp, (unsigned)maxContours); cbU16(&maxp, 0); cbU16(&maxp, 0); cbU16(&maxp, 2);
        for (int i = 0; i < 7; i++) cbU16(&maxp, 0);
        cbU16(&maxp, 0);

        cbU16(&os2, 4); cbU16(&os2, (unsigned)(advanceMax / 2)); cbU16(&os2, 400); cbU16(&os2, 5); cbU16(&os2, 0);
        for (int i = 0; i < 4; i++) cbU16(&os2, (unsigned)(UPM / 2));      /* subscript size, offset */
        for (int i = 0; i < 4; i++) cbU16(&os2, (unsigned)(UPM / 2));      /* superscript */
        cbU16(&os2, 50); cbU16(&os2, (unsigned)(ascent / 3)); cbU16(&os2, 0);
        for (int i = 0; i < 10; i++) cbU8(&os2, 0);                       /* panose */
        cbU32(&os2, 1); cbU32(&os2, 0); cbU32(&os2, 0); cbU32(&os2, 0);   /* Basic Latin */
        cbPut(&os2, "GEVR", 4);
        cbU16(&os2, 0x0040); cbU16(&os2, 0x20); cbU16(&os2, 0x7E);
        cbU16(&os2, (unsigned)ascent); cbU16(&os2, (uint16_t)(int16_t)-descent); cbU16(&os2, 0);
        cbU16(&os2, (unsigned)(yMaxAll > ascent ? yMaxAll : ascent));
        cbU16(&os2, (unsigned)(-yMinAll > descent ? -yMinAll : descent));
        cbU32(&os2, 1); cbU32(&os2, 0);
        cbU16(&os2, (unsigned)ascent); cbU16(&os2, (unsigned)ascent); cbU16(&os2, 0); cbU16(&os2, 0x20); cbU16(&os2, 2);

        /* cmap: format 4, 0x20..0x7E to glyphs 1..95 */
        cbU16(&cmap, 0); cbU16(&cmap, 2);
        cbU16(&cmap, 0); cbU16(&cmap, 3); cbU32(&cmap, 20);   /* Unicode 2.0 BMP */
        cbU16(&cmap, 3); cbU16(&cmap, 1); cbU32(&cmap, 20);   /* Windows Unicode BMP: the same subtable */
        cbU16(&cmap, 4); cbU16(&cmap, 32); cbU16(&cmap, 0);
        cbU16(&cmap, 4); cbU16(&cmap, 4); cbU16(&cmap, 1); cbU16(&cmap, 0);   /* two segments */
        cbU16(&cmap, 0x7E); cbU16(&cmap, 0xFFFF); cbU16(&cmap, 0);
        cbU16(&cmap, 0x20); cbU16(&cmap, 0xFFFF);
        cbU16(&cmap, (uint16_t)(1 - 0x20)); cbU16(&cmap, 1);
        cbU16(&cmap, 0); cbU16(&cmap, 0);

        compName(&name, names);
        cbU32(&postT, 0x00030000); cbU32(&postT, 0); cbU16(&postT, (uint16_t)(int16_t)-(UPM / 10));
        cbU16(&postT, (unsigned)(UPM / 20)); for (int i = 0; i < 5; i++) cbU32(&postT, 0);

        tables[count].tag = "OS/2"; tables[count++].b = &os2;
        tables[count].tag = "cmap"; tables[count++].b = &cmap;
        tables[count].tag = "glyf"; tables[count++].b = &glyf;
        tables[count].tag = "head"; tables[count++].b = &head;
        tables[count].tag = "hhea"; tables[count++].b = &hhea;
        tables[count].tag = "hmtx"; tables[count++].b = &hmtx;
        if (kern.n > 0) { tables[count].tag = "kern"; tables[count++].b = &kern; }
        tables[count].tag = "loca"; tables[count++].b = &loca;
        tables[count].tag = "maxp"; tables[count++].b = &maxp;
        tables[count].tag = "name"; tables[count++].b = &name;
        tables[count].tag = "post"; tables[count++].b = &postT;
        {
            int range = 1, selector = 0;

            while (range * 2 <= count) { range *= 2; selector++; }
            cbU32(&out, 0x00010000); cbU16(&out, (unsigned)count); cbU16(&out, (unsigned)(range * 16));
            cbU16(&out, (unsigned)selector); cbU16(&out, (unsigned)(count * 16 - range * 16));
        }
        offset = 12 + 16 * (size_t)count;
        for (int i = 0; i < count; i++)
        {
            cbPut(&out, tables[i].tag, 4);
            cbU32(&out, compSum(tables[i].b->p, tables[i].b->n));
            cbU32(&out, (uint32_t)offset);
            cbU32(&out, (uint32_t)tables[i].b->n);
            offset += (tables[i].b->n + 3) & ~(size_t)3;
        }
        for (int i = 0; i < count; i++)
        {
            cbPut(&out, tables[i].b->p, tables[i].b->n);
            cbAlign(&out);
        }
        /* head's checkSumAdjustment: the whole font's sum taken from 0xB1B0AFBA */
        whole = compSum(out.p, out.n);
        for (int i = 0, o = 12; i < count; i++, o += 16)
        {
            if (memcmp(tables[i].tag, "head", 4) == 0)
            {
                const uint32_t headAt = (uint32_t)out.p[o + 8] << 24 | (uint32_t)out.p[o + 9] << 16 |
                                        (uint32_t)out.p[o + 10] << 8 | out.p[o + 11];
                const uint32_t adj = 0xB1B0AFBAu - whole;

                out.p[headAt + 8] = (uint8_t)(adj >> 24);
                out.p[headAt + 9] = (uint8_t)(adj >> 16);
                out.p[headAt + 10] = (uint8_t)(adj >> 8);
                out.p[headAt + 11] = (uint8_t)adj;
            }
        }
        free(head.p); free(hhea.p); free(maxp.p); free(os2.p); free(cmap.p); free(name.p); free(postT.p);
    }
    free(glyf.p);
    free(loca.p);
    free(hmtx.p);
    free(kern.p);
    *outSize = (int)out.n;
    return out.p;
}

/* an item's model the renderer captured for the watch (gfx_pc.cpp), sent; a
 * font's glyphs made into its TrueType font first */
static void compPostCaptured(void)
{
#ifndef GEVR_COMPANION_TEST_RELAY_PORT
    extern int gfx_watch_model_take(int *item, uint8_t *out, int cap);
    static uint8_t model[1 << 20];   /* a font's glyphs can be bigger than a model */
    int item = 0;
    const int size = gfx_watch_model_take(&item, model, (int)sizeof(model));

    if (size > 0 && (item >> 8) == GEVR_COMP_ASK_FONT)
    {
        const int font = item & 0xFF;
        int ttfSize = 0;
        uint8_t *ttf = font <= 1 && s_fontHave[font] ? compFontBuild(font, model, size, &ttfSize) : NULL;

        if (ttf == NULL || ttfSize > GEVR_COMP_MODEL_MAX)
            compLog("watch font: font %d not made (%d bytes)", font, ttfSize);
        else
        {
            compLog("watch font: font %d, a TrueType font of %d bytes", font, ttfSize);
            gevrCompanionPostModel(item, ttf, ttfSize);
        }
        free(ttf);
    }
    else if (size > 0)
        gevrCompanionPostModel(item, model, size);
#endif
}

/* the game's watch theme hash from the menus (gevrCompanionMenuFrame), for the idle state */
static atomic_int s_menuMusicHash;

void gevrCompanionMenuFrame(uint16_t musicHash)
{
    atomic_store(&s_menuMusicHash, (int)musicHash);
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
    memset(&s_gatherScores, 0, sizeof(s_gatherScores));
    memset(&s_gatherBriefing, 0, offsetof(GevrCompanionBriefing, text) + 1);   /* the text is the game's to fill */
    state.watchPage = GEVR_COMP_PAGE_DOWN;
    if (!gevrCompanionGather(&state, &s_gatherObjectives, &s_gatherInventory, &s_gatherBriefing, &s_gatherScores))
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
        /* poll, not select: an fd past FD_SETSIZE (or -1) would be written past an fd_set */
        struct pollfd p = { DNSServiceRefSockFD(resolve), POLLIN, 0 };

        if (p.fd < 0)
            break;
        if (poll(&p, 1, 100) > 0)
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
        struct pollfd p = { DNSServiceRefSockFD(browse), POLLIN, 0 };

        if (p.fd < 0)
            break;
        if (poll(&p, 1, 100) > 0)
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
    gevrUdpNoReset(s);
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
    static GevrCompanionScores scores;
    static GevrCompanionModel model[COMP_MODEL_PARTS];
    int modelParts = 0;
    static GevrCompanionModel musicPart;
    const uint8_t *music = NULL;
    int musicSize = 0;
    void *const side[COMP_SIDES] = { &objectives, &inventory, &briefing, &scores };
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
            /* the theme's hash: the watch asks for it at the menus, as the game opens (owner 2026-12-11) */
            state.musicHash = (uint16_t)atomic_load(&s_menuMusicHash);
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
                const unsigned char *ip = (const unsigned char *)&from.sin_addr;   /* not inet_ntoa's shared buffer */

                relayHeardAt = now;
                gevrCompanionFromWatch(buf, n);
                snprintf(text, sizeof(text), "iPhone at %u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
                compSetStatus(text);
            }
        }
        SDL_Delay(20);
    }
    return 0;
}
#endif
