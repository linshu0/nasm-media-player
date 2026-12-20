; FEAT-16 与生产源码同对象链接的无窗口事务/重启夹具。
bits 64
default rel
%include "mediaplayer.asm"

%assign check_site 0
%macro EXPECT_EAX 1
    %assign check_site check_site+1
    cmp eax, %1
    je %%ok
    mov r11d, check_site
    call feat16_fail
%%ok:
%endmacro

%macro EXPECT_DWORD 2
    %assign check_site check_site+1
    cmp dword [rel %1], %2
    je %%ok
    mov r11d, check_site
    call feat16_fail
%%ok:
%endmacro

section .bss
feat16_failed resd 1
feat16_first resd 1
feat16_argv resq 1
feat16_work resb MEDIA_PATH_CAPACITY_CHARS*2
feat16_identity_path resb TRACK_IDENTITY_PATH_CHARS*2

section .data
feat16_bad_root:
    dw 'Z',':','\','f','e','a','t','1','6','-','m','i','s','s','i','n','g','\',0
feat16_identity_file:
    dw 't','r','a','c','k','_','i','d','s','_','v','1','.','d','a','t',0
track1: dw 'f','e','a','t','1','6','-','1',0
track2: dw 'f','e','a','t','1','6','-','2',0
track3: dw 'f','e','a','t','1','6','-','3',0
track4: dw 'f','e','a','t','1','6','-','4',0
track5: dw 'f','e','a','t','1','6','-','5',0
track6: dw 'f','e','a','t','1','6','-','6',0
track7: dw 'f','e','a','t','1','6','-','7',0

section .text
feat16_fail:
    inc dword [rel feat16_failed]
    cmp dword [rel feat16_first], 0
    jne .done
    mov [rel feat16_first], r11d
.done:
    ret

feat16_copy_wide:
    mov ax, [rdx]
    mov [rcx], ax
    add rdx, 2
    add rcx, 2
    test ax, ax
    jnz feat16_copy_wide
    ret

feat16_set_root:
    lea rcx, [rel g_path_buf]
    mov rdx, r8
    call feat16_copy_wide
    lea rcx, [rel g_path_buf]
.scan:
    cmp word [rcx], 0
    je .slash
    add rcx, 2
    jmp .scan
.slash:
    mov word [rcx], '\'
    mov word [rcx+2], 0
    ret

feat16_clear_checks:
    lea r10, [rel g_checked_tracks]
    xor eax, eax
.loop:
    cmp eax, MAX_TRACKS
    jge .done
    mov byte [r10+rax], 0
    inc eax
    jmp .loop
.done:
    ret

feat16_init_identity:
    sub rsp, 0x28
    lea rcx, [rel feat16_identity_path]
    lea rdx, [rel feat16_work]
    call feat16_copy_wide
    lea rcx, [rel feat16_identity_path]
.scan:
    cmp word [rcx], 0
    je .slash
    add rcx, 2
    jmp .scan
.slash:
    mov word [rcx], '\'
    add rcx, 2
    lea rdx, [rel feat16_identity_file]
    call feat16_copy_wide
    lea rcx, [rel feat16_identity_path]
    call identity_runtime_init
    mov ecx, 1
    lea rdx, [rel track1]
    call identity_runtime_assign
    mov ecx, 2
    lea rdx, [rel track2]
    call identity_runtime_assign
    mov ecx, 3
    lea rdx, [rel track3]
    call identity_runtime_assign
    mov ecx, 4
    lea rdx, [rel track4]
    call identity_runtime_assign
    mov ecx, 5
    lea rdx, [rel track5]
    call identity_runtime_assign
    mov ecx, 6
    lea rdx, [rel track6]
    call identity_runtime_assign
    ; 槽 7 故意稍后注册，用于真实的部分成功/失败汇总。
    add rsp, 0x28
    ret

feat16_assign7:
    sub rsp, 0x28
    mov ecx, 7
    lea rdx, [rel track7]
    call identity_runtime_assign
    add rsp, 0x28
    ret

feat16_reset_favorites:
    mov dword [rel g_track_count], 8
    mov eax, TRACK_COUNT
    lea r10, [rel g_tracks]
.loop:
    cmp eax, [rel g_track_count]
    jge .done
    imul edx, eax, TRACK_SIZE
    mov byte [r10+rdx+60], 0
    inc eax
    jmp .loop
.done:
    ret

feat16_seed_playlist:
    ; [4,2,3,1]
    mov dword [rel g_user_playlist_count], 1
    mov dword [rel g_user_playlist_counts], 4
    mov dword [rel g_user_playlist_tracks], 4
    mov dword [rel g_user_playlist_tracks+4], 2
    mov dword [rel g_user_playlist_tracks+8], 3
    mov dword [rel g_user_playlist_tracks+12], 1
    mov dword [rel g_view], VIEW_USER_BASE
    ret

