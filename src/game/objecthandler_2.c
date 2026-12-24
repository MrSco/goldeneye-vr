#include <ultra64.h>
#include "chrobjdata.h"
#include "gevr_model.h"
#include "gevr_modassets.h"
#include "gevr_handpatch.h"
#include "gevr_oddjobhat.h"
#include "gevr_bean.h"
#include "gevr_n64mag.h"
#include "gevr_romlayout.h"
#include "gevr_gexmodel.h"
#include "system.h"
#include "image.h"
#include "math_asinfacosf.h"
#include "math_ceil.h"
#include "math_floor.h"
#include "math_unk_05A9E0.h"
#include "model.h"
#include "ob.h"
#include "objecthandler.h"
#include "quaternion.h"
#include "tex.h"


/***
 * Perfect Dark:
 * void modeldef0f1a7560(struct modeldef *modeldef, u16 filenum, u32 arg2, struct modeldef *modeldef2, struct texpool *texpool, bool arg5)
 * 
 * NTSC address 0x7F0762E0.
*/
/*
 * PORT: the same pass in pointer-width arithmetic.
 *
 * After a model file is loaded its display lists are rewritten: the texture
 * pseudo-commands the files carry are expanded into real texture loads by
 * texLoadFromGdl(), which makes each list longer. The original does this in
 * place, using the room the allocation still has past the file. It first
 * moves the tail of the file - every display list; the files keep them last -
 * up to the far end of that room, then writes each expanded list back
 * starting where the first list used to be, and finally trims the allocation
 * to the new end. Display list references are segment-5 offsets throughout,
 * before and after; only the offsets change.
 *
 * The original computed all of this in s32 with pointers folded into the
 * arithmetic, which cannot hold a host address. This keeps the offsets as
 * offsets and the pointers as pointers.
 */
void sub_GAME_7F0762E0(ModelFileHeader *objheader, u8 *name, u8 *dst, struct texpool *buffer)
{
    ModelNode *node;
    ModelNode *curnode;
    Gfx *gdl;          /* a segment-5 reference (0x05000000 | offset), never dereferenced here */
    Gfx *curgdl;
    u8 *filedata = (u8 *)objheader->Switches;
    s32 filenum = fileGetIndex((char *)name);
    s32 romremaining = get_rom_remaining_buffer_for_index(filenum);   /* bytes in the allocation */
    s32 pcremaining = get_pc_remaining_buffer_for_index(filenum);     /* bytes in the file */
    u32 firstofs;      /* where the first display list sits; the expanded ones start there too */
    u32 tailsize;      /* bytes from the first display list to the end of the file */
    u8 *moved;         /* the tail's temporary home, at the end of the allocation */
    u32 replacementofs;
    u32 cursize;

    node = NULL;
    modelIterateDisplayLists(objheader, &node, &gdl);

    if (gdl == NULL)
    {
        return;
    }

    firstofs = (u32)((uintptr_t)gdl & 0x00ffffff);
    tailsize = (u32)pcremaining - firstofs;
    moved = filedata + romremaining - tailsize;

    if (firstofs > (u32)pcremaining || moved < filedata + pcremaining)
    {
        sysLogPrintf(LOG_ERROR, "model %s: no room to rewrite its display lists (file %d bytes, allocation %d)",
                (char *)name, pcremaining, romremaining);
        return;
    }

    texCopyGdls((Gfx *)(filedata + firstofs), (Gfx *)moved, (s32)tailsize);
    texLoadFromModelFileHeader(objheader, buffer);

    replacementofs = firstofs;

    do
    {
        curnode = node;
        curgdl = gdl;
        modelIterateDisplayLists(objheader, &node, &gdl);

        if (gdl != NULL)
        {
            cursize = (u32)((uintptr_t)gdl & 0x00ffffff) - (u32)((uintptr_t)curgdl & 0x00ffffff);
        }
        else
        {
            cursize = (u32)pcremaining - (u32)((uintptr_t)curgdl & 0x00ffffff);
        }

        modelNodeReplaceGdl(0, curnode, curgdl, (Gfx *)(uintptr_t)(0x05000000u | replacementofs));

        /* PORT: the list's painter's section, if it has one, marked as it expands (#440) */
        gevrPainterListBegin(objheader, (u32)((uintptr_t)curgdl & 0x00ffffff));
        replacementofs += texLoadFromGdl((Gfx *)(moved + (((uintptr_t)curgdl & 0x00ffffff) - firstofs)),
                (s32)cursize, (Gfx *)(filedata + replacementofs), buffer);
        gevrPainterListEnd();
    }
    while (node != NULL);

    fileSetSize(filenum, filedata, (replacementofs + 0xf) & ~0xfu, dst == NULL);
}


