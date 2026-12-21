bits 64

global _start
extern main

section .text
_start:
    call main

    ; main's return value is in RAX.
    mov rdi, rax
    mov rax, 2          ; SYS_EXIT
    int 0x80

    ud2