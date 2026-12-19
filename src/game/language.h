#ifndef _LVL_TEXT_H_
#define _LVL_TEXT_H_
#include <ultra64.h>
#include "bondconstants.h"

struct jpncharpixels {
	/*0x00*/ u32 unk00;
	/*0x04*/ u32 unk04;
	/*0x08*/ u32 unk08;
};

struct jpncacheitem {
	u16 ttl : 2; //cannonically timeleft
	u16 codepoint : 14;
};


extern s32 j_text_trigger;

void langLoadToAddr(u32 id);
void langTick(void);
u8 * langGet(s32 slotID);
#ifdef GEVR
/* 1 for no string: langGet's NULL, or an imported hack's stand-in for one (language.c) */
s32 langIsNone(const u8 *text);
#endif
void langLoadToBank(int id, u8 *target, int size);
LEVELID langGetLangBankIndexFromStagenum(LEVELID level);
struct jpncharpixels *langGetJpnCharPixels(s32 codepoint);

#endif
