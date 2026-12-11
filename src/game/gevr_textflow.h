#ifndef GEVR_TEXTFLOW_H
#define GEVR_TEXTFLOW_H

/*
 * Wrap a message into a narrower width the way the cartridge lays out its own
 * dialogue (#392): "Valentin: Now I must leave - the guards\n           are out
 * in force..." is one paragraph whose later lines hang under the text after the
 * speaker's name. A source line that starts with spaces continues the paragraph
 * above it when it has the paragraph's hanging indent (or sets it). A paragraph whose
 * lines all fit is left as it is; otherwise its words are reflowed across
 * those lines, and every line made by the wrap gets the
 * hanging indent, so nothing lands back at the left margin. A line with no
 * leading spaces starts a new paragraph. A trailing newline is kept.
 *
 * width(line, ctx) gives a line's width in the font's units, leading spaces
 * included. A word wider than wrapwidth gets a line to itself. dst is always
 * terminated; returns the length written.
 */
typedef int (*GevrTextWidthFn)(const char *line, void *ctx);

int gevrTextFlow(const char *src, char *dst, int dstsize, int wrapwidth,
                 GevrTextWidthFn width, void *ctx);

/* A one-line status too wide for wrapwidth broken between its " - " parts, joined while
 * they fit, and by words within a part too wide (the bottom line, bondview2.c). */
int gevrTextFlowStatus(const char *src, char *dst, int dstsize, int wrapwidth,
                       GevrTextWidthFn width, void *ctx);

#endif
