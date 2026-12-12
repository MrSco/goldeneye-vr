/*
 * iOS: the app around SDL's UIKit app (port/src/main.c calls
 * SDL_UIKitRunApp).
 *
 * Two traps found by rebelancap's perfect-dark-ios (MIT,
 * port/licenses/perfect-dark-ios.txt), whose fixes these are:
 *
 * - An app linked against the iOS 27 SDK must declare a UIScene manifest, or
 *   UIKit kills it at launch. SDL 2 has no scene support: it builds its
 *   UIWindow without a scene, and with a manifest declared such a window is
 *   never composited (a black screen at full frame rate). The scene delegate
 *   below (Info.plist names it) moves every sceneless window onto the scene.
 * - SDL's HIDAPI Steam backend opens CoreBluetooth when the pads start, which
 *   iOS answers by killing the app unless it asked first. Pads come through
 *   GameController (SDL's MFi backend) instead.
 */
#import <UIKit/UIKit.h>
#import <GameController/GameController.h>
#import <QuartzCore/QuartzCore.h>
#include <math.h>

#include <SDL.h>

#include "ios_app.h"

static UIWindowScene *gevrForegroundScene(void)
{
    UIWindowScene *any = nil;
    for (UIScene *sc in UIApplication.sharedApplication.connectedScenes) {
        if (![sc isKindOfClass:UIWindowScene.class]) continue;
        if (sc.activationState == UISceneActivationStateForegroundActive) return (UIWindowScene *)sc;
        if (!any) any = (UIWindowScene *)sc;
    }
    return any;
}

void sysLogPrintf(int level, const char *fmt, ...);

/* Adds the GCEventInteraction to a view once: controller events under it go
 * to GameController (SDL) instead of becoming UI input. On visionOS they go to
 * "the view the user is gazing at" and up the responder chain, so the window
 * (the root of everything the game draws) and its root view get it as well as
 * the game's own view (gevrIosGraftWindows, gevrIosSetHostView). */
static void gevrIosClaimControllers(UIView *v)
{
    if (!v) return;
#if TARGET_OS_TV
    // Apple TV: SDL's view controller is a GCEventViewController that already
    // keeps controller events from UIKit (SDL_HINT_APPLE_TV_CONTROLLER_UI_EVENTS)
    (void)v;
#else
    if (@available(iOS 18.0, *)) {
        for (id<UIInteraction> i in v.interactions) {
            if ([i isKindOfClass:GCEventInteraction.class]) return;
        }
        GCEventInteraction *only = [[GCEventInteraction alloc] init];
        only.handledEventTypes = GCUIEventTypeGamepad;   // exclusively to GameController (receivesEventsInView NO)
        [v addInteraction:only];
        sysLogPrintf(0, "ios: game controllers to the game: GCEventInteraction on %s (in a window %d, on a scene %d)",
                     NSStringFromClass(v.class).UTF8String, v.window != nil, v.window.windowScene != nil);
    }
#endif
}

/* The game's view (ios_angle.mm): a sceneless window is in no list UIKit
 * keeps, so the view is the one way to it. */
static UIView *s_hostView;
void gevrIosSetHostView(void *view)
{
    s_hostView = (__bridge UIView *)view;
    if (!s_hostView) return;   // ios_angle.mm: a context that failed to come up
    /*
     * Game controllers to the game alone (SDL reads them through
     * GameController). Without this, visionOS (the iPad app on Vision Pro,
     * 2026-11-14) also turns a pad into UI input for the view under the
     * viewer's gaze: its sticks arrived as arrow keys (the stick binds: a full
     * turn from a nudge of the walking stick) and A as Return (Start, and a
     * flood of new lines in a text box). Apple's answer is GCEventInteraction.
     */
    UIView *v = s_hostView;
    dispatch_async(dispatch_get_main_queue(), ^{ gevrIosClaimControllers(v); });
    // the controllers there already (the connect note below runs before the log opens)
    for (GCController *c in GCController.controllers) {
        sysLogPrintf(0, "ios: controller: %s (%s), extended gamepad %d, micro gamepad %d",
                     c.vendorName.UTF8String ?: "?", c.productCategory.UTF8String ?: "?",
                     c.extendedGamepad != nil, c.microGamepad != nil);
    }
}

