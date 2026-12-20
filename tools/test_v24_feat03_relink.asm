bits 64
default rel

%include "track_identity_constants.inc"
%include "feat03_config.asm"

extern g_track_count, g_tracks, g_track_file_state, g_path_buf
extern g_identity_runtime_book, g_identity_runtime_pending_save
extern g_identity_runtime_test_fail_relink_save, g_relink_test_fail_library_save
extern g_bass_ok
extern identity_runtime_init, identity_runtime_assign, identity_runtime_flush
extern identity_runtime_get_track_id, identity_runtime_resolve_id
extern identity_runtime_get_generation, identity_runtime_get_next_id
extern identity_register_path, identity_remove_id, identity_save, identity_load
extern identity_validate, identity_serialize, identity_find_path
extern save_library, bass_init, paths_equal_w, track_relink, write_file_atomic
extern file_state_classify_path
extern __imp_lstrcpyW, __imp_MoveFileExW, __imp_ExitProcess

global feat03_relink_entry

%macro CHECK_EAX 1
    cmp eax, %1
    je %%ok
    inc dword [rsp+0x24]
%%ok:
%endmacro

%macro STORE_RESULT 0
    mov [rsp+0x20], eax
%endmacro

section .bss
align 8
verify_book resb TRACK_IDENTITY_FILE_SIZE
baseline_book resb TRACK_IDENTITY_FILE_SIZE
id0 resq 1
id1 resq 1
id_extra resq 1
found_id resq 1
slot_out resd 1

section .text

books_equal:
    mov r8, rcx
    mov r9, rdx
    mov ecx, TRACK_IDENTITY_FILE_SIZE / 8
.loop:
    test ecx, ecx
    jz .yes
    mov rax, [r8]
    cmp rax, [r9]
    jne .no
    add r8, 8
    add r9, 8
    dec ecx
    jmp .loop
.yes:
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

feat03_relink_entry:
    sub rsp, 0x88
    mov dword [rsp+0x20], 0
    mov dword [rsp+0x24], 0

%if FEAT03_KIND = 1
    ; 重启：身份册从磁盘加载，新槽路径仍需解析到原 ID 与原 slot。
    lea rcx, [rel g_path_buf]
    lea rdx, [rel scenario_base]
    call [rel __imp_lstrcpyW]
    lea rcx, [rel scenario_identity]
    call identity_runtime_init
    CHECK_EAX TRACK_IDENTITY_OK
    mov dword [rel g_track_count], FEAT03_COUNT
    lea rdx, [rel g_tracks]
    lea rax, [rel p0_new]
    mov [rdx+64], rax
%if FEAT03_SLOT1
    add rdx, 72
    lea rax, [rel p1_new]
    mov [rdx+64], rax
%endif
    xor ecx, ecx
    lea rdx, [rel p0_new]
    call identity_runtime_assign
    CHECK_EAX TRACK_IDENTITY_FOUND
    xor ecx, ecx
    lea rdx, [rel id0]
    call identity_runtime_get_track_id
    CHECK_EAX TRACK_IDENTITY_OK
    mov rax, [rel id0]
    cmp rax, 1
    je .restart_id0_ok
    inc dword [rsp+0x24]
.restart_id0_ok:
%if FEAT03_SLOT1
    mov ecx, 1
    lea rdx, [rel p1_new]
    call identity_runtime_assign
    CHECK_EAX TRACK_IDENTITY_FOUND
    mov ecx, 1
    lea rdx, [rel id1]
    call identity_runtime_get_track_id
    CHECK_EAX TRACK_IDENTITY_OK
    mov rax, [rel id1]
    cmp rax, 2
    je .restart_id1_ok
    inc dword [rsp+0x24]
.restart_id1_ok:
%endif
    lea rcx, [rel verify_book]
    lea rdx, [rel scenario_identity]
    call identity_load
    CHECK_EAX TRACK_IDENTITY_OK
    lea rcx, [rel verify_book]
    call identity_validate
    CHECK_EAX TRACK_IDENTITY_OK
    cmp qword [rel verify_book+TRACK_IDENTITY_HDR_GENERATION], 1
    je .restart_gen_ok
    inc dword [rsp+0x24]
