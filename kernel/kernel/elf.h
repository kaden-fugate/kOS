#ifndef ELF_H
#define ELF_H

#include <stdint.h>
#include "kernel/task.h"

// errors
enum elf_error {
    // general parsing / caller errors.
    ELF_ERR_INVALID_ARG            = 100,
    ELF_ERR_IMAGE_TOO_SMALL        = 101,

    // ELF64 main-header errors. */
    ELF_ERR_EHDR_SIZE              = 110,
    ELF_ERR_IDENT_MAGIC            = 111,
    ELF_ERR_IDENT_CLASS            = 112,
    ELF_ERR_IDENT_DATA             = 113,
    ELF_ERR_IDENT_VERSION          = 114,
    ELF_ERR_IDENT_OSABI            = 115,
    ELF_ERR_IDENT_ABI_VERSION      = 116,
    ELF_ERR_IDENT_PADDING          = 117,
    ELF_ERR_EHDR_TYPE              = 118,
    ELF_ERR_EHDR_MACHINE           = 119,
    ELF_ERR_EHDR_VERSION           = 120,

    // program-header table errors.
    ELF_ERR_PHDR_ENTRY_SIZE        = 130,
    ELF_ERR_PHDR_TABLE_RANGE       = 131,

    // PT_LOAD segment errors.
    ELF_ERR_SEG_FILE_SIZE          = 140,
    ELF_ERR_SEG_FILE_RANGE         = 141,
    ELF_ERR_SEG_EMPTY              = 142,
    ELF_ERR_SEG_VADDR_LOW          = 143,
    ELF_ERR_SEG_VADDR_RANGE        = 144,
    ELF_ERR_SEG_PAGE_OFFSET        = 145,
    ELF_ERR_SEG_WX                 = 146,
    ELF_ERR_SEG_OVERLAP            = 147,
    ELF_ERR_SEG_PAGE_OVERLAP       = 148,

    // program validation errors.
    ELF_ERR_NO_LOAD_SEGMENT        = 150,
    ELF_ERR_ENTRY_NOT_EXEC         = 151,

    // address-space creation.
    ELF_ERR_SPAWN_PML4_ALLOC       = 200,

    // PT_LOAD page allocation / mapping.
    ELF_ERR_SPAWN_SEG_PAGE_ALLOC   = 210,
    ELF_ERR_SPAWN_SEG_MAP          = 211,
    ELF_ERR_SPAWN_TOO_MANY_PAGES   = 212,

    // user stack creation.
    ELF_ERR_SPAWN_STACK_PAGE_ALLOC = 220,
    ELF_ERR_SPAWN_STACK_MAP        = 221,

    // scheduler task creation.
    ELF_ERR_SPAWN_TASK_ALLOC       = 230,

    // internal cleanup / bookkeeping.
    ELF_ERR_SPAWN_CLEANUP          = 240
};

int elf_validate(const uint8_t*, uint64_t);
int elf_spawn(const uint8_t*, uint64_t, task**);
int elf_read(const uint8_t*, uint64_t);

#endif