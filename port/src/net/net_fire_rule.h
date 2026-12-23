#ifndef NET_FIRE_RULE_H
#define NET_FIRE_RULE_H

/*
 * Whether a player's move says a hand fires (net_player_sync.c netSyncSendMove). The other
 * copies fire its stand-in from a full magazine (netSyncCopyHand), so this bit alone decides the
 * shots they see. A headset sends its controller's trigger as pulled, so a gun with an ammo type
 * (takesAmmo) and an empty magazine sends none: its trigger only clicks (owner 2026-12-09: "they
 * saw me shooting the gun even though I was out of bullets"). Almost every gun is CLICKY
 * (gunWeaponStats.inc.c), and that let the dry pulls through before. An item with no ammo type
 * keeps the old rule: CLICKY ones (the game's default stats) fire at an empty count.
 *
 * trigger: the hand's trigger as the copy reads it; unarmed: an item that never fires (no item,
 * the trigger item); magazine: its rounds loaded; shot: the hand fired within the last
 * NET_LAST_SHOT_TICKS. The shot that empties the magazine has emptied it by the time the move goes
 * out, so without that the last round of every magazine was a dry pull to everyone else (2026-12-23);
 * a few ticks of it, as a move may be lost, fewer than any gun's next round takes.
 * port/tests/net_fire_rule_native.c.
 */
#define NET_LAST_SHOT_TICKS 3
static inline int netFireSent(int trigger, int unarmed, int magazine, int takesAmmo, int clicky, int shot)
{
    if (unarmed) return 0;
    if (magazine <= 0 && takesAmmo && shot) return 1;
    if (!trigger) return 0;
    if (magazine <= 0 && (takesAmmo || !clicky)) return 0;
    return 1;
}

#endif
