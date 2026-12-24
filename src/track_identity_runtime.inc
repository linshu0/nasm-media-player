; ============================================================
;  阶段 2：独立身份册的进程内生命周期与曲目槽映射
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
global identity_runtime_clear_prepare, identity_runtime_clear_commit
global identity_runtime_clear_restore
global identity_runtime_get_track_id
global identity_runtime_resolve_id
global identity_runtime_get_generation, identity_runtime_get_next_id
global identity_runtime_relink_prepare, identity_runtime_relink_commit
global identity_runtime_relink_restore
global identity_runtime_prepare_remove_id
global identity_runtime_prepare_remove_ids
global identity_runtime_remove_commit, identity_runtime_remove_finish
global identity_runtime_remove_restore

; 只读诊断变量：由生命周期 API 维护，供界面/后续域接线和隔离测试查询。
global g_identity_runtime_state, g_identity_runtime_pending_save
global g_identity_runtime_last_status, g_identity_runtime_load_status
global g_identity_runtime_init_status, g_identity_runtime_new_book
global g_identity_runtime_save_blocked, g_identity_runtime_save_attempts
global g_identity_runtime_save_successes, g_identity_runtime_save_failures
global g_identity_runtime_assign_failures
global g_identity_runtime_test_fail_relink_save
global g_identity_runtime_test_fail_remove_restore
global g_identity_runtime_test_fail_clear_save
global g_identity_runtime_test_fail_clear_restore
global g_identity_runtime_clear_active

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
g_identity_runtime_test_fail_remove_restore resd 1
g_identity_runtime_remove_active resd 1
g_identity_runtime_clear_active        resd 1
g_identity_runtime_test_fail_clear_save resd 1
g_identity_runtime_test_fail_clear_restore resd 1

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
    mov dword [rel g_identity_runtime_remove_active], 0
    mov dword [rel g_identity_runtime_clear_active], 0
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
    mov dword [rel g_identity_runtime_remove_active], 0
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
    ; 库事务失败后的恢复也使用 flush 重试；文件已回到活动册后可结束事务。
    mov dword [rel g_identity_runtime_remove_active], 0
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

; 清库事务的第一阶段。先保留整册前像，再把全部活动映射转墓碑并原子保存。
; 成功后事务保持 active，直到其余文件和 library.dat 提交完成；失败不留下新册。
identity_runtime_clear_prepare:
    sub rsp, 0x38
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .unavailable
    cmp dword [rel g_identity_runtime_relink_active], 0
    jne .unavailable
    cmp dword [rel g_identity_runtime_remove_active], 0
    jne .unavailable
    cmp dword [rel g_identity_runtime_clear_active], 0
    jne .unavailable
    cmp dword [rel g_identity_runtime_save_blocked], 0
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
    cmp dword [rel g_identity_runtime_test_fail_clear_save], 0
    jne .save_failed_test
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_path]
    call identity_save
    test eax, eax
    jnz .save_failed
    mov dword [rel g_identity_runtime_pending_save], 0
    mov dword [rel g_identity_runtime_clear_active], 1
    inc dword [rel g_identity_runtime_save_successes]
    mov dword [rel g_identity_runtime_last_status], TRACK_IDENTITY_OK
    xor eax, eax
    jmp .done
.save_failed_test:
    mov eax, TRACK_IDENTITY_IO_ERROR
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

; 其余域和旧曲库均已落盘后才关闭身份册墓碑事务。
identity_runtime_clear_commit:
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .invalid
    cmp dword [rel g_identity_runtime_clear_active], 0
    je .invalid
    mov dword [rel g_identity_runtime_clear_active], 0
    mov dword [rel g_identity_runtime_pending_save], 0
    xor eax, eax
    ret
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
    ret

; 清库后续阶段失败时的补偿。前像保留到实际写回成功，因此保存失败可原样重试；
; 内存册先恢复，磁盘册仍维持墓碑时也不会继续消费新映射。
identity_runtime_clear_restore:
    sub rsp, 0x28
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .invalid
    cmp dword [rel g_identity_runtime_clear_active], 0
    je .invalid
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    test eax, eax
    jnz .memory_fault
    inc dword [rel g_identity_runtime_save_attempts]
    cmp dword [rel g_identity_runtime_test_fail_clear_restore], 0
    je .clear_restore_save
    mov dword [rel g_identity_runtime_test_fail_clear_restore], 0
    jmp .save_failed_test