/* Moves SDL's sceneless windows onto the app's scene; returns how many. */
int gevrIosGraftWindows(void)
{
    UIWindowScene *scene = gevrForegroundScene();
    if (!scene) return 0;
    int moved = 0;
    NSMutableArray<UIWindow *> *windows = [NSMutableArray array];
    if (s_hostView.window) [windows addObject:s_hostView.window];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    for (UIWindow *w in UIApplication.sharedApplication.windows) {
        if (![windows containsObject:w]) [windows addObject:w];
    }
#pragma clang diagnostic pop
    for (UIWindow *w in windows) {
        gevrIosClaimControllers(w);
        gevrIosClaimControllers(w.rootViewController.view);
        if (w.windowScene) continue;
        w.windowScene = scene;
        [w makeKeyAndVisible];
        moved++;
        NSLog(@"GoldenEyeVR: moved SDL's window %@ onto the scene", NSStringFromCGRect(w.bounds));
    }
    return moved;
}

static UIWindow *startupWindow;
static UILabel *startupLabel;
static UIProgressView *startupBar;
static BOOL startupFinished;

static UIImage *startupLogo(void)
{
    NSString *path = [NSBundle.mainBundle pathForResource:@"gevr_logo" ofType:@"rgba"];
    NSData *data = path ? [NSData dataWithContentsOfFile:path] : nil;
    if (data.length != 384 * 128 * 4) return nil;
    CGDataProviderRef provider = CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGImageRef image = CGImageCreate(384, 128, 8, 32, 384 * 4, rgb, kCGImageAlphaNoneSkipLast,
                                     provider, NULL, true, kCGRenderingIntentDefault);
    UIImage *logo = image ? [UIImage imageWithCGImage:image] : nil;
    CGImageRelease(image);
    CGColorSpaceRelease(rgb);
    CGDataProviderRelease(provider);
    return logo;
}

void gevrIosStartup(const char *status, float progress)
{
    if (startupFinished) return;
    if (!startupWindow) {
        UIWindowScene *scene = gevrForegroundScene();
        if (!scene || scene.activationState == UISceneActivationStateBackground) return;
        startupWindow = [[UIWindow alloc] initWithWindowScene:scene];
        startupWindow.windowLevel = UIWindowLevelNormal + 1;
        startupWindow.userInteractionEnabled = NO;
        startupWindow.rootViewController = [UIViewController new];
        UIView *root = startupWindow.rootViewController.view;
        root.backgroundColor = UIColor.blackColor;
        UIColor *gold = [UIColor colorWithRed:1 green:0.84 blue:0.47 alpha:1];
        UIImageView *logo = [[UIImageView alloc] initWithImage:startupLogo()];
        logo.contentMode = UIViewContentModeScaleAspectFit;
        startupBar = [[UIProgressView alloc] initWithProgressViewStyle:UIProgressViewStyleDefault];
        startupBar.progressTintColor = gold;
        startupBar.trackTintColor = [gold colorWithAlphaComponent:0.3];
        startupLabel = [UILabel new];
        startupLabel.textColor = gold;
        startupLabel.textAlignment = NSTextAlignmentCenter;
        startupLabel.font = [UIFont monospacedSystemFontOfSize:16 weight:UIFontWeightMedium];
        startupLabel.adjustsFontSizeToFitWidth = YES;
        for (UIView *view in @[logo, startupBar, startupLabel]) {
            view.translatesAutoresizingMaskIntoConstraints = NO;
            [root addSubview:view];
        }
        [NSLayoutConstraint activateConstraints:@[
            [logo.centerXAnchor constraintEqualToAnchor:root.centerXAnchor],
            [logo.bottomAnchor constraintEqualToAnchor:root.centerYAnchor],
            [logo.widthAnchor constraintEqualToAnchor:root.widthAnchor multiplier:0.4],
            [logo.heightAnchor constraintEqualToAnchor:logo.widthAnchor multiplier:1.0/3.0],
            [startupBar.leadingAnchor constraintEqualToAnchor:logo.leadingAnchor],
            [startupBar.trailingAnchor constraintEqualToAnchor:logo.trailingAnchor],
            [startupBar.topAnchor constraintEqualToAnchor:logo.bottomAnchor constant:20],
            [startupLabel.centerXAnchor constraintEqualToAnchor:root.centerXAnchor],
            [startupLabel.widthAnchor constraintEqualToAnchor:root.widthAnchor multiplier:0.8],
            [startupLabel.topAnchor constraintEqualToAnchor:startupBar.bottomAnchor constant:12]
        ]];
        startupWindow.hidden = NO;
    }
    NSString *line = [NSString stringWithUTF8String:status];
#if !TARGET_OS_TV
    extern int gevrIosWatchConnecting(void);
    if (gevrIosWatchConnecting()) line = [line stringByAppendingString:@" / Connecting Apple Watch"];
#endif
    startupLabel.text = line.uppercaseString;
    [startupBar setProgress:progress animated:NO];
    [startupWindow layoutIfNeeded];
    [CATransaction flush];
}

