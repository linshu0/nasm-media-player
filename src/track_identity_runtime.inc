; ============================================================
; 稳定ID侧存 阶段 2：独立身份册的进程内生命周期与曲目槽映射
;
; 身份册与旧 library.dat 分开保存。本模块只在内存中维护 g_tracks 的
; 并行槽位 ID；TRACK_SIZE、TRACK 结构和七种旧 DAT 均不改变。
; ============================================================

%include "track_identity_constants.inc"

IDENTITY_RUNTIME_UNINITIALIZED equ 0
IDENTITY_RUNTIME_READY         equ 1
IDENTITY_RUNTIME_FAULT         equ 2

IDENTITY_RUNTIME_LOAD_ABSENT   equ 0
IDENTITY_RUNTIME_LOAD_EXISTING equ 1

global identity_runtime_init, identity_runtime_tidy
global identity_runtime_assign, identity_runtime_flush
global identity_runtime_prepare_clear, identity_runtime_clear_slots
global identity_runtime_get_track_id
global identity_runtime_resolve_id
global identity_runtime_get_generation, identity_runtime_get_next_id
global identity_runtime_relink_prepare, identity_runtime_relink_commit
global identity_runtime_relink_restore

; 只读诊断变量：由生命周期 API 维护，供界面/后续域接线和隔离测试查询。
global g_identity_runtime_state, g_identity_runtime_pending_save
global g_identity_runtime_last_status, g_identity_runtime_load_status
global g_identity_runtime_init_status, g_identity_runtime_new_book
global g_identity_runtime_save_blocked, g_identity_runtime_save_attempts
global g_identity_runtime_save_successes, g_identity_runtime_save_failures
global g_identity_runtime_assign_failures
global g_identity_runtime_test_fail_relink_save

section .bss
align 8
g_identity_runtime_book          resb TRACK_IDENTITY_FILE_SIZE
g_identity_runtime_snapshot      resb TRACK_IDENTITY_FILE_SIZE
g_identity_runtime_slot_ids      resq MAX_TRACKS
g_identity_runtime_path          resb MEDIA_PATH_CAPACITY_CHARS*2

g_identity_runtime_state            resd 1
g_identity_runtime_pending_save     resd 1
g_identity_runtime_last_status      resd 1
g_identity_runtime_load_status      resd 1
g_identity_runtime_init_status      resd 1
g_identity_runtime_new_book         resd 1
g_identity_runtime_save_blocked     resd 1
g_identity_runtime_save_attempts    resd 1
g_identity_runtime_save_successes   resd 1
g_identity_runtime_save_failures    resd 1
g_identity_runtime_assign_failures  resd 1
g_identity_runtime_relink_active      resd 1
g_identity_runtime_relink_prior_pending resd 1
g_identity_runtime_test_fail_relink_save resd 1

section .data
s_track_identity_file:
    dw 0x0074, 0x0072, 0x0061, 0x0063, 0x006B, 0x005F, 0x0069, 0x0064
    dw 0x0073, 0x005F, 0x0076, 0x0031, 0x002E, 0x0064, 0x0061, 0x0074, 0

section .text

; 返回 1 表示 g_identity_runtime_path 已构成应用目录下的完整身份册路径。
identity_runtime_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_identity_runtime_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_identity_runtime_path]
    lea rdx, [rel s_track_identity_file]
    call path_append
    test eax, eax
    jz .fail
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

; rcx=可选完整身份册路径；NULL 时使用应用目录。
; 不存在才新册；已有册必须先完整加载/验证。损坏或访问失败保留原文件并封锁写入。
; 对 READY/FAULT 状态重复调用不再初始化，返回第一次结果，避免覆盖内存映射。
identity_runtime_init:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_UNINITIALIZED
    je .start
    mov eax, [rel g_identity_runtime_init_status]
    jmp .done
.start:
    mov dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_UNINITIALIZED
    mov dword [rel g_identity_runtime_pending_save], 0
    mov dword [rel g_identity_runtime_last_status], 0
    mov dword [rel g_identity_runtime_load_status], IDENTITY_RUNTIME_LOAD_ABSENT
    mov dword [rel g_identity_runtime_init_status], 0
    mov dword [rel g_identity_runtime_new_book], 0
    mov dword [rel g_identity_runtime_save_blocked], 0
    mov dword [rel g_identity_runtime_save_attempts], 0
    mov dword [rel g_identity_runtime_save_successes], 0
    mov dword [rel g_identity_runtime_save_failures], 0
    mov dword [rel g_identity_runtime_assign_failures], 0
    mov dword [rel g_identity_runtime_relink_active], 0
    mov dword [rel g_identity_runtime_relink_prior_pending], 0
    lea rdi, [rel g_identity_runtime_slot_ids]
    xor eax, eax
    mov ecx, MAX_TRACKS
    cld
    rep stosq

    mov rcx, [rsp+0x20]
    test rcx, rcx
    jnz .copy_path
    call identity_runtime_build_path
    test eax, eax
    jz .path_failed
    jmp .inspect_file