.clear_restore_save:
    lea rcx, [rel g_identity_runtime_snapshot]
    lea rdx, [rel g_identity_runtime_path]
    call identity_save
    test eax, eax
    jnz .save_failed
    mov dword [rel g_identity_runtime_clear_active], 0
    mov dword [rel g_identity_runtime_pending_save], 0
    inc dword [rel g_identity_runtime_save_successes]
    mov dword [rel g_identity_runtime_last_status], TRACK_IDENTITY_OK
    xor eax, eax
    add rsp, 0x28
    ret
.save_failed_test:
    mov eax, TRACK_IDENTITY_IO_ERROR
.save_failed:
    inc dword [rel g_identity_runtime_save_failures]
    mov [rel g_identity_runtime_last_status], eax
    add rsp, 0x28
    ret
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

; 旧接口保持一次调用即完成清库身份提交；新事务使用上面三个显式阶段。
identity_runtime_prepare_clear:
    sub rsp, 0x28
    call identity_runtime_clear_prepare
    test eax, eax
    jnz .done
    call identity_runtime_clear_commit
.done:
    add rsp, 0x28
    ret

;  ：只把一个活动 ID 转墓碑并先提交身份册。成功时保留完整的
; 活动册前像，供随后 library.dat 写失败时精准恢复。要求没有旁挂待保存
; 变更，避免本事务顺带提交无关 ID。
; rcx=稳定 ID；返回 TRACK_IDENTITY_OK 或验证/保存错误。
identity_runtime_prepare_remove_id:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .unavailable
    test rcx, rcx
    jz .invalid
    cmp dword [rel g_identity_runtime_pending_save], 0
    jne .unavailable
    cmp dword [rel g_identity_runtime_relink_active], 0
    jne .unavailable
    cmp dword [rel g_identity_runtime_remove_active], 0
    jne .unavailable
    cmp dword [rel g_identity_runtime_clear_active], 0
    jne .unavailable
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_serialize
    test eax, eax
    jnz .done
    lea rcx, [rel g_identity_runtime_book]
    mov rdx, [rsp+0x20]
    call identity_remove_id
    test eax, eax
    jnz .done
    inc dword [rel g_identity_runtime_save_attempts]
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_path]
    call identity_save
    test eax, eax
    jnz .save_failed
    mov dword [rel g_identity_runtime_pending_save], 0
    mov dword [rel g_identity_runtime_remove_active], 1
    inc dword [rel g_identity_runtime_save_successes]
    mov dword [rel g_identity_runtime_last_status], TRACK_IDENTITY_OK
    xor eax, eax
    jmp .done
.save_failed:
    mov [rsp+0x28], eax
    inc dword [rel g_identity_runtime_save_failures]
    mov [rel g_identity_runtime_last_status], eax
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    test eax, eax
    jz .save_restored
    mov dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_FAULT
    mov dword [rel g_identity_runtime_save_blocked], 1
    jmp .done
.save_restored:
    mov eax, [rsp+0x28]
    jmp .done
.unavailable:
    mov eax, TRACK_IDENTITY_INVALID
    mov [rel g_identity_runtime_last_status], eax
    jmp .done
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
.done:
    add rsp, 0x38
    ret

;  ：一个已核验的稳定 ID 数组作为同一身份册事务。仅序列化一次、
; 只保存一次；任一 ID 无法墓碑化时恢复刚捕获的活动册前像，不触碰磁盘。
; 成功后的 remove_active 与单 ID 入口语义相同，提交侧存或 library.dat 失败
; 时由 identity_runtime_remove_restore 原子恢复整册。
; rcx=QWORD ID 数组，edx=1..MAX_TRACKS 个项。
identity_runtime_prepare_remove_ids:
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x30
    mov r12, rcx
    mov r13d, edx
    mov r14d, 0
    test r12, r12
    jz .invalid
    test r13d, r13d
    jz .invalid
    cmp r13d, MAX_TRACKS
    ja .invalid
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .unavailable
    cmp dword [rel g_identity_runtime_pending_save], 0
    jne .unavailable
    cmp dword [rel g_identity_runtime_relink_active], 0
    jne .unavailable
    cmp dword [rel g_identity_runtime_remove_active], 0
    jne .unavailable
    cmp dword [rel g_identity_runtime_clear_active], 0
    jne .unavailable
    cmp dword [rel g_identity_runtime_save_blocked], 0
    jne .unavailable

    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_serialize
    test eax, eax
    jnz .done
.remove_loop:
    cmp r14d, r13d
    jae .save
    mov rdx, [r12+r14*8]
    test rdx, rdx
    jz .remove_failed
    lea rcx, [rel g_identity_runtime_book]
    call identity_remove_id
    test eax, eax
    jnz .remove_failed
    inc r14d
    jmp .remove_loop

