/* gevr_viewroom.c on data from stdin: test_viewroom.py. "level <rooms> <portals> <script cmds>", then a line
 * for each portal (a b), script command (type length arg) and room from 1 (min xyz max xyz); prints each
 * room's gevrViewRoomFor. */
#include <stdio.h>
#include <stdlib.h>
#include "gevr_viewroom.h"

typedef struct { unsigned char type, length, pad[2]; int arg; } Cmd;

int main(void)
{
    int rooms, np, nc, i;
    while (scanf(" level %d %d %d", &rooms, &np, &nc) == 3) {
        GevrViewPortal *p = calloc((size_t)np + 1, sizeof *p);
        Cmd *c = calloc((size_t)nc + 1, sizeof *c);
        GevrViewBox *b = calloc((size_t)rooms, sizeof *b);
        for (i = 0; i < np; i++) if (scanf("%d %d", &p[i].a, &p[i].b) != 2) return 2;
        for (i = 0; i < nc; i++) {
            int t, l;
            if (scanf("%d %d %d", &t, &l, &c[i].arg) != 3) return 2;
            c[i].type = (unsigned char)t;
            c[i].length = (unsigned char)l;
        }
        for (i = 1; i < rooms; i++)
            if (scanf("%f %f %f %f %f %f", &b[i].min[0], &b[i].min[1], &b[i].min[2], &b[i].max[0], &b[i].max[1], &b[i].max[2]) != 6) return 2;
        printf("%d", gevrViewRoomFor(0, p, np, nc ? c : NULL, b, rooms));
        for (i = 1; i <= rooms; i++) printf(" %d", gevrViewRoomFor(i, p, np, nc ? c : NULL, b, rooms));
        printf("\n");
        free(p); free(c); free(b);
    }
    return 0;
}
