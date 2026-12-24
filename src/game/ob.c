#include <ultra64.h>
#include <string.h>
#include "macro.h"
#include "ob.h"
#include "ramrom.h"
#include <deb.h>
#include <memp.h>
#include <assets/obseg/obseg.h>
#include "decompress.h"
#include <inflate/inflate.h>
#ifdef GEVR
#include "gevr_gexmodel.h"
#endif
#include "indy_comms.h"
#ifdef GEVR
#include <bondtypes.h> /* ModelFileHeader, for the model hook below */
#include "gevr_model.h"
#include "gevr_modassets.h"
#include "gevr_romcheck.h"
#include "gevr_romswap.h"
#include "gevr_stage.h"
#include "gevr_house_level.h"
#include "system.h"
extern void gevrRomBindFileTable(void);
extern void gevrReportUnboundFile(fileentry *entry, s32 index);
#endif
#include "assets/obseg/file_resource_id_enums.h"

//bss
//800888b0

 resource_lookup_data_entry resource_lookup_data_array[OBJ_INDEX_MAX];
#ifdef GEVR
/*
 * The size fileSetSize recorded came from a load into the caller's own buffer
 * (a gun buffer: the solo intro's Bond, a hand), not from this bank. It is the
 * file after its display lists were rewritten; a bank load reusing it as the
 * allocation has no room to rewrite them again (objecthandler_2.c
 * sub_GAME_7F0762E0: the file plus its moved tail must fit). Third person
 * loads Bond's head a second time the multiplayer way, and in Original mode
 * his face drew from unrewritten lists, black and flickering ("no room to
 * rewrite its display lists (file 8192 bytes, allocation 8880)", headset log
 * 2026-11-05). Such a load takes the bank's room as a first load does.
 */
static u8 s_gevrSizeFromBuffer[OBJ_INDEX_MAX];
#endif


// data
//D:80046050
s32 ob_c_debug_notice_list_entry = 0;


#include <assets/obseg/file_resource_table.inc.c>
/* struct fileentry file_resource_table[] =
   {
       blah;
    };
 */


//D:800482D4
s32 file_entry_max = OBJ_INDEX_END;
#ifdef GEVR
/* how far a hack campaign's longer file table may widen file_entry_max (gevr_romcampaign.c) */
const s32 gevrFileSlots = OBJ_INDEX_MAX;
#endif




