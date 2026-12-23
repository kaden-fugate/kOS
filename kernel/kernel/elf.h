#ifndef ELF_H
#define ELF_H

#include <stdint.h>
#include "kernel/task.h"

int elf_validate(const uint8_t*, uint64_t);
int elf_spawn(const uint8_t*, uint64_t, task**);
int elf_read(const uint8_t*, uint64_t);

#endif