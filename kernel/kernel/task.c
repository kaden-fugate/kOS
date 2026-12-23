#include "task.h"
#include "cpu.h"
#include "tss.h"

#include "drivers/serial.h"
#include "kernel/user_mode.h"
#include "kutil/consts.h"
#include "mm/heap.h"
#include "mm/pmm.h"
#include "mm/vmm.h"

task boot_task;
task *current;
task *task_b;

extern void switch_context(uint64_t*, uint64_t);
extern uint8_t kernel_stack_top[];

task *task_create(void (*entry)(void)) {
    task *t = kmalloc(sizeof(task));
    if (!t)
        return NULL;

    t->stk_base = kmalloc(TASK_STACK_SIZE);
    if (!t->stk_base) { 
        kfree(t); 
        return NULL; 
    }

    uint64_t top  = (uint64_t)(t->stk_base + TASK_STACK_SIZE) & ~0xFULL;
    t->kstack_top = top;
    uint64_t *sp  = (uint64_t*)top;

    *(--sp) = (uint64_t)task_exit;  // function to execute on task completion
    *(--sp) = (uint64_t)entry;      // entry point of the new task
    *(--sp) = 0;                    // rbp
    *(--sp) = 0;                    // rbx
    *(--sp) = 0;                    // r12
    *(--sp) = 0;                    // r13
    *(--sp) = 0;                    // r14
    *(--sp) = 0;                    // r15

    t->rsp   = (uint64_t)sp;
    t->next  = NULL;
    t->state = TASK_READY;

    t->pml4                 = k_pml4;
    t->pml4_phys            = boot_task.pml4_phys;
    t->user_rip             = 0;
    t->user_rsp             = 0;
    t->owns_user_addr_space = false;
    t->user_page_count      = 0;

    return t;
}

void schedule() {
    task *prev = current;
    task *next = prev->next;

    if (!next || next == prev) 
        return;

    current = next;

    if (next->pml4_phys != prev->pml4_phys)
        write_cr3(next->pml4_phys);

    tss_set_rsp0(next->kstack_top);
    switch_context(&prev->rsp, next->rsp);
}

void task_init() {
    boot_task.next       = &boot_task;
    boot_task.state      = TASK_RUNNING;
    boot_task.kstack_top = (uint64_t)kernel_stack_top;
    boot_task.stk_base   = NULL;
    boot_task.pml4       = k_pml4;
    boot_task.pml4_phys  = read_cr3() & PTE_ADDR_MASK;
    boot_task.rsp        = 0;

    current = &boot_task;
    serial_printf("boot kstack_top=%x\n", boot_task.kstack_top);
}

void task_add(task *t) {
    uint64_t f = irq_save();
    t->next = current->next;
    current->next = t;
    irq_restore(f);
}

static task *task_remove(task *t) {
    task *prev = t;
    while (prev->next != t) 
        prev = prev->next;

    task *next = t->next;
    prev->next = next;
    t->next = NULL;

    return next;
}

__attribute__((noreturn))
void task_exit() {
    irq_save();

    task *dead = current;
    task *next = task_remove(dead);

    dead->state = TASK_DEAD;
    current = next;
    write_cr3(next->pml4_phys);

    tss_set_rsp0(next->kstack_top);
    switch_context(&dead->rsp, next->rsp);

    for (;;) { 
        asm volatile("cli");
        asm volatile("hlt");
    }
}

void task_join(task *t) {
    while(t->state != TASK_DEAD) 
        asm volatile("hlt");
}

void task_reap(task *t) {
    if (t == NULL || t == &boot_task)
        return;

    if (t->owns_user_addr_space) {
        for (uint16_t i = 0; i < t->user_page_count; i++) {
            vmm_unmap(t->pml4, t->user_pages[i].virt);
            pmm_free(t->user_pages[i].phys, 0);
        }

        pmm_free(t->pml4_phys, 0);
    }

    kfree(t->stk_base);
    kfree(t);
}

__attribute__((noreturn))
void user_task_entry(void) {
    enter_user(current->user_rip, current->user_rsp);

    /* enter_user should never return. */
    __builtin_unreachable();
}