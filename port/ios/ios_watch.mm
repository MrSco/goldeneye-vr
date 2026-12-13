/*
 * The Apple Watch companion on the iPhone (docs/apple-watch.md,
 * port/include/gevr_companion.h). Three jobs:
 *
 * - This phone's game to its watch: gevrCompanionPlatformPost hands the HUD's
 *   packets to the watch app through WatchConnectivity. The watch answers
 *   each with its own packet (heart rate, the Action Button), which goes to
 *   the game (gevrCompanionFromWatch).
 * - The relay for every other device: a UDP listener on GEVR_COMPANION_PORT,
 *   advertised by Bonjour as _gevr-watch._udp. A Quest, a PC, an Apple TV
 *   finds it (gevr_companion.c) and sends the same packets; they go on to the
 *   watch, and the watch's answers go back to that game.
 * - Staying up for the relay: a workout the watch app starts is mirrored to
 *   this app (HealthKit, iOS 17). HealthKit launches the app in the background
 *   for it and keeps it running while the workout lasts, so the phone can stay
 *   locked in a pocket. gevrIosWatchWaitForeground keeps the game itself
 *   (SDL, the GL context) from starting until someone opens the app.
 *
 * Apple TV builds this file too (the iOS library's glob) and has none of it.
 */
#import <Foundation/Foundation.h>
#include "gevr_companion.h"

#if TARGET_OS_IOS && !TARGET_OS_MACCATALYST
#import <UIKit/UIKit.h>
#import <WatchConnectivity/WatchConnectivity.h>
#import <HealthKit/HealthKit.h>
#import <Network/Network.h>
#include <os/lock.h>

extern "C" void sysLogPrintf(int level, const char *fmt, ...);

#define GEVR_COMPANION_PORT_TEXT "27009"   /* gevr_companion.c's GEVR_COMPANION_PORT */
#define WATCH_STATE_EVERY 0.2              /* five states a second; an event goes at once */
#define WATCH_INFLIGHT_MAX 2
#define WATCH_SIDE_INFLIGHT 2              /* side packets on their way at once (watchSidePump) */
#define WATCH_SIDE_QUEUE_MAX 64

@interface GEVRWatchLink : NSObject <WCSessionDelegate, HKWorkoutSessionDelegate>
@end

static GEVRWatchLink *s_link;
static dispatch_queue_t s_queue;          /* everything below runs on it */
static HKHealthStore *s_health;
static id s_mirrored;                     /* the watch's workout, mirrored here (an HKWorkoutSession, iOS 17) */
static nw_listener_t s_listener;
static nw_connection_t s_game;            /* the LAN game sending to the relay */
static CFAbsoluteTime s_gameHeardAt;
static CFAbsoluteTime s_phonePlayingAt;   /* this phone's game last posted a state from a level */
static CFAbsoluteTime s_answeredGameAt;
static NSData *s_fromWatch;               /* the watch's newest packet */
static int s_inflight;                    /* states on their way */
static int s_sideInflight;                /* side packets on their way */
static NSMutableArray<NSData *> *s_sideQueue;
static CFAbsoluteTime s_sentAt;
static uint16_t s_lastHits, s_lastKills, s_lastDeaths;
static uint8_t s_lastMode = 0xff;
static uint8_t s_lastPage = 0xff;         /* the game's watch page: a turn goes at once (the pages follow) */
static os_unfair_lock s_canLock = OS_UNFAIR_LOCK_INIT;
static int s_canPost;                     /* paired, the watch app installed (cached for the game thread) */

static void watchSend(NSData *packet, BOOL force);

/* which game the watch follows now (gevrCompanionPickSource) */
static int watchSource(CFAbsoluteTime now)
{
    return gevrCompanionPickSource(s_phonePlayingAt > 0 ? now - s_phonePlayingAt : -1,
                                   s_game != nil && s_gameHeardAt > 0 ? now - s_gameHeardAt : -1);
}

