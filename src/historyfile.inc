; ============================================================
; 播放历史持久化（history.dat，最多 64 条曲目索引）
; ============================================================
section .bss
g_history_path resb MEDIA_PATH_CAPACITY_CHARS*2
g_history_buf resb 268

section .text

global history_build_path, history_save_file, history_save_file_no_notify, history_load_file
global g_history_path, g_history_buf

history_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_history_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_history_path]
    lea rdx, [rel s_history_file]
    call path_append
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

history_save_file:
    sub rsp, 0x28
    call history_save_file_no_notify
    test eax, eax
    jnz .done
    call notify_save_failure
    xor eax, eax
.done:
    add rsp, 0x28
    ret

; 无弹窗事务核心。旧 history 与侧存都成功才清 dirty；任一步失败返回 0，
; 保留当前内存历史和可重试状态。
history_save_file_no_notify:
    sub rsp, 0x68
    mov dword [rel g_history_identity_save_status], 0
    mov ecx, [rel g_history_count]
    cmp ecx, HISTORY_IDS_MAX_ITEMS
    ja .save_failed
    lea rdx, [rel g_history_buf]
    mov dword [rdx], 0x54534948
    mov dword [rdx+4], 2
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
    test eax, eax
    jz .save_failed
    ; 损坏身份册/受保护历史侧存时保留旧 history.dat 正常保存；不覆盖侧存。
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .legacy_write
    call history_identity_build_path
    test eax, eax
    jz .save_failed
    cmp dword [rel g_history_identity_save_blocked], 0
    jne .legacy_write
    lea rcx, [rel g_history_identity_descriptor]
    lea rdx, [rel g_history_buf]
    mov r8d, [rsp+0x4c]
    call ordered_identity_build_buffer
    test eax, eax
    jz .save_failed
    mov [rsp+0x50], eax

    ; 旧格式先落盘，保存成功后再写绑定其完整字节摘要的稳定 ID 序列。
    lea rcx, [rel g_history_path]
    lea rdx, [rel g_history_buf]
    mov r8d, [rsp+0x4C]
    call write_file_atomic
    test eax, eax
    jz .save_failed
    lea rcx, [rel g_history_identity_path]
    lea rdx, [rel g_history_identity_buf]
    mov r8d, [rsp+0x50]
    call write_file_atomic
    test eax, eax
    jz .save_failed
    mov dword [rel g_history_identity_save_status], 1
    mov dword [rel g_history_dirty], 0
    mov eax, 1
    jmp .done
.legacy_write:
    lea rcx, [rel g_history_path]
    lea rdx, [rel g_history_buf]
    mov r8d, [rsp+0x4C]
    call write_file_atomic
    test eax, eax
    jz .save_failed
    mov dword [rel g_history_dirty], 0
    mov eax, 1
    jmp .done
.save_failed:
    mov dword [rel g_history_dirty], 1
    xor eax, eax
.done:
    add rsp, 0x68
    ret

history_load_file:
    sub rsp, 0x68
    call history_build_path
    test eax, eax
    jz .not_found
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
    test eax, eax
    jz .read_fail
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    cmp dword [rsp+0x48], 12
    jb .not_found
    lea rdx, [rel g_history_buf]
    cmp dword [rdx], 0x54534948
    jne .not_found
    mov eax, [rdx+4]
    cmp eax, 2
    je .ver_ok
    cmp eax, 1
    jne .not_found
.ver_ok:
    mov [rsp+0x50], eax
    mov eax, [rsp+0x48]
    sub eax, 12
    shr eax, 2
    mov ecx, [rdx+8]
    cmp ecx, 64
    jbe .count_ok
    mov ecx, 64
.count_ok:
    ; 修复 帧长度校验：校验实际字节数覆盖 12 + count×4，拒绝截断文件
    mov eax, ecx
    shl eax, 2
    add eax, 12
    cmp [rsp+0x48], eax
    jb .not_found
    xor r8d, r8d
    xor r9d, r9d
    lea r10, [rel g_history_order]
    add rdx, 12
.load_loop:
    cmp r9d, ecx
    jge .loaded
    mov eax, [rdx+r9*4]
    ; v1 旧文件含 12 首演示曲目偏移
    cmp dword [rsp+0x50], 1
    jne .mig_done
    cmp eax, LEGACY_TRACKS
    jb .skip
    sub eax, LEGACY_TRACKS
.mig_done:
    cmp eax, [rel g_track_count]
    jae .skip
    mov [r10+r8*4], eax
    inc r8d
.skip:
    inc r9d
    jmp .load_loop
.loaded:
    mov [rel g_history_count], r8d
    call history_identity_build_path
    test eax, eax
    jz .side_path_failed
    lea rcx, [rel g_history_identity_path]
    lea rdx, [rel g_history_buf]
    mov r8d, [rsp+0x48]
    lea r9, [rel g_history_identity_descriptor]
    call ordered_identity_load
    test eax, eax
    jz .loaded_done
    lea r10, [rel g_history_identity_output]
    mov ecx, [r10+HISTORY_IDS_MAX_ITEMS*4]
    mov [rel g_history_count], ecx
    lea r9, [rel g_history_order]
    xor edx, edx
.side_copy:
    cmp edx, ecx
    jge .loaded_done
    mov eax, [r10+rdx*4]
    mov [r9+rdx*4], eax
    inc edx
    jmp .side_copy
.side_path_failed:
    mov dword [rel g_history_identity_load_status], ORDERED_IDS_STATUS_PATH
.loaded_done:
    mov eax, 1
    add rsp, 0x68
    ret
.read_fail:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
.not_found:
    xor eax, eax
    add rsp, 0x68
    ret