void gevrIosStartupEnd(void)
{
    if (startupFinished) return;
    startupFinished = YES;
    startupWindow.hidden = YES;
    startupWindow = nil;
    startupBar = nil;
    startupLabel = nil;
    [CATransaction flush];
}

@interface GevrSceneDelegate : UIResponder <UIWindowSceneDelegate>
@property (nonatomic, strong) UIWindow *window;
@end

@implementation GevrSceneDelegate
- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session
      options:(UISceneConnectionOptions *)options
{
    gevrIosGraftWindows();
}

- (void)sceneDidBecomeActive:(UIScene *)scene
{
    gevrIosGraftWindows();
    if (!startupWindow) gevrIosStartup("Starting game", 0.01f);
}
@end

/*
 * A fatal error on iOS and Apple TV (port/src/system.c sysFatalError), from
 * #260 (e-ee): SDL's message box makes a window with no scene, which UIKit
 * never shows, and waits on it forever. An Apple TV 4K (1st gen) sat on a grey
 * screen there when ANGLE refused it ES 3.0. The alert goes on the app's scene
 * instead; off the main thread, or with no scene, it is only logged.
 */
void gevrIosFatalError(const char *msg)
{
    @autoreleasepool {
        if (![NSThread isMainThread]) {
            NSLog(@"GoldenEyeVR: fatal error (off main thread): %s", msg ? msg : "");
            return;
        }
        UIWindowScene *scene = gevrForegroundScene();
        for (int i = 0; !scene && i < 20; i++) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
            scene = gevrForegroundScene();
        }
        if (!scene) {
            NSLog(@"GoldenEyeVR: fatal error (no UIWindowScene): %s", msg ? msg : "");
            return;
        }
#if TARGET_OS_TV
        // the remote and pads drive the alert (Select or Back closes it)
        SDL_SetHintWithPriority(SDL_HINT_APPLE_TV_CONTROLLER_UI_EVENTS, "1", SDL_HINT_OVERRIDE);
#endif
        NSString *text = msg ? [NSString stringWithUTF8String:msg] : nil;
        if (!text && msg) text = [NSString stringWithCString:msg encoding:NSISOLatin1StringEncoding];
        if (!text.length) text = @"An unrecoverable error occurred.";

        UIWindow *alertWindow = [[UIWindow alloc] initWithWindowScene:scene];
        const CGRect sceneBounds = scene.coordinateSpace.bounds;
        if (!CGRectIsEmpty(sceneBounds)) alertWindow.frame = sceneBounds;
        alertWindow.windowLevel = UIWindowLevelAlert + 1;
        UIViewController *host = [[UIViewController alloc] init];
        host.view.backgroundColor = [UIColor blackColor];
        alertWindow.rootViewController = host;
        [alertWindow makeKeyAndVisible];
        [alertWindow layoutIfNeeded];
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];

        UIAlertController *alert = [UIAlertController alertControllerWithTitle:@"GoldenEye VR - Fatal Error"
                                                                       message:text
                                                                preferredStyle:UIAlertControllerStyleAlert];
        __block BOOL dismissed = NO, presented = NO;
        UIAlertAction *close = [UIAlertAction actionWithTitle:@"Close" style:UIAlertActionStyleCancel
                                                      handler:^(UIAlertAction *action) { (void)action; dismissed = YES; }];
        [alert addAction:close];
        alert.preferredAction = close;
        [host presentViewController:alert animated:YES completion:^{ presented = YES; }];

        NSDate *presentDeadline = [NSDate dateWithTimeIntervalSinceNow:2.0];
        while (!dismissed) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
            if (![UIApplication.sharedApplication.connectedScenes containsObject:scene]) break;
            if (presented) {
                if (host.presentedViewController == nil) break;
            } else if (host.presentedViewController == alert) {
                presented = YES;
            } else if ([presentDeadline timeIntervalSinceNow] <= 0.0) {
                NSLog(@"GoldenEyeVR: fatal error alert failed to present: %@", text);
                break;
            }
        }
        alertWindow.hidden = YES;
    }
}