void load_resource(u8 *ptrdata, s32 bytes,  fileentry *srcfile,  resource_lookup_data_entry *lookupdata)
{
    u8 *source;
    u8  buffer[HUFT_SCRATCH_BYTES];
    s32 unused;


    if (bytes == 0)
    {
        romCopy(ptrdata, srcfile->hw_address, lookupdata->rom_size);
        return;
    }
#ifdef GEVR
    /* Validate integer sizes before forming a pointer outside the allocation. */
    if (!ptrdata || bytes < 8 || lookupdata->rom_size > (((u32)bytes - 8u) & ~7u)) {
        /* a file bigger than the room the game gives it: there is no stage without
         * it, so this stays fatal, named as the hack's for the crash rule */
        if (ptrdata && bytes >= 8)
            sysLogHackData("file %s is %u compressed bytes; the game gives it %d", srcfile->filename,
                           lookupdata->rom_size, bytes);
        sysFatalError("rom: no room to load %s (%u compressed bytes, %d available)",
                srcfile->filename, lookupdata->rom_size, bytes);
    }
#endif
    source = (ptrdata + bytes) - ((lookupdata->rom_size + 7) & -8);
    if ((u32) (source - ptrdata) < 8U)
    {
        lookupdata->poolRemaining = 0;
    }
    else
    {
#if DEBUG
        char sp54[128];
        u32  stack[2];
#endif

        romCopy(source, srcfile->hw_address, lookupdata->rom_size);
#ifdef GEVR
        u32 written;
        int result = gevrInflate1172(source, lookupdata->rom_size, ptrdata, (u32)bytes, &written);
        if (result != 0) {
            sysLogHackData("file %s does not decompress (error %d)", srcfile->filename, result);
            sysFatalError("rom: cannot decompress %s (%u compressed bytes, %d available, error %d)",
                    srcfile->filename, lookupdata->rom_size, bytes, result);
        }
        lookupdata->poolRemaining = written;

        /* the Community Edition's fixes to GoldenEye's own stage data, not a
         * ROM hack's (gevr_romswap.c, DAB g_RomPatches[]) */
        {
            extern int gevrRomIsVariant(void);   /* gevr_romlayout.h */

            if (srcfile->filename != NULL && !gevrRomIsVariant())
            {
                gevrRomFixData(srcfile->filename, ptrdata, lookupdata->poolRemaining);
            }
        }
#else
        lookupdata->poolRemaining = decompressdata(source, ptrdata, buffer);
#endif

#ifdef GEVR
        /*
         * A model file is rebuilt in host layout here, while the whole region
         * (bytes) is still free to grow into: the compressed copy at its far
         * end has been consumed. See gevr_model.h.
         */
        if (gevrModelPendingHeader != NULL && gevrGexPendingFile != NULL && gevrGexPendingLen <= (u32)bytes)
        {
            /* GoldenEye X's model for this gun, built in gun.c (gevr_gexmodel.c) */
            memcpy(ptrdata, gevrGexPendingFile, gevrGexPendingLen);
            lookupdata->poolRemaining = gevrGexPendingLen;
            sysLogPrintf(LOG_NOTE, "gex: %s replaced by GoldenEye X's model (%u bytes)", srcfile->filename, gevrGexPendingLen);
        }
        if (gevrModelPendingHeader != NULL)
        {
            /*
             * The run's mod's own file for this model (gevr_modassets.h),
             * rebuilt already, in the cartridge's place; never in place of
             * GoldenEye X's. One that doesn't fit or convert leaves the
             * cartridge's here untouched, converted below as ever.
             */
            /* a mod's model for a hand's gun (gun.c, mod.weapon.model) names its own file */
            const char *asset = gevrModAssetPendingName != NULL ? gevrModAssetPendingName : srcfile->filename;
            u32 converted = gevrGexPendingFile == NULL && srcfile->filename != NULL && asset != NULL
                ? gevrModAssetModel(asset, ptrdata, (u32)bytes,
                                    gevrModelPendingHeader->numSwitches, gevrModelPendingHeader->numtextures)
                : 0;

            gevrModAssetLast = converted != 0;
            gevrModAssetPendingUsed = converted != 0 && gevrModAssetPendingName != NULL;
            if (converted == 0)
            {
                converted = gevrModelConvert(ptrdata, lookupdata->poolRemaining, (u32)bytes,
                        gevrModelPendingHeader->numSwitches, gevrModelPendingHeader->numtextures,
                        srcfile->filename);
            }

            if (converted != 0)
            {
                lookupdata->poolRemaining = converted;
            }
        }
        /* a stage's collision: GoldenEye's Tbg_<stage>_all_p_stanZ, Mario Characters' Tbg<stage>Z */
        else if (srcfile->filename != NULL && strncmp(srcfile->filename, "Tbg", 3) == 0)
        {
            size_t converted = gevrConvertStan(ptrdata, lookupdata->poolRemaining, bytes);
            if (!converted) {
                sysLogHackData("stage collision file %s is not one the port can read", srcfile->filename);
                sysFatalError("stage: collision conversion failed for %s", srcfile->filename);
            }
            /* the player's scanned home, when the house is chosen (docs/house-mixed-reality.md) */
            converted = gevrHouseLevelStan(ptrdata, converted, bytes);
            lookupdata->poolRemaining = converted;
            sysLogPrintf(LOG_NOTE, "stage: converted collision %s (%u host bytes)", srcfile->filename, (u32)converted);
        }
        else if (srcfile->filename != NULL && strncmp(srcfile->filename, "Ubrief", 6) == 0)
        {
            gevrRomSwapBriefing(ptrdata, lookupdata->poolRemaining);
        }
        else if (srcfile->filename != NULL && srcfile->filename[0] == 'U'
                 && (strncmp(srcfile->filename, "Usetup", 6) == 0
                     || strncmp(srcfile->filename, "Ump_", 4) == 0))
        {
            size_t converted = gevrConvertSetup(ptrdata, lookupdata->poolRemaining, bytes);
            if (!converted) {
                sysLogHackData("stage setup file %s is not one the port can read", srcfile->filename);
                sysFatalError("stage: setup conversion failed for %s", srcfile->filename);
            }
            lookupdata->poolRemaining = converted;
            sysLogPrintf(LOG_NOTE, "stage: converted setup %s (%u host bytes)", srcfile->filename, (u32)converted);
        }
        else if (srcfile->filename != NULL && srcfile->filename[0] == 'L')
        {
            /* a text bank (L<stage><language>): its offset table is big-endian */
            gevrRomSwapLangBank(ptrdata, lookupdata->poolRemaining, srcfile->filename);
        }
#endif
#if DEBUG
        if (result == 0)
        {
            sprintf(sp54, "DMA-Crash %s %d Ram: %02x%02x%02x%02x%02x%02x%02x%02x", "ob.c", 204, scratch[0], scratch[1], scratch[2], scratch[3], scratch[4], scratch[5], scratch[6], scratch[7]);
            crashSetMessage(sp54);
            CRASH();
        }
#endif

    }
}