.copy_path:
    mov rdx, rcx
    lea rcx, [rel g_identity_runtime_path]
    call path_copy
    test eax, eax
    jz .path_failed

.inspect_file:
    lea rcx, [rel g_identity_runtime_path]
    call [__imp_GetFileAttributesW]
    cmp eax, -1
    jne .existing
    call [__imp_GetLastError]
    cmp eax, 2                         ; ERROR_FILE_NOT_FOUND
    je .new_book
    cmp eax, 3                         ; ERROR_PATH_NOT_FOUND
    je .new_book
    mov eax, TRACK_IDENTITY_IO_ERROR
    jmp .fault

.new_book:
    lea rcx, [rel g_identity_runtime_book]
    call identity_init
    test eax, eax
    jnz .fault
    mov dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    mov dword [rel g_identity_runtime_load_status], IDENTITY_RUNTIME_LOAD_ABSENT
    mov dword [rel g_identity_runtime_new_book], 1
    ; 空册也属于启动时建立的新册；在首个批尾、单首尾部或退出 tidy 时落盘。
    mov dword [rel g_identity_runtime_pending_save], 1
    xor eax, eax
    mov [rel g_identity_runtime_last_status], eax
    mov [rel g_identity_runtime_init_status], eax
    jmp .done

.existing:
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_path]
    call identity_load
    test eax, eax
    jnz .fault
    mov dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    mov dword [rel g_identity_runtime_load_status], IDENTITY_RUNTIME_LOAD_EXISTING
    mov dword [rel g_identity_runtime_pending_save], 0
    mov dword [rel g_identity_runtime_last_status], TRACK_IDENTITY_OK
    mov dword [rel g_identity_runtime_init_status], TRACK_IDENTITY_OK
    xor eax, eax
    jmp .done

.path_failed:
    mov eax, TRACK_IDENTITY_INVALID
.fault:
    mov dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_FAULT
    mov dword [rel g_identity_runtime_save_blocked], 1
    mov [rel g_identity_runtime_load_status], eax
    mov dword [rel g_identity_runtime_last_status], eax
    mov dword [rel g_identity_runtime_init_status], eax
.done:
    add rsp, 0x38
    ret

; ecx=g_tracks 槽位（0..MAX_TRACKS-1），rdx=该槽已保存的完整路径。
; 成功时把身份册 ID 写入并行槽数组，并在身份内容变化时标为待保存。
identity_runtime_assign:
    sub rsp, 0x48
    mov [rsp+0x20], ecx
    mov [rsp+0x28], rdx
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .unavailable
    cmp ecx, MAX_TRACKS
    jae .invalid
    test rdx, rdx
    jz .invalid
    lea rcx, [rel g_identity_runtime_book]
    lea r8, [rsp+0x30]
    call identity_register_path
    cmp eax, TRACK_IDENTITY_CREATED
    je .changed
    cmp eax, TRACK_IDENTITY_FOUND
    je .store
    cmp eax, TRACK_IDENTITY_REVIVED
    je .changed
    inc dword [rel g_identity_runtime_assign_failures]
    mov [rel g_identity_runtime_last_status], eax
    jmp .done
.changed:
    mov dword [rel g_identity_runtime_pending_save], 1
.store:
    mov ecx, [rsp+0x20]
    mov rdx, [rsp+0x30]
    lea r8, [rel g_identity_runtime_slot_ids]
    mov [r8+rcx*8], rdx
    mov [rel g_identity_runtime_last_status], eax
    jmp .done
.unavailable:
    mov eax, TRACK_IDENTITY_INVALID
    mov [rel g_identity_runtime_last_status], eax
    inc dword [rel g_identity_runtime_assign_failures]
    jmp .done
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
    mov [rel g_identity_runtime_last_status], eax
    inc dword [rel g_identity_runtime_assign_failures]
.done:
    add rsp, 0x48
    ret

; 无待保存变化时不写盘。失败时内存册、悬空槽 ID 与 pending 标志均保留；
; 下一次批尾、单首导入或退出 tidy 会重试。本函数不触碰旧曲库文件。
identity_runtime_flush:
    sub rsp, 0x38
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .unavailable
    cmp dword [rel g_identity_runtime_pending_save], 0
    je .clean
    inc dword [rel g_identity_runtime_save_attempts]
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_path]
    call identity_save
    test eax, eax
    jnz .failed
    mov dword [rel g_identity_runtime_pending_save], 0
    inc dword [rel g_identity_runtime_save_successes]
    mov dword [rel g_identity_runtime_last_status], TRACK_IDENTITY_OK
    xor eax, eax
    jmp .done
