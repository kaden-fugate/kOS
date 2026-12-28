#ifndef TASK_H
#define TASK_H

#include <stdint.h>

#include "mm/heap.h"

#define TASK_STACK_SIZE     16384
#define TASK_MAX_USER_PAGES 160

enum task_state { TASK_READY, TASK_RUNNING, TASK_DEAD };

typedef struct {
    uint64_t phys;
    uint64_t virt;
} task_user_page;

typedef struct task {
    // general task members
    uint64_t                 rsp;        // saved stack ptr
    uint64_t                *pml4;       // current pml4
    uint64_t                 pml4_phys;  // phys addr of current pml4
    uint8_t                 *stk_base;   // base of the stack
    uint64_t                 kstack_top; // top of this tasks kernel stack
    struct task             *next;       // next task to run
    volatile enum task_state state;      // task state

    // only relevant for tasks created from ELF executables
    uint64_t user_rip;
    uint64_t user_rsp;

    // kernel tasks use pml4 but do not own it. elf tasks pml4 and addr space
    uint8_t        owns_user_addr_space;
    task_user_page user_pages[TASK_MAX_USER_PAGES];
    uint16_t       user_page_count;

} task;

extern task boot_task;
extern task *current;

task *task_create(void (*)(void));
void schedule();
void task_init();
void task_add(task*);
__attribute__((noreturn))
void task_exit();
void task_join(task*);
void task_reap(task*);

// scheduler entry function for an ELF created user process
__attribute__((noreturn))
void user_task_entry(void);

#endif