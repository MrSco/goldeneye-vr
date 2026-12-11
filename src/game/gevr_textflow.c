/* Hanging-indent word wrap for the top and lower messages (#392); see gevr_textflow.h. */
#include "gevr_textflow.h"

#define FLOW_LINE_MAX 256

typedef struct
{
    char *dst;
    int size;
    int len;
} FlowOut;

static void flowPut(FlowOut *o, const char *s, int n)
{
    while (n-- > 0 && o->len < o->size - 1)
    {
        o->dst[o->len++] = *s++;
    }
    o->dst[o->len] = '\0';
}

/* leading spaces of the source line at s (up to its newline or the end) */
static int flowLead(const char *s)
{
    int n = 0;
    while (s[n] == ' ')
    {
        n++;
    }
    return n;
}

int gevrTextFlow(const char *src, char *dst, int dstsize, int wrapwidth,
                 GevrTextWidthFn width, void *ctx)
{
    FlowOut o;
    const char *p = src;
    int firstpara = 1;

    if (dst == 0 || dstsize <= 0)
    {
        return 0;
    }
    o.dst = dst;
    o.size = dstsize;
    o.len = 0;
    dst[0] = '\0';
    if (src == 0)
    {
        return 0;
    }

    while (*p != '\0')
    {
        /* one paragraph: this source line and the indented lines that hang under it */
        const char *end;
        const char *q;
        int firstlead = flowLead(p);
        int hang = -1;
        char line[FLOW_LINE_MAX];
        int linelen;
        int words = 0;

        end = p;
        for (;;)
        {
            while (*end != '\0' && *end != '\n')
            {
                end++;
            }
            if (*end == '\n' && end[1] != '\0' && end[1] != '\n')
            {
                int lead = flowLead(end + 1);
                if (lead > 0 && (hang < 0 || lead == hang))
                {
                    hang = lead;
                    end++;
                    continue;
                }
            }
            break;
        }
        if (hang < 0)
        {
            hang = firstlead;
        }

        if (!firstpara)
        {
            flowPut(&o, "\n", 1);
        }
        firstpara = 0;

        /* every source line fits: the cartridge's own breaks stand */
        {
            const char *s = p;
            int fits = 1;
            while (fits && s < end)
            {
                const char *e = s;
                int n;
                while (e < end && *e != '\n')
                {
                    e++;
                }
                n = (int) (e - s);
                if (n >= FLOW_LINE_MAX)
                {
                    fits = 0;
                    break;
                }
                for (linelen = 0; linelen < n; linelen++)
                {
                    line[linelen] = s[linelen];
                }
                line[n] = '\0';
                fits = width(line, ctx) <= wrapwidth;
                s = e < end ? e + 1 : e;
            }
            if (fits)
            {
                flowPut(&o, p, (int) (end - p));
                goto next;
            }
        }

        /* the first line keeps its own indent */
        for (linelen = 0; linelen < firstlead && linelen < FLOW_LINE_MAX - 1; linelen++)
        {
            line[linelen] = ' ';
        }
        line[linelen] = '\0';

        q = p;
        while (q < end)
        {
            const char *w;
            int wl;
            int save = linelen;

            while (q < end && (*q == ' ' || *q == '\n'))
            {
                q++;
            }
            if (q >= end)
            {
                break;
            }
            w = q;
            while (q < end && *q != ' ' && *q != '\n')
            {
                q++;
            }
            wl = (int) (q - w);
            if (wl > FLOW_LINE_MAX / 2)
            {
                wl = FLOW_LINE_MAX / 2;   /* messages are under 0x97 bytes; a guard, not a case */
            }

            /* try the word on this line */
            if (words > 0 && linelen < FLOW_LINE_MAX - 1)
            {
                line[linelen++] = ' ';
            }
            if (linelen + wl < FLOW_LINE_MAX)
            {
                int i;
                for (i = 0; i < wl; i++)
                {
                    line[linelen + i] = w[i];
                }
                linelen += wl;
                line[linelen] = '\0';
            }

            if (words > 0 && width(line, ctx) > wrapwidth)
            {
                /* it does not fit: close the line before it, the word starts the next under the hang */
                int i;
                flowPut(&o, line, save);
                flowPut(&o, "\n", 1);
                linelen = 0;
                for (i = 0; i < hang && linelen < FLOW_LINE_MAX - 1; i++)
                {
                    line[linelen++] = ' ';
                }
                for (i = 0; i < wl && linelen < FLOW_LINE_MAX - 1; i++)
                {
                    line[linelen++] = w[i];
                }
                line[linelen] = '\0';
            }
            words++;
        }
        flowPut(&o, line, linelen);

next:
        p = end;
        if (*p == '\n')
        {
            if (p[1] == '\0')
            {
                flowPut(&o, "\n", 1);   /* the cartridge's closing newline */
                p++;
            }
            else
            {
                p++;
                while (*p == '\n')
                {
                    flowPut(&o, "\n", 1);   /* a blank line stays */
                    p++;
                }
            }
        }
    }
    return o.len;
}