.failed:
    inc dword [rel g_identity_runtime_save_failures]
    mov [rel g_identity_runtime_last_status], eax
    jmp .done
.unavailable:
    mov eax, TRACK_IDENTITY_INVALID
    mov [rel g_identity_runtime_last_status], eax
    jmp .done
.clean:
    xor eax, eax
.done:
    add rsp, 0x38
    ret

; 清库事务的身份册阶段。先保留内存前像，再把全部活动映射转墓碑并原子保存。
; 只有保存成功才向调用者返回 OK；失败恢复前像，旧曲库和旧槽位仍完全可用。
identity_runtime_prepare_clear:
    sub rsp, 0x38
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .unavailable
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_serialize
    test eax, eax
    jnz .done
    lea rcx, [rel g_identity_runtime_book]
    call identity_clear_active
    test eax, eax
    jnz .done
    inc dword [rel g_identity_runtime_save_attempts]
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_path]
    call identity_save
    test eax, eax
    jnz .save_failed
    mov dword [rel g_identity_runtime_pending_save], 0
    inc dword [rel g_identity_runtime_save_successes]
    mov dword [rel g_identity_runtime_last_status], TRACK_IDENTITY_OK
    xor eax, eax
    jmp .done
.save_failed:
    mov [rsp+0x20], eax
    inc dword [rel g_identity_runtime_save_failures]
    mov [rel g_identity_runtime_last_status], eax
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    test eax, eax
    jz .restored
    ; 前像来自刚验证的活册；若恢复本身失败，封锁身份写入并保留明确错误。
    mov dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_FAULT
    mov dword [rel g_identity_runtime_save_blocked], 1
    jmp .done
.restored:
    mov eax, [rsp+0x20]
    jmp .done
.unavailable:
    mov eax, TRACK_IDENTITY_INVALID
    mov [rel g_identity_runtime_last_status], eax
.done:
    add rsp, 0x38
    ret

; 旧曲目槽被清空后丢掉并行 ID；身份册中的墓碑映射仍保留。
identity_runtime_clear_slots:
    lea rdi, [rel g_identity_runtime_slot_ids]
    xor eax, eax
    mov ecx, MAX_TRACKS
    cld
    rep stosq
    ret

; Relink 身份册阶段：保存整册前像，专用改绑原 ID，再原子写身份册。
; 返回 OK 只表示磁盘身份册已就绪，调用者仍须完成 library.dat 后 commit；
; 失败会在返回前恢复内存前像，旧磁盘册由原子写保持原样。
identity_runtime_relink_prepare:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov [rsp+0x28], rdx
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .unavailable
    cmp dword [rel g_identity_runtime_relink_active], 0
    jne .unavailable
    test rdx, rdx
    jz .invalid
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_serialize
    test eax, eax
    jnz .done
    mov eax, [rel g_identity_runtime_pending_save]
    mov [rel g_identity_runtime_relink_prior_pending], eax
    mov ecx, [rsp+0x20]
    lea rdx, [rsp+0x30]
    call identity_runtime_get_track_id
    test eax, eax
    jnz .done
    lea rcx, [rel g_identity_runtime_book]
    mov rdx, [rsp+0x30]
    mov r8, [rsp+0x28]
    call identity_rebind_path
    test eax, eax
    jnz .restore_memory
    inc dword [rel g_identity_runtime_save_attempts]
    cmp dword [rel g_identity_runtime_test_fail_relink_save], 0
    jne .save_failed_test
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_path]
    call identity_save
    test eax, eax
    jnz .save_failed
    mov dword [rel g_identity_runtime_pending_save], 0
    mov dword [rel g_identity_runtime_relink_active], 1
    inc dword [rel g_identity_runtime_save_successes]
    mov dword [rel g_identity_runtime_last_status], TRACK_IDENTITY_OK
    xor eax, eax
    jmp .done
.save_failed_test:
    mov eax, TRACK_IDENTITY_IO_ERROR
.save_failed:
    mov [rsp+0x24], eax
    inc dword [rel g_identity_runtime_save_failures]
    mov [rel g_identity_runtime_last_status], eax
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    test eax, eax
    jz .failed_restored
    mov dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_FAULT
    mov dword [rel g_identity_runtime_save_blocked], 1
    jmp .done
.failed_restored:
    mov eax, [rsp+0x24]
    jmp .done
.restore_memory:
    mov [rsp+0x24], eax
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    test eax, eax
    jnz .memory_fault
    mov eax, [rsp+0x24]
    mov [rel g_identity_runtime_last_status], eax
    jmp .done
