#ifndef ELF_H
#define ELF_H

#include <stdint.h>

int elf_validate(const uint8_t *, uint64_t);

#endif