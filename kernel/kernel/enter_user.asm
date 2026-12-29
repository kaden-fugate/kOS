; void enter_user(uint64_t user_rip, uint64_t user_rsp)
; rdi = user RIP, rsi = user RSP
global enter_user
enter_user:
    cli

    push qword 0x23     ; user ss
    push rsi            ; user rsp
    push qword 0x200    ; rflags: interrupt enable
    push qword 0x1B     ; user cs
    push rdi            ; user rip

    ; clear inherited kernel register values. leave rsp pointing at the iretq frame.
    xor rax, rax
    xor rbx, rbx
    xor rcx, rcx
    xor rdx, rdx
    xor rsi, rsi
    xor rdi, rdi
    xor rbp, rbp
    xor r8,  r8
    xor r9,  r9
    xor r10, r10
    xor r11, r11
    xor r12, r12
    xor r13, r13
    xor r14, r14
    xor r15, r15

    iretq

section .rodata
global user_test_begin
global user_test_end

%define USER_DATA_BASE 0x0000000050000000
%define SYS_WRITE      1
%define SYS_EXIT       2
%define SYS_YIELD      3

user_test_begin:
    mov ax, 0x23
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    mov rbx, USER_DATA_BASE
    mov r12, [rbx]

    mov rax, 0xA5A5A5A5A5A5A5A5
    xor r12, rax
    mov [rbx], r12

    mov rax, SYS_YIELD
    int 0x80

    mov rax, SYS_WRITE
    lea rdi, [rel user_message] 
    mov rsi, user_message_end - user_message 
    int 0x80

    mov rax, SYS_EXIT
    int 0x80

    ud2

user_message:
    db "hello from ring 3", 10
user_message_end:

user_test_end: