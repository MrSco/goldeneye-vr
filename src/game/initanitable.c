#include <ultra64.h>
#include <memp.h>
#include "initanitable.h"
#include "objecthandler.h"
#include "bondgame.h"
#include "gevr_rom_segments.h"
#include "gevr_romswap.h"
#include "system.h"
#ifdef GEVR
#include "gevr_romlayout.h"
#endif

//bss

// Where animation frames are saved. Can possibly hold as much as nine, but the game will ever store four at maximum.
char animations_frame_buffer[0x2D0];

// Msg Queue stuff (unused)
OSMesgQueue animMsgQ;
char dword_CODE_bss_80069458[0xC0]; // Unused. Possibly meant for unused message queue.
OSMesg animMesg[8];

// Animation table ptr
struct animation_table_data * ptr_animation_table;

//data
struct bondstruct_unk_animation_related D_80029D60 = {
    NULL,
    &animations_frame_buffer, // Two pointers. One always points to the start of the buffer, the other can be modified.
    &animations_frame_buffer
};

uintptr_t animation_table_ptrs1[] = {
    PTR_ANIM_idle,
    PTR_ANIM_fire_standing,
    PTR_ANIM_fire_standing_fast,
    PTR_ANIM_fire_hip,
    PTR_ANIM_fire_shoulder_left,
    PTR_ANIM_fire_turn_right1,
    PTR_ANIM_fire_turn_right2,
    PTR_ANIM_fire_kneel_right_leg,
    PTR_ANIM_fire_kneel_left_leg,
    PTR_ANIM_fire_kneel_left,
    PTR_ANIM_fire_kneel_right,
    PTR_ANIM_fire_roll_left,
    PTR_ANIM_fire_roll_right1,
    PTR_ANIM_fire_roll_left_fast,
    PTR_ANIM_hit_left_shoulder,
    PTR_ANIM_hit_right_shoulder,
    PTR_ANIM_hit_left_arm,
    PTR_ANIM_hit_right_arm,
    PTR_ANIM_hit_left_hand,
    PTR_ANIM_hit_right_hand,
    PTR_ANIM_hit_left_leg,
    PTR_ANIM_hit_right_leg,
    PTR_ANIM_death_genitalia,
    PTR_ANIM_hit_neck,
    PTR_ANIM_death_neck,
    PTR_ANIM_death_stagger_back_to_wall,
    PTR_ANIM_death_forward_face_down,
    PTR_ANIM_death_forward_spin_face_up,
    PTR_ANIM_death_backward_fall_face_up1,
    PTR_ANIM_death_backward_spin_face_down_right,
    PTR_ANIM_death_backward_spin_face_up_right,
    PTR_ANIM_death_backward_spin_face_down_left,
    PTR_ANIM_death_backward_spin_face_up_left,
    PTR_ANIM_death_forward_face_down_hard,
    PTR_ANIM_death_forward_face_down_soft,
    PTR_ANIM_death_fetal_position_right,
    PTR_ANIM_death_fetal_position_left,
    PTR_ANIM_death_backward_fall_face_up2,
    PTR_ANIM_side_step_left,
    PTR_ANIM_fire_roll_right2,
    PTR_ANIM_walking,
    PTR_ANIM_sprinting,
    PTR_ANIM_running,
    PTR_ANIM_bond_eye_walk,
    PTR_ANIM_bond_eye_fire,
    PTR_ANIM_bond_watch,
    PTR_ANIM_surrendering_armed,
    PTR_ANIM_surrendering_armed_drop_weapon,
    PTR_ANIM_fire_walking,
    PTR_ANIM_fire_running,
    PTR_ANIM_null50,
    PTR_ANIM_null51,
    PTR_ANIM_fire_jump_to_side_left,
    PTR_ANIM_fire_jump_to_side_right,
    PTR_ANIM_hit_butt_long,
    PTR_ANIM_hit_butt_short,
    PTR_ANIM_death_head,
    PTR_ANIM_death_left_leg,
    PTR_ANIM_slide_right,
    PTR_ANIM_slide_left,
    PTR_ANIM_jump_backwards,
    PTR_ANIM_extending_left_hand,
    PTR_ANIM_fire_throw_grenade,
    PTR_ANIM_spotting_bond,
    PTR_ANIM_look_around,
    PTR_ANIM_fire_standing_one_handed_weapon,
    PTR_ANIM_fire_standing_draw_one_handed_weapon_fast,
    PTR_ANIM_fire_standing_draw_one_handed_weapon_slow,
    PTR_ANIM_fire_hip_one_handed_weapon_fast,
    PTR_ANIM_fire_hip_one_handed_weapon_slow,
    PTR_ANIM_fire_hip_forward_one_handed_weapon,
    PTR_ANIM_fire_standing_right_one_handed_weapon,
    PTR_ANIM_fire_step_right_one_handed_weapon,
    PTR_ANIM_fire_standing_left_one_handed_weapon_slow,
    PTR_ANIM_fire_standing_left_one_handed_weapon_fast,
    PTR_ANIM_fire_kneel_forward_one_handed_weapon_slow,
    PTR_ANIM_fire_kneel_forward_one_handed_weapon_fast,
    PTR_ANIM_fire_kneel_right_one_handed_weapon_slow,
    PTR_ANIM_fire_kneel_right_one_handed_weapon_fast,
    PTR_ANIM_fire_kneel_left_one_handed_weapon_slow,
    PTR_ANIM_fire_kneel_left_one_handed_weapon_fast,
    PTR_ANIM_fire_kneel_left_one_handed_weapon,
    PTR_ANIM_aim_walking_one_handed_weapon,
    PTR_ANIM_aim_walking_left_one_handed_weapon,
    PTR_ANIM_aim_walking_right_one_handed_weapon,
    PTR_ANIM_aim_running_one_handed_weapon,
    PTR_ANIM_aim_running_right_one_handed_weapon,
    PTR_ANIM_aim_running_left_one_handed_weapon,
    PTR_ANIM_aim_sprinting_one_handed_weapon,
    PTR_ANIM_running_one_handed_weapon,
    PTR_ANIM_sprinting_one_handed_weapon,
    PTR_ANIM_null91,
    PTR_ANIM_null92,
    PTR_ANIM_null93,
    PTR_ANIM_null94,
    PTR_ANIM_null95,
    PTR_ANIM_null96,
    PTR_ANIM_draw_one_handed_weapon_and_look_around,
    PTR_ANIM_draw_one_handed_weapon_and_stand_up,
    PTR_ANIM_aim_one_handed_weapon_left_right,
    PTR_ANIM_cock_one_handed_weapon_and_turn_around,
    PTR_ANIM_holster_one_handed_weapon_and_cross_arms,
    PTR_ANIM_cock_one_handed_weapon_turn_around_and_stand_up,
    PTR_ANIM_draw_one_handed_weapon_and_turn_around,
    PTR_ANIM_step_forward_and_hold_one_handed_weapon,
    PTR_ANIM_holster_one_handed_weapon_and_adjust_suit,
    PTR_ANIM_idle_unarmed,
    PTR_ANIM_walking_unarmed,
    PTR_ANIM_fire_walking_dual_wield,
    PTR_ANIM_fire_walking_dual_wield_hands_crossed,
    PTR_ANIM_fire_running_dual_wield,
    PTR_ANIM_fire_running_dual_wield_hands_crossed,
    PTR_ANIM_fire_sprinting_dual_wield,
    PTR_ANIM_fire_sprinting_dual_wield_hands_crossed,
    PTR_ANIM_walking_female,
    PTR_ANIM_running_female,
    PTR_ANIM_fire_kneel_dual_wield,
    PTR_ANIM_fire_kneel_dual_wield_left,
    PTR_ANIM_fire_kneel_dual_wield_right,
    PTR_ANIM_fire_kneel_dual_wield_hands_crossed,
    PTR_ANIM_fire_kneel_dual_wield_hands_crossed_left,
    PTR_ANIM_fire_kneel_dual_wield_hands_crossed_right,
    PTR_ANIM_fire_standing_dual_wield,
    PTR_ANIM_fire_standing_dual_wield_left,
    PTR_ANIM_fire_standing_dual_wield_right,
    PTR_ANIM_fire_standing_dual_wield_hands_crossed_left,
    PTR_ANIM_fire_standing_dual_wield_hands_crossed_right,
    PTR_ANIM_fire_standing_aiming_down_sights,
    PTR_ANIM_fire_kneel_aiming_down_sights,
    PTR_ANIM_hit_taser,
    PTR_ANIM_death_explosion_forward,
    PTR_ANIM_death_explosion_left1,
    PTR_ANIM_death_explosion_back_left,
    PTR_ANIM_death_explosion_back1,
    PTR_ANIM_death_explosion_right,
    PTR_ANIM_death_explosion_forward_right1,
    PTR_ANIM_death_explosion_back2,
    PTR_ANIM_death_explosion_forward_roll,
    PTR_ANIM_death_explosion_forward_face_down,
    PTR_ANIM_death_explosion_left2,
    PTR_ANIM_death_explosion_forward_right2,
    PTR_ANIM_death_explosion_forward_right2_alt,
    PTR_ANIM_death_explosion_forward_right3,
    PTR_ANIM_null143,
    PTR_ANIM_null144,
    PTR_ANIM_null145,
    PTR_ANIM_null146,
    PTR_ANIM_running_hands_up,
    PTR_ANIM_sprinting_hands_up,
    PTR_ANIM_aim_and_blow_one_handed_weapon,
    PTR_ANIM_aim_one_handed_weapon_left,
    PTR_ANIM_aim_one_handed_weapon_right,
    PTR_ANIM_conversation,
    PTR_ANIM_drop_weapon_and_show_fight_stance,
    PTR_ANIM_yawning,
    PTR_ANIM_swatting_flies,
    PTR_ANIM_scratching_leg,
    PTR_ANIM_scratching_butt,
    PTR_ANIM_adjusting_crotch,
    PTR_ANIM_sneeze,
    PTR_ANIM_conversation_cleaned,
    PTR_ANIM_conversation_listener,
    PTR_ANIM_startled_and_looking_around,
    PTR_ANIM_laughing_in_disbelief,
    PTR_ANIM_surrendering_unarmed,
    PTR_ANIM_coughing_standing,
    PTR_ANIM_coughing_kneel1,
    PTR_ANIM_coughing_kneel2,
    PTR_ANIM_standing_up,
    PTR_ANIM_null169,
    PTR_ANIM_dancing,
    PTR_ANIM_dancing_one_handed_weapon,
    PTR_ANIM_keyboard_right_hand1,
    PTR_ANIM_keyboard_right_hand2,
    PTR_ANIM_keyboard_left_hand,
    PTR_ANIM_keyboard_right_hand_tapping,
    PTR_ANIM_bond_eye_fire_alt,
    PTR_ANIM_dam_jump,
    PTR_ANIM_surface_vent_jump,
    PTR_ANIM_cradle_jump,
    PTR_ANIM_cradle_fall,
    PTR_ANIM_credits_bond_kissing,
    PTR_ANIM_credits_natalya_kissing,
    0
#ifdef GEVR
    /*
     * Room for every record the binder reads from a hack's table
     * (GEVR_ANIM_TABLE1_CAP), and the end marker after them. Eight spare
     * slots held Mario Characters' 3 but not a hack with 210 (reports
     * 3abf6bed/46430b0d): its AI asked for 191 and up, past the end marker.
     */
    , [GEVR_ANIM_TABLE1_CAP] = 0
#endif
};

