#ifndef USER_SYSCALL_H
#define USER_SYSCALL_H

#include <stdint.h>

#define SYS_WRITE 1
#define SYS_EXIT  2

static inline uint64_t sys_write(const char *buffer, uint64_t length) {
    uint64_t result = SYS_WRITE;

    asm volatile(
        "int $0x80"
        : "+a"(result)
        : "D"(buffer), "S"(length)
        : "memory"
    );

    return result;
}

#endif