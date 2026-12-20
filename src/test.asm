bits 64
default rel

extern __imp_MessageBoxW
extern __imp_ExitProcess

section .text
global Entry
Entry:
    sub rsp, 0x28
    xor ecx, ecx
    lea rdx, [msg]
    lea r8, [cap]
    xor r9d, r9d
    call [__imp_MessageBoxW]
    xor ecx, ecx
    call [__imp_ExitProcess]
    add rsp, 0x28
    ret

section .data
msg: dw 'H','e','l','l','o',' ',0x4E2D,0x6587,0
cap: dw 'A','s','m',0