/* Before SDL starts (port/src/main.c) */
void gevrIosPrepare(void)
{
#if !TARGET_OS_TV
    {
        // the Apple Watch link (ios_watch.mm): HealthKit's handler for the watch's
        // workout has to be set before the app finishes launching
        extern void gevrIosWatchStart(void);
        gevrIosWatchStart();
    }
#endif
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_HIDAPI, "0", SDL_HINT_OVERRIDE);
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_HIDAPI_STEAM, "0", SDL_HINT_OVERRIDE);
    // the keyboard (a lobby name, a friend code) goes away on Return
    SDL_SetHintWithPriority(SDL_HINT_RETURN_KEY_HIDES_IME, "1", SDL_HINT_OVERRIDE);
    // landscape only, so SDL never lays its view out portrait (Info.plist agrees)
    SDL_SetHintWithPriority(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight", SDL_HINT_OVERRIDE);
#if TARGET_OS_TV
    // Apple TV: the Siri Remote is a pad, read through GameController (its
    // edge and centre clicks, either generation: tvRemoteButtons; Back as B,
    // Play/Pause as X), and it drives the launcher. Every controller's presses are the game's alone,
    // so Back never leaves the app (the TV button still does). As keys
    // instead, its presses never reached SDL's view (simulator, 2026-11-18:
    // the system's Settings took the same presses). tvos_upload.mm hands
    // controllers to UIKit while its dialog is up.
    SDL_SetHintWithPriority(SDL_HINT_TV_REMOTE_AS_JOYSTICK, "1", SDL_HINT_OVERRIDE);
    SDL_SetHintWithPriority(SDL_HINT_APPLE_TV_CONTROLLER_UI_EVENTS, "0", SDL_HINT_OVERRIDE);
    // No touch screen: SDL made a mouse of the remote's touch surface too (a
    // touch a press, a swipe a drag wherever the pointer was), which grabbed
    // the launcher's sliders and dragged them (#268, Apple TV 4K)
    SDL_SetHintWithPriority(SDL_HINT_TOUCH_MOUSE_EVENTS, "0", SDL_HINT_OVERRIDE);
#endif
    // which controllers the system hands the app (the iPad app on Vision Pro)
    [NSNotificationCenter.defaultCenter addObserverForName:GCControllerDidConnectNotification object:nil queue:nil
                                                usingBlock:^(NSNotification *n) {
        GCController *c = n.object;
        sysLogPrintf(0, "ios: controller connected: %s (%s), extended gamepad %d", c.vendorName.UTF8String ?: "?",
                     c.productCategory.UTF8String ?: "?", c.extendedGamepad != nil);
    }];
}