.save:
    inc dword [rel g_identity_runtime_save_attempts]
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_path]
    call identity_save
    test eax, eax
    jnz .save_failed
    mov dword [rel g_identity_runtime_pending_save], 0
    mov dword [rel g_identity_runtime_remove_active], 1
    inc dword [rel g_identity_runtime_save_successes]
    mov dword [rel g_identity_runtime_last_status], TRACK_IDENTITY_OK
    xor eax, eax
    jmp .done

.remove_failed:
    mov [rsp+0x20], eax
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    test eax, eax
    jz .pre_save_restored
    mov dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_FAULT
    mov dword [rel g_identity_runtime_save_blocked], 1
    jmp .done
.pre_save_restored:
    mov eax, [rsp+0x20]
    mov [rel g_identity_runtime_last_status], eax
    jmp .done

.save_failed:
    mov [rsp+0x24], eax
    inc dword [rel g_identity_runtime_save_failures]
    mov [rel g_identity_runtime_last_status], eax
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    test eax, eax
    jz .save_restored
    mov dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_FAULT
    mov dword [rel g_identity_runtime_save_blocked], 1
    jmp .done
.save_restored:
    mov eax, [rsp+0x24]
    jmp .done
.unavailable:
    mov eax, TRACK_IDENTITY_INVALID
    mov [rel g_identity_runtime_last_status], eax
    jmp .done
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
    mov [rel g_identity_runtime_last_status], eax
.done:
    add rsp, 0x30
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; ecx=已由 library.dat 成功提交的槽位。此函数只结束内存事务并丢掉悬空槽 ID；
; 身份册墓碑已在 prepare 阶段落盘，墓碑记录和记录代次保持不变。
identity_runtime_remove_commit:
    cmp dword [rel g_identity_runtime_remove_active], 0
    je .invalid
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .invalid
    cmp ecx, MAX_TRACKS
    jae .invalid
    lea rdx, [rel g_identity_runtime_slot_ids]
    mov qword [rdx+rcx*8], 0
    mov dword [rel g_identity_runtime_pending_save], 0
    mov dword [rel g_identity_runtime_remove_active], 0
    mov dword [rel g_identity_runtime_last_status], TRACK_IDENTITY_OK
    xor eax, eax
    ret
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
    ret

;  的 commit 会清掉传入槽位的并行 ID。 已按映射平移整个并行数组，
; 目标槽此时属于原下一首曲目，不能再用旧槽号清理。此入口只结束已经先
; 落盘的身份册墓碑事务；调用者负责保留已经验证的新 slot_ids。
identity_runtime_remove_finish:
    cmp dword [rel g_identity_runtime_remove_active], 0
    je .invalid
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .invalid
    mov dword [rel g_identity_runtime_pending_save], 0
    mov dword [rel g_identity_runtime_remove_active], 0
    mov dword [rel g_identity_runtime_last_status], TRACK_IDENTITY_OK
    xor eax, eax
    ret
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
    ret

; library.dat 写失败后把身份册前像恢复并重新原子保存。保存仍失败时保留
; pending 活动册前像，现有 identity_runtime_flush/tidy 会继续重试，不能把
; 已恢复的内存册与墓碑文件当成成功提交。
identity_runtime_remove_restore:
    sub rsp, 0x38
    cmp dword [rel g_identity_runtime_remove_active], 0
    je .already_clean
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .invalid
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    test eax, eax
    jnz .done
    mov dword [rel g_identity_runtime_pending_save], 1
    cmp dword [rel g_identity_runtime_test_fail_remove_restore], 0
    je .restore_save
    mov dword [rel g_identity_runtime_test_fail_remove_restore], 0
    mov eax, TRACK_IDENTITY_IO_ERROR
    mov [rel g_identity_runtime_last_status], eax
    jmp .done
.restore_save:
    inc dword [rel g_identity_runtime_save_attempts]
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel g_identity_runtime_path]
    call identity_save
    test eax, eax
    jnz .save_failed
    mov dword [rel g_identity_runtime_pending_save], 0
    mov dword [rel g_identity_runtime_remove_active], 0
    inc dword [rel g_identity_runtime_save_successes]
    mov dword [rel g_identity_runtime_last_status], TRACK_IDENTITY_OK
    xor eax, eax
    jmp .done
.save_failed:
    inc dword [rel g_identity_runtime_save_failures]
    mov [rel g_identity_runtime_last_status], eax
    jmp .done
.already_clean:
    xor eax, eax
    jmp .done
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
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
    cmp dword [rel g_identity_runtime_clear_active], 0
    jne .unavailable
    cmp dword [rel g_identity_runtime_remove_active], 0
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