static void relayAnswerGame(void)
{
    nw_connection_t game = s_game;
    NSData *answer = s_fromWatch;

    if (game == nil)
        return;
    if (answer == nil)
    {
        /* no word from the watch yet: an empty answer, so the game knows the relay is here */
        GevrCompanionFromWatch empty;
        memset(&empty, 0, sizeof(empty));
        empty.h.magic = GEVR_COMPANION_MAGIC;
        empty.h.version = GEVR_COMPANION_VERSION;
        empty.h.kind = GEVR_COMP_FROM_WATCH;
        answer = [NSData dataWithBytes:&empty length:sizeof(empty)];
    }
    dispatch_data_t data = dispatch_data_create(answer.bytes, answer.length, s_queue, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
    nw_connection_send(game, data, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, true, ^(nw_error_t error) { (void)error; });
    s_answeredGameAt = CFAbsoluteTimeGetCurrent();
}

/* the watch's answer: to this phone's game and to the LAN game */
static void fromWatch(NSData *data)
{
    if (data.length < GEVR_COMP_FROM_WATCH_MIN)   /* an older watch app's ends before argItem */
        return;
    const GevrCompanionFromWatch *answer = (const GevrCompanionFromWatch *)data.bytes;
    if (answer->h.magic != GEVR_COMPANION_MAGIC || answer->h.kind != GEVR_COMP_FROM_WATCH)
        return;
    BOOL news = s_fromWatch == nil || s_fromWatch.length < GEVR_COMP_FROM_WATCH_MIN ||
                ((const GevrCompanionFromWatch *)s_fromWatch.bytes)->commandSeq != answer->commandSeq;
    s_fromWatch = data;
    /* this phone's game takes the presses only while the watch follows it: an
     * Abort or Equip for the Quest the phone relays for is the Quest's alone
     * (counted here as seen, so it never runs later either) */
    gevrCompanionFromWatchFor(data.bytes, (int)data.length,
                              watchSource(CFAbsoluteTimeGetCurrent()) != GEVR_COMP_SOURCE_LAN);
    if (news && watchSource(CFAbsoluteTimeGetCurrent()) == GEVR_COMP_SOURCE_LAN)
        relayAnswerGame();   /* a press goes to the LAN game now, not with the next state */
}

/* the log says when the watch app comes and goes (the session's own first
 * word comes before the log is open), and why a send failed, once per reason */
static void watchTellReach(WCSession *session)
{
    static int told = -1;
    int reach = session.activationState == WCSessionActivationStateActivated && session.reachable;

    if (reach == told)
        return;
    told = reach;
    sysLogPrintf(0, "watch: the watch app is %s (session %s, paired %d, app %d)", reach ? "reachable" : "out of reach",
                 session.activationState == WCSessionActivationStateActivated ? "active" : "not active",
                 session.paired, session.watchAppInstalled);
}

static void watchTellError(NSError *error)
{
    static NSInteger told;

    if (error == nil || error.code == told)
        return;
    told = error.code;
    sysLogPrintf(0, "watch: a send failed: %s (%ld)", error.localizedDescription.UTF8String, (long)error.code);
}

static void watchSidePump(void);

/* one message to the watch; side packets count apart from the states */
static void watchMessage(WCSession *session, NSData *packet, BOOL side)
{
    int *inflight = side ? &s_sideInflight : &s_inflight;

    (*inflight)++;
    [session sendMessageData:packet
        replyHandler:^(NSData *reply) {
            dispatch_async(s_queue, ^{
                *inflight = *inflight > 0 ? *inflight - 1 : 0;
                fromWatch(reply);
                if (side)
                    watchSidePump();
            });
        }
        errorHandler:^(NSError *error) {
            dispatch_async(s_queue, ^{
                *inflight = *inflight > 0 ? *inflight - 1 : 0;
                watchTellError(error);
                if (side)
                    watchSidePump();
            });
        }];
}

static BOOL watchReachable(WCSession *session)
{
    watchTellReach(session);
    return session.activationState == WCSessionActivationStateActivated && session.reachable;
}

/* a state: dropped while the watch is behind (the next is newer); an event's goes all the same */
static void watchSend(NSData *packet, BOOL force)
{
    WCSession *session = WCSession.defaultSession;

    if (!watchReachable(session))
        return;
    if (!force && s_inflight >= WATCH_INFLIGHT_MAX)
        return;   /* the watch is behind: this one is stale before it lands */
    watchMessage(session, packet, NO);
}

/* The side packets (a model's or a font's parts, the lists) wait their turn,
 * WATCH_SIDE_INFLIGHT at a time. All at once, a 46 KB model's 8 parts held
 * the link for seconds: the states behind them were dropped, the watch heard
 * nothing for 3 s and left the game (owner 2026-12-08: the face's clock
 * flipped to the time of day; "Transfer timed out"). */
static void watchSidePump(void)
{
    WCSession *session = WCSession.defaultSession;

    if (!watchReachable(session))
    {
        [s_sideQueue removeAllObjects];   /* the watch asks again when it is back */
        return;
    }
    while (s_sideInflight < WATCH_SIDE_INFLIGHT && s_sideQueue.count > 0)
    {
        NSData *next = s_sideQueue.firstObject;
        [s_sideQueue removeObjectAtIndex:0];
        watchMessage(session, next, YES);
    }
}

static void watchSendSide(NSData *packet)
{
    if (s_sideQueue == nil)
        s_sideQueue = [NSMutableArray array];
    if ([s_sideQueue containsObject:packet])
        return;   /* asked again before it went: once is enough */
    if (s_sideQueue.count >= WATCH_SIDE_QUEUE_MAX)
        [s_sideQueue removeObjectAtIndex:0];
    [s_sideQueue addObject:packet];
    watchSidePump();
}

/* a state packet: at five a second, but at once when something happened */
static void watchSendState(NSData *packet)
{
    const GevrCompanionState *s = (const GevrCompanionState *)packet.bytes;
    CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
    const uint8_t page = packet.length > GEVR_COMP_STATE_PAGES ? s->watchPage : GEVR_COMP_PAGE_DOWN;
    BOOL event = s->hits != s_lastHits || s->killEvents != s_lastKills || s->deathEvents != s_lastDeaths ||
                 s->mode != s_lastMode || page != s_lastPage;

    if (!event && now - s_sentAt < WATCH_STATE_EVERY)
        return;
    s_lastHits = s->hits;
    s_lastKills = s->killEvents;
    s_lastDeaths = s->deathEvents;
    s_lastMode = s->mode;
    s_lastPage = page;
    s_sentAt = now;
    watchSend(packet, event);
}

/* The watch music (GEVR_COMP_MODEL_MUSIC, ~170 parts, a megabyte): put back
 * together here and handed to the watch as one file. WatchConnectivity's file
 * transfer queues it, survives the watch app being away and never loses a
 * part, where 170 messages at once would. The watch asks again only after a
 * while, so one music is sent once a minute at most. */
static NSMutableDictionary<NSNumber *, NSData *> *s_musicParts;
static uint16_t s_musicHash;
static int s_musicCount;
static uint16_t s_musicSentHash;
static CFAbsoluteTime s_musicSentAt;

static void watchMusicPart(NSData *packet)
{
    const GevrCompanionModel *m = (const GevrCompanionModel *)packet.bytes;
    const size_t head = offsetof(GevrCompanionModel, data);

    if (packet.length < head || packet.length < head + m->size || m->parts == 0 || m->part >= m->parts)
        return;
    if (s_musicParts == nil || m->hash != s_musicHash || m->parts != s_musicCount)
    {
        s_musicParts = [NSMutableDictionary dictionary];
        s_musicHash = m->hash;
        s_musicCount = m->parts;
    }
    s_musicParts[@(m->part)] = [NSData dataWithBytes:m->data length:m->size];
    if ((int)s_musicParts.count < s_musicCount)
        return;
    NSMutableData *whole = [NSMutableData data];
    for (int i = 0; i < s_musicCount; i++)
        [whole appendData:s_musicParts[@(i)]];
    s_musicParts = nil;
    CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
    if (s_musicSentHash == s_musicHash && now - s_musicSentAt < 60)
        return;
    WCSession *session = WCSession.defaultSession;
    if (session.activationState != WCSessionActivationStateActivated)
        return;
    NSURL *url = [NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:
                  [NSString stringWithFormat:@"gevr-watch-music-%04x.bin", s_musicHash]]];
    if (![whole writeToURL:url atomically:YES])
        return;
    s_musicSentHash = s_musicHash;
    s_musicSentAt = now;
    [session transferFile:url metadata:@{ @"gevr": @"music" }];
    sysLogPrintf(0, "watch music: %lu bytes to the watch as a file", (unsigned long)whole.length);
}

