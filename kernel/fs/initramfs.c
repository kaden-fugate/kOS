#include "initramfs.h"

#include "drivers/serial.h"
#include "kernel/multiboot.h"
#include "kutil/string.h"

static const uint8_t *archive_base;
static uint64_t archive_phys_start;
static uint64_t archive_phys_end;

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

    char first_6[7]  = {0};
    char expected[7] = "070701\0";
    memcpy(first_6, archive_base, 6);

    if (memcmp(first_6, expected, 6) != 0) {
        serial_printf("[initramfs_validate]: first 6 bytes are not 070701! (%s)\n", 
            first_6);
        return -1;
    }

    serial_printf("[initramfs_validate]: archive base=[%x], size=[%u], "
        "first 6 bytes=[%s].\n", archive_base, initramfs_size(), first_6);

    return 0;
}