#include <ultra64.h>
#include <bondconstants.h>
#include <bondtypes.h>
#include "objective_status.h"
#include "assets/obseg/text/LmiscE.h"
#include "language.h"
#include "PR/os.h"
#include "str.h"
#include "bondview.h"
#ifdef GEVR
#include "system.h"
#include "chrai.h"
#include "aicommands2.h"
#include "net_coop.h"
#include "../../port/vr/gevr_pause_menu.h"
#include "net_game.h"
#include "player.h"
#endif

#ifdef GEVR
/*
 * The setup converter (port/src/gevr_setup.c) stores these records' payload as
 * native 32-bit words, and MissionObjectiveRecord reads them that way: TextID
 * at +8, MinDificulty at +12. The twin structs used here (objective_entry,
 * watchMenuObjectiveText) instead read the low halfword / low byte at the
 * big-endian positions - text as a u16 at +0xA, difficulty as an s8 at +0xF -
 * which on this host are the *high* halves, always 0. Briefing pages showed
 * string 0, objectives were all treated as Agent difficulty, and the
 * objectives page crashed in strcat on langGet(0) == NULL. Take the low part
 * of the word instead, which is right on both byte orders.
 */
#define GEVR_SETUP_WORD(rec, off) (*(u32 *)((u8 *)(rec) + (off)))
#define OBJECTIVE_TEXT(e)       ((u16)GEVR_SETUP_WORD((e), 8))
#define OBJECTIVE_DIFFICULTY(e) ((s8)GEVR_SETUP_WORD((e), 12))
#define BRIEFING_TEXT(e)        ((u16)GEVR_SETUP_WORD((e), 8))
#else
#define OBJECTIVE_TEXT(e)       ((e)->text)
#define OBJECTIVE_DIFFICULTY(e) ((e)->difficulty)
#define BRIEFING_TEXT(e)        ((e)->text)
#endif

//Public variables - move to header
// bss
//CODE.bss:80075D30
struct objective_entry * objective_ptrs[OBJECTIVES_MAX];
OBJECTIVESTATUS         objectiveStatuses[OBJECTIVES_MAX]; //This is an array of 10 OBJECTIVESTATUS,

//CODE.bss:80075D80
u32 *ptr_last_tag_entry_type16;
//CODE.bss:80075D84
struct watchMenuObjectiveText *ptr_last_briefing_setup_entry_type23;
//CODE.bss:80075D88
struct criteria_roomentered *ptr_last_enter_room_subobject_entry_type20;
//CODE.bss:80075D8C
struct criteria_deposit *ptr_last_deposit_in_room_subobject_entry_type21;
//CODE.bss:80075D90
struct criteria_picture *ptr_last_photo_obj_in_room_subobject_entry_type1E;

// data
s32 objective_count = 0xFFFFFFFF;
s32 objective_status_display_disabled = FALSE;



/*
 * Return Tag with TagID
 */
TagObjectRecord *sub_GAME_7F057080(s32 TagID) //#MATCH
{
    u16              ID  = TagID;
    TagObjectRecord *tag = ptr_last_tag_entry_type16;
    while (tag)
    {
        if (tag->ID == ID)
        {
            return tag;
        }
        tag = tag->NextTag;
    }
    return NULL;
}





/*
 * Return Object with TagID  
 * Address 7F0570C0
 */
ObjectRecord *objFindByTagId(s32 TagID) //#MATCH
{
    TagObjectRecord *tag = sub_GAME_7F057080(TagID);
    ObjectRecord *   obj = NULL;

    if (tag)
    {
        obj = tag->TaggedObject;
    }
    if (obj && !(obj->runtime_bitflags & 0x10))
    {
        obj = NULL; //clear object
    }
    return obj;
}



