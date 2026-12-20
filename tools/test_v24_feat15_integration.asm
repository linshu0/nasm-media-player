; 与生产源码同对象链接的无窗口 FEAT-15 持久化/失败恢复夹具。
bits 64
default rel
%include "mediaplayer.asm"

%assign check_site 0
%macro EXPECT_EAX 1
    %assign check_site check_site + 1
    cmp eax, %1
    je %%ok
    mov r11d, check_site
    call feat15_fail
%%ok:
%endmacro

%macro EXPECT_DWORD 2
    %assign check_site check_site + 1
    cmp dword [rel %1], %2
    je %%ok
    mov r11d, check_site
    call feat15_fail
%%ok:
%endmacro

section .bss
feat15_fail_count resd 1
feat15_first_fail resd 1
feat15_argv resq 1
feat15_work_path resb MEDIA_PATH_CAPACITY_CHARS*2
feat15_identity_path resb TRACK_IDENTITY_PATH_CHARS*2

section .data
feat15_bad_root:
    dw 'Z',':','\','f','e','a','t','1','5','-','m','i','s','s','i','n','g','\',0
feat15_identity_file:
    dw 't','r','a','c','k','_','i','d','s','_','v','1','.','d','a','t',0
feat15_track_1: dw 'f','e','a','t','1','5','-','1',0
feat15_track_2: dw 'f','e','a','t','1','5','-','2',0
feat15_track_3: dw 'f','e','a','t','1','5','-','3',0
feat15_track_4: dw 'f','e','a','t','1','5','-','4',0

section .text

feat15_fail:
    inc dword [rel feat15_fail_count]
    cmp dword [rel feat15_first_fail], 0
    jne .done
    mov [rel feat15_first_fail], r11d
.done:
    ret

; rcx=目标，rdx=源 NUL 结尾宽字符串。
feat15_copy_wide:
    mov ax, [rdx]
    mov [rcx], ax
    add rdx, 2
    add rcx, 2
    test ax, ax
    jnz feat15_copy_wide
    ret

feat15_set_root:
    lea rcx, [rel g_path_buf]
    mov rdx, r8
    call feat15_copy_wide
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

feat15_init_identity:
    sub rsp, 0x28
    lea rcx, [rel feat15_identity_path]
    lea rdx, [rel feat15_work_path]
    call feat15_copy_wide
    lea rcx, [rel feat15_identity_path]
.scan:
    cmp word [rcx], 0
    je .slash
    add rcx, 2
    jmp .scan
.slash:
    mov word [rcx], '\'
    add rcx, 2
    lea rdx, [rel feat15_identity_file]
    call feat15_copy_wide
    lea rcx, [rel feat15_identity_path]
    call identity_runtime_init
    mov ecx, 1
    lea rdx, [rel feat15_track_1]
    call identity_runtime_assign
    mov ecx, 2
    lea rdx, [rel feat15_track_2]
    call identity_runtime_assign
    mov ecx, 3
    lea rdx, [rel feat15_track_3]
    call identity_runtime_assign
    mov ecx, 4
    lea rdx, [rel feat15_track_4]
    call identity_runtime_assign
    add rsp, 0x28
    ret

feat15_fill_queue:
    mov dword [rel g_queue_count], 4
    mov dword [rel g_queue_order], 4
    mov dword [rel g_queue_order+4], 1
    mov dword [rel g_queue_order+8], 2
    mov dword [rel g_queue_order+12], 3
    mov dword [rel g_view], VIEW_QUEUE
    mov dword [rel g_view_count], 4
    mov dword [rel g_view_order], 4
    mov dword [rel g_view_order+4], 1
    mov dword [rel g_view_order+8], 2
    mov dword [rel g_view_order+12], 3
    mov dword [rel g_scroll_top], 1
    ret

