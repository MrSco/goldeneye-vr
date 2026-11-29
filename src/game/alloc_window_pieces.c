#include <ultra64.h>
#include <bondconstants.h>
#include <memp.h>
#include "alloc_window_pieces.h"
#include "glass.h"



void alloc_shattered_window_pieces(void)
{
    s32 i;
    s32 level = lvlGetCurrentStageToLoad();

#ifdef GEVR
    /* split screen shares 200 shards out; one view online has solo's 200 (#377: it
     * had a quarter, counting the party's slots) */
    {
        extern int gevrLocalViewCount(void);
        SHATTERED_WINDOW_PIECES_BUFFER_LEN = (200 / MIN(MAX(gevrLocalViewCount(), 1), 4));
    }
#else
    SHATTERED_WINDOW_PIECES_BUFFER_LEN = (200 / getPlayerCount());
#endif
    if ((level == LEVELID_STREETS) || (level == LEVELID_DEPOT))
    {
        SHATTERED_WINDOW_PIECES_BUFFER_LEN = (SHATTERED_WINDOW_PIECES_BUFFER_LEN >> 1);
    }
#ifdef DEBUG
    osSyncPrintf("Allocating %d bytes for glass data (%d bits)\n", SHATTERED_WINDOW_PIECES_BUFFER_LEN * sizeof(s_shattered_window_piece), SHATTERED_WINDOW_PIECES_BUFFER_LEN);
#endif

    ptr_shattered_window_pieces = mempAllocBytesInBank(((SHATTERED_WINDOW_PIECES_BUFFER_LEN * sizeof(s_shattered_window_piece)) + 0xF) & ~0xF, MEMPOOL_STAGE);

    for(i=0; i<SHATTERED_WINDOW_PIECES_BUFFER_LEN; i++)
    {
        ptr_shattered_window_pieces[i].active = 0;
    }

    g_NextShardNum = 0;
}