/*
* Address: 0x7f057104
*/
u8 * get_ptr_text_for_watch_breifing_page(WATCH_BRIEFING_PAGE page)
{
    struct watchMenuObjectiveText * curentry;
    u8 * textptr;

    textptr = NULL;

    for (curentry = ptr_last_briefing_setup_entry_type23; curentry != 0; curentry = curentry->nextentry)
    {
        if (page == curentry->menu)
        {
            textptr = langGet(BRIEFING_TEXT(curentry));
            break;
        }
    }

#ifdef GEVR
    if (langIsNone((const u8 *) textptr))   /* NULL, or a hack's stand-in (language.c) */
#else
    if (textptr == NULL)
#endif
    {
        if (page == 0)
        {
            textptr = langGet(getStringID(LMISC, MISC_STR_29_ERROR_LF)); //"E R R O R\n"
        }
        else if (page == 1)
        {
            textptr = langGet(getStringID(LMISC, MISC_STR_2A_NOBRIEFING_LF)); //"no briefing for this mission\n"
        }
        else
        {
            textptr = langGet(getStringID(LMISC, MISC_STR_2B_LF)); //"\n"
        }
    }

    return textptr;
}



//objectiveGetCount
s32 objectiveGetCount(void)
{
    return objective_count + 1;
}



u8 * get_text_for_objective(int objectiveIndex)
{
    u8 *textptr;
    
    if ((objectiveIndex < 10) && (objective_ptrs[objectiveIndex] != 0)) {
        return langGet(OBJECTIVE_TEXT(objective_ptrs[objectiveIndex]));
    }
    return 0;
}



s32 get_difficulty_for_objective(s32 objectiveIndex)
{
    struct objective_entry * entry;

    if (objectiveIndex < OBJECTIVES_MAX)
    {
        entry = objective_ptrs[objectiveIndex];
        if (entry != NULL)
        {
            return OBJECTIVE_DIFFICULTY(entry);
        }
    }
    return 0;
}



//horrible hack to get ai matching, but it does correctly refrence this func with 2 params
#if defined(__APPLE__) || defined(__EMSCRIPTEN__)
/* Mach-O has no weak aliases (clang ignores the pragma there): a real one (iOS). WebAssembly
 * has them, but checks signatures: chrai.c calls this with two arguments, the alias takes one */
OBJECTIVESTATUS get_status_of_objective(s32 objectiveNum);
s32 objectiveGetStatus_WEAK(s32 objectiveNum, s32 unused)
{
    return get_status_of_objective(objectiveNum);
}
#else
#pragma weak    objectiveGetStatus_WEAK = get_status_of_objective
#endif

/*
 * Return Status of objective.
 * Note: This matches but may not in future depending on the result of var
 * "OBJECTIVESTATUS *objectiveStatuses". 
 * https://decomp.me/scratch/MF31e
 */
