; ============================================================
; 批量撤销 批量结果与最近一次撤销的纯模型
; 本文件只含内存状态和叶函数，不调用系统、窗口或持久化入口。
; 持久化事务和界面接线放在 batch.inc。
; ============================================================
BATCH_OUTCOME_FAIL    equ 0
BATCH_OUTCOME_SUCCESS equ 1
BATCH_OUTCOME_SKIP    equ 2

BATCH_FEEDBACK_NONE         equ 0
BATCH_FEEDBACK_ACTION       equ 1
BATCH_FEEDBACK_UNDO_OK      equ 2
BATCH_FEEDBACK_UNDO_FAILED  equ 3

BATCH_UNDO_NONE            equ 0
BATCH_UNDO_ADD_PLAYLIST    equ 1
BATCH_UNDO_ADD_QUEUE       equ 2
BATCH_UNDO_FAVORITE        equ 3
BATCH_UNDO_UNFAVORITE      equ 4
BATCH_UNDO_REMOVE_PLAYLIST equ 5
BATCH_UNDO_REMOVE_QUEUE    equ 6

section .bss
; 对外可直接观测的批结束汇总。
g_batch_result_success  resd 1
g_batch_result_fail     resd 1
g_batch_result_skip     resd 1
g_batch_feedback_mode   resd 1

; 单级撤销记录：新事务成功发布时整体替换；保存失败的发布不触碰旧记录。
g_batch_undo_available       resd 1
g_batch_undo_kind            resd 1
g_batch_undo_target          resd 1
g_batch_undo_changed_count   resd 1
g_batch_undo_snapshot_count  resd 1
g_batch_undo_snapshot_after_count resd 1
g_batch_undo_ids             resq MAX_TRACKS
g_batch_undo_old_flags       resb MAX_TRACKS
g_batch_undo_snapshot_before resd MAX_TRACKS
g_batch_undo_snapshot_after  resd MAX_TRACKS

; 当前事务暂存区。保存成功后才复制到上面的最近撤销记录。
g_batch_stage_ids             resq MAX_TRACKS
g_batch_stage_old_flags       resb MAX_TRACKS
g_batch_stage_snapshot_before resd MAX_TRACKS
g_batch_stage_snapshot_after  resd MAX_TRACKS
g_batch_stage_snapshot_count  resd 1
g_batch_stage_snapshot_after_count resd 1
g_batch_stage_changed_count   resd 1
g_batch_outcome_count         resd 1
g_batch_outcomes              resd MAX_TRACKS

section .text

; ecx=成功数，edx=失败数，r8d=跳过数。一次写入批结束汇总。
batch_model_publish_result:
    mov [rel g_batch_result_success], ecx
    mov [rel g_batch_result_fail], edx
    mov [rel g_batch_result_skip], r8d
    mov dword [rel g_batch_feedback_mode], BATCH_FEEDBACK_ACTION
    ret

; ecx=动作类型，edx=歌单索引，r8d=改动条目数，r9d=快照条目数。
; 只有改动数非零才替换，避免全跳过/全失败冲掉仍可用的旧撤销。
batch_model_publish_undo:
    test ecx, ecx
    jz .reject
    test r8d, r8d
    jz .reject
    cmp r8d, MAX_TRACKS
    ja .reject
    cmp r9d, MAX_TRACKS
    ja .reject
    mov [rel g_batch_undo_kind], ecx
    mov [rel g_batch_undo_target], edx
    mov [rel g_batch_undo_changed_count], r8d
    mov [rel g_batch_undo_snapshot_count], r9d
    mov dword [rel g_batch_undo_available], 1
    mov eax, 1
    ret
.reject:
    xor eax, eax
    ret

; 只有撤销保存成功才消费记录。
batch_model_consume_undo:
    mov eax, [rel g_batch_undo_available]
    mov dword [rel g_batch_undo_available], 0
    mov dword [rel g_batch_undo_kind], BATCH_UNDO_NONE
    mov dword [rel g_batch_undo_changed_count], 0
    mov dword [rel g_batch_undo_snapshot_count], 0
    mov dword [rel g_batch_undo_snapshot_after_count], 0
    ret

batch_model_mark_undo_failed:
    mov dword [rel g_batch_feedback_mode], BATCH_FEEDBACK_UNDO_FAILED
    mov eax, [rel g_batch_undo_available]
    ret

; rcx=outcomes，edx=条数，r8=三个 DWORD 的输出缓冲；返回汇总条数。
batch_model_count_outcomes:
    push r8
    xor eax, eax
    xor r9d, r9d
    xor r10d, r10d
    xor r11d, r11d
.loop:
    cmp eax, edx
    jge .store
    mov r8d, [rcx+rax*4]
    cmp r8d, BATCH_OUTCOME_SUCCESS
    je .success
    cmp r8d, BATCH_OUTCOME_SKIP
    je .skip
    inc r10d
    jmp .next
.success:
    inc r9d
    jmp .next
.skip:
    inc r11d
.next:
    inc eax
    jmp .loop
.store:
    pop r8
    mov [r8], r9d
    mov [r8+4], r10d
    mov [r8+8], r11d
    ret

; 写入事务失败后，把本来会成功的条目标为失败；返回改写数量。
batch_model_reject_saved_successes:
    xor eax, eax
    xor edx, edx
.loop:
    cmp eax, ecx
    jge .done
    lea r8, [rel g_batch_outcomes]
    cmp dword [r8+rax*4], BATCH_OUTCOME_SUCCESS
    jne .next
    mov dword [r8+rax*4], BATCH_OUTCOME_FAIL
    inc edx
.next:
    inc eax
    jmp .loop
.done:
    mov eax, edx
    ret

; rcx=勾选字节数组，rdx=收藏字节数组，r8d=槽位数。
; 全部已勾选且已收藏时返回 0（取消收藏），否则返回 1（收藏）。
batch_model_choose_favorite_desired:
    xor r9d, r9d
    xor r10d, r10d
.loop:
    cmp r9d, r8d
    jge .all_checked
    cmp byte [rcx+r9], 0
    je .next
    inc r10d
    cmp byte [rdx+r9], 0
    je .not_all
.next:
    inc r9d
    jmp .loop
.all_checked:
    test r10d, r10d
    jz .not_all
    xor eax, eax
    ret
.not_all:
    mov eax, 1
    ret

; ecx=当前收藏值，edx=目标值；不同则成功，相同则跳过。
batch_model_favorite_outcome:
    cmp ecx, edx
    je .skip
    mov eax, BATCH_OUTCOME_SUCCESS
    ret
.skip:
    mov eax, BATCH_OUTCOME_SKIP
    ret

; rcx=当前序列，rdx=事务后的精确序列，r8d=条数。
batch_model_snapshot_matches:
    xor eax, eax
.loop:
    cmp eax, r8d
    jge .equal
    mov r9d, [rcx+rax*4]
    cmp r9d, [rdx+rax*4]
    jne .different
    inc eax
    jmp .loop
.equal:
    mov eax, 1
    ret
.different:
    xor eax, eax
    ret