/* A light tap from the Taptic Engine (port/flat/window/flat_touch.cpp's
 * Touch vibration): SDL lists no haptic device for the phone itself. */
void gevrIosHaptic(void)
{
#if TARGET_OS_TV
    return;   // no touch controls and no Taptic Engine on a TV
#else
    static UIImpactFeedbackGenerator *tap;
    if (!tap) {
        tap = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight];
    }
    [tap impactOccurred];
    [tap prepare];   // keeps the engine warm for the next press
#endif
}

/*
 * Every touch on the game's view, held, so the touch controls can ask its
 * phase: a finger whose end never reached SDL (user, iPhone, 2026-11-09: the
 * stick and AIM stuck held, ten lifts lost in a fight) is let go of within a
 * poll. rebelancap's perfect-dark-ios found the same on device (its D-034
 * stuck-stick watchdog, PDTouchOverlay.m): a touch's phase says ended or
 * cancelled though its callback never came, and a UITouch must be held
 * strongly to be asked. SDL's finger ids are the UITouch addresses
 * (SDL_uikitview.m). A gesture recognizer that never recognises sees every
 * touch first and changes nothing for the view.
 */
#import <UIKit/UIGestureRecognizerSubclass.h>

static NSMutableDictionary<NSNumber *, UITouch *> *s_touches;   /* by address */

static void gevrHoldTouches(NSSet<UITouch *> *touches)
{
    if (!s_touches) s_touches = [NSMutableDictionary dictionary];
    for (UITouch *t in touches) s_touches[@((uintptr_t)(__bridge void *)t)] = t;
}

static void gevrForgetEnded(void)
{
    NSMutableArray<NSNumber *> *gone = nil;
    for (NSNumber *k in s_touches) {
        const UITouchPhase p = s_touches[k].phase;
        if (p == UITouchPhaseEnded || p == UITouchPhaseCancelled) {
            if (!gone) gone = [NSMutableArray array];
            [gone addObject:k];
        }
    }
    if (gone) [s_touches removeObjectsForKeys:gone];
}

@interface GevrTouchWatcher : UIGestureRecognizer
@end

@implementation GevrTouchWatcher
- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    if (s_touches.count > 32) gevrForgetEnded();   // ended ones SDL never asked about
    gevrHoldTouches(touches);
}
@end

/* 1: the touch is down; 0: its phase says the finger left; -1: not one we hold */
int gevrIosTouchIsLive(long long fingerId)
{
    NSNumber *k = @((uintptr_t)fingerId);
    UITouch *t = s_touches[k];
    if (!t) return -1;
    if (t.phase == UITouchPhaseEnded || t.phase == UITouchPhaseCancelled) {
        [s_touches removeObjectForKey:k];
        return 0;
    }
    return 1;
}

void gevrIosWatchTouches(void *view)
{
    UIView *v = (__bridge UIView *)view;
    GevrTouchWatcher *w = [[GevrTouchWatcher alloc] initWithTarget:nil action:nil];
    w.cancelsTouchesInView = NO;
    w.delaysTouchesBegan = NO;
    w.delaysTouchesEnded = NO;
    [v addGestureRecognizer:w];
}

/*
 * Online voice from a phone (port/src/net/net_voice.c): SDL opens the mic in
 * the audio session's default mode, which records the phone's own speaker
 * too - the game and the other players' voices - and the Quest heard
 * "absolute muddled garbage" (user, 2026-11-09). The voice chat mode turns on
 * Apple's echo cancellation and noise suppression on the built-in mic. SDL's
 * category and options stay as they are, so it leaves the mode alone, and
 * puts its own back (playback, default mode) when the mic closes.
 */
#import <AVFoundation/AVFoundation.h>