struct ModelAnimation *animation_table_ptrs2[] = {
    PTR_ANIM_helicopter_cradle,
    PTR_ANIM_plane_runway,
    PTR_ANIM_helicopter_takeoff,
    0
#ifdef GEVR
    /* the same for the aircraft's: chrai.c's AI_PlayAnimation reads it by the script's id too */
    , [GEVR_ANIM_TABLE2_CAP] = 0
#endif
};



struct anim_entry
{
    s32 unk00;
    s32 unk04;
    s32 unk08;
    s32 unk0C;
    s32 unk10;
};

void expand_ani_table_entries(uintptr_t *arg0)
{
    uintptr_t *var_v0;

    var_v0 = arg0;
    while (*var_v0 != 0) {
        if (*var_v0 != 1) {
            /*
             * The table arrives from the cartridge holding offsets, and this
             * turns them into addresses. The slot itself is a pointer and can
             * hold one, so compute at pointer width - the original cast through
             * s32 produced a truncated address that the next two lines then
             * dereferenced, which is where this faulted.
             */
            *var_v0 = *var_v0 + (uintptr_t)&ptr_animation_table->data;

            /*
             * unk08 and unk10 - ModelAnimation's bitDescriptors and bitStream -
             * used to be relocated here, by adding the table base to the offset
             * the cartridge stored. That worked on the N64, where the four bytes
             * the cartridge reserved were exactly a pointer's width. Here they
             * are not, and an absolute address written back into those slots was
             * cut in half; the halves were then read as one pointer, which is
             * what faulted in modelAnimReadRootMotionValue.
             *
             * They are left as offsets now and resolved on each read instead,
             * by modelAnimBitDescriptors() and modelAnimBitStream().
             */
        }
        var_v0++;
    }

    /*
     * The second pass that lived here added _animation_entriesSegmentRomStart
     * to each animation's address slot, turning the cartridge offset into an
     * absolute ROM address. The slot is four bytes and a host pointer is
     * eight, so the sum was truncated. The offset is left as it came and
     * loadAnimationFrame() adds the segment base when it reads it.
     */
}

