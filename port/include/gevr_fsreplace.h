#pragma once

/*
 * One file over another, in one step: `from` takes the name `to`, replacing
 * the file there if there is one. 1 when it did; on failure both files are
 * as they were.
 *
 * Every save that writes a temporary file and moves it into place uses this,
 * not rename(): Windows' rename() refuses when `to` exists (EEXIST), and the
 * hand-made "remove(to), then rename" loses the old file whenever the second
 * step fails. On Windows it is MoveFileExW with MOVEFILE_REPLACE_EXISTING on
 * the UTF-8 paths, then MoveFileExA for a path in the ANSI code page (the one
 * fopen() reads); elsewhere it is rename(), which replaces already.
 *
 * Files only: MoveFileEx cannot put a folder over a folder.
 * port/tests/test_rename_class.py keeps bare rename() calls out of the saves.
 */

#ifdef __cplusplus
extern "C" {
#endif

int gevrFileReplace(const char *from, const char *to);

#ifdef __cplusplus
}
#endif
