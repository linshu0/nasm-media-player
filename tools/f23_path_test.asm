bits 64
default rel

extern path_copy, path_append, build_library_path
extern g_path_buf, g_library_path
extern __imp_ExitProcess
global f23_test_entry

section .bss
test_src resb 2048
test_dst resb 2048
fail_count resd 1

section .data
test_base: dw 'a', 'b', 'c', 0
test_suffix: dw '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 0

%macro FILL_WSTRING 3
    lea rdi, [rel %1]
    mov ax, %3
    mov ecx, %2
    cld
    rep stosw
    mov word [rdi], 0
%endmacro

%macro EXPECT_ZERO 0
    test eax, eax
    jz %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_ONE 0
    test eax, eax
    jnz %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

section .text
f23_test_entry:
    push rdi
    push rsi
    sub rsp, 0x28
    mov dword [rel fail_count], 0

    ; path_copy 的空指针与空源必须失败，并在可写目标上清空字符串。
    xor ecx, ecx
    lea rdx, [rel test_base]
    call path_copy
    EXPECT_ZERO

    mov word [rel test_dst], 'x'
    lea rcx, [rel test_dst]
    xor edx, edx
    call path_copy
    EXPECT_ZERO
    cmp word [rel test_dst], 0
    je .null_src_cleared
    inc dword [rel fail_count]
.null_src_cleared:

    mov word [rel test_src], 0
    mov word [rel test_dst], 'x'
    lea rcx, [rel test_dst]
    lea rdx, [rel test_src]
    call path_copy
    EXPECT_ZERO
    cmp word [rel test_dst], 0
    je .empty_src_cleared
    inc dword [rel fail_count]
.empty_src_cleared:

    ; 520 字符缓冲区可容纳 519 字符加终止符，520 字符必须失败。
    FILL_WSTRING test_src, 519, 0x41
    lea rcx, [rel test_dst]
    lea rdx, [rel test_src]
    call path_copy
    EXPECT_ONE
    cmp word [rel test_dst+1038], 0
    je .copy_519_terminated
    inc dword [rel fail_count]
.copy_519_terminated:

    FILL_WSTRING test_src, 520, 0x42
    mov word [rel test_dst], 'x'
    lea rcx, [rel test_dst]
    lea rdx, [rel test_src]
    call path_copy
    EXPECT_ZERO
    cmp word [rel test_dst], 0
    je .copy_520_cleared
    inc dword [rel fail_count]
.copy_520_cleared:

    ; path_append 的空指针必须失败；溢出不得截断或改写原目标。
    xor ecx, ecx
    lea rdx, [rel test_suffix]
    call path_append
    EXPECT_ZERO

    FILL_WSTRING test_dst, 510, 0x58
    lea rcx, [rel test_dst]
    lea rdx, [rel test_suffix]
    call path_append
    EXPECT_ZERO
    cmp word [rel test_dst+1020], 0
    jne .append_overflow_changed
    cmp word [rel test_dst+1018], 0x58
    je .append_overflow_intact
.append_overflow_changed:
    inc dword [rel fail_count]
.append_overflow_intact:

    FILL_WSTRING test_dst, 509, 0x59
    lea rcx, [rel test_dst]
    lea rdx, [rel test_suffix]
    call path_append
    EXPECT_ONE
    cmp word [rel test_dst+1038], 0
    je .append_519_terminated
    inc dword [rel fail_count]
.append_519_terminated:

    ; 调用真实构建函数，验证任一步失败都不会返回成功。
    mov word [rel g_path_buf], 0
    mov word [rel g_library_path], 'x'
    call build_library_path
    EXPECT_ZERO
    cmp word [rel g_library_path], 0
    je .builder_empty_cleared
    inc dword [rel fail_count]
.builder_empty_cleared:

    FILL_WSTRING g_path_buf, 519, 0x5A
    call build_library_path
    EXPECT_ZERO

    mov word [rel g_path_buf], 'C'
    mov word [rel g_path_buf+2], ':'
    mov word [rel g_path_buf+4], 0
    call build_library_path
    EXPECT_ONE
    cmp word [rel g_library_path], 0
    jne .builder_success
    inc dword [rel fail_count]
.builder_success:

    mov ecx, [rel fail_count]
    call [rel __imp_ExitProcess]
    int3