#ifdef GEVR
#include <stdlib.h>
#include "gevr_romlayout.h"

/*
 * A hack campaign whose own animation tables (gevr_romcampaign.c) put the
 * records elsewhere than GoldenEye's: TND64 rebuilt the segment, and reading
 * it at GoldenEye's offsets crashed it starting (report 3020ba2c: root motion
 * in initWeaponAnimGroups). Its segment rebuilt at GoldenEye's offsets
 * (gevr_romswap.c) takes this segment's place. FALSE when the hack's records
 * are GoldenEye's (Goldfinger 64's are, to the byte) or no hack is bound.
 */
static s32 gevrAnimLoadHackSegment(s32 hackSize)
{
    static u32 geOfs[ARRAYCOUNT(animation_table_ptrs1) + ARRAYCOUNT(animation_table_ptrs2)];
    static u32 hackOfs[ARRAYCOUNT(animation_table_ptrs1) + ARRAYCOUNT(animation_table_ptrs2)];
    const uint32_t *hack1, *hack2;
    int n1, n2, i, ge1 = 0, ge2 = 0;
    u32 count = 0, size = 0, appendAt, appended = 0, appendAt2, appended2 = 0;
    s32 moved = FALSE;
    u8 *bytes, *rebuilt;

    if (hackSize <= 0 || !gevrRomAnimTables(&hack1, &n1, &hack2, &n2))
    {
        return FALSE;
    }
    while (animation_table_ptrs1[ge1] != 0)
    {
        ge1++;
    }
    while (animation_table_ptrs2[ge2] != NULL)
    {
        ge2++;
    }
    for (i = 0; i < ge1 && i < n1; i++)
    {
        geOfs[count] = (u32)animation_table_ptrs1[i];
        hackOfs[count] = hack1[i];
        moved |= geOfs[count] != hackOfs[count];
        count++;
    }
    /* the hack's animations past GoldenEye's, kept where its bytes have them; the table's spare slots take them */
    appendAt = count;
    for (i = ge1; i < n1 && i < (int)ARRAYCOUNT(animation_table_ptrs1) - 1; i++)
    {
        geOfs[count] = GEVR_ANIM_APPEND;
        hackOfs[count] = hack1[i];
        moved = TRUE;
        count++;
        appended++;
    }
    for (i = 0; i < ge2 && i < n2; i++)
    {
        geOfs[count] = (u32)(uintptr_t)animation_table_ptrs2[i];
        hackOfs[count] = hack2[i];
        moved |= geOfs[count] != hackOfs[count];
        count++;
    }
    /* and the aircraft's: chrai.c's AI_PlayAnimation indexes ptrs2 by the hack's id the same way */
    appendAt2 = count;
    for (i = ge2; i < n2 && i < (int)ARRAYCOUNT(animation_table_ptrs2) - 1; i++)
    {
        geOfs[count] = GEVR_ANIM_APPEND;
        hackOfs[count] = hack2[i];
        moved = TRUE;
        count++;
        appended2++;
    }
    if (!moved)
    {
        return FALSE;
    }
    if (n1 != ge1 || n2 != ge2)
    {
        s32 short1 = n1 > ge1 + (int)appended, short2 = n2 > ge2 + (int)appended2;

        if (short1 || short2)
        {
            sysLogHackData("the hack's animation tables hold %d and %d records, GoldenEye's %d and %d; %u and %u added, "
                           "the rest have no slot", n1, n2, ge1, ge2, appended, appended2);
        }
        else
        {
            /* every record has a slot: the tables hold the whole hack, a note (system.h) */
            sysLogHackNote("the hack's animation tables hold %d and %d records, GoldenEye's %d and %d; %u and %u added",
                           n1, n2, ge1, ge2, appended, appended2);
        }
    }
    bytes = malloc((size_t)hackSize);
    if (bytes == NULL)
    {
        return FALSE;
    }
    romCopy(bytes, _animation_dataSegmentRomStart, hackSize);
    rebuilt = gevrRomRebuildAnimationData(bytes, (u32)hackSize, geOfs, hackOfs, count, &size);
    free(bytes);
    if (rebuilt == NULL)
    {
        return FALSE;
    }
    for (i = 0; i < (int)appended; i++)
    {
        /* 1 is the null placeholder: 0 would end the table */
        animation_table_ptrs1[ge1 + i] = geOfs[appendAt + i] ? geOfs[appendAt + i] : 1;
    }
    for (i = 0; i < (int)appended2; i++)
    {
        animation_table_ptrs2[ge2 + i] = (struct ModelAnimation *)(uintptr_t)(geOfs[appendAt2 + i] ? geOfs[appendAt2 + i] : 1);
    }
    ptr_animation_table = (struct animation_table_data *)rebuilt;
    return TRUE;
}
#endif

