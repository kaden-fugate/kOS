#ifndef CONSTS_H
#define CONSTS_H

#include "kernel/layout.h"
#include <stdint.h>

#define PAGE_SIZE 4096ULL

#define OK    0
#define ERROR 1

#define true 1
#define TRUE 1
#define false 0
#define FALSE 0

#define NULL ((void*)0x0)

#define MAX_ORDER 10

#define PHYS_TO_VIRT(phys) \
    ((void *)((uint64_t)(phys) + PHYS_MAP_BASE))

#define DIRECT_VIRT_TO_PHYS(virt) \
    ((uint64_t)(virt) - PHYS_MAP_BASE)

#define KERNEL_VIRT_TO_PHYS(virt) \
    ((uint64_t)(virt) - KERNEL_VMA)

// virt addr -> page table level macros
#define PML4_IDX(addr) (((addr) >> 39) & 0x1FF)
#define PDPT_IDX(addr) (((addr) >> 30) & 0x1FF)
#define PD_IDX(addr)   (((addr) >> 21) & 0x1FF)
#define PT_IDX(addr)   (((addr) >> 12) & 0x1FF)

// page table entry macros
#define PTE_PRESENT   (1ULL << 0)
#define PTE_WRITEABLE (1ULL << 1)
#define PTE_USER      (1ULL << 2)
#define PTE_PS        (1ULL << 7)
#define PTE_NX        (1ULL << 63)
#define PTE_ADDR_MASK (0x000FFFFFFFFFF000ULL)

static inline void outb(uint16_t port, uint8_t val) {
    asm volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    asm volatile("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static uint64_t align_to_page(uint64_t size) {
    return (size + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
}

static uint64_t page_floor(uint64_t addr) {
    return addr & ~(PAGE_SIZE - 1);
}

#endif