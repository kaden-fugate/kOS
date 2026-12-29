#include "task.h"
#include "cpu.h"
#include "tss.h"

#include "kernel/user_mode.h"
#include "kutil/consts.h"
#include "mm/heap.h"
#include "mm/pmm.h"
#include "mm/vmm.h"

task boot_task;
task *current;

extern void switch_context(uint64_t*, uint64_t);
extern uint8_t kernel_stack_top[];

// wrap the running kernel in boot_task and start a one-task circular queue. the cpu is
// already using the boot stack. the first switch away saves its kernel stack position in
// boot_task.rsp
void task_init() {
    boot_task.next       = &boot_task;
    boot_task.state      = TASK_RUNNING;
    boot_task.kstack_top = (uint64_t)kernel_stack_top;
    boot_task.stk_base   = NULL;
    boot_task.pml4       = k_pml4;
    boot_task.pml4_phys  = read_cr3() & PTE_ADDR_MASK;
    boot_task.rsp        = 0;

    current = &boot_task;
}

// create a task off the run queue. the caller finishes configuring it before task_add()
// makes it runnable. return NULL on allocation failure.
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

    // build the stack frame that switch_context() expects. the first switch pops r15
    // through rbp, then ret jumps to entry. if entry returns, its return address leads
    // to task_exit().
    *(--sp) = (uint64_t)task_exit;  // task exit to execute on task completion
    *(--sp) = (uint64_t)entry;      // entry point of the new task
    *(--sp) = 0;                    // rbp
    *(--sp) = 0;                    // rbx
    *(--sp) = 0;                    // r12
    *(--sp) = 0;                    // r13
    *(--sp) = 0;                    // r14
    *(--sp) = 0;                    // r15

    t->rsp   = (uint64_t)sp;        // stack pointer with registers + entry + exit loaded
    t->next  = NULL;                // task_add() will initialize this value
    t->state = TASK_READY;          // task is ready to run

    // kernel tasks share the kernel pml4 by default. the ELF loader supplies a private
    // address space and user entry values before queueing an ELF task.
    t->pml4                 = k_pml4;
    t->pml4_phys            = boot_task.pml4_phys;
    t->user_rip             = 0;
    t->user_rsp             = 0;
    t->owns_user_addr_space = false;
    t->user_page_count      = 0;

    return t;
}

// called with interrupts disabled. select the next task in the circular queue. shared
// kernel mappings keep the outgoing stack accessible after the cr3 change, until
// switch_context() loads the incoming stack.
void schedule() {
    task *prev = current;
    task *next = prev->next;

    if (!next || next == prev) 
        return;

    if (next->pml4_phys != prev->pml4_phys)
        write_cr3(next->pml4_phys);

    // rsp0 is for the next entry from ring 3. the immediate switch uses next->rsp to
    // resume a saved kernel context or start a new task.
    tss_set_rsp0(next->kstack_top);

    // switch from task A to task B, update each tasks state and switch current
    prev->state = TASK_READY;
    next->state = TASK_RUNNING;
    current     = next;
    switch_context(&prev->rsp, next->rsp);
}

// insert a fully initialized task immediately after current. keep interrupts disabled
// across both link updates so the timer sees a consistent queue.
void task_add(task *t) {
    uint64_t f = irq_save();
    t->next = current->next;
    current->next = t;
    irq_restore(f);
}

// unlink a task already in the circular queue and retrun its successor. the caller must
// disable interrupts and leave another task runable.
static task *task_remove(task *t) {
    task *prev = t;
    while (prev->next != t) 
        prev = prev->next;

    task *next = t->next;
    prev->next = next;
    t->next = NULL;

    return next;
}

// remove the current task from the queue and switch to its successor. the exiting task
// still uses its kernel stack until switch_context() changes rsp. another task must
// reclaim it afterward.
__attribute__((noreturn))
void task_exit() {
    irq_save();

    task *dead = current;
    task *next = task_remove(dead);

    dead->state = TASK_DEAD;
    write_cr3(next->pml4_phys);

    tss_set_rsp0(next->kstack_top);

    next->state = TASK_RUNNING;
    current     = next;
    switch_context(&dead->rsp, next->rsp);

    for (;;) { 
        asm volatile("cli");
        asm volatile("hlt");
    }
}

// wait for the target to reach TASK_DEAD. the caller must keep the task record valid and
// allow interrupts to wake the cpu from hlt.
void task_join(task *t) {
    while(t->state != TASK_DEAD) 
        asm volatile("hlt");
}

// reclaim a task after it has exited and switched away. the caller must have exclusive
// responsibility for reaping it. only tasks that own their address space can release its
// user frames and page tables.
void task_reap(task *t) {
    if (t == NULL || t == &boot_task)
        return;

    if (t->owns_user_addr_space) {
        for (uint16_t i = 0; i < t->user_page_count; i++) {
            vmm_unmap(t->pml4, t->user_pages[i].virt);
            pmm_free(t->user_pages[i].phys, 0);
        }

        vmm_destroy_user_pml4(t->pml4, t->pml4_phys);
    }

    kfree(t->stk_base);
    kfree(t);
}

// first kernel entry for an ELF task. the scheduler has already selected its address
// space and kernel stack. enter_user() uses the initial user rip and rsp to start the
// program in ring 3.
__attribute__((noreturn))
void user_task_entry(void) {
    enter_user(current->user_rip, current->user_rsp);

    // enter_user should never return.
    __builtin_unreachable();
}