#ifdef GEVR
/*
 * A script names an animation by its 16-bit id, and chraction.c and chrai.c
 * read the table at it. An id past the table, at the end marker (0) or at a
 * null row (1) holds no animation: reading one crashed a hack's cutscene
 * (reports 3abf6bed/46430b0d). Every slot past the end marker is 0 too, so
 * the slot alone says it.
 */
static s32 gevrAnimTableHas(const uintptr_t *table, s32 slots, s32 id)
{
    return id >= 0 && id < slots - 1 && table[id] > 1;
}

s32 gevrAnimTable1Has(s32 id)
{
    return gevrAnimTableHas(animation_table_ptrs1, ARRAYCOUNT(animation_table_ptrs1), id);
}

s32 gevrAnimTable2Has(s32 id)
{
    return gevrAnimTableHas((const uintptr_t *)animation_table_ptrs2, ARRAYCOUNT(animation_table_ptrs2), id);
}

void gevrAnimSkipped(const char *who, s32 num, s32 id)
{
    /* each id once, the first 16: a list that asks every frame would fill the log */
    static s32 logged[16];
    static s32 count;
    s32 i;

    /* GoldenEye and the built-in campaigns: v0.6.4 read past the table; a fatal now (system.h) */
    sysFatalUnlessHack("%s %d asked for animation %d, which the table does not hold", who, num, id);

    for (i = 0; i < count; i++)
    {
        if (logged[i] == id)
        {
            return;
        }
    }
    if (count < (s32)ARRAYCOUNT(logged))
    {
        logged[count++] = id;
        sysLogHackData("%s %d asked for animation %d, which the table does not hold; skipped",
                     who, num, id);
    }
}
#endif