OBJECTIVESTATUS get_status_of_objective(s32 objectiveNum) //#MATCH
{
    MissionObjectiveRecord *objective;
    OBJECTIVESTATUS         currentstatus;
    OBJECTIVESTATUS         status = OBJECTIVESTATUS_COMPLETE;

#ifdef GEVR
    /* co-op (#94): a teammate's headset shows the host's mission (net_coop.c) */
    if (gevrCoopPuppets() && objectiveNum >= 0 && objectiveNum < 10)
    {
        return (OBJECTIVESTATUS)gevrCoopHostObjectiveStatus(objectiveNum);
    }
#endif

    if (objectiveNum < 10)
    {
        if (!&objective_ptrs[objectiveNum]->id)
        {
            status = objectiveStatuses[objectiveNum];
        }
        else
        {
            // for each objective in objectives
            for (objective = &objective_ptrs[objectiveNum]->id; objective->type != PROPDEF_OBJECTIVE_END; objective = sizepropdef(objective) + (PropDefHeaderRecord *)objective)
            {
                {
                    currentstatus = OBJECTIVESTATUS_COMPLETE;
                    switch (objective->type)
                    {
                        case PROPDEF_OBJECTIVE_DESTROY_OBJECT:
                        {
                            ObjectRecord *obj = objFindByTagId(objective->ObjRefID);
                            if (obj && obj->prop && objIsHealthy(obj))
                            {
                                currentstatus = OBJECTIVESTATUS_INCOMPLETE;
                            }
                            break;
                        }
                        case PROPDEF_OBJECTIVE_COMPLETE_CONDITION:
                        {
                            if (!chrHasStageFlag(NULL, objective->ObjRefID))
                            {
                                currentstatus = OBJECTIVESTATUS_INCOMPLETE;
                            }
                            break;
                        }
                        case PROPDEF_OBJECTIVE_FAIL_CONDITION:
                        {
                            if (chrHasStageFlag(NULL, objective->ObjRefID))
                            {
                                currentstatus = OBJECTIVESTATUS_FAILED;
                            }
                            break;
                        }
                        case PROPDEF_OBJECTIVE_COLLECT_OBJECT:
                        {
                            ObjectRecord *obj = objFindByTagId(objective->ObjRefID);
                            if (!obj || !obj->prop || !objIsHealthy(obj))
                            {
                                currentstatus = OBJECTIVESTATUS_FAILED;
                            }
#ifdef GEVR
                            /* co-op: a teammate holding it has it for the team */
                            else if (!bondinvHasPropInInv(obj->prop) && !gevrCoopTeammateHolds(objective->ObjRefID))
#else
                            else if (!bondinvHasPropInInv(obj->prop))
#endif
                            {
                                currentstatus = OBJECTIVESTATUS_INCOMPLETE;
                            }
                            break;
                        }
                        case PROPDEF_OBJECTIVE_DEPOSIT_OBJECT:
                        {
                            ObjectRecord *obj = objFindByTagId(objective->ObjRefID);
#ifdef GEVR
                            if (obj && obj->prop && (bondinvHasPropInInv(obj->prop) || gevrCoopTeammateHolds(objective->ObjRefID)))
#else
                            if (obj && obj->prop && bondinvHasPropInInv(obj->prop))
#endif
                            {
                                currentstatus = OBJECTIVESTATUS_INCOMPLETE;
                            }
                            break;
                        }
                        case PROPDEF_OBJECTIVE_PHOTOGRAPH:
                        {
                            ObjectRecord *obj = objFindByTagId(objective->ObjRefID);
                            if (!objective->TextID) //0x8
                            {
                                if (!obj || !obj->prop || !objIsHealthy(obj))
                                {
                                    currentstatus = OBJECTIVESTATUS_FAILED;
                                }
                                else
                                {
                                    currentstatus = OBJECTIVESTATUS_INCOMPLETE;
                                }
                            }
                            break;
                        }
                        case PROPDEF_OBJECTIVE_ENTER_ROOM:
                        {
                            if (!objective->TextID) //0x8
                            {
                                currentstatus = OBJECTIVESTATUS_INCOMPLETE;
                            }
                            break;
                        }
                        case PROPDEF_OBJECTIVE_DEPOSIT_OBJECT_IN_ROOM:
                        {
                            if (!objective->MinDificulty) //0xc
                            {
                                currentstatus = OBJECTIVESTATUS_INCOMPLETE;
                            }
                            break;
                        }
                        case PROPDEF_OBJECTIVE_COPY_ITEM:
                        {
#ifdef GEVR
                            if (!get_keyanalyzer_flag() && !gevrCoopAnyCopiedKey())
#else
                            if (!get_keyanalyzer_flag())
#endif
                            {
                                currentstatus = OBJECTIVESTATUS_INCOMPLETE;
                            }
                            break;
                        }
                        case PROPDEF_OBJECTIVE_END:
                        case PROPDEF_OBJECTIVE_START:
                        case PROPDEF_OBJECTIVE_NULL:
                        {
                            break;
                        }
                        default:
                        {
#    ifdef DEBUG
                            osSyncPrintf("unknown goal propdef %d\n", objective->type);
#    endif
                            break;
                        }
                    }
                    if (status == OBJECTIVESTATUS_COMPLETE)
                    {
                        if (currentstatus != OBJECTIVESTATUS_COMPLETE)
                        {
                            status = currentstatus;
                        }
                    }
                    else if ((status == OBJECTIVESTATUS_INCOMPLETE) && (currentstatus == OBJECTIVESTATUS_FAILED))
                    {
                        status = currentstatus;
                    }

                    //objective  = objheader;
                }
            }
        } // if objheader
    }     //objnum < 10

    if (get_debug_all_obj_complete_flag())
    {
        status = OBJECTIVESTATUS_COMPLETE;
    }
    return status;
}