void resource_load_from_indy(u8 *ptrdata, s32 bytes,  fileentry *srcfile,  resource_lookup_data_entry *lookupdata)
{
#ifdef GEVR
    /*
     * There is no dev host on this port, so the only honest outcome is "did not
     * load". The original body below walks a payload buffer the host was
     * supposed to have filled, which faults here.
     *
     * Reaching this at all means the ROM loader left hw_address NULL for the
     * file, so report which one - the array index is what identifies it in the
     * manifest.
     */
    gevrReportUnboundFile(srcfile, (s32)(srcfile - file_resource_table));

    if (lookupdata) {
        lookupdata->poolRemaining = 0;
    }

    return;
#else
    u8 *pPayload;
    u8 buffer[8448];
    s32 size;
    static const u8 rz_header_1[] = {0x11, 0x72, 0x00, 0x00};
    static const u8 rz_header_2[] = {0x11, 0x72, 0x00, 0x00};

    if (!bytes)
    {
        indycommHostLoadFile(srcfile->filename, ptrdata);
        return;
    }
    indycommHostCheckFileExists(srcfile->filename, &lookupdata->pc_size);
    pPayload = (ptrdata + bytes) - ((lookupdata->pc_size + 7) & -8);
    if ((pPayload - ptrdata) < 8U)
    {
        lookupdata->poolRemaining = 0;
    }
    else
    {
        indycommHostLoadFile(srcfile->filename, pPayload);
        if ((pPayload[0] == rz_header_1[0]) && (pPayload[1] == rz_header_2[1]))
        {
            size = decompressdata(pPayload, ptrdata, &buffer);
        }
        else
        {
            bcopy(pPayload, ptrdata, lookupdata->pc_size);
            size = lookupdata->pc_size;
        }
        lookupdata->poolRemaining = size;
    }
#endif
}





void obInit(void)
{
    s32 size;
    s32 i;

    debTryAdd(&ob_c_debug_notice_list_entry, "ob_c_debug");
    
    for (i = 1; i < file_entry_max - 1; i++)
    {
        size = (file_resource_table[i + 1].hw_address - file_resource_table[i].hw_address);

        resource_lookup_data_array[i].rom_size = size;
        resource_lookup_data_array[i].poolRemaining = 0;
        resource_lookup_data_array[i].pc_size = 0;
        resource_lookup_data_array[i].rom_remaining = 0;

        if (size);
    }

#ifdef GEVR
    /*
     * Fill hw_address and rom_size from the player's cartridge. The loop above
     * derives sizes from the gap to the next entry, which does not hold here:
     * the table is shared across regions and a US ROM has no data for the
     * PAL-only levels, so the loader writes both fields itself.
     */
    gevrRomBindFileTable();
#endif
}


#if !defined(LEFTOVERDEBUG)
/* VERSION_EU */
/* same as below version, shuffled in EU */
void obLoadBGFileBytesAtOffset(u8 *bgname, u8 *target, s32 offset, s32 len)
{
  s32 index;
   fileentry *fileentry;

  index = fileGetIndex(bgname);
  fileentry = &file_resource_table[index];

  if (resource_lookup_data_array[index].rom_size != 0)
  {
    //if the size of offset data would exceed file size, loop forever
    if ((resource_lookup_data_array[index].rom_size + 0xF) < (offset + len))
    {
      while (1){};
    }
    romCopy(target, &fileentry->hw_address[offset], len);
  }

}
#endif

#if defined(LEFTOVERDEBUG)
/* no VERSION_EU */
void *_fileIndexLoadToBank(s32 index, FILELOADMETHOD param_2, s32 size, u8 bank)
{
    return fileIndexLoadToBank(index, param_2, size, bank);
}
#endif