void alloc_load_expand_ani_table(void)
{
    s32 animsDataSegmentSize;
    const u8 *probe;
    ModelAnimation *anim;

    osCreateMesgQueue(&animMsgQ, animMesg, 8);
    {
        extern void initAnimationsBuffer(void *animBuffer, OSMesgQueue *mq, s32 unused);
        initAnimationsBuffer(&D_80029D60, &animMsgQ, (s32)(uintptr_t)&dword_CODE_bss_80069458);
    }

    animsDataSegmentSize = (s32)((uintptr_t)_animation_dataSegmentEnd - (uintptr_t)_animation_dataSegmentStart);

#ifdef GEVR
    if (gevrAnimLoadHackSegment(animsDataSegmentSize))
    {
        expand_ani_table_entries(animation_table_ptrs1);
        expand_ani_table_entries((uintptr_t *)animation_table_ptrs2);
        return;
    }
#endif
    ptr_animation_table = mempAllocBytesInBank(animsDataSegmentSize, MEMPOOL_PERMANENT);

    romCopy(ptr_animation_table, _animation_dataSegmentRomStart, animsDataSegmentSize);

    /*
     * The bytes are the cartridge's, big-endian. Show one header as it
     * arrived so the swap below can be checked against the cartridge dump
     * (fire_standing_fast, at 0x214: 00 00 47 74 00 51 0c 00 00 00 01 58 ...),
     * then swap every header and descriptor block in the segment.
     */
    probe = ptr_animation_table->data + PTR_ANIM_fire_standing_fast;
    sysLogPrintf(LOG_NOTE, "anim: table at %p (%d bytes); raw header at 0x%X: "
            "%02x %02x %02x %02x  %02x %02x %02x %02x  %02x %02x %02x %02x  %02x %02x %02x %02x  %02x %02x %02x %02x",
            (void *)ptr_animation_table, animsDataSegmentSize, PTR_ANIM_fire_standing_fast,
            probe[0], probe[1], probe[2], probe[3], probe[4], probe[5], probe[6], probe[7],
            probe[8], probe[9], probe[10], probe[11], probe[12], probe[13], probe[14], probe[15],
            probe[16], probe[17], probe[18], probe[19]);

    gevrRomSwapAnimationData(ptr_animation_table->data, animsDataSegmentSize);

    anim = (ModelAnimation *)probe;
    sysLogPrintf(LOG_NOTE, "anim: fire_standing_fast decodes to address 0x%X frames %u bits %u flags 0x%X descriptors 0x%X rootbits %u framebits %u stream 0x%X",
            anim->address, anim->unk04, anim->unk06, anim->unk07, anim->bitDescriptors, anim->unk0C, anim->unk0E, anim->bitStream);
    sysLogPrintf(LOG_NOTE, "anim: descriptors resolve to %p, stream to %p, entries base %p",
            (void *)modelAnimBitDescriptors(anim), (void *)modelAnimBitStream(anim), (void *)_animation_entriesSegmentRomStart);

    expand_ani_table_entries(animation_table_ptrs1);
    expand_ani_table_entries((uintptr_t *)animation_table_ptrs2);
}