static void watchPacket(NSData *packet)
{
    if (packet.length < sizeof(GevrCompanionHeader))
        return;
    const GevrCompanionHeader *h = (const GevrCompanionHeader *)packet.bytes;
    if (h->magic != GEVR_COMPANION_MAGIC || h->version != GEVR_COMPANION_VERSION)
        return;
    /* an older game's state ends before magSize (GEVR_COMP_STATE_MIN): pass it on whole all the same */
    if (h->kind == GEVR_COMP_STATE && packet.length >= GEVR_COMP_STATE_MIN)
        watchSendState(packet);
    else if (h->kind == GEVR_COMP_MODEL && packet.length > offsetof(GevrCompanionModel, reserved) &&
             ((const GevrCompanionModel *)h)->item == GEVR_COMP_MODEL_MUSIC &&
             ((const GevrCompanionModel *)h)->reserved == GEVR_COMP_ASK_ITEM)   /* not a picture's 0xFD */
        watchMusicPart(packet);
    else if (h->kind == GEVR_COMP_OBJECTIVES || h->kind == GEVR_COMP_INVENTORY || h->kind == GEVR_COMP_BRIEFING ||
             h->kind == GEVR_COMP_MODEL || h->kind == GEVR_COMP_SCORES)
        watchSendSide(packet);   /* sent when they change (and now and then again): each goes, in turn */
}

