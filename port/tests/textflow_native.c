/* The top message's hanging-indent wrap (src/game/gevr_textflow.c, #392). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gevr_textflow.h"

/* a stand-in for Zurich: 5 per space as textMeasure counts it, 7 per glyph */
static int fakeWidth(const char *line, void *ctx)
{
    int w = 0, best = 0;
    (void)ctx;
    for (; *line; line++)
    {
        if (*line == '\n') { if (w > best) best = w; w = 0; }
        else w += *line == ' ' ? 5 : 7;
    }
    return w > best ? w : best;
}

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* The words of s, in order, joined by one space. */
static void words(const char *s, char *out)
{
    int n = 0;
    while (*s)
    {
        while (*s == ' ' || *s == '\n') s++;
        if (!*s) break;
        if (n) out[n++] = ' ';
        while (*s && *s != ' ' && *s != '\n') out[n++] = *s++;
    }
    out[n] = '\0';
}

static int lead(const char *s)
{
    int n = 0;
    while (s[n] == ' ') n++;
    return n;
}

/*
 * The class: any cartridge-style message (first line flush left, later lines
 * hanging under the speaker's name) wrapped into any width keeps its words in
 * order, never leaves a line at the margin after the first, and fits.
 */
static void checkHanging(const char *src, int width, int hang)
{
    char out[1024], a[1024], b[1024], line[256];
    const char *p;
    int lineno = 0;

    gevrTextFlow(src, out, sizeof out, width, fakeWidth, NULL);
    words(src, a);
    words(out, b);
    CHECK(strcmp(a, b) == 0, "width %d: words changed\n  in:  %s\n  out: %s", width, a, b);
    CHECK(out[strlen(out) - 1] == '\n', "width %d: the closing newline was lost", width);

    for (p = out; *p; lineno++)
    {
        const char *e = strchr(p, '\n');
        int n = e ? (int)(e - p) : (int)strlen(p);
        memcpy(line, p, n);
        line[n] = '\0';
        if (lineno == 0)
            CHECK(lead(line) == 0, "width %d: the first line moved", width);
        else
            CHECK(lead(line) == hang, "width %d: line %d hangs %d, not %d: \"%s\"\n%s", width, lineno, lead(line), hang, line, out);
        if (strchr(line + lead(line), ' ') != NULL)   /* more than one word */
            CHECK(fakeWidth(line, NULL) <= width, "width %d: line %d is %d wide: \"%s\"", width, lineno, fakeWidth(line, NULL), line);
        p += n + (e ? 1 : 0);
    }
}

