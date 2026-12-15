#include "kutil/string.h"

void memset(void *dest, int value, size_t size) {
    uint8_t *ptr = (uint8_t *) dest;
    uint8_t  val = (uint8_t)   value;

    for (size_t i = 0; i < size; i++)
        ptr[i] = val;
}

void memcpy(void *dest, const void *src, size_t size) {
    uint8_t *d = (uint8_t*)dest;
    const uint8_t *s = (const uint8_t*)src;

    for (size_t i = 0; i < size; i++) d[i] = s[i];
}

int memcmp(const void *p1, const void *p2, size_t size) {
    const char *c1 = (char *)p1;
    const char *c2 = (char *)p2;

    for (; size > 0; size--, c1++, c2++) {
        if (*c1 != *c2) return *c1 - *c2;
    }

    return 0;
}

int strcmp(const char *s1, const char *s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }

    return *(const unsigned char *)s1 - *(const unsigned char *)s2;
}