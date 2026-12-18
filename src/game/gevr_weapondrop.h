#ifndef _GEVR_WEAPONDROP_H_
#define _GEVR_WEAPONDROP_H_

#include <ultra64.h>
#include "bondtypes.h"
#include "gevr_drop.h"

struct netbuf;
struct player;

void gevrPlayerDropReset(void);
s32  gevrCanDropWeapon(struct player *pl, s32 hand);
s32  gevrCanDropLocalWeapon(void);
s32  gevrDropActiveWeapon(s32 playernum, s32 hand);

/* Pickup & propobj hooks */
s32  gevrPlayerDropGetAmmo(WeaponObjRecord *wep, s32 *ammo_out);
s32  gevrPlayerDropBlockedForPlayer(PropRecord *prop, s32 playernum);
s32  gevrPlayerDropIsTracked(ObjectRecord *obj);
void gevrPlayerDropObjectFreed(ObjectRecord *obj);
s32  gevrPlayerDropHandleClientPickup(PropRecord *prop, s32 playernum);
s32  gevrPlayerDropOnTakenLocal(ObjectRecord *obj, s32 playernum);

/* Network hooks (called by net_coop.c) */
void gevrPlayerDropTick(void);
void gevrPlayerDropSendRoster(s32 to);
void gevrPlayerDropReceive(s32 slot, s32 from_host, struct netbuf *b);

#endif /* _GEVR_WEAPONDROP_H_ */