feat15_fill_playlist:
    mov dword [rel g_user_playlist_count], 1
    mov dword [rel g_user_playlist_counts], 4
    mov dword [rel g_user_playlist_tracks], 4
    mov dword [rel g_user_playlist_tracks+4], 1
    mov dword [rel g_user_playlist_tracks+8], 2
    mov dword [rel g_user_playlist_tracks+12], 2
    mov dword [rel g_view], VIEW_USER_BASE
    mov dword [rel g_view_count], 4
    mov dword [rel g_view_order], 4
    mov dword [rel g_view_order+4], 1
    mov dword [rel g_view_order+8], 2
    mov dword [rel g_view_order+12], 2
    mov dword [rel g_scroll_top], 1
    ret

global feat15_integration_entry
feat15_integration_entry:
    sub rsp, 0x48
    mov dword [rel feat15_fail_count], 0
    mov dword [rel feat15_first_fail], 0
    call [__imp_GetCommandLineW]
    mov rcx, rax
    lea rdx, [rsp+0x20]
    call [__imp_CommandLineToArgvW]
    test rax, rax
    jz .no_argv
    mov [rel feat15_argv], rax
    cmp dword [rsp+0x20], 2
    jl .no_argv
    mov rax, [rel feat15_argv]
    mov r8, [rax+8]
    lea rcx, [rel feat15_work_path]
    mov rdx, r8
    call feat15_copy_wide
    call feat15_set_root

    ; 无窗口布局夹具；验证失败回滚时滚动位置仍可保持。
    mov dword [rel g_track_count], 7
    call feat15_init_identity
    mov qword [rel g_hwnd], 0
    mov dword [rel g_clientW], 1200
    mov dword [rel g_clientH], 300
    mov dword [rel g_row_h], 42
    mov dword [rel g_sort_mode], 0
    mov dword [rel g_search_len], 0
    mov dword [rel g_multi_select], 0
    call layout_update

    ; 队列：唯一槽 [4,1,2,3]，源 0 放到原边界 3，最终槽 2。
    call feat15_fill_queue
    mov dword [rel g_current], 2
    mov dword [rel g_selected], 4
    mov dword [rel g_queue_dirty], 0
    mov ecx, VIEW_QUEUE
    xor edx, edx
    mov r8d, 4
    call drag_reorder_start
    EXPECT_EAX 1
    mov ecx, 3
    call drag_reorder_update
    EXPECT_EAX 3
    call drag_reorder_commit
    EXPECT_EAX 2
    mov ecx, eax
    call drag_reorder_ui_apply
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_order, 1
    EXPECT_DWORD g_queue_order+4, 2
    EXPECT_DWORD g_queue_order+8, 4
    EXPECT_DWORD g_queue_order+12, 3
    EXPECT_DWORD g_current, 2
    EXPECT_DWORD g_selected, 4
    EXPECT_DWORD g_scroll_top, 1
    EXPECT_DWORD g_queue_dirty, 0
    EXPECT_DWORD g_drag_reorder_failed, 0
    call drag_reorder_cancel

    ; 清内存后从真实 queue.dat 重载，顺序保持。
    mov dword [rel g_queue_count], 0
    mov dword [rel g_queue_order], 0
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_count, 4
    EXPECT_DWORD g_queue_order, 1
    EXPECT_DWORD g_queue_order+4, 2
    EXPECT_DWORD g_queue_order+8, 4
    EXPECT_DWORD g_queue_order+12, 3

    ; 歌单允许重复槽；[4,1,2,2] 源 0 移到末尾，原槽实例整体安全搬移。
    call feat15_fill_playlist
    mov dword [rel g_current], 2
    mov dword [rel g_selected], 4
    mov ecx, VIEW_USER_BASE
    xor edx, edx
    mov r8d, 4
    call drag_reorder_start
    EXPECT_EAX 1
    mov ecx, 4
    call drag_reorder_update
    EXPECT_EAX 4
    call drag_reorder_commit
    EXPECT_EAX 3
    mov ecx, eax
    call drag_reorder_ui_apply
    EXPECT_EAX 1
    EXPECT_DWORD g_user_playlist_tracks, 1
    EXPECT_DWORD g_user_playlist_tracks+4, 2
    EXPECT_DWORD g_user_playlist_tracks+8, 2
    EXPECT_DWORD g_user_playlist_tracks+12, 4
    EXPECT_DWORD g_current, 2
    EXPECT_DWORD g_selected, 4
    EXPECT_DWORD g_scroll_top, 1
    EXPECT_DWORD g_drag_reorder_failed, 0
    call drag_reorder_cancel

    ; 重新加载 playlists.dat，重复项和顺序都保持。
    mov dword [rel g_user_playlist_tracks], 0
    mov dword [rel g_user_playlist_tracks+4], 0
    mov dword [rel g_user_playlist_tracks+8], 0
    mov dword [rel g_user_playlist_tracks+12], 0
    call playlists_load
    EXPECT_DWORD g_user_playlist_count, 1
    EXPECT_DWORD g_user_playlist_counts, 4
    EXPECT_DWORD g_user_playlist_tracks, 1
    EXPECT_DWORD g_user_playlist_tracks+4, 2
    EXPECT_DWORD g_user_playlist_tracks+8, 2
    EXPECT_DWORD g_user_playlist_tracks+12, 4

    ; 队列落盘失败：无弹窗入口返回 0，内存顺序、当前/选择 ID、滚动全部恢复。
    call feat15_fill_queue
    lea r8, [rel feat15_bad_root]
    call feat15_set_root
    mov dword [rel g_current], 1
    mov dword [rel g_selected], 4
    mov dword [rel g_queue_dirty], 0
    mov ecx, VIEW_QUEUE
    mov edx, 1
    mov r8d, 4
    call drag_reorder_start
    EXPECT_EAX 1
    xor ecx, ecx
    call drag_reorder_update
    call drag_reorder_commit
    EXPECT_EAX 0
    mov ecx, eax
    call drag_reorder_ui_apply
    EXPECT_EAX 0
    EXPECT_DWORD g_queue_order, 4
    EXPECT_DWORD g_queue_order+4, 1
    EXPECT_DWORD g_queue_order+8, 2
    EXPECT_DWORD g_queue_order+12, 3
    EXPECT_DWORD g_current, 1
    EXPECT_DWORD g_selected, 4
    EXPECT_DWORD g_scroll_top, 1
    EXPECT_DWORD g_queue_dirty, 0
    EXPECT_DWORD g_drag_reorder_failed, 1
    EXPECT_DWORD g_drag_reorder_failed_view, VIEW_QUEUE
    call drag_reorder_cancel

    ; 歌单落盘失败采用同一恢复语义，且失败提示绑定当前歌单视图。
    call feat15_fill_playlist
    lea r8, [rel feat15_bad_root]
    call feat15_set_root
    mov dword [rel g_current], 2
    mov dword [rel g_selected], 1
    mov ecx, VIEW_USER_BASE
    xor edx, edx
    mov r8d, 4
    call drag_reorder_start
    EXPECT_EAX 1
    mov ecx, 4
    call drag_reorder_update
    call drag_reorder_commit
    EXPECT_EAX 3
    mov ecx, eax
    call drag_reorder_ui_apply
    EXPECT_EAX 0
    EXPECT_DWORD g_user_playlist_tracks, 4
    EXPECT_DWORD g_user_playlist_tracks+4, 1
    EXPECT_DWORD g_user_playlist_tracks+8, 2
    EXPECT_DWORD g_user_playlist_tracks+12, 2
    EXPECT_DWORD g_current, 2
    EXPECT_DWORD g_selected, 1
    EXPECT_DWORD g_scroll_top, 1
    EXPECT_DWORD g_drag_reorder_failed, 1
    EXPECT_DWORD g_drag_reorder_failed_view, VIEW_USER_BASE

    mov ecx, [rel feat15_first_fail]
    test ecx, ecx
    jnz .exit_code
    mov ecx, [rel feat15_fail_count]
.exit_code:
    call [__imp_ExitProcess]

.no_argv:
    mov ecx, 250
    call [__imp_ExitProcess]
