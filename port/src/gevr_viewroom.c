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
    OP_IF = 0x50, OP_ENDIF_CONTINUE = 0x52, OP_IF_STACK = 0x5a, OP_ELSE = 0x5b, OP_ENDIF = 0x5c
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

int gevrViewScriptShows(const void *script, int from, int room)
{
    const ViewCmd *c = (const ViewCmd *)script;
    int stack[STACK] = { 0 }, top = 0;
    int run[NEST + 1] = { 1 }, depth = 0;   /* run[d]: the block at depth d is carried out */
    int visible = 1, n = 0;                 /* current_visibility starts as shown (sub_GAME_7F0B8A24) */

    while (c != NULL && c->type != OP_END && n < LONGEST) {
        const int step = c->length ? c->length : 1;
        const int on = run[depth];
        int v;

        switch (c->type) {
        case OP_PUSH: if (on && top < STACK) stack[top++] = c->arg; break;
        case OP_POP: if (on && top > 0) top--; break;
        case OP_NOT: if (on && top > 0) stack[top - 1] = !stack[top - 1]; break;
        case OP_AND: case OP_OR: case OP_XOR:
            if (on && top > 1) {
                v = stack[--top];
                stack[top - 1] = c->type == OP_AND ? stack[top - 1] & v : c->type == OP_OR ? stack[top - 1] | v : stack[top - 1] ^ v;
            }
            break;
        case OP_ROOM_IN_RANGE: if (on && top < STACK) stack[top++] = c[1].arg <= from && from <= c[2].arg; break;
        case OP_FORCE_VISIBLE: if (on) visible = 1; break;
        case OP_MATCH_PORTAL: case OP_REMOVE_VIS: if (on) visible = 0; break;
        case OP_ADD_ROOM: if (on && visible && c[1].arg == room) return 1; break;
        case OP_IF: if (depth < NEST) { run[depth + 1] = on; depth++; } break;
        case OP_IF_STACK:
            v = top > 0 ? stack[--top] : 0;
            if (depth < NEST) { run[depth + 1] = on && v; depth++; }
            break;
        case OP_ELSE: if (depth > 0) run[depth] = run[depth - 1] && !run[depth]; break;
        case OP_ENDIF: case OP_ENDIF_CONTINUE: if (depth > 0) depth--; break;
        default: break;
        }
        c += step;
        n += step;
    }
    return 0;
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