/*
 * A one-line status ("ODDJOB SWARM - WAVE 12 - 30 ENEMIES LEFT - 12345 PTS") too wide
 * for wrapwidth: its " - " parts joined on a line while they fit, a new line where one
 * does not, and a part wider than a line wrapped by its words. A message with its own
 * line breaks, or one that fits, goes through gevrTextFlow as it is.
 */
int gevrTextFlowStatus(const char *src, char *dst, int dstsize, int wrapwidth,
                       GevrTextWidthFn width, void *ctx)
{
    char joined[FLOW_LINE_MAX * 2];
    char line[FLOW_LINE_MAX];
    int jn = 0, ln = 0;
    const char *p = src;

    if (src == 0 || dst == 0 || dstsize <= 0)
    {
        if (dst != 0 && dstsize > 0) dst[0] = '\0';
        return 0;
    }
    for (const char *c = src; *c != '\0'; c++)
    {
        if (*c == '\n' && c[1] != '\0')
        {
            return gevrTextFlow(src, dst, dstsize, wrapwidth, width, ctx);
        }
    }
    line[0] = '\0';
    while (*p != '\0' && *p != '\n')
    {
        const char *e = p;
        int n, save = ln, i;

        while (*e != '\0' && *e != '\n' && !(e[0] == ' ' && e[1] == '-' && e[2] == ' '))
        {
            e++;
        }
        n = (int) (e - p);
        /* the part after the line so far, " - " between */
        if (ln > 0 && ln + 3 < FLOW_LINE_MAX - 1)
        {
            line[ln++] = ' '; line[ln++] = '-'; line[ln++] = ' ';
        }
        for (i = 0; i < n && ln < FLOW_LINE_MAX - 1; i++)
        {
            line[ln++] = p[i];
        }
        line[ln] = '\0';
        if (save > 0 && width(line, ctx) > wrapwidth)
        {
            /* close the line before this part; the part starts the next */
            for (i = 0; i < save && jn < (int) sizeof(joined) - 2; i++)
            {
                joined[jn++] = line[i];
            }
            if (jn < (int) sizeof(joined) - 1)
            {
                joined[jn++] = '\n';   /* a join full drops the rest's breaks: never past its end */
            }
            ln = 0;
            for (i = 0; i < n && ln < FLOW_LINE_MAX - 1; i++)
            {
                line[ln++] = p[i];
            }
            line[ln] = '\0';
        }
        p = *e == ' ' ? e + 3 : e;
    }
    for (int i = 0; i < ln && jn < (int) sizeof(joined) - 1; i++)
    {
        joined[jn++] = line[i];
    }
    if (*p == '\n' && jn < (int) sizeof(joined) - 1)
    {
        joined[jn++] = '\n';   /* a closing newline */
    }
    joined[jn] = '\0';
    return gevrTextFlow(joined, dst, dstsize, wrapwidth, width, ctx);
}