.restart_gen_ok:
    cmp qword [rel verify_book+TRACK_IDENTITY_HDR_NEXT_ID], FEAT03_SLOT1 + 2
    je .restart_next_ok
    inc dword [rsp+0x24]
.restart_next_ok:
    mov qword [rel found_id], 0
    lea rcx, [rel verify_book]
    lea rdx, [rel p0_new]
    lea r8, [rel found_id]
    call identity_find_path
    CHECK_EAX TRACK_IDENTITY_FOUND
    cmp [rel found_id], 1
    je .restart_find0_ok
    inc dword [rsp+0x24]
.restart_find0_ok:
    mov rcx, 1
    lea rdx, [rel slot_out]
    call identity_runtime_resolve_id
    CHECK_EAX TRACK_IDENTITY_OK
    cmp dword [rel slot_out], 0
    je .restart_slot0_ok
    inc dword [rsp+0x24]
.restart_slot0_ok:
%if FEAT03_SLOT1
    mov rcx, 2
    lea rdx, [rel slot_out]
    call identity_runtime_resolve_id
    CHECK_EAX TRACK_IDENTITY_OK
    cmp dword [rel slot_out], 1
    je .restart_slot1_ok
    inc dword [rsp+0x24]
.restart_slot1_ok:
%endif
    lea rcx, [rel p0_new]
    call file_state_classify_path
    cmp eax, 1
    je .restart_file_ok
    inc dword [rsp+0x24]
.restart_file_ok:
    jmp .finish
%endif

%if FEAT03_KIND = 0
    ; 首次成功：注册原路径和 ID，保存旧 library，再由真实 MoveFileEx 移动文件。
    lea rcx, [rel g_path_buf]
    lea rdx, [rel scenario_base]
    call [rel __imp_lstrcpyW]
    lea rcx, [rel scenario_identity]
    call identity_runtime_init
    CHECK_EAX TRACK_IDENTITY_OK
%if FEAT03_INIT_BASS
    call bass_init
    cmp dword [rel g_bass_ok], 0
    jne .success_bass_ok
    inc dword [rsp+0x24]
.success_bass_ok:
%endif
    mov dword [rel g_track_count], FEAT03_COUNT
    lea rdx, [rel g_tracks]
    lea rax, [rel p0_old]
    mov [rdx+64], rax
%if FEAT03_SLOT1
    add rdx, 72
    lea rax, [rel p1_old]
    mov [rdx+64], rax
%endif
    xor ecx, ecx
    lea rdx, [rel p0_old]
    call identity_runtime_assign
    CHECK_EAX TRACK_IDENTITY_CREATED
    xor ecx, ecx
    lea rdx, [rel id0]
    call identity_runtime_get_track_id
    CHECK_EAX TRACK_IDENTITY_OK
%if FEAT03_SLOT1
    mov ecx, 1
    lea rdx, [rel p1_old]
    call identity_runtime_assign
    CHECK_EAX TRACK_IDENTITY_CREATED
    mov ecx, 1
    lea rdx, [rel id1]
    call identity_runtime_get_track_id
    CHECK_EAX TRACK_IDENTITY_OK
%endif
    call identity_runtime_flush
    CHECK_EAX TRACK_IDENTITY_OK
    call save_library
    CHECK_EAX 1
    cmp eax, 1
    je .setup_library_ok
    mov ecx, 88
    call [rel __imp_ExitProcess]
.setup_library_ok:
    lea rcx, [rel baseline_book]
    lea rdx, [rel scenario_identity]
    call identity_load
    CHECK_EAX TRACK_IDENTITY_OK
    mov rax, [rel baseline_book+TRACK_IDENTITY_HDR_GENERATION]
    mov [rsp+0x40], rax
    mov rax, [rel baseline_book+TRACK_IDENTITY_HDR_NEXT_ID]
    mov [rsp+0x48], rax
    mov eax, [rel baseline_book+TRACK_IDENTITY_HDR_COUNT]
    mov [rsp+0x50], eax
