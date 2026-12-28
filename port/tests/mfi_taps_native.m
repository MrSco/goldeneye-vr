// test_mfi_taps.py: port/ios/gevr_mfi_taps.h with GameController's own (software) pad
#include "gevr_mfi_taps.h"
#include <stdio.h>

static int s_failed;
static void check(BOOL ok, const char *what)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    s_failed += !ok;
}
// the pad's queue handled, as SDL's event pump runs the main loop
static void pump(void)
{
    [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
}
static BOOL poll(GCControllerButtonInput *b)
{
    pump();
    gevrMfiUpdate();
    return gevrMfiPressed(b);
}

int main(void)
{
    @autoreleasepool {
        GCController *pad = [GCController controllerWithExtendedGamepad];
        GCControllerButtonInput *a = pad.extendedGamepad.buttonA, *b = pad.extendedGamepad.buttonB;
        GCControllerButtonInput *rt = pad.extendedGamepad.rightTrigger;
        __block int before = 0;
        b.pressedChangedHandler = ^(GCControllerButtonInput *button, float value, BOOL pressed) { before++; };

        check(!poll(a) && !poll(b) && !poll(rt), "nothing pressed: nothing held");
        [a setValue:1.0f];
        [a setValue:0.0f];
        pump();
        check(!a.isPressed, "a tap over before the update: the pad itself says not held (SDL's own read)");
        gevrMfiUpdate();
        check(gevrMfiPressed(a) && gevrMfiPressed(a), "it counts as held for that update, however often it is asked");
        check(!poll(a), "and only for that one");

        [a setValue:1.0f];
        check(poll(a) && poll(a), "a press still held is held");
        [a setValue:0.0f];
        check(!poll(a), "let go, it is let go in the next update, none later");

        [b setValue:1.0f];
        [b setValue:0.0f];
        check(poll(b) && !poll(b), "a tap of a button with another handler counts as well");
        check(before == 2, "and that handler still gets its press and release");

        [rt setValue:1.0f];
        [rt setValue:0.0f];
        pump();
        gevrMfiUpdate();
        check(rt.value == 0.0f && gevrMfiValue(rt) == 1.0f, "a trigger pulled and let go: pulled for that update");
        pump();
        gevrMfiUpdate();
        check(gevrMfiValue(rt) == 0.0f, "and at rest in the next");
        [rt setValue:0.6f];
        pump();
        gevrMfiUpdate();
        check(gevrMfiValue(rt) > 0.55f && gevrMfiValue(rt) < 0.65f, "a trigger held half way reads half way");
        check(!gevrMfiPressed(nil), "a button the pad has not");
    }
    printf(s_failed ? "%d FAILED\n" : "ok\n", s_failed);
    return s_failed != 0;
}
