#ifndef INITRAMFS_H
#define INITRAMFS_H

#include "kutil/consts.h"

int initramfs_init(uint32_t);
uint64_t initramfs_phys_start();
uint64_t initramfs_phys_end();
const uint8_t *initramfs_base();
uint64_t initramfs_size();
int initramfs_validate();
int initramfs_list();
int initramfs_find(const char *, const uint8_t **, uint64_t *);

#endif