%if FEAT03_MOVE
    lea rcx, [rel p0_old]
    lea rdx, [rel p0_new]
    xor r8d, r8d
    call [rel __imp_MoveFileExW]
    cmp eax, 1
    je .move0_ok
    inc dword [rsp+0x24]
.move0_ok:
%if FEAT03_SLOT1
    lea rcx, [rel p1_old]
    lea rdx, [rel p1_new]
    mov r8d, 2                 ; MOVEFILE_COPY_ALLOWED：真实跨卷移动
    call [rel __imp_MoveFileExW]
    cmp eax, 1
    je .move1_ok
    inc dword [rsp+0x24]
.move1_ok:
%endif
%endif
    lea rdx, [rel g_track_file_state]
    mov dword [rdx], FEAT03_STATE0
%if FEAT03_SLOT1
    mov dword [rdx+4], FEAT03_STATE1
%endif
    xor ecx, ecx
    lea rdx, [rel p0_new]
    call track_relink
    STORE_RESULT
    CHECK_EAX 0
    lea rcx, [rel g_tracks]
    mov rcx, [rcx+64]
    lea rdx, [rel p0_new]
    call paths_equal_w
    cmp eax, 1
    je .newpath0_ok
    inc dword [rsp+0x24]
.newpath0_ok:
%if FEAT03_SLOT1
    mov ecx, 1
    lea rdx, [rel p1_new]
    call track_relink
    CHECK_EAX 0
    lea rcx, [rel g_tracks]
    mov rcx, [rcx+72+64]
    lea rdx, [rel p1_new]
    call paths_equal_w
    cmp eax, 1
    je .newpath1_ok
    inc dword [rsp+0x24]
.newpath1_ok:
%endif
    xor ecx, ecx
    lea rdx, [rel found_id]
    call identity_runtime_get_track_id
    CHECK_EAX TRACK_IDENTITY_OK
    mov rax, [rel found_id]
    cmp rax, [rel id0]
    je .sameid0_ok
    inc dword [rsp+0x24]
.sameid0_ok:
    xor ecx, ecx
    lea rdx, [rel slot_out]
    mov rcx, [rel id0]
    call identity_runtime_resolve_id
    CHECK_EAX TRACK_IDENTITY_OK
    cmp dword [rel slot_out], 0
    je .sameslot0_ok
    inc dword [rsp+0x24]
.sameslot0_ok:
    lea rcx, [rel baseline_book]
    lea rdx, [rel scenario_identity]
    call identity_load
    CHECK_EAX TRACK_IDENTITY_OK
    mov rax, [rel baseline_book+TRACK_IDENTITY_HDR_GENERATION]
    cmp rax, [rsp+0x40]
    je .gen_same
    inc dword [rsp+0x24]
.gen_same:
    mov rax, [rel baseline_book+TRACK_IDENTITY_HDR_NEXT_ID]
    cmp rax, [rsp+0x48]
    je .next_same
    inc dword [rsp+0x24]
.next_same:
    mov eax, [rel baseline_book+TRACK_IDENTITY_HDR_COUNT]
    cmp eax, [rsp+0x50]
    je .count_same
    inc dword [rsp+0x24]
.count_same:
    mov qword [rel found_id], 0
    lea rcx, [rel baseline_book]
    lea rdx, [rel p0_old]
    lea r8, [rel found_id]
    call identity_find_path
    CHECK_EAX TRACK_IDENTITY_NO_MATCH
    lea rcx, [rel baseline_book]
    lea rdx, [rel p0_new]
    lea r8, [rel found_id]
    call identity_find_path
    CHECK_EAX TRACK_IDENTITY_FOUND
    mov rax, [rel found_id]
    cmp rax, [rel id0]
    je .diskfind0_ok
    inc dword [rsp+0x24]
.diskfind0_ok:
    cmp dword [rel g_track_count], FEAT03_COUNT
    je .trackcount_same
    inc dword [rsp+0x24]
.trackcount_same:
    lea rdx, [rel g_track_file_state]
    cmp dword [rdx], 1
    je .state0_ok
    inc dword [rsp+0x24]
