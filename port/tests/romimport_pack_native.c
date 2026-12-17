/* Run the same FILE-based entry point used by desktop and Android pickers. */
#define main binder_main
#include "romcampaign_native.c"
#undef main
#include "gevr_romhack.h"
/* Test fixture stages into its private temporary directory. */
int gevrRomImportReplace(const char *from, const char *to) {
    remove(to);
    return rename(from, to) == 0;
}
int main(int argc, char **argv)
{
    char why[512] = {0};
    FILE *f = argc == 2 ? fopen(argv[1], "rb") : NULL;
    if (!f) return 2;
    int rc = gevrRomHackImport(f, argv[1], "ge.z64", ".", why, sizeof(why));
    fclose(f);
    puts(why);
    return rc ? 1 : 0;
}