void gevrIosVoiceChatMode(void)
{
    AVAudioSession *s = AVAudioSession.sharedInstance;
    NSError *err = nil;
    if (![s setCategory:s.category mode:AVAudioSessionModeVoiceChat options:s.categoryOptions error:&err]) {
        NSLog(@"GoldenEyeVR: voice chat mode refused: %@", err);
    }
}

/* Apple TV: a microphone only when one is connected (port/pc/pc_services.cpp) */
int gevrIosMicAvailable(void)
{
    return AVAudioSession.sharedInstance.isInputAvailable ? 1 : 0;
}

#if TARGET_OS_TV
/*
 * #268: what the Siri Remote sends, from GameController itself (SDL's view of
 * it is the launcher's stick; tvSwipeTrack logs the steps it takes from that).
 * Polled by the menus each frame (flat_launcher.cpp), so nothing replaces a
 * handler SDL might set. Its elements once, then every button's press and
 * release, each touch of the surface (where it lands, a sample every 0.1 s
 * while it moves, where it lifts) and the ring's clicks (Cardinal Direction
 * Pad, 2nd generation). Capped per run so a long session stays readable.
 */
void gevrTvRemoteLogPoll(void)
{
    static unsigned lines;
    static NSMutableDictionary<NSString *, NSNumber *> *pressed;
    static NSMutableSet<NSString *> *described;
    static float touchX[8], touchY[8], startX[8], startY[8], maxX[8], maxY[8];
    static double touchAt[8], sampleAt[8];
    if (lines > 6000) return;
    if (!pressed) {
        pressed = [NSMutableDictionary dictionary];
        described = [NSMutableSet set];
    }
    const double now = CACurrentMediaTime();
    for (GCController *c in GCController.controllers) {
        if (!c.microGamepad || c.extendedGamepad) continue;   // the remote: a micro gamepad alone
        GCPhysicalInputProfile *p = c.physicalInputProfile;
        NSString *who = c.productCategory ?: c.vendorName ?: @"remote";
        if (![described containsObject:who]) {
            [described addObject:who];
            NSArray *buttons = [p.buttons.allKeys sortedArrayUsingSelector:@selector(compare:)];
            NSArray *dpads = [p.dpads.allKeys sortedArrayUsingSelector:@selector(compare:)];
            sysLogPrintf(0, "tvremote: %s: buttons [%s], dpads [%s], absolute %d, rotation %d", who.UTF8String,
                         [buttons componentsJoinedByString:@", "].UTF8String,
                         [dpads componentsJoinedByString:@", "].UTF8String,
                         c.microGamepad.reportsAbsoluteDpadValues, c.microGamepad.allowsRotation);
            lines++;
        }
        for (NSString *name in p.buttons) {
            GCControllerButtonInput *b = p.buttons[name];
            NSString *key = [who stringByAppendingFormat:@"/%@", name];
            const BOOL now_ = b.isPressed;
            if ([pressed[key] boolValue] != now_) {
                pressed[key] = @(now_);
                sysLogPrintf(0, "tvremote: %s %s (%.2f)", name.UTF8String, now_ ? "pressed" : "released", b.value);
                lines++;
            }
        }
        int slot = 0;
        for (NSString *name in [p.dpads.allKeys sortedArrayUsingSelector:@selector(compare:)]) {
            if (slot >= 8) break;
            GCControllerDirectionPad *d = p.dpads[name];
            const int i = slot++;
            // a clicking pad (the ring): its four directions as presses
            const BOOL ring = [name rangeOfString:@"Cardinal"].location != NSNotFound;
            if (ring) {
                const char *dirs[4] = { "up", "down", "left", "right" };
                GCControllerButtonInput *bs[4] = { d.up, d.down, d.left, d.right };
                for (int k = 0; k < 4; k++) {
                    NSString *key = [who stringByAppendingFormat:@"/%@/%s", name, dirs[k]];
                    const BOOL on = bs[k].isPressed;
                    if ([pressed[key] boolValue] != on) {
                        pressed[key] = @(on);
                        sysLogPrintf(0, "tvremote: %s %s %s", name.UTF8String, dirs[k], on ? "pressed" : "released");
                        lines++;
                    }
                }
                continue;
            }
            const float x = d.xAxis.value, y = d.yAxis.value;
            const BOOL touched = x != 0.0f || y != 0.0f;
            const BOOL was = touchAt[i] > 0.0;
            if (touched && !was) {
                touchAt[i] = sampleAt[i] = now;
                startX[i] = maxX[i] = x;
                startY[i] = maxY[i] = y;
                sysLogPrintf(0, "tvremote: %s touch at (%.2f %.2f)", name.UTF8String, x, y);
                lines++;
            } else if (touched) {
                if (fabsf(x - startX[i]) > fabsf(maxX[i] - startX[i])) maxX[i] = x;
                if (fabsf(y - startY[i]) > fabsf(maxY[i] - startY[i])) maxY[i] = y;
                if (now - sampleAt[i] >= 0.1 && (x != touchX[i] || y != touchY[i])) {
                    sampleAt[i] = now;
                    sysLogPrintf(0, "tvremote: %s at (%.2f %.2f) +%.0f ms", name.UTF8String, x, y,
                                 (now - touchAt[i]) * 1000.0);
                    lines++;
                }
            } else if (was) {
                sysLogPrintf(0, "tvremote: %s lifted after %.0f ms at (%.2f %.2f), from (%.2f %.2f), furthest (%.2f %.2f)",
                             name.UTF8String, (now - touchAt[i]) * 1000.0, touchX[i], touchY[i], startX[i], startY[i],
                             maxX[i], maxY[i]);
                lines++;
                touchAt[i] = 0.0;
            }
            touchX[i] = x;
            touchY[i] = y;
        }
    }
    if (lines > 6000) sysLogPrintf(0, "tvremote: enough for one run, the rest unlogged");
}
#endif

