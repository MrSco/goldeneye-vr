/* port/tests/test_patch.py: gevr_patch.c on files. usage: patch_native source patch target [maxMB] */
#include "gevr_patch.h"

#include <stdio.h>
#include <stdlib.h>

static unsigned char *readAll(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    unsigned char *buf;
    long n;

    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = (unsigned char *)malloc(n > 0 ? (size_t)n : 1);
    if (buf && n > 0 && fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    *len = n > 0 ? (size_t)n : 0;
    return buf;
}

int main(int argc, char **argv)
{
    size_t srcLen, patchLen, outLen;
    unsigned char *src, *patch, *out;
    char why[256] = "";
    int kind;
    FILE *f;

    if (argc < 4) {
        return 2;
    }
    src = readAll(argv[1], &srcLen);
    patch = readAll(argv[2], &patchLen);
    if (!src || !patch) {
        return 2;
    }
    out = gevrPatchApply(src, srcLen, patch, patchLen, (size_t)(argc > 4 ? atoi(argv[4]) : 64) << 20, &outLen, why,
                         sizeof(why));
    kind = gevrPatchKind(patch, patchLen);
    free(patch);
    free(src);
    if (!out) {
        printf("%s\n", why);
        return 1;
    }
    f = fopen(argv[3], "wb");
    if (!f || fwrite(out, 1, outLen, f) != outLen) {
        return 2;
    }
    fclose(f);
    printf("kind %d, %lu bytes\n", kind, (unsigned long)outLen);
    free(out);
    return 0;
}