.state0_ok:
%if FEAT03_SLOT1
    cmp dword [rdx+4], 1
    je .state1_ok
    inc dword [rsp+0x24]
.state1_ok:
%endif
    jmp .finish
%endif

%if FEAT03_KIND = 5
    ; 同一旧路径文本还被另一槽引用时，只改目标槽及其稳定 ID，另一槽原样保留。
    lea rcx, [rel g_path_buf]
    lea rdx, [rel scenario_base]
    call [rel __imp_lstrcpyW]
    lea rcx, [rel scenario_identity]
    call identity_runtime_init
    CHECK_EAX TRACK_IDENTITY_OK
    call bass_init
    cmp dword [rel g_bass_ok], 0
    jne .map_bass_ok
    inc dword [rsp+0x24]
.map_bass_ok:
    mov dword [rel g_track_count], 2
    lea rdx, [rel g_tracks]
    lea rax, [rel p0_old]
    mov [rdx+64], rax
    lea rax, [rel p1_old]
    mov [rdx+72+64], rax
    xor ecx, ecx
    lea rdx, [rel p0_old]
    call identity_runtime_assign
    CHECK_EAX TRACK_IDENTITY_CREATED
    xor ecx, ecx
    lea rdx, [rel id0]
    call identity_runtime_get_track_id
    CHECK_EAX TRACK_IDENTITY_OK
    mov ecx, 1
    lea rdx, [rel p1_old]
    call identity_runtime_assign
    CHECK_EAX TRACK_IDENTITY_CREATED
    mov ecx, 1
    lea rdx, [rel id1]
    call identity_runtime_get_track_id
    CHECK_EAX TRACK_IDENTITY_OK
    call identity_runtime_flush
    CHECK_EAX TRACK_IDENTITY_OK
    ; 制造“旧路径文本已属于别槽”的内存映射；另一槽的稳定 ID 仍是 id1。
    lea rdx, [rel g_tracks]
    lea rax, [rel p0_old]
    mov [rdx+72+64], rax
    call save_library
    CHECK_EAX 1
    lea rcx, [rel p0_old]
    lea rdx, [rel p0_new]
    xor r8d, r8d
    call [rel __imp_MoveFileExW]
    cmp eax, 1
    je .map_move_ok
    inc dword [rsp+0x24]
.map_move_ok:
    lea rdx, [rel g_track_file_state]
    mov dword [rdx], 2
    mov dword [rdx+4], 3
    xor ecx, ecx
    lea rdx, [rel p0_new]
    call track_relink
    CHECK_EAX 0
    lea rcx, [rel g_tracks+72+64]
    mov rcx, [rcx]
    lea rdx, [rel p0_old]
    call paths_equal_w
    cmp eax, 1
    je .map_other_path_ok
    inc dword [rsp+0x24]
.map_other_path_ok:
    mov ecx, 1
    lea rdx, [rel found_id]
    call identity_runtime_get_track_id
    CHECK_EAX TRACK_IDENTITY_OK
    mov rax, [rel found_id]
    cmp rax, [rel id1]
    je .map_other_id_ok
    inc dword [rsp+0x24]
.map_other_id_ok:
    mov rcx, [rel id1]
    lea rdx, [rel slot_out]
    call identity_runtime_resolve_id
    CHECK_EAX TRACK_IDENTITY_OK
    cmp dword [rel slot_out], 1
    je .map_other_slot_ok
    inc dword [rsp+0x24]
.map_other_slot_ok:
    jmp .finish
%endif

    ; 拒绝与失败注入：建立书/库后核对 API 返回码、身份册前像、槽指针与状态。
    lea rcx, [rel g_path_buf]
    lea rdx, [rel scenario_base]
    call [rel __imp_lstrcpyW]
    lea rcx, [rel scenario_identity]
    call identity_runtime_init
    CHECK_EAX TRACK_IDENTITY_OK
%if FEAT03_INIT_BASS
    call bass_init
    cmp dword [rel g_bass_ok], 0
    jne .reject_bass_ok
    inc dword [rsp+0x24]