#if defined(LEFTOVERDEBUG)
/* no VERSION_EU */
void *_fileIndexLoadToAddr(int index, FILELOADMETHOD param_2, u8 *ptrdata, int size)
{
    return fileIndexLoadToAddr(index, param_2, ptrdata, size);
}
#endif

void *_fileNameLoadToBank(char *filename, FILELOADMETHOD loadMethod, s32 size, u8 bank)
{
    return fileIndexLoadToBank(fileGetIndex(filename), loadMethod, size, bank);
}

void * _fileNameLoadToAddr(char *filename, FILELOADMETHOD loadMethod, u8 *ptrdata, s32 size)
{
    return fileIndexLoadToAddr(fileGetIndex(filename), loadMethod, ptrdata, size);
}

#if defined(LEFTOVERDEBUG)
/* no VERSION_EU */
/**
 * 0F18AC 7F0BCD7C
 * loads data stored at an offset of a bg file
 */
void obLoadBGFileBytesAtOffset(u8 *bgname, u8 *target, s32 offset, s32 len)
{
  s32 index;
   fileentry *fileentry;

  index = fileGetIndex(bgname);
  fileentry = &file_resource_table[index];

  if (resource_lookup_data_array[index].rom_size != 0)
  {
    //if the size of offset data would exceed file size, loop forever
    if ((resource_lookup_data_array[index].rom_size + 0xF) < (offset + len))
    {
      while (1){};
    }
    romCopy(target, &fileentry->hw_address[offset], len);
  }

}
#endif





void *fileIndexLoadToBank(s32 index, FILELOADMETHOD loadMethod, s32 size, u8 bank) //#MATCH https://decomp.me/scratch/uqiBe
{
    resource_lookup_data_entry *info = &resource_lookup_data_array[index];
    s32                         bytes;
    void                       *ptrdata = NULL;

    if (loadMethod == FILELOADMETHOD_EXTRAMEM || loadMethod == FILELOADMETHOD_DEFAULT || loadMethod == 2)
    {
#ifdef GEVR
        if (index > 0 && index < OBJ_INDEX_MAX && s_gevrSizeFromBuffer[index])
        {
            s_gevrSizeFromBuffer[index] = 0;
            info->poolRemaining = 0;   /* a first load's room (above) */
        }
#endif
        // bytes = info->poolRemaining;
        if (info->poolRemaining == 0)
        { // verify pool remaining is 0
            info->poolRemaining = mempGetBankSizeLeft(bank);
            // info->poolRemaining = bytes;
        }
        // bytes = info->poolRemaining;
        ptrdata             = mempAllocBytesInBank(info->poolRemaining, bank); // get pointer to allocated space in bank
        info->rom_remaining = info->poolRemaining;

        if (file_resource_table[index].hw_address == 0) //IF NULL, check indy
        {
            resource_load_from_indy(ptrdata, info->poolRemaining, &file_resource_table[index], info);
        }
        else
        {
            load_resource(ptrdata, info->poolRemaining, &file_resource_table[index], info);
        }
        if (loadMethod != FILELOADMETHOD_EXTRAMEM)
        {
            // mempRealloc
            mempAddEntryOfSizeToBank(ptrdata, info->poolRemaining, bank);
        }
    }
    else // skipped in PD
    {
        if (info->poolRemaining == 0)
        {
            if (info->rom_size != 0)
            {
                info->poolRemaining = info->rom_size;
            }
            else
            {
                info->poolRemaining = info->pc_size;
            }
        }
        ptrdata             = mempAllocBytesInBank(info->poolRemaining, bank);
        info->rom_remaining = info->poolRemaining;

        if (file_resource_table[index].hw_address == 0)
        {
            resource_load_from_indy(ptrdata, 0, &file_resource_table[index], info);
        }
        else
        {
            load_resource(ptrdata, 0, &file_resource_table[index], info);
        }
        if (size == 0)
        {
            info->loaded_bank = bank;
        }
    }
    return ptrdata;
}





