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

/*
 * What a copy's newest move says of the trigger (net_core.c NET_MSG_PLAYER_STATE), when the move
 * before it was never played here: that one's shot too. A shot is one move's fire bit, and only the
 * newest move is kept, so a machine drawing slower than the shooter lost most of the single shots
 * (a 120 fps PC host seen at 30 fps: one shot in five, 2026-12-23). played: the copy has ticked since
 * the last move; same: both moves are of one life and one gun, so the shot is that gun's.
 */
static inline unsigned netFireKept(unsigned last, unsigned now, unsigned fireBits, int played, int same)
{
    return played || !same ? now : now | (last & fireBits);
}

#endif
