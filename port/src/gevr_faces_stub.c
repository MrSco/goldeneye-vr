/*
 * STUB, to be deleted when the face library merges (owner, 2026-12-05: up to ten
 * saved faces). The library (gevr_photo.h) owns these four calls; the bots in a
 * saved face (net_core.c netBotWearFace, the bot pickers) use only them. Until it
 * lands, this reads the library's own records as it keeps them: goldeneye-vr.ini's
 * Face<i>Name (empty: the slot is free), Face<i>Chr, Face<i>Outfit, Face<i>Head,
 * and $S/photos/face<i>.png, the face's 256 x 128 cut. The ini is read once, as the
 * program starts (else at the first ask): the settings' first save rewrites the
 * file without these keys.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <PR/ultratypes.h>
#include "fs.h"

#define GEVR_FACES_STUB 10   /* GEVR_FACES */

static struct {
    char name[32];
    s32 chr, outfit, head;
} s_face[GEVR_FACES_STUB];
static s32 s_faceRead;

static void faceRead(void)
{
    FILE *f;
    char line[256];

    if (s_faceRead) return;
    f = fopen("goldeneye-vr.ini", "r");
    if (!f) return;
    s_faceRead = 1;
    while (fgets(line, sizeof(line), f))
    {
        s32 i;
        char key[16];
        const char *eq;

        if (strncmp(line, "Face", 4) != 0) continue;
        i = (s32)strtol(line + 4, NULL, 10);
        if (i < 0 || i >= GEVR_FACES_STUB || line[4] < '0' || line[4] > '9') continue;
        eq = strchr(line, '=');
        if (!eq) continue;
        snprintf(key, sizeof(key), "%.*s", (int)(eq - line), line);
        if (!strcmp(key + 5, "Name"))
        {
            snprintf(s_face[i].name, sizeof(s_face[i].name), "%s", eq + 1);
            s_face[i].name[strcspn(s_face[i].name, "\r\n")] = '\0';
        }
        else if (!strcmp(key + 5, "Chr")) s_face[i].chr = atoi(eq + 1);
        else if (!strcmp(key + 5, "Outfit")) s_face[i].outfit = atoi(eq + 1);
        else if (!strcmp(key + 5, "Head")) s_face[i].head = atoi(eq + 1);
    }
    fclose(f);
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((constructor)) static void faceReadEarly(void)
{
    faceRead();
}
#endif

s32 gevrFaceUsed(s32 face)
{
    if (face < 0 || face >= GEVR_FACES_STUB) return 0;
    faceRead();
    return s_face[face].name[0] != '\0';
}

const char *gevrFaceName(s32 face)
{
    return gevrFaceUsed(face) ? s_face[face].name : "";
}

s32 gevrFaceLook(s32 face, s32 *chr, s32 *outfit, s32 *head)
{
    if (!gevrFaceUsed(face)) return 0;
    *chr = s_face[face].chr;
    *outfit = s_face[face].outfit;
    *head = s_face[face].head;
    return 1;
}

s32 gevrFacePath(s32 face, char *out, s32 size)
{
    char rel[32];
    FILE *f;

    if (size > 0) out[0] = '\0';
    if (!gevrFaceUsed(face) || size <= 0) return 0;
    snprintf(rel, sizeof(rel), "$S/photos/face%d.png", (int)face);
    snprintf(out, (size_t)size, "%s", fsFullPath(rel));
    f = fopen(out, "rb");
    if (!f)
    {
        out[0] = '\0';
        return 0;
    }
    fclose(f);
    return 1;
}