#ifdef GEVR
s32 g_gevrObjectivesDone;   /* bondview2.c gevr_cheat.txt "objdone": a test's way to a mission's end */
#endif

bool objectiveIsAllComplete(void)
{
    DIFFICULTY objdiff;
    DIFFICULTY curdiff;
    int objective;

#ifdef GEVR
    if (g_gevrObjectivesDone)
    {
        return TRUE;
    }
#endif
    for (objective = 0; objective < objectiveGetCount(); objective++)
    {
        objdiff = get_difficulty_for_objective(objective);
        curdiff = lvlGetSelectedDifficulty();
        if ((objdiff <= curdiff) && (get_status_of_objective(objective) != OBJECTIVESTATUS_COMPLETE))
        {
            return FALSE;
        }
    }
    return TRUE;
}


#ifdef BUGFIX_R1
void objectivestatusDisableStatusDisplay(void)
{
  objective_status_display_disabled = TRUE;
  return;
}
#endif


void display_objective_status_text_on_status_change(void) 
{
    s32 i;
    s32 availableindex = 0;
    char buffer[50] = "";
    enum OBJECTIVESTATUS status;

#ifdef BUGFIX_R1
    if (objective_status_display_disabled) { return; }
#endif

    for (i = 0; i <= objective_count; i++) {
        status = get_status_of_objective(i);
        if (objectiveStatuses[i] != status) {
            objectiveStatuses[i] = status;
            if (get_difficulty_for_objective(i) <= lvlGetSelectedDifficulty()) {
                if (j_text_trigger != 0)
                {
                    sprintf(&buffer, "%s \x80%c ", langGet(getStringID(LMISC, MISC_STR_2C_OBJECTIVE)), availableindex + 0x1A);
                }
                else
                {
                    sprintf(&buffer, "%s %c: ", langGet(getStringID(LMISC, MISC_STR_2C_OBJECTIVE)), availableindex + 0x61);
                }
                if (status == OBJECTIVESTATUS_COMPLETE)
                {
                    strcat(&buffer, langGet(getStringID(LMISC, MISC_STR_2D_COMPLETED_LF)));
                }
                else if (status == OBJECTIVESTATUS_INCOMPLETE)
                {
                    strcat(&buffer, langGet(getStringID(LMISC, MISC_STR_2E_INCOMPLETE_LF)));
                }
                else if (status == OBJECTIVESTATUS_FAILED)
                {
                    strcat(&buffer, langGet(getStringID(LMISC, MISC_STR_2F_FAILED_LF)));
                }
#if defined(VERSION_US) && !defined(BUGFIX_R1)
                hudmsgBottomShow(&buffer);
#else
                jp_hudmsgBottomShow(&buffer);
#endif
            }
        }
        if (get_difficulty_for_objective(i) <= lvlGetSelectedDifficulty()) {
            availableindex++;
        }
    }
}


/**
 * Iterate list of ptr_last_enter_room_subobject_entry_type20, if it's the same
 * room as the argument then set the `flag` property.
 * 
 * US address 7F057744.
 * 
 * Perfect Dark method objectiveCheckRoomEntered.
*/
void objectivestatusCheckRoomEntered(s32 roomid)
{
    struct criteria_roomentered *var_v0;
    struct PadRecord* setupPad;
    struct StandTile *stan;
    
    var_v0 = ptr_last_enter_room_subobject_entry_type20;
    while (var_v0 != NULL)
    {
        if (var_v0->status == 0)
        {
            if (isNotBoundPad(var_v0->pad))
            {
                setupPad = &g_CurrentSetup.pads[var_v0->pad];
            }
            else
            {
                setupPad = (struct PadRecord*)&g_CurrentSetup.boundpads[getBoundPadNum((s32)var_v0->pad)];
            }

            stan = setupPad->stan;

            if ((stan != NULL) && (roomid == stan->room))
            {
                var_v0->status = 1;
#ifdef GEVR
                gevrCoopReportRoom(roomid);   /* co-op: a teammate's room counts on the host */
#endif
            }
        }

        var_v0 = var_v0->next;
    }
}





