#include "initramfs.h"

#include "drivers/serial.h"
#include "kernel/multiboot.h"
#include "kutil/string.h"

#define CPIO_HEADER_SIZE 110

#define STOP     1
#define CONTINUE 0
#define ERROR   -1
typedef struct __attribute__((packed)) {
    char magic[6];  // magic number (070701)
    char ino[8];
    char mode[8];   // file type + permissions
    char uid[8];
    char gid[8];
    char nlink[8];
    char mtime[8];
    char filesize[8]; // filesize in bytes
    char devmajor[8];
    char devminor[8];
    char rdevmajor[8];
    char rdevminor[8];
    char namesize[8]; // filename len + '\0'
    char check[8];
} cpio_newc_header;

typedef struct {
    const char    *name;
    const uint8_t *data;
    uint64_t       size;
    uint32_t       mode;
} initramfs_entry;

typedef struct {
    const char    *wanted_path;
    const uint8_t *data;
    uint64_t       size;
    uint32_t       mode;
    uint8_t        found;
} find_context;

typedef int (*visit_fn) (
    initramfs_entry *ent,
    void            *context
);

static const uint8_t *archive_base;
static uint64_t       archive_phys_start;
static uint64_t       archive_phys_end;

static int is_newc_header(const cpio_newc_header *header) {
    return !memcmp(header->magic, "070701", 6);
}

static uint64_t align4(const uint64_t value) {
    return (value + 3) & ~3ULL;
}

static uint64_t parse_hex8(const char str[8]) {
    uint64_t val = 0;

    for (uint8_t i = 0; i < 8; i++) {
        char c = str[i];
        uint8_t digit = 0;

        if (c >= '0' && c <= '9') 
            digit = c - '0';
        else if (c >= 'a' && c <= 'f')
            digit = (c - 'a') + 10;
        else
            return 0;
        
        val = (val << 4) | digit;
    }

    return val;
}

static int initramfs_walk(visit_fn visit, void *context) {
    const uint8_t *base   = archive_base;
    const uint64_t size   = initramfs_size();
    uint64_t       offset = 0;

    if (!base || !visit){
        return ERROR;
    }

    while (offset < size) {
        if (size - offset < 110)
            return ERROR;

        cpio_newc_header *header = (cpio_newc_header *)(base + offset);
        if (!is_newc_header(header)) {
            return ERROR;
        }
        
        uint32_t mode     = (uint32_t) parse_hex8(header->mode);
        uint64_t filesize = (uint64_t) parse_hex8(header->filesize);
        uint64_t namesize = (uint64_t) parse_hex8(header->namesize);

        if (!namesize){
            return ERROR;
        }
        
        uint64_t name_offset = offset + 110;
        uint64_t data_offset = align4(name_offset + namesize);
        uint64_t next_offset = align4(data_offset + filesize);

        if (name_offset > size || data_offset > size || next_offset > size){
            return ERROR;
        }
        
        const char    *name = base + name_offset;
        const uint8_t *data = base + data_offset;

        if (name[namesize - 1] != '\0'){
            return ERROR;
        }
        
        if (strcmp(name, "TRAILER!!!") == 0){
            return STOP;
        }
        
        initramfs_entry ent = {
            .name = name,
            .data = data,
            .size = filesize,
            .mode = mode
        };
        int result = visit(&ent, context);

        if (result == STOP || result == ERROR){
            return result;
        }
        
        offset = next_offset;
    }

    return ERROR;
}

static int list_visitor(initramfs_entry *ent, void *context) {
    serial_printf(
        "name:\t%s\nsize:\t%u\nmode:\t%x\n\n", 
        ent->name, ent->size, ent->mode
    );
    return CONTINUE;
}

static int find_visitor(initramfs_entry *ent, void *context) {
    if (!context)
        return ERROR;

    if (strcmp(ent->name, ((find_context *)context)->wanted_path) == 0){
        ((find_context *)context)->data  = ent->data;
        ((find_context *)context)->size  = ent->size;
        ((find_context *)context)->mode  = ent->mode;
        ((find_context *)context)->found = 1;
        return STOP;
    }

    return CONTINUE;
}

int initramfs_init(uint32_t mb_info_phys) {
    serial_printf("[initramfs] start.\n");
    const struct mb2_info *info = (const struct mb2_info *)PHYS_TO_VIRT(mb_info_phys);

    const uint8_t *end = (const uint8_t *)info + info->total_size;
    const struct mb2_tag *tag = (const struct mb2_tag *)(
        (const uint8_t *)info + sizeof(struct mb2_info)
    );

    archive_base       = NULL;
    archive_phys_start = 0;
    archive_phys_end   = 0;

    while ((const uint8_t *)tag < end && tag->type != MB2_TAG_END) {
        if (tag->type == MB2_TAG_MODULE) {
            const struct mb2_tag_module *module = (const struct mb2_tag_module *)tag;

            if (module->mod_start >= module->mod_end) {
                serial_print("[initramfs] invalid module range\n");
                return -1;
            }

            archive_phys_start = module->mod_start;
            archive_phys_end   = module->mod_end;
            archive_base       = PHYS_TO_VIRT(archive_phys_start);

            serial_printf(
                "[initramfs] loaded: phys=[%x, %x), size=%u bytes\n",
                archive_phys_start,
                archive_phys_end,
                initramfs_size()
            );
            return 0;
        }

        tag = mb2_next_tag(tag);
    }

    serial_printf("[initramfs] no module found.\n");
    return -1;
}

uint64_t initramfs_phys_start() { 
    return archive_phys_start; 
}

uint64_t initramfs_phys_end() { 
    return archive_phys_end; 
}

const uint8_t *initramfs_base() {
    return archive_base;
}

uint64_t initramfs_size() {
    return archive_phys_end - archive_phys_start;
}

int initramfs_validate() {
    if (archive_base == NULL) {
        serial_print("[initramfs_validate]: archive_base NULL!\n");
        return -1;
    }
    else if (initramfs_size() < 110) {
        serial_printf("[initramfs_validate]: initramfs size < 110! (%u)\n", 
            initramfs_size());
        return -1;
    }

    char first_6[7] = {0};
    memcpy(first_6, archive_base, 6);

    if (memcmp(first_6, "070701", 6) != 0) {
        serial_printf("[initramfs_validate]: first 6 bytes are not 070701! (%s)\n", 
            first_6);
        return -1;
    }

    serial_printf("[initramfs_validate]: archive base=[%x], size=[%u], "
        "first 6 bytes=[%s].\n", archive_base, initramfs_size(), first_6);

    return 0;
}

int initramfs_list() {
    return initramfs_walk(list_visitor, NULL) == STOP ? 0 : 1;
}

int initramfs_find(const char *path, const uint8_t **data_out, uint64_t *size_out) {
    if (!path || !data_out || !size_out) return ERROR;

    find_context context = {
        .wanted_path = path,
        .found       = 0
    };

    int result = initramfs_walk(find_visitor, &context);

    if (result == ERROR || !context.found)
        return ERROR;
    
    *data_out = context.data;
    *size_out = context.size;
    return STOP;
}