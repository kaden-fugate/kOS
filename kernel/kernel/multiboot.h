#ifndef MULTIBOOT_H
#define MULTIBOOT_H

#include <stdint.h>

struct mb2_info {
    uint32_t total_size;
    uint32_t reserved;
} __attribute__((packed));

/* ------------------------------------------------------------------------- *\
|                                                                             |
| struct name: mb_tag                                                         |
| description: mirrors the exact layout for a multiboot2 tag. these tags will |
|              tell us the type of multiboot flag we're looking at (0 =       |
|              terminator [stop], 6 = usable memory [we like this], anything  |
|              else is currently unused).                                     |
| layout:                                                                     |
|   bits 00-31: type of tag                                                   |
|   bits 32-63: size of the given tag (used to skip to next tag)              |
\* ------------------------------------------------------------------------- */
struct mb2_tag {
    uint32_t type;
    uint32_t size;
} __attribute__((packed));

struct mb2_tag_module {
    uint32_t type;
    uint32_t size;
    uint32_t mod_start;
    uint32_t mod_end;
    char     cmdline[];
} __attribute__((packed));

#define MB2_TAG_END         0
#define MB2_TAG_MODULE      3
#define MB2_TAG_FRAMEBUFFER 8

static inline uint64_t mb2_align8(uint64_t value) {
    return (value + 7ULL) & ~7ULL;
}

static inline const struct mb2_tag *
mb2_next_tag(const struct mb2_tag *tag) {
    return (const struct mb2_tag *)mb2_align8(
        (uint64_t)tag + tag->size
    );
}


#endif