.reject_bass_ok:
%endif
    mov dword [rel g_track_count], FEAT03_COUNT
    lea rdx, [rel g_tracks]
    lea rax, [rel p0_old]
    mov [rdx+64], rax
%if FEAT03_SLOT1
    add rdx, 72
    lea rax, [rel p1_old]
    mov [rdx+64], rax
%endif
    xor ecx, ecx
    lea rdx, [rel p0_old]
    call identity_runtime_assign
    CHECK_EAX TRACK_IDENTITY_CREATED
    xor ecx, ecx
    lea rdx, [rel id0]
    call identity_runtime_get_track_id
    CHECK_EAX TRACK_IDENTITY_OK
%if FEAT03_SLOT1
    mov ecx, 1
    lea rdx, [rel p1_old]
    call identity_runtime_assign
    CHECK_EAX TRACK_IDENTITY_CREATED
    mov ecx, 1
    lea rdx, [rel id1]
    call identity_runtime_get_track_id
    CHECK_EAX TRACK_IDENTITY_OK
%endif
    call identity_runtime_flush
    CHECK_EAX TRACK_IDENTITY_OK
    call save_library
    CHECK_EAX 1
%if FEAT03_EXTRA
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel p_extra]
    lea r8, [rel id_extra]
    call identity_register_path
    CHECK_EAX TRACK_IDENTITY_CREATED
%if FEAT03_TOMBSTONE
    lea rcx, [rel g_identity_runtime_book]
    mov rdx, [rel id_extra]
    call identity_remove_id
    CHECK_EAX TRACK_IDENTITY_OK
%endif
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel scenario_identity]
    call identity_save
    CHECK_EAX TRACK_IDENTITY_OK
    mov dword [rel g_identity_runtime_pending_save], 0
%endif
    lea rdx, [rel g_track_file_state]
    mov dword [rdx], FEAT03_STATE0
%if FEAT03_SLOT1
    mov dword [rdx+4], FEAT03_STATE1
%endif
    mov rax, [rel g_tracks+64]
    mov [rsp+0x58], rax
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel baseline_book]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_serialize
    CHECK_EAX TRACK_IDENTITY_OK
    lea rcx, [rel scenario_baseline]
    lea rdx, [rel baseline_book]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call write_file_atomic
    CHECK_EAX 1
    mov dword [rel g_identity_runtime_test_fail_relink_save], FEAT03_HOOK_ID
    mov dword [rel g_relink_test_fail_library_save], FEAT03_HOOK_LIB
    xor ecx, ecx
    lea rdx, [rel p0_new]
    call track_relink
    mov [rsp+0x20], eax
    cmp eax, FEAT03_EXPECT
    je .api_result_ok
    inc dword [rsp+0x24]
.api_result_ok:
    xor ecx, ecx
    lea rdx, [rel found_id]
    call identity_runtime_get_track_id
    CHECK_EAX TRACK_IDENTITY_OK
    mov rax, [rel found_id]
    cmp rax, [rel id0]
    je .reject_id_ok
    inc dword [rsp+0x24]
.reject_id_ok:
    lea rcx, [rel g_identity_runtime_book]
    lea rdx, [rel baseline_book]
    call books_equal
    cmp eax, 1
    je .reject_book_ok
    inc dword [rsp+0x24]
.reject_book_ok:
    mov rax, [rel g_tracks+64]
    cmp rax, [rsp+0x58]
    je .reject_path_ok
    inc dword [rsp+0x24]
.reject_path_ok:
    lea rdx, [rel g_track_file_state]
    cmp dword [rdx], FEAT03_STATE0
    je .reject_state_ok
    inc dword [rsp+0x24]
.reject_state_ok:

.finish:
    cmp dword [rsp+0x24], 0
    je .normal_exit
    mov ecx, [rsp+0x20]
    imul ecx, ecx, 10
    add ecx, [rsp+0x24]
    cmp ecx, 255
    jbe .exit
    mov ecx, 255
    jmp .exit
.normal_exit:
    mov ecx, [rsp+0x20]
.exit:
    call [rel __imp_ExitProcess]
    hlt
