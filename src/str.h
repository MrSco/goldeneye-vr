#ifndef _STR_H_
#define _STR_H_

#include <ultra64.h>
/*#include <stddef.h>*/

/* The names in parentheses: a C library that makes them function-like macros
 * (Apple's fortified string.h: strcpy is __builtin___strcpy_chk) leaves these
 * declarations alone whatever came first (net_game.h's rules headers bring
 * string.h ahead of this in bondview.c; test_str_header.py) */
char *(strcpy)(char *dst, const char *src);
char *(strncpy)(char *dst, const char *src, size_t n);
char *(strcat)(char *dst, const char *src);
int (strcmp)(const char* str1, const char* str2);
int (strncmp)(const char *str1, const char *str2, size_t n);
long int (strtol)(const char *str, char **endptr, int base);

#endif
