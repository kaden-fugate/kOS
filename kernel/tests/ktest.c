#include "ktest.h"

#include "drivers/serial.h"
#include "drivers/pic.h"
#include "drivers/pit.h"

#include "fs/initramfs.h"

#include "kernel/elf.h"
#include "kernel/task.h"

#include "kutil/consts.h"

#include "mm/pmm.h"
#include "mm/vmm.h"
#include "mm/heap.h"

#include "heap_stress.h"
#include "pmm_stress.h"
#include "vmm_stress.h"
#include "tss_test.h"
#include "user_mode_test.h"

uint8_t stall() {
    while( !(current == &boot_task && current->next == &boot_task) ) 
        asm volatile("sti; hlt");
    
    return 0;
}

void ktest_pre_mt(void (*p)(uint32_t, uint32_t)) {
    serial_print("Welcome to kOS.\n");

    uint64_t rip;
    asm volatile("lea 0(%%rip), %0" : "=r"(rip));

    uint64_t rsp;
    asm volatile("mov %%rsp, %0" : "=r"(rsp));

    serial_printf("[higher-half] kernel_main= %x \n", p);
    serial_printf("[higher-half] RIP= %x \n", rip);
    serial_printf("[higher-half] RSP= %x \n", rsp);
    
    // test idt is working (keep uncommented if you dont want things to break)
    // int x = 1 / 0;
    // serial_print("If you see this, IDT didn't work! :(\n");

    pmm_test();
    vmm_test();
    heap_test();
    initramfs_validate();
}

void pre_emption_test() {
    run_heap_test();
    stall();

    run_pmm_test();
    stall();

    run_vmm_test();
    stall();

    serial_print("[pre_emption_test]: done.\n");
}

void ktest_post_mt() {
    run_user_mode_test();
}

void ktest_elf() {
    int            rc   = OK;
    const uint8_t *data = NULL;
    uint64_t       size = 0;

    initramfs_list();
    rc = initramfs_find("./bin/hello", &data, &size);
    if (rc != OK) {
        serial_print("[ktest_elf] initramfs_find failed.\n");
        return;
    }
    
    elf_validate(data, size);
    elf_read(data, size);

    task *hello = NULL;
    rc = elf_spawn(data, size, &hello);
    if (rc != OK) {
        serial_printf("[elf_spawn] failed: %d\n", rc);
        return;
    }

    task_join(hello);
    task_reap(hello);

    serial_printf("[ktest_elf] hello exited and was reaped.\n");
}