/***
 * NTSC addres 0x7F0764A4.
*/
void load_object_fill_header(struct ModelFileHeader *objheader, u8 *name, u8* dst, s32 size, struct texpool * buffer)
{
    void *filedata;

    /*
     * PORT: load_resource() rebuilds the file in host layout as it lands, and
     * needs the switch and texture counts only this header knows.
     */
    gevrModelPendingHeader = objheader;
    gevrModAssetLast = 0;   /* set by load_resource when the file is a mod's (gevr_modassets.h) */

    if (dst != 0)
    {
        filedata = _fileNameLoadToAddr(name, 0, dst, size);
    }
    else
    {
        filedata = _fileNameLoadToBank(name, 0, 0x100, 4);
    }

    gevrModelPendingHeader = NULL;

    objheader->Switches = (struct ModelNode **)filedata;

    /* the switch entries are pointer width in the host layout */
    objheader->Textures = (struct ModelFileTextures *)&((uintptr_t *)filedata)[objheader->numSwitches];

    objheader->RootNode = (struct ModelNode *)&objheader->Textures[objheader->numtextures];

    sub_GAME_7F075A90(objheader, 0x5000000, (uintptr_t)filedata);
    sub_GAME_7F0762E0(objheader, name, dst, buffer);

    /*
     * PORT: a mod's own model file (gevr_modassets.h) isn't the cartridge's
     * mesh: the patches measured on the cartridge's (the VR hands' shells,
     * the hat's nodes, Bean's meshes, the magazines' vertices) leave it alone,
     * and the mod's look is what's drawn. Their old registrations still go.
     */
    const int modModel = gevrModAssetLast;

    gevrModAssetLast = 0;
    /* PORT: close the hand and arm models' open shells for VR (issue #9) */
    if (!modModel) gevrHandPatchApply(objheader, (const char *)name, buffer);
    /* PORT: Mods, Oddjob's hat in place of the throwing knife (draw time only) */
    if (!modModel) gevrHatModelLoaded(objheader, (const char *)name);
    /* Clear stale registrations even when GE-X or an unmapped file takes this slot. */
    gevrBeanForgetModel(objheader);
    gevrBeanForgetModelStorage(filedata, (u32)get_pc_remaining_buffer_for_index(fileGetIndex((char *)name)));
    /* Converted GE-X first-person rigs retain their arms, guns and reloads. A
     * private copy kept to one texture (gevr_model.h gevrModelKeepHeader) is no one's to draw. */
    if (!gevrGexPendingFile && !modModel && objheader != gevrModelKeepHeader) gevrBeanModelApply(objheader, (const char *)name);
    /* GoldenEye's own guns' magazines, to take out by hand (gevr_n64mag.h): the cartridge's art only */
    gevrN64MagForget(objheader);
    gevrN64MagForgetStorage(filedata, (u32)get_pc_remaining_buffer_for_index(fileGetIndex((char *)name)));
    if (!gevrGexPendingFile && !modModel && gevrRomRetailArt() && objheader != gevrModelKeepHeader) gevrN64MagApply(objheader, (const char *)name);
}




void fileLoad(struct ModelFileHeader *header,char *name)
{
   load_object_fill_header(header,name,0,0,0);
   return;
}


void load_object_into_memory_unused_maybe(struct ModelFileHeader *header,int *recallstring,int *targetloc,int sizeleft)
{
   load_object_fill_header(header,recallstring,targetloc,sizeleft,0);
   return;
}