#if TARGET_OS_TV
/*
 * The Siri Remote's buttons, either generation (#268: its touch alone does
 * nothing, too touchy to steer with; on an Apple TV 4K a 2nd generation's
 * swipes stepped two or three items, and back as the finger lifted). A 2nd
 * generation's ring clicks (its Cardinal Direction Pad) and centre click
 * (Button Center): SDL's A is any click, the ring's too. A 1st generation
 * has one click, the whole touch surface: sorted by where the finger is when
 * it clicks (reportsAbsoluteDpadValues, the surface's centre 0), an edge is
 * that way and the middle is the centre click, kept for as long as it is held.
 * Its swipes never stepped the launcher on an Apple TV HD (2026-11-20: tvOS
 * 26 calls it "Coalesced Remote"), so its click only ever chose START.
 * *dir: 1 up, 2 down, 3 left, 4 right, 0 none. 1 with a remote connected.
 */
static int tvRemoteButtons(int *dir, int *centre)
{
    static int firstGenClick = -1;   // the 1st generation's click as sorted at its press
    int found = 0;
    *dir = 0;
    *centre = 0;
    for (GCController *c in GCController.controllers) {
        GCMicroGamepad *m = c.microGamepad;
        if (!m || c.extendedGamepad) continue;
        GCPhysicalInputProfile *p = c.physicalInputProfile;
        GCControllerDirectionPad *ring = p.dpads[@"Cardinal Direction Pad"];
        GCControllerButtonInput *center = p.buttons[@"Button Center"];
        found = 1;
        if (ring && center) {   // 2nd generation
            if (ring.up.isPressed) *dir = 1;
            else if (ring.down.isPressed) *dir = 2;
            else if (ring.left.isPressed) *dir = 3;
            else if (ring.right.isPressed) *dir = 4;
            if (center.isPressed) *centre = 1;
            continue;
        }
        if (!m.reportsAbsoluteDpadValues) m.reportsAbsoluteDpadValues = YES;   // where the finger is
        if (m.buttonA.isPressed) {
            if (firstGenClick < 0) {
                const float x = m.dpad.xAxis.value, y = m.dpad.yAxis.value;
                const float ax = fabsf(x), ay = fabsf(y);
                firstGenClick = ax < 0.5f && ay < 0.5f ? 0 : ax > ay ? (x > 0 ? 4 : 3) : (y > 0 ? 1 : 2);
            }
            if (firstGenClick == 0) *centre = 1;
            else *dir = firstGenClick;
        } else {
            firstGenClick = -1;
        }
    }
    return found;
}

