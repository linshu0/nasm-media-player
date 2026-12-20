; FEAT-16 无窗口纯模型夹具。
bits 64
default rel

MAX_TRACKS equ 256
%include "batch_undo.inc"
extern __imp_ExitProcess

global Entry

%assign checks 0
%macro EXPECT 1
    %assign checks checks+1
    cmp eax, %1
    je %%ok
    inc dword [rel failed]
    cmp dword [rel first_fail], 0
    jne %%ok
    mov dword [rel first_fail], checks
%%ok:
%endmacro

section .bss
failed resd 1
first_fail resd 1
counts resd 3

section .data
checked_all: db 0,1,1,0
fav_all: db 0,1,1,1
fav_mixed: db 0,1,0,1
snap_a: dd 4,1,2,3
snap_b: dd 4,1,2,3
snap_c: dd 4,2,1,3

section .text
Entry:
    sub rsp, 0x28
    mov dword [rel g_batch_outcomes], BATCH_OUTCOME_SUCCESS
    mov dword [rel g_batch_outcomes+4], BATCH_OUTCOME_FAIL
    mov dword [rel g_batch_outcomes+8], BATCH_OUTCOME_SKIP
    mov dword [rel g_batch_outcomes+12], BATCH_OUTCOME_SUCCESS
    mov dword [rel g_batch_outcomes+16], BATCH_OUTCOME_FAIL
    lea rcx, [rel g_batch_outcomes]
    mov edx, 5
    lea r8, [rel counts]
    call batch_model_count_outcomes
    EXPECT 5
    cmp dword [rel counts], 2
    jne .bad_count
    cmp dword [rel counts+4], 2
    jne .bad_count
    cmp dword [rel counts+8], 1
    jne .bad_count
    jmp .count_ok
.bad_count:
    inc dword [rel failed]
    mov dword [rel first_fail], 100
.count_ok:

    ; 全跳过/失败的发布不得替换旧记录。
    mov ecx, BATCH_UNDO_ADD_QUEUE
    xor edx, edx
    mov r8d, 2
    mov r9d, 4
    call batch_model_publish_undo
    EXPECT 1
    mov ecx, BATCH_UNDO_FAVORITE
    xor edx, edx
    xor r8d, r8d
    xor r9d, r9d
    call batch_model_publish_undo
    EXPECT 0
    mov eax, [rel g_batch_undo_kind]
    EXPECT BATCH_UNDO_ADD_QUEUE
    mov eax, [rel g_batch_undo_available]
    EXPECT 1

    ; 新成功事务覆盖最近记录；消费后不再可用。
    mov ecx, BATCH_UNDO_REMOVE_PLAYLIST
    mov edx, 3
    mov r8d, 1
    mov r9d, 4
    call batch_model_publish_undo
    EXPECT 1
    mov eax, [rel g_batch_undo_kind]
    EXPECT BATCH_UNDO_REMOVE_PLAYLIST
    call batch_model_consume_undo
    EXPECT 1
    mov eax, [rel g_batch_undo_available]
    EXPECT 0
    call batch_model_consume_undo
    EXPECT 0

    ; 保存失败把“计划成功”改记失败，跳过保持跳过。
    mov dword [rel g_batch_outcomes], BATCH_OUTCOME_SUCCESS
    mov dword [rel g_batch_outcomes+4], BATCH_OUTCOME_SKIP
    mov dword [rel g_batch_outcomes+8], BATCH_OUTCOME_SUCCESS
    mov ecx, 3
    call batch_model_reject_saved_successes
    EXPECT 2
    mov eax, [rel g_batch_outcomes]
    EXPECT BATCH_OUTCOME_FAIL
    mov eax, [rel g_batch_outcomes+4]
    EXPECT BATCH_OUTCOME_SKIP
    mov eax, [rel g_batch_outcomes+8]
    EXPECT BATCH_OUTCOME_FAIL

    ; 混合收藏只改非收藏项；全部已收藏才转成取消收藏。
    lea rcx, [rel checked_all]
    lea rdx, [rel fav_all]
    mov r8d, 4
    call batch_model_choose_favorite_desired
    EXPECT 0
    lea rcx, [rel checked_all]
    lea rdx, [rel fav_mixed]
    mov r8d, 4
    call batch_model_choose_favorite_desired
    EXPECT 1
    mov ecx, 0
    mov edx, 1
    call batch_model_favorite_outcome
    EXPECT BATCH_OUTCOME_SUCCESS
    mov ecx, 1
    mov edx, 1
    call batch_model_favorite_outcome
    EXPECT BATCH_OUTCOME_SKIP

    ; 事务后快照用于拒绝覆盖普通编辑。
    lea rcx, [rel snap_a]
    lea rdx, [rel snap_b]
    mov r8d, 4
    call batch_model_snapshot_matches
    EXPECT 1
    lea rcx, [rel snap_a]
    lea rdx, [rel snap_c]
    mov r8d, 4
    call batch_model_snapshot_matches
    EXPECT 0

    mov ecx, [rel first_fail]
    test ecx, ecx
    jnz .exit
    mov ecx, [rel failed]
.exit:
    call [__imp_ExitProcess]
