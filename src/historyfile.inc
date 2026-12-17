; ============================================================
; 播放历史持久化（history.dat，最多 64 条曲目索引）
; ============================================================
section .bss
g_history_path resb 1040
g_history_buf resb 268

section .text

history_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_history_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    lea rcx, [rel g_history_path]
    lea rdx, [rel s_history_file]
    call path_append
    add rsp, 0x28
    ret

history_save_file:
    sub rsp, 0x68
    lea rdx, [rel g_history_buf]
    mov dword [rdx], 0x54534948
    mov dword [rdx+4], 1
    mov ecx, [rel g_history_count]
    mov [rdx+8], ecx
    xor eax, eax
    lea r9, [rel g_history_order]
.copy_loop:
    cmp eax, ecx
    jge .copy_done
    mov r8d, [r9+rax*4]
    mov [rdx+12+rax*4], r8d
    inc eax
    jmp .copy_loop
.copy_done:
    imul eax, ecx, 4
    add eax, 12
    mov [rsp+0x4C], eax
    call history_build_path
    lea rcx, [rel g_history_path]
    lea rdx, [rel g_history_buf]
    mov r8d, [rsp+0x4C]
    call write_file_atomic
    add rsp, 0x68
    ret

history_load_file:
    sub rsp, 0x68
    call history_build_path
    lea rcx, [rel g_history_path]
    mov edx, 0x80000000
    mov r8d, 1
    xor r9d, r9d
    mov qword [rsp+0x20], 3
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .not_found
    mov [rsp+0x40], rax
    mov dword [rsp+0x48], 0
    mov rcx, rax
    lea rdx, [rel g_history_buf]
    mov r8d, 268
    lea r9, [rsp+0x48]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    cmp dword [rsp+0x48], 12
    jb .not_found
    lea rdx, [rel g_history_buf]
    cmp dword [rdx], 0x54534948
    jne .not_found
    cmp dword [rdx+4], 1
    jne .not_found
    mov eax, [rsp+0x48]
    sub eax, 12
    shr eax, 2
    mov ecx, [rdx+8]
    cmp ecx, 64
    jbe .count_ok
    mov ecx, 64
.count_ok:
    cmp ecx, eax
    jbe .capacity_ok
    mov ecx, eax
.capacity_ok:
    xor r8d, r8d
    xor r9d, r9d
    lea r10, [rel g_history_order]
    add rdx, 12
.load_loop:
    cmp r9d, ecx
    jge .loaded
    mov eax, [rdx+r9*4]
    cmp eax, [rel g_track_count]
    jae .skip
    mov [r10+r8*4], eax
    inc r8d
.skip:
    inc r9d
    jmp .load_loop
.loaded:
    mov [rel g_history_count], r8d
    mov eax, 1
    add rsp, 0x68
    ret
.not_found:
    xor eax, eax
    add rsp, 0x68
    ret