.memory_fault:
    mov dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_FAULT
    mov dword [rel g_identity_runtime_save_blocked], 1
    mov eax, TRACK_IDENTITY_IO_ERROR
    jmp .done
.unavailable:
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
.done:
    add rsp, 0x38
    ret

; 两次落盘均成功后结束 Relink 身份事务；之后 pending 不再悬空。
identity_runtime_relink_commit:
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .invalid
    cmp dword [rel g_identity_runtime_relink_active], 0
    je .invalid
    mov dword [rel g_identity_runtime_relink_active], 0
    mov dword [rel g_identity_runtime_pending_save], 0
    xor eax, eax
    ret
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
    ret

; library.dat 失败后的身份册补偿：把前像同时写回磁盘与内存并恢复原 pending。
identity_runtime_relink_restore:
    sub rsp, 0x28
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .invalid
    cmp dword [rel g_identity_runtime_relink_active], 0
    je .invalid
    inc dword [rel g_identity_runtime_save_attempts]
    lea rcx, [rel g_identity_runtime_snapshot]
    lea rdx, [rel g_identity_runtime_path]
    call identity_save
    test eax, eax
    jnz .save_failed
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    test eax, eax
    jnz .memory_fault
    mov dword [rel g_identity_runtime_relink_active], 0
    mov eax, [rel g_identity_runtime_relink_prior_pending]
    mov [rel g_identity_runtime_pending_save], eax
    inc dword [rel g_identity_runtime_save_successes]
    xor eax, eax
    add rsp, 0x28
    ret
.save_failed:
    inc dword [rel g_identity_runtime_save_failures]
    mov [rel g_identity_runtime_last_status], eax
.memory_fault:
    mov dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_FAULT
    mov dword [rel g_identity_runtime_save_blocked], 1
    mov eax, TRACK_IDENTITY_IO_ERROR
    add rsp, 0x28
    ret
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
    add rsp, 0x28
    ret

; rcx=槽位，rdx=QWORD 输出。只查询活动槽的内存映射，不访问磁盘。
identity_runtime_get_track_id:
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .invalid
    cmp ecx, MAX_TRACKS
    jae .invalid
    test rdx, rdx
    jz .invalid
    lea r8, [rel g_identity_runtime_slot_ids]
    mov rax, [r8+rcx*8]
    test rax, rax
    jz .missing
    mov [rdx], rax
    mov eax, TRACK_IDENTITY_OK
    ret
.missing:
    mov eax, TRACK_IDENTITY_NO_MATCH
    ret
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
    ret

; rcx=稳定 ID，rdx=DWORD 槽位输出。仅解析当前活动槽的并行映射；
; 同一 ID 若误挂在多个槽位则视为歧义，不任选其一，整套队列会回退。
identity_runtime_resolve_id:
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .invalid
    test rcx, rcx
    jz .invalid
    test rdx, rdx
    jz .invalid
    lea r8, [rel g_identity_runtime_slot_ids]
    xor eax, eax                    ; 0=未命中，否则为槽位+1
    xor r10d, r10d
.scan:
    cmp r10d, MAX_TRACKS
    jae .scan_done
    cmp [r8+r10*8], rcx
    jne .next
    test eax, eax
    jnz .invalid
    lea eax, [r10d+1]
.next:
    inc r10d
    jmp .scan
.scan_done:
    test eax, eax
    jz .not_found
    dec eax
    mov [rdx], eax
    mov eax, TRACK_IDENTITY_OK
    ret
.not_found:
    mov eax, TRACK_IDENTITY_NO_MATCH
    ret
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
    ret

; RAX=当前目录 generation；未就绪或故障返回 0。
identity_runtime_get_generation:
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .none
    mov rax, [rel g_identity_runtime_book + TRACK_IDENTITY_HDR_GENERATION]
    ret
.none:
    xor eax, eax
    ret

; RAX=下一次将分配的 ID；未就绪或故障返回 0。
identity_runtime_get_next_id:
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .none
    mov rax, [rel g_identity_runtime_book + TRACK_IDENTITY_HDR_NEXT_ID]
    ret
.none:
    xor eax, eax
    ret

; 窗口销毁/启动失败时调用。待保存内容最多尝试写一次；重复调用为无操作。
identity_runtime_tidy:
    sub rsp, 0x28
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_UNINITIALIZED
    jne .active
    xor eax, eax
    jmp .done
.active:
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .stop
    call identity_runtime_flush
    jmp .return_after_stop
.stop:
    xor eax, eax
.return_after_stop:
    mov dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_UNINITIALIZED
.done:
    add rsp, 0x28
    ret
