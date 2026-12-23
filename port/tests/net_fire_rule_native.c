/* net_fire_rule.h: what a move says a hand fires (test_net_dry_fire.py builds and runs this) */
#include "net_fire_rule.h"
#include <stdio.h>

static int s_failed;

static void expect(const char *what, int got, int want)
{
    if (got != want) {
        printf("FAIL %s: %d, want %d\n", what, got, want);
        s_failed = 1;
    }
}

int main(void)
{
    /* a gun with an ammo type (the KF7: CLICKY, AmmoType 1) */
    expect("a loaded gun's pull fires", netFireSent(1, 0, 30, 1, 1, 0), 1);
    expect("an empty gun's pull is dry (the headset's trigger, CLICKY or not)", netFireSent(1, 0, 0, 1, 1, 0), 0);
    expect("an empty gun that is not CLICKY is dry", netFireSent(1, 0, 0, 1, 0, 0), 0);
    expect("no pull, no fire", netFireSent(0, 0, 30, 1, 1, 0), 0);
    /* an item with no ammo type keeps the old rule */
    expect("a CLICKY item with no ammo type fires at an empty count", netFireSent(1, 0, 0, 0, 1, 0), 1);
    expect("an item with no ammo type, not CLICKY, at an empty count does not", netFireSent(1, 0, 0, 0, 0, 0), 0);
    expect("no item never fires", netFireSent(1, 1, 30, 1, 1, 0), 0);
    /* the shot that empties the magazine: seen, though the magazine reads empty by the time it is sent */
    expect("the last round is seen (a headset, its trigger still held)", netFireSent(1, 0, 0, 1, 1, 1), 1);
    expect("the last round is seen (the trigger let go since)", netFireSent(0, 0, 0, 1, 1, 1), 1);
    expect("a shot with rounds left is the trigger's to say", netFireSent(0, 0, 5, 1, 1, 1), 0);
    if (!s_failed) printf("PASS net_fire_rule\n");
    return s_failed;
}
