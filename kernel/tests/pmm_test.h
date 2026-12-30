#ifndef PMM_TEST_H
#define PMM_TEST_H

enum pmm_test_result {
    PMM_TEST_SETUP_FAILED     = 100,
    PMM_TEST_CAPACITY_REACHED = 101,
    PMM_TEST_RECOVERY_FAILED  = 102
};

int pmm_test();
const char *pmm_test_error_desc(int err);

#endif