static void refreshCanPost(void)
{
    WCSession *session = WCSession.defaultSession;
    int can = session.activationState == WCSessionActivationStateActivated && session.paired && session.watchAppInstalled;

    os_unfair_lock_lock(&s_canLock);
    s_canPost = can;
    os_unfair_lock_unlock(&s_canLock);
}

/* ---- the LAN relay ---- */

static void relayReceive(nw_connection_t connection)
{
    nw_connection_receive_message(connection, ^(dispatch_data_t content, nw_content_context_t context, bool complete,
                                                nw_error_t error) {
        (void)context;
        (void)complete;
        if (content != nil)
        {
            const void *bytes = NULL;
            size_t size = 0;
            dispatch_data_t flat = dispatch_data_create_map(content, &bytes, &size);
            NSData *packet = [NSData dataWithBytes:bytes length:size];
            (void)flat;
            if (s_game != connection)
            {
                /* the newest game to talk is the one the watch follows */
                if (s_game != nil && s_game != connection)
                    nw_connection_cancel(s_game);
                s_game = connection;
                sysLogPrintf(0, "watch: a game on the LAN is sending (relay)");
            }
            s_gameHeardAt = CFAbsoluteTimeGetCurrent();
            /* while this phone's own game is in a level the watch is its: the LAN
             * game hears nothing and, after its ten seconds, looks again */
            if (watchSource(s_gameHeardAt) == GEVR_COMP_SOURCE_LAN)
            {
                watchPacket(packet);
                if (s_gameHeardAt - s_answeredGameAt > 0.5)
                    relayAnswerGame();
            }
        }
        if (error == nil)
            relayReceive(connection);
    });
}

static void relayStart(void)
{
    if (s_listener != nil)
        return;
    nw_parameters_t params = nw_parameters_create_secure_udp(NW_PARAMETERS_DISABLE_PROTOCOL,
                                                             NW_PARAMETERS_DEFAULT_CONFIGURATION);
    nw_parameters_set_reuse_local_address(params, true);
    s_listener = nw_listener_create_with_port(GEVR_COMPANION_PORT_TEXT, params);
    if (s_listener == nil)
    {
        sysLogPrintf(0, "watch: no relay listener (port %s)", GEVR_COMPANION_PORT_TEXT);
        return;
    }
    nw_advertise_descriptor_t ad = nw_advertise_descriptor_create_bonjour_service(NULL, GEVR_COMPANION_SERVICE, NULL);
    nw_listener_set_advertise_descriptor(s_listener, ad);
    nw_listener_set_queue(s_listener, s_queue);
    nw_listener_set_state_changed_handler(s_listener, ^(nw_listener_state_t state, nw_error_t error) {
        if (state == nw_listener_state_ready)
            sysLogPrintf(0, "watch: relay listening on UDP %s (%s)", GEVR_COMPANION_PORT_TEXT, GEVR_COMPANION_SERVICE);
        else if (state == nw_listener_state_failed)
        {
            sysLogPrintf(0, "watch: relay failed (%d)", error ? nw_error_get_error_code(error) : 0);
            nw_listener_cancel(s_listener);
            s_listener = nil;
            /* a moment later: the port may be held by the last run's listener */
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC), s_queue, ^{ relayStart(); });
        }
    });
    nw_listener_set_new_connection_handler(s_listener, ^(nw_connection_t connection) {
        nw_connection_set_queue(connection, s_queue);
        nw_connection_start(connection);
        relayReceive(connection);
    });
    nw_listener_start(s_listener);
}

@implementation GEVRWatchLink