/*
 * The launcher and the panels (flat_launcher.cpp): *step a direction this
 * frame (1 up, 2 down, 3 left, 4 right; a held click repeats as tvOS's menus
 * do), *select the centre click held. 1 with a remote connected.
 */
int gevrTvRemoteMenu(int *step, int *select)
{
    static int heldDir;
    static double heldSince, lastRepeat;
    int dir = 0;
    *step = 0;
    const int found = tvRemoteButtons(&dir, select);
    const double now = CACurrentMediaTime();
    if (dir && dir != heldDir) {
        *step = dir;   // a new click
        heldSince = lastRepeat = now;
    } else if (dir && now - heldSince > 0.45 && now - lastRepeat > 0.12) {
        *step = dir;   // held: the next item every 0.12 s after a moment
        lastRepeat = now;
    }
    heldDir = dir;
    return found;
}

/*
 * The game (input.c): the same clicks as held, a d-pad (*dx -1 left, 1 right;
 * *dy 1 up, -1 down) and the centre click. 1 with a remote connected.
 */
int gevrTvRemoteHeld(int *dx, int *dy, int *centre)
{
    int dir = 0;
    const int found = tvRemoteButtons(&dir, centre);
    *dx = dir == 3 ? -1 : dir == 4 ? 1 : 0;
    *dy = dir == 1 ? 1 : dir == 2 ? -1 : 0;
    return found;
}
#endif

/*
 * A DualSense's adaptive triggers (input.c inputDualSenseFeel and
 * inputDualSenseBuzz): SDL's Apple driver sends a DualSense no effects, so
 * GameController's own, on every DualSense connected (one, in practice).
 * The feel is what the hand holds: a gun's bump that gives (the weapon mode),
 * a steady push, or a slope; the buzz is a shot's or a strike's.
 */
void gevrIosDualSenseFeel(int right, int mode, float start, float end, float force0, float force1)
{
    for (GCController *c in GCController.controllers) {
        if (![c.extendedGamepad isKindOfClass:[GCDualSenseGamepad class]]) continue;
        GCDualSenseGamepad *ds = (GCDualSenseGamepad *)c.extendedGamepad;
        GCDualSenseAdaptiveTrigger *t = right ? ds.rightTrigger : ds.leftTrigger;
        switch (mode) {
            case 1:
                [t setModeWeaponWithStartPosition:start endPosition:end resistiveStrength:force0];
                break;
            case 2:
                [t setModeFeedbackWithStartPosition:start resistiveStrength:force0];
                break;
            case 3:
                if (@available(iOS 15.4, tvOS 15.4, macOS 12.3, *)) {
                    [t setModeSlopeFeedbackWithStartPosition:start endPosition:end startStrength:force0 endStrength:force1];
                } else {
                    [t setModeFeedbackWithStartPosition:start resistiveStrength:(force0 + force1) * 0.5f];
                }
                break;
            default:
                [t setModeOff];
                break;
        }
    }
}

void gevrIosDualSenseBuzz(int right, float start, float amp, float freq)
{
    for (GCController *c in GCController.controllers) {
        if (![c.extendedGamepad isKindOfClass:[GCDualSenseGamepad class]]) continue;
        GCDualSenseGamepad *ds = (GCDualSenseGamepad *)c.extendedGamepad;
        GCDualSenseAdaptiveTrigger *t = right ? ds.rightTrigger : ds.leftTrigger;
        if (amp > 0.f) [t setModeVibrationWithStartPosition:start amplitude:amp frequency:freq];
        else [t setModeOff];
    }
}
