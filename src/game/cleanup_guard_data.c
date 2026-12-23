#include <ultra64.h>
#include "chr.h"
#ifdef GEVR
#include "gevr_toys.h"
#endif


void cleanupGuardData(void)
{
    int i;
#ifdef GEVR
    /* the Diorama's copies, past the guards (initguards.c): a gun still firing is let go of too */
    const int slots = g_ChrSlots != NULL ? g_NumChrSlots + GEVR_TOY_SLOTS : 0;
#else
    const int slots = g_NumChrSlots;
#endif

    for (i = 0; i < slots; i++) {
        if (g_ChrSlots[i].model != 0) {
            chrpropCleanupForRemoval(g_ChrSlots[i].prop);
            chrpropDelist(g_ChrSlots[i].prop);
            chrpropDisable(g_ChrSlots[i].prop);
            chrpropFree(g_ChrSlots[i].prop);
        }
    }
}