- (void)session:(WCSession *)session activationDidCompleteWithState:(WCSessionActivationState)state error:(NSError *)error
{
    dispatch_async(s_queue, ^{
        refreshCanPost();
        sysLogPrintf(0, "watch: session %s (paired %d, app %d)",
                     state == WCSessionActivationStateActivated ? "active" : "not active", session.paired,
                     session.watchAppInstalled);
        /* the relay only on a phone with the watch app: nothing to relay to otherwise */
        if (session.paired && session.watchAppInstalled)
            relayStart();
    });
}

- (void)sessionWatchStateDidChange:(WCSession *)session
{
    dispatch_async(s_queue, ^{
        refreshCanPost();
        if (session.paired && session.watchAppInstalled)
            relayStart();
    });
}

- (void)sessionReachabilityDidChange:(WCSession *)session
{
    dispatch_async(s_queue, ^{ watchTellReach(session); });
}

- (void)sessionDidBecomeInactive:(WCSession *)session { (void)session; }

- (void)sessionDidDeactivate:(WCSession *)session
{
    [session activateSession];   /* a new watch paired: talk to it */
}

- (void)session:(WCSession *)session didReceiveMessageData:(NSData *)data
{
    (void)session;
    dispatch_async(s_queue, ^{ fromWatch(data); });
}

- (void)session:(WCSession *)session didReceiveMessageData:(NSData *)data replyHandler:(void (^)(NSData *))replyHandler
{
    (void)session;
    replyHandler([NSData data]);
    dispatch_async(s_queue, ^{ fromWatch(data); });
}

/* the mirrored workout (iOS 17): nothing to do but keep it (it keeps this app running) */
- (void)workoutSession:(HKWorkoutSession *)workoutSession
      didChangeToState:(HKWorkoutSessionState)toState
             fromState:(HKWorkoutSessionState)fromState
                  date:(NSDate *)date API_AVAILABLE(ios(17.0))
{
    (void)fromState;
    (void)date;
    dispatch_async(s_queue, ^{
        if (toState == HKWorkoutSessionStateEnded && s_mirrored == workoutSession)
        {
            s_mirrored = nil;
            sysLogPrintf(0, "watch: the workout ended");
        }
    });
}

- (void)workoutSession:(HKWorkoutSession *)workoutSession didFailWithError:(NSError *)error API_AVAILABLE(ios(17.0))
{
    (void)workoutSession;
    sysLogPrintf(0, "watch: workout error %s", error.localizedDescription.UTF8String);
}

- (void)workoutSession:(HKWorkoutSession *)workoutSession didReceiveDataFromRemoteWorkoutSession:(NSArray<NSData *> *)data
    API_AVAILABLE(ios(17.0))
{
    (void)workoutSession;
    dispatch_async(s_queue, ^{
        for (NSData *d in data)
            fromWatch(d);
    });
}

@end

/* The relay outlives this app's screen only with the watch's workout mirrored
 * here: without one iOS suspends the app as it leaves the screen, and the
 * Quest's link to the watch goes with it (owner 2026-12-08, a Horde match).
 * So leaving the app while a LAN game is sending asks the watch for its
 * workout (HealthKit starts the watch app for it; its Settings > Workout may
 * say no), and holds the app up meanwhile, 30 s at most. */
static UIBackgroundTaskIdentifier s_keepTask = UIBackgroundTaskInvalid;

static void relayKeepEnd(void)
{
    dispatch_async(dispatch_get_main_queue(), ^{
        if (s_keepTask != UIBackgroundTaskInvalid)
        {
            [UIApplication.sharedApplication endBackgroundTask:s_keepTask];
            s_keepTask = UIBackgroundTaskInvalid;
        }
    });
}

static void relayKeepAlive(void)
{
    if (s_keepTask == UIBackgroundTaskInvalid)
        s_keepTask = [UIApplication.sharedApplication beginBackgroundTaskWithName:@"gevr.watch.relay"
                                                                expirationHandler:^{ relayKeepEnd(); }];
    dispatch_async(s_queue, ^{
        CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
        if (s_mirrored != nil || s_health == nil || watchSource(now) != GEVR_COMP_SOURCE_LAN)
        {
            relayKeepEnd();   /* kept up already, or nothing to relay */
            return;
        }
        HKWorkoutConfiguration *config = [HKWorkoutConfiguration new];
        config.activityType = HKWorkoutActivityTypeFitnessGaming;
        config.locationType = HKWorkoutSessionLocationTypeIndoor;
        sysLogPrintf(0, "watch: the app left while relaying: the watch is asked for its workout");
        [s_health startWatchAppWithWorkoutConfiguration:config completion:^(BOOL success, NSError *error) {
            if (!success)
            {
                sysLogPrintf(0, "watch: the watch's workout was not started: %s",
                             error ? error.localizedDescription.UTF8String : "no reason");
                relayKeepEnd();
            }
        }];
    });
}