feat16_seed_queue:
    mov dword [rel g_queue_count], 4
    mov dword [rel g_queue_order], 4
    mov dword [rel g_queue_order+4], 2
    mov dword [rel g_queue_order+8], 1
    mov dword [rel g_queue_order+12], 3
    mov dword [rel g_view], VIEW_QUEUE
    ret

feat16_reload_playlist:
    sub rsp, 0x28
    mov dword [rel g_user_playlist_counts], 0
    mov dword [rel g_user_playlist_tracks], 0
    mov dword [rel g_user_playlist_tracks+4], 0
    mov dword [rel g_user_playlist_tracks+8], 0
    mov dword [rel g_user_playlist_tracks+12], 0
    mov dword [rel g_user_playlist_tracks+16], 0
    call playlists_load
    add rsp, 0x28
    ret

feat16_reload_queue:
    sub rsp, 0x28
    mov dword [rel g_queue_count], 0
    mov dword [rel g_queue_order], 0
    mov dword [rel g_queue_order+4], 0
    mov dword [rel g_queue_order+8], 0
    mov dword [rel g_queue_order+12], 0
    mov dword [rel g_queue_order+16], 0
    call queue_load_file
    add rsp, 0x28
    ret

global feat16_integration_entry
feat16_integration_entry:
    sub rsp, 0x58
    mov dword [rel feat16_failed], 0
    mov dword [rel feat16_first], 0
    call [__imp_GetCommandLineW]
    mov rcx, rax
    lea rdx, [rsp+0x20]
    call [__imp_CommandLineToArgvW]
    test rax, rax
    jz .no_argv
    mov [rel feat16_argv], rax
    cmp dword [rsp+0x20], 2
    jl .no_argv
    mov rax, [rel feat16_argv]
    mov r8, [rax+8]
    lea rcx, [rel feat16_work]
    mov rdx, r8
    call feat16_copy_wide
    lea r8, [rel feat16_work]
    call feat16_set_root

    mov dword [rel g_track_count], 8
    mov dword [rel g_hwnd], 0
    mov dword [rel g_sort_mode], 0
    mov dword [rel g_search_len], 0
    mov dword [rel g_clientW], 1200
    mov dword [rel g_clientH], 360
    mov dword [rel g_row_h], 42
    call feat16_init_identity
    call feat16_reset_favorites
    call layout_update

    ; 1. 部分成功：槽 5 加入，缺稳定 ID 的槽 7 失败；重复项跳过。
    mov dword [rel g_user_playlist_count], 1
    mov dword [rel g_user_playlist_counts], 2
    mov dword [rel g_user_playlist_tracks], 2
    mov dword [rel g_user_playlist_tracks+4], 1
    mov dword [rel g_view], VIEW_USER_BASE
    call feat16_clear_checks
    mov byte [rel g_checked_tracks+2], 1
    mov byte [rel g_checked_tracks+5], 1
    mov byte [rel g_checked_tracks+7], 1
    xor ecx, ecx
    call batch_add_to_playlist
    EXPECT_EAX 1
    EXPECT_DWORD g_batch_result_success, 1
    EXPECT_DWORD g_batch_result_fail, 1
    EXPECT_DWORD g_batch_result_skip, 1
    EXPECT_DWORD g_user_playlist_counts, 3
    EXPECT_DWORD g_user_playlist_tracks+8, 5
    EXPECT_DWORD g_batch_undo_available, 1
    EXPECT_DWORD g_batch_undo_kind, BATCH_UNDO_ADD_PLAYLIST
    call feat16_reload_playlist
    EXPECT_DWORD g_user_playlist_counts, 3
    EXPECT_DWORD g_user_playlist_tracks+8, 5
    mov dword [rel g_multi_select], 1
    mov ecx, VK_Z
    mov edx, 1                 ; Ctrl
    xor r8d, r8d
    call main_keydown
    EXPECT_EAX 1
    EXPECT_DWORD g_user_playlist_counts, 2
    EXPECT_DWORD g_user_playlist_tracks, 2
    EXPECT_DWORD g_user_playlist_tracks+4, 1
    EXPECT_DWORD g_batch_undo_available, 0
    call feat16_reload_playlist
    EXPECT_DWORD g_user_playlist_counts, 2

    ; 2. 歌单移除按原顺序/位置恢复，并在真实文件重载后保持。
    call feat16_seed_playlist
    call batch_save_playlists_transaction
    EXPECT_EAX 1
    call feat16_clear_checks
    mov byte [rel g_checked_tracks+2], 1
    mov byte [rel g_checked_tracks+1], 1
    call batch_remove_from_playlist
    EXPECT_EAX 2
    EXPECT_DWORD g_user_playlist_counts, 2
    EXPECT_DWORD g_user_playlist_tracks, 4
    EXPECT_DWORD g_user_playlist_tracks+4, 3
    EXPECT_DWORD g_batch_undo_kind, BATCH_UNDO_REMOVE_PLAYLIST
    call batch_undo_last
    EXPECT_EAX 1
    EXPECT_DWORD g_user_playlist_counts, 4
    EXPECT_DWORD g_user_playlist_tracks, 4
    EXPECT_DWORD g_user_playlist_tracks+4, 2
    EXPECT_DWORD g_user_playlist_tracks+8, 3
    EXPECT_DWORD g_user_playlist_tracks+12, 1
    call feat16_reload_playlist
    EXPECT_DWORD g_user_playlist_tracks, 4
    EXPECT_DWORD g_user_playlist_tracks+4, 2

    ; 3. 连续两批只撤销最近一批，不误删第一批新增。
    mov dword [rel g_user_playlist_counts], 2
    mov dword [rel g_user_playlist_tracks], 2
    mov dword [rel g_user_playlist_tracks+4], 1
    call feat16_clear_checks
    mov byte [rel g_checked_tracks+5], 1
    xor ecx, ecx
    call batch_add_to_playlist
    call feat16_clear_checks
    mov byte [rel g_checked_tracks+6], 1
    xor ecx, ecx
    call batch_add_to_playlist
    EXPECT_DWORD g_user_playlist_counts, 4
    EXPECT_DWORD g_user_playlist_tracks+12, 6
    call batch_undo_last
    EXPECT_EAX 1
    EXPECT_DWORD g_user_playlist_counts, 3
    EXPECT_DWORD g_user_playlist_tracks+8, 5
    EXPECT_DWORD g_batch_undo_available, 0
    call batch_undo_last
    EXPECT_EAX 0

    ; 4. 队列加入只撤销本次新增；移除后恢复精确顺序。
    call feat16_seed_queue
    mov dword [rel g_queue_dirty], 0
    call queue_save_file_no_notify
    EXPECT_EAX 1
    call feat16_clear_checks
    mov byte [rel g_checked_tracks+2], 1
    mov byte [rel g_checked_tracks+5], 1
    call batch_add_queue
    EXPECT_EAX 1
    EXPECT_DWORD g_batch_result_success, 1
    EXPECT_DWORD g_batch_result_skip, 1
    EXPECT_DWORD g_queue_count, 5
    call feat16_reload_queue
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_count, 5
    call batch_undo_last
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_count, 4
    EXPECT_DWORD g_queue_order, 4
    EXPECT_DWORD g_queue_order+4, 2
    call feat16_reload_queue
    EXPECT_DWORD g_queue_count, 4
    EXPECT_DWORD g_queue_order+12, 3
    call feat16_clear_checks
    mov byte [rel g_checked_tracks+1], 1
    mov byte [rel g_checked_tracks+2], 1
    call batch_remove_from_queue
    EXPECT_EAX 2
    EXPECT_DWORD g_queue_count, 2
    EXPECT_DWORD g_queue_order, 4
    EXPECT_DWORD g_queue_order+4, 3
    call batch_undo_last
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_count, 4
    EXPECT_DWORD g_queue_order+4, 2
    EXPECT_DWORD g_queue_order+8, 1
    call feat16_reload_queue
    EXPECT_DWORD g_queue_order+8, 1

    ; 5. 收藏混合操作跳过原有收藏；重启重载；撤销只移除本次新增。
    call feat16_reset_favorites
    lea r10, [rel g_tracks]
    mov byte [r10+2*TRACK_SIZE+60], 1
    call feat16_clear_checks
    mov byte [rel g_checked_tracks+2], 1
    mov byte [rel g_checked_tracks+5], 1
    mov byte [rel g_checked_tracks+6], 1
    call batch_add_favorites
    EXPECT_EAX 2
    EXPECT_DWORD g_batch_result_success, 2
    EXPECT_DWORD g_batch_result_skip, 1
    EXPECT_DWORD g_batch_undo_kind, BATCH_UNDO_FAVORITE
    EXPECT_DWORD g_batch_undo_changed_count, 2
    call feat16_reset_favorites
    call batch_favorites_load
    EXPECT_EAX 1
    lea r10, [rel g_tracks]
    movzx eax, byte [r10+2*TRACK_SIZE+60]
    EXPECT_EAX 1
    movzx eax, byte [r10+5*TRACK_SIZE+60]
    EXPECT_EAX 1
    movzx eax, byte [r10+6*TRACK_SIZE+60]
    EXPECT_EAX 1
    call batch_undo_last
    EXPECT_EAX 1
    lea r10, [rel g_tracks]
    movzx eax, byte [r10+2*TRACK_SIZE+60]
    EXPECT_EAX 1
    movzx eax, byte [r10+5*TRACK_SIZE+60]
    EXPECT_EAX 0
    movzx eax, byte [r10+6*TRACK_SIZE+60]
    EXPECT_EAX 0
    call feat16_reset_favorites
    call batch_favorites_load
    lea r10, [rel g_tracks]
    movzx eax, byte [r10+2*TRACK_SIZE+60]
    EXPECT_EAX 1
    movzx eax, byte [r10+5*TRACK_SIZE+60]
    EXPECT_EAX 0

    ; 6. 批量取消收藏恢复原收藏；撤销保存失败保留记录和事务后内存，可重试。
    call feat16_reset_favorites
    lea r10, [rel g_tracks]
    mov byte [r10+2*TRACK_SIZE+60], 1
    mov byte [r10+4*TRACK_SIZE+60], 1
    call feat16_clear_checks
    mov byte [rel g_checked_tracks+2], 1
    mov byte [rel g_checked_tracks+4], 1
    call batch_add_favorites
    EXPECT_EAX 2
    EXPECT_DWORD g_batch_undo_kind, BATCH_UNDO_UNFAVORITE
    lea r10, [rel g_tracks]
    movzx eax, byte [r10+2*TRACK_SIZE+60]
    EXPECT_EAX 0
    movzx eax, byte [r10+4*TRACK_SIZE+60]
    EXPECT_EAX 0
    lea r8, [rel feat16_bad_root]
    call feat16_set_root
    call batch_undo_last
    EXPECT_EAX 0
    EXPECT_DWORD g_batch_undo_available, 1
    EXPECT_DWORD g_batch_feedback_mode, BATCH_FEEDBACK_UNDO_FAILED
    lea r10, [rel g_tracks]
    movzx eax, byte [r10+2*TRACK_SIZE+60]
    EXPECT_EAX 0
    lea r8, [rel feat16_work]
    call feat16_set_root
    call batch_undo_last
    EXPECT_EAX 1
    EXPECT_DWORD g_batch_undo_available, 0
    lea r10, [rel g_tracks]
    movzx eax, byte [r10+2*TRACK_SIZE+60]
    EXPECT_EAX 1
    movzx eax, byte [r10+4*TRACK_SIZE+60]
    EXPECT_EAX 1
    call feat16_reset_favorites
    call batch_favorites_load
    lea r10, [rel g_tracks]
    movzx eax, byte [r10+4*TRACK_SIZE+60]
    EXPECT_EAX 1

    ; 7. 失败批量不能冒充成功或冲掉旧撤销；歌单/队列内存回滚。
    call feat16_seed_playlist
    call batch_save_playlists_transaction
    EXPECT_EAX 1
    call feat16_assign7
    call feat16_clear_checks
    mov byte [rel g_checked_tracks+7], 1
    call batch_add_favorites
    EXPECT_EAX 1
    EXPECT_DWORD g_batch_undo_kind, BATCH_UNDO_FAVORITE
    lea r8, [rel feat16_bad_root]
    call feat16_set_root
    call feat16_clear_checks
    mov byte [rel g_checked_tracks+5], 1
    xor ecx, ecx
    call batch_add_to_playlist
    EXPECT_EAX 0
    EXPECT_DWORD g_batch_result_success, 0
    EXPECT_DWORD g_batch_result_fail, 1
    EXPECT_DWORD g_user_playlist_counts, 4
    EXPECT_DWORD g_user_playlist_tracks+12, 1
    EXPECT_DWORD g_batch_undo_available, 1
    EXPECT_DWORD g_batch_undo_kind, BATCH_UNDO_FAVORITE
    call batch_undo_last
    EXPECT_EAX 0
    EXPECT_DWORD g_batch_undo_available, 1
    lea r8, [rel feat16_work]
    call feat16_set_root
    call batch_undo_last
    EXPECT_EAX 1
    EXPECT_DWORD g_batch_undo_available, 0

    ; 队列保存失败同样回滚并恢复原 dirty 状态。
    call feat16_seed_queue
    mov dword [rel g_queue_dirty], 0
    call queue_save_file_no_notify
    lea r8, [rel feat16_bad_root]
    call feat16_set_root
    call feat16_clear_checks
    mov byte [rel g_checked_tracks+5], 1
    call batch_add_queue
    EXPECT_EAX 0
    EXPECT_DWORD g_queue_count, 4
    EXPECT_DWORD g_queue_order+12, 3
    EXPECT_DWORD g_queue_dirty, 0
    EXPECT_DWORD g_batch_result_fail, 1
    lea r8, [rel feat16_work]
    call feat16_set_root

    mov ecx, [rel feat16_first]
    test ecx, ecx
    jnz .exit_code
    mov ecx, [rel feat16_failed]
.exit_code:
    call [__imp_ExitProcess]
.no_argv:
    mov ecx, 250
    call [__imp_ExitProcess]
