#ifndef STRING_H
#define STRING_H

#include <stdint.h>
#include <stddef.h>

void memset(void*, int, size_t);
void memcpy(void*, const void*, size_t);
int memcmp(const void *, const void *, size_t);
int strcmp(const char *, const char *);

#endif