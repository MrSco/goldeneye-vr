/* Rooms nothing leads out of: gevr_viewroom.h (#448). */
#include <stddef.h>
#include <stdint.h>
#include "gevr_viewroom.h"

typedef struct ViewCmd {
    uint8_t type, length, pad[2];
    int32_t arg;
} ViewCmd;

/* bg.c's GlobalVisOpcode */
enum {
    OP_END = 0x00, OP_PUSH = 0x01, OP_POP = 0x02, OP_AND = 0x03, OP_OR = 0x04, OP_NOT = 0x05, OP_XOR = 0x06,
    OP_ROOM_IN_RANGE = 0x14, OP_FORCE_VISIBLE = 0x1e, OP_MATCH_PORTAL = 0x1f, OP_ADD_ROOM = 0x20, OP_REMOVE_VIS = 0x21,
    OP_SHOWN_IF_PORTAL = 0x22, OP_HIDDEN_IF_PORTAL = 0x23, OP_DISABLE = 0x24, OP_DISABLE_RANGE = 0x25, OP_PRELOAD = 0x26,
    OP_PRELOAD_RANGE = 0x27, OP_IF = 0x50, OP_STOP = 0x51, OP_ENDIF_CONTINUE = 0x52, OP_IF_STACK = 0x5a, OP_ELSE = 0x5b,
    OP_ENDIF = 0x5c
};
#define STACK 20
#define NEST 16
#define LONGEST 4096                /* Dam's, the longest, is under 400 */

int gevrViewScriptNames(const void *script, int room)
{
    const ViewCmd *c = (const ViewCmd *)script;
    int n = 0;

    while (c != NULL && c->type != OP_END && n < LONGEST) {
        const int step = c->length ? c->length : 1;
        if (c->type == OP_ROOM_IN_RANGE && c[1].arg <= room && room <= c[2].arg) return 1;
        c += step;
        n += step;
    }
    return 0;
}

/* one run of the list, for Bond in from: does it show room? */
typedef struct ViewRun {
    int from, room, stack[STACK], top;
    int hidden, stopped;            /* bg.c's current_visibility (0: shown), and its unk10: 0x51 stops the blocks around it too */
    int shown, off, left;           /* added to the view; disabled before that; commands left before giving up */
} ViewRun;

static void push(ViewRun *v, int value) { if (v->top < STACK) v->stack[v->top++] = value; }
static int pop(ViewRun *v) { return v->top > 0 ? v->stack[--v->top] : 0; }

/*
 * bg.c's parse_global_vis_command_list, command for command: a block is a call of its own, an
 * unknown command ends the whole list, an else is carried out whatever the block it is in, and
 * 0x51 stops this block and those around it. What depends on a portal being on screen counts as not
 * shown: that is no view of the room from everywhere in from.
 */
static const ViewCmd *run(const ViewCmd *c, int on, ViewRun *v, int depth)
{
    v->stopped = 0;
    while (v->left-- > 0) {
        const int step = c->length ? c->length : 1;
        int k;

        switch (c->type) {
        case OP_PUSH: if (on) push(v, c->arg); break;
        case OP_POP: if (on) pop(v); break;
        case OP_AND: if (on) { k = pop(v); push(v, pop(v) & k); } break;
        case OP_OR: if (on) { k = pop(v); push(v, pop(v) | k); } break;
        case OP_XOR: if (on) { k = pop(v); push(v, pop(v) ^ k); } break;
        case OP_NOT: if (on) push(v, !pop(v)); break;
        case OP_ROOM_IN_RANGE: if (on) push(v, c[1].arg <= v->from && v->from <= c[2].arg); break;
        case OP_FORCE_VISIBLE: if (on) v->hidden = 0; break;
        case OP_MATCH_PORTAL: case OP_REMOVE_VIS: case OP_HIDDEN_IF_PORTAL: if (on) v->hidden = 1; break;
        case OP_SHOWN_IF_PORTAL: case OP_PRELOAD: case OP_PRELOAD_RANGE: break;
        case OP_ADD_ROOM: if (on && !v->hidden && !v->off && c[1].arg == v->room) v->shown = 1; break;
        case OP_DISABLE: if (on && c[1].arg == v->room) v->off = 1; break;
        case OP_DISABLE_RANGE: if (on && c[1].arg <= v->room && v->room <= c[2].arg) v->off = 1; break;
        case OP_IF:
            if (depth >= NEST) { v->left = 0; return c; }
            c = run(c + step, on, v, depth + 1);
            c += c->length ? c->length : 1;             /* past the command after the block too, as the game's */
            continue;
        case OP_STOP: if (on) v->stopped = 1; on = 0; break;
        case OP_IF_STACK:
            if (depth >= NEST) { v->left = 0; return c; }
            k = pop(v);
            c = run(c + step, on && (k & 1), v, depth + 1);
            if (v->stopped) on = 0;
            continue;
        case OP_ELSE: on = !on; break;
        case OP_ENDIF_CONTINUE: v->stopped = 0; return c + step;
        case OP_ENDIF: return c + step;
        default: return c;                              /* the list's end, or a command there is none of */
        }
        c += step;
    }
    return c;
}

int gevrViewScriptShows(const void *script, int from, int room)
{
    ViewRun v = { .from = from, .room = room, .left = LONGEST };

    if (script) run((const ViewCmd *)script, 1, &v, 0);
    return v.shown;
}

static int linked(int room, const GevrViewPortal *portals, int numPortals)
{
    int i;
    for (i = 0; i < numPortals; i++) if (portals[i].a == room || portals[i].b == room) return 1;
    return 0;
}

int gevrViewRoomFor(int room, const GevrViewPortal *portals, int numPortals, const void *script,
                    const GevrViewBox *boxes, int rooms)
{
    int r, k, best = GEVR_VIEW_ALL;
    float bestOut = 0.0f, bestSize = 0.0f;

    if (room <= 0 || room >= rooms || numPortals <= 0 || linked(room, portals, numPortals) || gevrViewScriptNames(script, room))
        return GEVR_VIEW_OWN;

    /* of the rooms that see it: the one it lies in, the smallest of those; else the nearest */
    for (r = 1; r < rooms; r++) {
        float out = 0.0f, size = 1.0f;
        if (r == room || !linked(r, portals, numPortals) || !gevrViewScriptShows(script, r, room)) continue;
        for (k = 0; k < 3; k++) {
            const float at = 0.5f * (boxes[room].min[k] + boxes[room].max[k]);
            const float off = at < boxes[r].min[k] ? boxes[r].min[k] - at : at > boxes[r].max[k] ? at - boxes[r].max[k] : 0.0f;
            out += off * off;
            size *= boxes[r].max[k] - boxes[r].min[k] + 1.0f;
        }
        if (best == GEVR_VIEW_ALL || out < bestOut || (out == bestOut && size < bestSize)) {
            best = r;
            bestOut = out;
            bestSize = size;
        }
    }
    return best;
}