/* gevrIosPrepare (ios_app.m), before UIApplicationMain: HealthKit's
 * mirroring handler has to be there when it launches the app for a workout */
extern "C" void gevrIosWatchStart(void)
{
    if (s_link != nil)
        return;
    s_link = [GEVRWatchLink new];
    s_queue = dispatch_queue_create("gevr.watch", DISPATCH_QUEUE_SERIAL);
    if (WCSession.isSupported)
    {
        WCSession.defaultSession.delegate = s_link;
        [WCSession.defaultSession activateSession];
    }
    if (HKHealthStore.isHealthDataAvailable)
    {
        s_health = [HKHealthStore new];
        if (@available(iOS 17.0, *))
        {
            s_health.workoutSessionMirroringStartHandler = ^(HKWorkoutSession *mirrored) {
                dispatch_async(s_queue, ^{
                    s_mirrored = mirrored;
                    relayKeepEnd();   /* the workout keeps the app up now */
                    mirrored.delegate = s_link;
                    sysLogPrintf(0, "watch: the watch's workout is mirrored here");
                    if (WCSession.defaultSession.activationState == WCSessionActivationStateActivated)
                        relayStart();
                });
            };
        }
    }
    [NSNotificationCenter.defaultCenter addObserverForName:UIApplicationDidEnterBackgroundNotification object:nil
                                                     queue:NSOperationQueue.mainQueue
                                                usingBlock:^(NSNotification *note) {
                                                    (void)note;
                                                    relayKeepAlive();
                                                }];
}

/* the game's own launch (main.c gevrIosMain): wait while the app is in the
 * background, as it is when HealthKit starts it for the relay alone. The
 * relay, the watch link and the workout run on their own queue meanwhile. */
extern "C" void gevrIosWatchWaitForeground(void)
{
    int logged = 0;

    while (UIApplication.sharedApplication.applicationState == UIApplicationStateBackground)
    {
        BOOL anyScene = NO;
        for (UIScene *scene in UIApplication.sharedApplication.connectedScenes)
            if (scene.activationState != UISceneActivationStateBackground &&
                scene.activationState != UISceneActivationStateUnattached)
                anyScene = YES;
        if (anyScene)
            break;
        if (!logged)
        {
            logged = 1;
            sysLogPrintf(0, "watch: launched in the background (the watch's workout): the game waits for the app to open");
        }
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.25, false);
    }
}

extern "C" int gevrIosWatchConnecting(void)
{
    return s_link && WCSession.isSupported && WCSession.defaultSession.activationState == WCSessionActivationStateNotActivated;
}

/* the game's thread, a few times a second: 1 when this phone's watch takes it */
extern "C" int gevrCompanionPlatformPost(const void *packet, int size)
{
    int can;

    os_unfair_lock_lock(&s_canLock);
    can = s_canPost;
    os_unfair_lock_unlock(&s_canLock);
    if (!can || s_queue == nil)
        return 0;   /* an iPad, or no watch app: the LAN relay's way, to a phone that has one */
    NSData *data = [NSData dataWithBytes:packet length:(NSUInteger)size];
    dispatch_async(s_queue, ^{
        CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
        const GevrCompanionHeader *h = (const GevrCompanionHeader *)data.bytes;
        if (data.length >= GEVR_COMP_STATE_MIN && h->kind == GEVR_COMP_STATE &&
            ((const GevrCompanionState *)data.bytes)->mode != GEVR_COMP_MODE_IDLE)
            s_phonePlayingAt = now;
        if (watchSource(now) == GEVR_COMP_SOURCE_PHONE)
            watchPacket(data);   /* else a LAN game has the watch and this is the menus' standby */
    });
    return 1;
}

#else   /* Apple TV: no watch; the LAN relay's way (gevr_companion.c) */

extern "C" void gevrIosWatchStart(void) {}
extern "C" void gevrIosWatchWaitForeground(void) {}
extern "C" int gevrIosWatchConnecting(void) { return 0; }
extern "C" int gevrCompanionPlatformPost(const void *packet, int size)
{
    (void)packet;
    (void)size;
    return 0;
}

#endif