int main(void)
{
    /* the cartridge's own lines (Statue LstatE.c, Bond in the same file) */
    static const char *dialogue[] = {
        "Valentin: Now I must leave - the guards\n           are out in force and I fear they\n           may mistake me for a spy!\n",
        "Valentin: Janus will meet you by Lenin's\n           statue. Beware him, he's a Lienz\n           Cossack traitor.\n",
        "Bond: With an ex-KGB agent meeting\n        an MI6 operative in the middle\n        of St. Petersburg?\n",
        "Valentin: Good evening, Mr. Bond.\n           These are strange times...\n",
    };
    static const int hang[] = { 11, 11, 8, 11 };
    char out[1024];
    unsigned i;
    int w;

    for (i = 0; i < sizeof dialogue / sizeof *dialogue; i++)
        for (w = 120; w <= 400; w += 7)
            checkHanging(dialogue[i], w, hang[i]);

    /* #392's screen: the dash stays, "they" is not left alone at the margin */
    gevrTextFlow(dialogue[0], out, sizeof out, 240, fakeWidth, NULL);
    CHECK(strstr(out, "leave - the") != NULL, "the dialogue was split at its dash:\n%s", out);
    CHECK(strstr(out, "\nthey") == NULL, "\"they\" went back to the margin:\n%s", out);

    /* wide enough: the cartridge's layout, untouched */
    gevrTextFlow(dialogue[0], out, sizeof out, 1000, fakeWidth, NULL);
    CHECK(strcmp(out, dialogue[0]) == 0, "a message that fits was changed:\n%s", out);

    /* flush-left lines are separate paragraphs (the status split: "WARMUP 1:45" / "HOST CAN START EARLY") */
    gevrTextFlow("WARMUP 1:45\nHOST CAN START EARLY", out, sizeof out, 100, fakeWidth, NULL);
    CHECK(strcmp(out, "WARMUP 1:45\nHOST CAN START\nEARLY") == 0, "status lines: \"%s\"", out);

    /* a blank line stays a blank line */
    gevrTextFlow("A B\n\nC D\n", out, sizeof out, 1000, fakeWidth, NULL);
    CHECK(strcmp(out, "A B\n\nC D\n") == 0, "blank line: \"%s\"", out);

    /* a word wider than the width gets a line of its own and nothing overruns dst */
    gevrTextFlow("Valentin: Supercalifragilisticexpialidocious yes\n           no\n", out, 40, 60, fakeWidth, NULL);
    CHECK(strlen(out) == 39, "dst overrun or short: %u \"%s\"", (unsigned)strlen(out), out);

    /* The bottom line (bondview2.c): a Horde status wider than the view breaks between its
     * " - " parts, joined while they fit, never cut off at the edge (owner 2026-12-10: the buy
     * prompt read "... - NEED" with the rest past it). 260: a 320-wide view less its margins. */
    {
        static const char *status[] = {
            "ODDJOB SWARM - WAVE 12 - 30 ENEMIES LEFT - 12345 PTS",
            "HORDE OVER - 12 WAVES - 345 KILLS - 12345 PTS",
            "WALL BUY: AR33 ASSAULT RIFLE [1800 PTS] (500 PTS) - NEED 1300 MORE PTS",
        };
        for (unsigned i = 0; i < sizeof status / sizeof status[0]; i++)
        {
            char want[256], got[256];
            const char *l;
            CHECK(fakeWidth(status[i], NULL) > 260, "status %u fits already", i);
            gevrTextFlowStatus(status[i], out, sizeof out, 260, fakeWidth, NULL);
            /* every word, in order (the dash at a break goes); each line fits */
            words(status[i], want);
            words(out, got);
            {
                char *d;
                while ((d = strstr(want, " - ")) != NULL) memmove(d, d + 2, strlen(d + 2) + 1);
                while ((d = strstr(got, " - ")) != NULL) memmove(d, d + 2, strlen(d + 2) + 1);
                CHECK(strcmp(want, got) == 0, "words lost: \"%s\" from \"%s\"", out, status[i]);
            }
            CHECK(strchr(out, '\n') != NULL, "status %u not broken: \"%s\"", i, out);
            for (l = out; l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL)
            {
                char one[256];
                int n = 0;
                while (l[n] && l[n] != '\n') { one[n] = l[n]; n++; }
                one[n] = '\0';
                CHECK(fakeWidth(one, NULL) <= 260, "line too wide: \"%s\"", one);
                CHECK(n > 0 && one[0] != '-' && one[n - 1] != '-', "a dash left at a line's end: \"%s\"", one);
            }
        }
        gevrTextFlowStatus(status[0], out, sizeof out, 260, fakeWidth, NULL);
        CHECK(strcmp(out, "ODDJOB SWARM - WAVE 12\n30 ENEMIES LEFT - 12345 PTS") == 0, "swarm: \"%s\"", out);
        gevrTextFlowStatus(status[2], out, sizeof out, 260, fakeWidth, NULL);
        /* a part too wide wraps by its words; the reason after it keeps a line of its own */
        CHECK(strcmp(out, "WALL BUY: AR33 ASSAULT RIFLE [1800\nPTS] (500 PTS)\nNEED 1300 MORE PTS") == 0, "buy: \"%s\"", out);
        /* a short one stands */
        gevrTextFlowStatus("WAVE 1 IN 3 - 500 PTS", out, sizeof out, 260, fakeWidth, NULL);
        CHECK(strcmp(out, "WAVE 1 IN 3 - 500 PTS") == 0, "short: \"%s\"", out);
        {
            /* a status longer than the join's 512 bytes, every part a line of its own: the
             * line breaks past the join's end are dropped, not written past it (the build's
             * stack protector would stop the run) */
            static char longer[64 * 40];
            static char big[8192];
            int n = 0, parts;
            for (parts = 0; parts < 60; parts++)
                n += snprintf(longer + n, sizeof longer - n, "%sABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", parts ? " - " : "");
            gevrTextFlowStatus(longer, big, sizeof big, 260, fakeWidth, NULL);
            CHECK(strncmp(big, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789\nABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789\n", 74) == 0,
                  "long: \"%.80s\"", big);
            CHECK(strlen(big) < 600, "long: %u bytes from a 512-byte join", (unsigned)strlen(big));
        }
    }

    if (failures)
    {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("textflow: ok\n");
    return 0;
}
