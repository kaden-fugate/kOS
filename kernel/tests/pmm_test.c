#include "pmm_test.h"

#include "drivers/serial.h"
#include "kutil/consts.h"
#include "mm/pmm.h"

const uint8_t FREE_LIST_ORDER = 9;
const uint8_t ALLOC_ORDER     = 0;

const char *pmm_test_error_desc(int err) {
    switch (err) {
        case PMM_TEST_SETUP_FAILED:
            return "Could not allocate memory for free-list.";
        case PMM_TEST_CAPACITY_REACHED:
            return "Could not fit physical addresses of allocated pages into the free-list.";
        case PMM_TEST_RECOVERY_FAILED:
            return "Initial free bytes does not match final free bytes.";
        default:
            return "Unknown error code.";
    }
}

int pmm_test() {
    uint64_t init_free    = pmm_free_bytes();
    uint64_t phys_list    = pmm_alloc(FREE_LIST_ORDER);
    
    if (phys_list == 0)
        return PMM_TEST_SETUP_FAILED;

    uint64_t *p_free_list = PHYS_TO_VIRT(phys_list);
    serial_printf(
        "[pmm_test] free list initialized:\n"
        "[pmm_test]    physical: %x\n[pmm_test]    virtual:  %x\n", 
        phys_list, p_free_list
    );
        
    const uint64_t capacity = (PAGE_SIZE << FREE_LIST_ORDER) / sizeof(uint64_t);
    uint64_t count = 0;
    int exhausted  = false;
    
    while (count < capacity) {
        uint64_t phys = pmm_alloc(ALLOC_ORDER);
        if (phys == 0) {
            exhausted = true;
            break;
        }

        p_free_list[count++] = phys;
    }

    if (!exhausted) {
        serial_printf(
            "[pmm_test] capacity reached:\n"
            "[pmm_test]    allocated: %u pages\n[pmm_test]    capacity:  %u pages",
            count, capacity
        );
    }

    serial_printf(
        "[pmm_test] all memory allocated:\n"
        "[pmm_test]    initial:   %u bytes\n"
        "[pmm_test]    allocated: %u bytes (%u pages)\n", 
        init_free,
        (PAGE_SIZE << ALLOC_ORDER) * count + (PAGE_SIZE << FREE_LIST_ORDER), 
        count + (1ULL << FREE_LIST_ORDER)
    );

    for (uint64_t j = 0; j < count; j++)
        pmm_free(p_free_list[j], ALLOC_ORDER);

    pmm_free(phys_list, FREE_LIST_ORDER);

    uint64_t final_free = pmm_free_bytes();
    uint64_t errors     = pmm_check();
    if (init_free == (uint64_t) - 1 || init_free != final_free) {
        serial_printf(
            "[pmm_test] failed to free all memory:\n"
            "[pmm_test]    initial: %u bytes\n[pmm_test]    final:   %u bytes\n",
            init_free, final_free
        );

        return PMM_TEST_RECOVERY_FAILED;
    }

    if (errors != 0) {
        serial_printf("[pmm_test] pmm_check() failed:\n[pmm_test]    errors: %u\n", 
            errors);
        return PMM_TEST_RECOVERY_FAILED;
    }

    serial_print("[pmm_test] all memory freed.\n");
    return exhausted ?  OK : PMM_TEST_CAPACITY_REACHED;
}