// A pad's quick taps on Apple devices (included by SDL's SDL_mfijoystick.m, which
// cmake/sdl2_pad_taps.cmake patches; port/tests/test_mfi_taps.py).
//
// SDL asks a GameController pad what it holds once a frame. A tap that begins and ends between
// two of those asks (a stutter: a slow drive, a busy frame) was never seen: a quick press of A,
// Menu or the trigger did nothing. GameController tells each press as it handles the pad's
// queue, so each button notes its own, and the next update has it held for that one update: SDL
// then sends its press and its release, and the game keeps the press for its tick (input.c
// inputPadTap).
#ifndef GEVR_MFI_TAPS_H
#define GEVR_MFI_TAPS_H

#import <Foundation/Foundation.h>
#import <GameController/GameController.h>
#import <objc/runtime.h>
#include <stdatomic.h>

@interface GevrMfiTap : NSObject {
@public
    atomic_int pressed;     // went down since the last update (the handler's queue)
    int held;               // of this update
    unsigned update;
}
@end
@implementation GevrMfiTap
@end

static unsigned s_gevrMfiUpdate;

// a pad's update begins: SDL may ask for one button twice in it (as an axis and as a button)
static void gevrMfiUpdate(void)
{
    s_gevrMfiUpdate++;
}

static BOOL gevrMfiTapped(GCControllerButtonInput *b)
{
    static const char key;
    GevrMfiTap *t = b ? objc_getAssociatedObject(b, &key) : nil;
    if (!b) return NO;
    if (!t) {
        t = [GevrMfiTap new];
        objc_setAssociatedObject(b, &key, t, OBJC_ASSOCIATION_RETAIN);
        GevrMfiTap *tap = t;
        GCControllerButtonValueChangedHandler before = b.pressedChangedHandler;
        b.pressedChangedHandler = ^(GCControllerButtonInput *button, float value, BOOL pressed) {
            if (pressed) atomic_store(&tap->pressed, 1);
            if (before) before(button, value, pressed);
        };
    }
    if (t->update != s_gevrMfiUpdate) {
        t->update = s_gevrMfiUpdate;
        t->held = atomic_exchange(&t->pressed, 0);
    }
    return t->held != 0;
}

static BOOL gevrMfiPressed(GCControllerButtonInput *b)
{
    const BOOL tapped = gevrMfiTapped(b);
    return b.isPressed || tapped;
}

// a trigger (or a button SDL has as an axis): pulled all the way for a pull that is over
static float gevrMfiValue(GCControllerButtonInput *b)
{
    const BOOL tapped = gevrMfiTapped(b);
    return tapped && !b.isPressed ? 1.0f : b.value;
}

#endif