void *fileIndexLoadToAddr(s32 index, FILELOADMETHOD loadMethod, void *ptrdata, s32 bytes) //#match https://decomp.me/scratch/YExRh
{
    resource_lookup_data_entry *info = &resource_lookup_data_array[index];

    if (!info->poolRemaining)
    {
        if (info->rom_size)
        {
            info->poolRemaining = info->rom_size;
        }
        else
        {
            info->poolRemaining = info->pc_size;
        }
    }
    if (loadMethod == FILELOADMETHOD_EXTRAMEM || loadMethod == FILELOADMETHOD_DEFAULT || loadMethod == 2)
    {
        if (!file_resource_table[index].hw_address)
        {
            info->rom_remaining = bytes;
            resource_load_from_indy(ptrdata, bytes, &file_resource_table[index], &resource_lookup_data_array[index]);
        }
        else
        {
            info->rom_remaining = bytes;
            //fix a1/a0 inversion by manual pointer "info"
            load_resource(ptrdata, bytes, &file_resource_table[index], &resource_lookup_data_array[index]);
        }
    }
    else
    {
        if (!file_resource_table[index].hw_address)
        {
            resource_load_from_indy(ptrdata, 0, &file_resource_table[index], &resource_lookup_data_array[index]);
        }
        else
        {
            load_resource(ptrdata, 0, &file_resource_table[index], &resource_lookup_data_array[index]);
        }
    }

    return ptrdata;
}






s32 get_pc_remaining_buffer_for_index(s32 index)
{
    return resource_lookup_data_array[index].poolRemaining;
}


s32 get_rom_remaining_buffer_for_index(s32 index)
{
    return resource_lookup_data_array[index].rom_remaining;
}


void fileSetSize(s32 filenum, u8* ptr, u32 size, s32 reallocate)
{
    resource_lookup_data_array[filenum].poolRemaining = size;
    resource_lookup_data_array[filenum].rom_remaining = size;
#ifdef GEVR
    if (filenum > 0 && filenum < OBJ_INDEX_MAX)
    {
        s_gevrSizeFromBuffer[filenum] = reallocate == 0;
    }
#endif
    if (reallocate != 0)
    {
        mempAddEntryOfSizeToBank(ptr, resource_lookup_data_array[filenum].poolRemaining, MEMPOOL_STAGE);
    }
}


s32 get_pc_buffer_remaining_value(u8 *name)
{
    int index;

    index = fileGetIndex(name);
    return resource_lookup_data_array[index].poolRemaining;
}


void obBlankResourcesLoadedInBank(u8 bank)
{
    int i;
    for (i = 1; i < file_entry_max; i++) {
        if (resource_lookup_data_array[i].loaded_bank <= bank) {
            resource_lookup_data_array[i].loaded_bank = '\0';
        }
        if (bank == 4) {
            resource_lookup_data_array[i].poolRemaining = 0;
        }
    }
}

void obBlankResourcesInBank5(void) {
  obBlankResourcesLoadedInBank(MEMPOOL_ME);
}




s32 fileGetIndex(char *resname)
{
    s32 i;
    s32 stack;
    s32 size;
    struct resource_lookup_data_entry *lookup;

    for (i = 1; i < file_entry_max; i++)
    {
        if (file_resource_table[i].filename != NULL)
        {
            if (strcmp(resname, file_resource_table[i].filename) == 0)
            {
                return i;
            }
        }
    }
    
    i = file_entry_max;
    
    //too many files exist
    if (i >= OBJ_INDEX_MAX)
    {
        return 0;
    }
    
    file_entry_max++;

    if (indycommHostCheckFileExists(resname, &size) == 0)
    {
        return 0;
    }

    file_resource_table[i].index = i; // offset 0
    file_resource_table[i].filename = resname;  // offset 4

    lookup = &resource_lookup_data_array[i];
    
    if(1);

    lookup->unk_11 = 0;
    file_resource_table[i].hw_address = 0;  // offset 8
    lookup->rom_size = 0;
    lookup->poolRemaining = 0;
    lookup->pc_size = ALIGN16_a(size);
    lookup->rom_remaining = 0;
    lookup->loaded_bank = 0;

    return i;
}





void removed_handle_filetable_entry(u32 index)
{
    return;
}

void removed_loop_handle_filetable_entries(void)
{
    int i;
    for (i = 1; (i < file_entry_max); i++)
    {
        removed_handle_filetable_entry(i);
    }
}

void removed_loop_filetableentries(void)
{
    int i;

    for (i = 1; (i < file_entry_max); i++)
    {
        ;
    }
}




// removed
void sub_GAME_7F0BD410(void)
{
    s32 i;

    for (i = 1; i < file_entry_max; i++)
    {
        // unknown which property is referenced, just need to get the compiler to
        // correctly reference the parent object.
        if (resource_lookup_data_array[i].poolRemaining)
        {
            // removed
        }    
    }
}