/**
 * US address 7F0577E8.
*/
void objectivestatusCheckDeposit(s32 weaponnum, s32 roomid)
{
    struct criteria_deposit *dep;
    s32 padid;
    PadRecord *pad;

    for (dep = ptr_last_deposit_in_room_subobject_entry_type21; dep != NULL; dep = dep->next)
    {
        if (dep->flag == 0 && weaponnum == dep->weaponnum)
        {
            padid = dep->padid;

            if (isNotBoundPad((u32)padid))
            {
                pad = &g_CurrentSetup.pads[padid];
            }
            else
            {
                pad = (PadRecord *)&g_CurrentSetup.boundpads[getBoundPadNum(padid)];
            }

            if (pad->stan != NULL && roomid == pad->stan->room)
            {
                dep->flag = 1;
#ifdef GEVR
                gevrCoopReportDeposit(weaponnum, roomid);
#endif
            }
        }
    }
}



/**
 * NTSC address 0x7F057898.
*/
void objectiveTakePictureHandler(void)
{
    ObjectRecord *target_object;
    PropRecord *target_prop;
    struct coord3d sp84;
    struct coord2d sp7C;
    struct coord2d sp74;
    struct rectbbox sp64;
    s32 padding2[2];
    struct criteria_picture *criteria;

    criteria = ptr_last_photo_obj_in_room_subobject_entry_type1E;
    for (; criteria != NULL; criteria = criteria->next)
    {
        if (criteria->flag == 0)
        {
            target_object = objFindByTagId(criteria->tag_id);
            
            if (target_object != NULL)
            {
                target_prop = target_object->prop;
                
                if ((target_prop != NULL) 
                    && (target_prop->flags & PROPFLAG_ONSCREEN)
                    && (target_prop->zDepth >= 0.0f) // draw/render distance
                    && (objIsHealthy(target_object) != 0)
                    && (objGetOnscreenRenderBounds(target_object->prop, &sp84, &sp7C, &sp74) != 0))
                {
                    projectRectCornersTo2D(&sp84, &sp7C, &sp74, &sp64.right, &sp64.left);
                    
                    if (getPlayer_c_screenleft() < sp64.right)
                    {
                        if ((sp64.right < (getPlayer_c_screenleft() + getPlayer_c_screenwidth())) && (getPlayer_c_screenleft() < sp64.left))
                        {
                            if ((sp64.left < (getPlayer_c_screenleft() + getPlayer_c_screenwidth())) && (getPlayer_c_screentop() < sp64.down))
                            {
                                if ((sp64.down < (getPlayer_c_screentop() + getPlayer_c_screenheight())) && (getPlayer_c_screentop() < sp64.up))
                                {
                                    if (sp64.up < (getPlayer_c_screentop() + getPlayer_c_screenheight()))
                                    {
                                        criteria->flag = 1;
#ifdef GEVR
                                        gevrCoopReportPhoto(criteria->tag_id);
#endif
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}


#ifdef GEVR
/*
 * Co-op (#94). The host runs the mission: its guards, its scripts and so its
 * stage flags. A teammate's headset shows the host's objectives
 * (get_status_of_objective) and reports what its own player does that the
 * objectives count: a room entered, an item deposited, a photograph, the key
 * copied, the objective items it holds (net_coop.c).
 */

/* Any player's key analyzer copied the GoldenEye key (a teammate's, as reported) */
s32 gevrCoopAnyCopiedKey(void)
{
    s32 i;

    if (!gevrCoopActive())
    {
        return FALSE;
    }
    for (i = 0; i < 4; i++)
    {
        if (g_playerPointers[i] != NULL && g_playerPointers[i]->copiedgoldeneye)
        {
            return TRUE;
        }
    }
    return FALSE;
}

/* The host: every objective's status, as its own player's inventory has it */
s32 gevrCoopObjectiveSnapshot(u8 *statuses, s32 max, s32 localslot)
{
    s32 prev = get_cur_playernum();
    s32 count = objectiveGetCount();
    s32 i;

    if (count > max)
    {
        count = max;
    }
    set_cur_player(localslot);
    for (i = 0; i < count; i++)
    {
        statuses[i] = (u8)get_status_of_objective(i);
    }
    set_cur_player(prev);
    return count;
}

static s32 gevrCoopAppendHeldTag(s32 tag, s32 *tags, s32 n, s32 max)
{
    ObjectRecord *obj = objFindByTagId(tag);
    s32 i;
    if (obj == NULL || obj->prop == NULL || !bondinvHasPropInInv(obj->prop)) return n;
    for (i = 0; i < n; i++) if (tags[i] == tag) return n;
    if (n >= max)
    {
        sysLogPrintf(LOG_ERROR, "coop: held mission tag limit %d exceeded", max);
        return n;
    }
    tags[n++] = tag;
    return n;
}

/* Include tags tested only by AI (#162), but not every tagged gun: Train
 * has more than the packet's eight tags. Retail mission criteria fit it.
 * Exact prop identity matters; granting a weapon ID cannot satisfy the AI. */
s32 gevrCoopHeldObjectiveTags(s32 *tags, s32 max, s32 localslot)
{
    MissionObjectiveRecord *objective;
    s32 prev = get_cur_playernum();
    s32 n = 0;
    s32 i;

    set_cur_player(localslot);
    for (i = 0; i < objectiveGetCount() && i < OBJECTIVES_MAX; i++)
    {
        if (objective_ptrs[i] == NULL) continue;
        for (objective = &objective_ptrs[i]->id; objective->type != PROPDEF_OBJECTIVE_END;
                objective = sizepropdef(objective) + (PropDefHeaderRecord *)objective)
        {
            if (objective->type == PROPDEF_OBJECTIVE_COLLECT_OBJECT || objective->type == PROPDEF_OBJECTIVE_DEPOSIT_OBJECT)
                n = gevrCoopAppendHeldTag(objective->ObjRefID, tags, n, max);
        }
    }
    if (g_CurrentSetup.ailists != NULL)
    {
        for (i = 0; g_CurrentSetup.ailists[i].ailist != NULL; i++)
        {
            u8 *list = (u8 *)g_CurrentSetup.ailists[i].ailist;
            s32 offset = 0;
            while (list[offset] != AI_EndList)
            {
                if (list[offset] == AI_IFBondCollectedObject)
                {
                    AiIFBondCollectedObjectRecord *ai = (AiIFBondCollectedObjectRecord *)(list + offset);
                    n = gevrCoopAppendHeldTag(ai->OBJECT_TAG, tags, n, max);
                }
                /* Stage-local PRINT commands retain their strings. */
                offset += chraiitemsize(list, offset);
            }
        }
    }
    set_cur_player(prev);
    return n;
}

/* The host: a teammate photographed this */
void gevrCoopApplyPhoto(s32 tag)
{
    struct criteria_picture *criteria;

    for (criteria = ptr_last_photo_obj_in_room_subobject_entry_type1E; criteria != NULL; criteria = criteria->next)
    {
        if (criteria->flag == 0 && criteria->tag_id == tag)
        {
            criteria->flag = 1;
        }
    }
}
#endif

//filebreak

#ifdef GEVR
/* Text/status come from each ROM; the co-op status getter follows the host. */
int gevrPauseObjective(int index,char *text,unsigned size) {
    extern DIFFICULTY lvlGetSelectedDifficulty(void);
    if(index<0 || index>=objectiveGetCount() || get_difficulty_for_objective(index)>lvlGetSelectedDifficulty())return -1;
    const unsigned char *source=get_text_for_objective(index);if(!source)return -1;
    if(size) {unsigned i=0;while(source[i] && i+1<size){text[i]=source[i]=='\n'?' ':source[i];i++;}text[i]=0;}
    return get_status_of_objective(index);
}
#endif
