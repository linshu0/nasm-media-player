; ============================================================
; 批量勾选与批量操作（加入歌单 / 队列 / 收藏）
; ============================================================
section .bss
g_multi_select      resd 1
g_checked_tracks    resb MAX_TRACKS
g_btn_multi_x       resd 1
g_batch_all_x       resd 1
g_batch_playlist_x  resd 1
g_batch_queue_x     resd 1
g_batch_fav_x       resd 1
g_batch_done_x      resd 1
g_sel_count_buf     resb 64

section .data
s_ui_multi:
    dw 0x591A, 0x9009, 0
s_ui_select_all:
    dw 0x5168, 0x9009, 0
s_ui_select_none:
    dw 0x53D6, 0x6D88, 0x5168, 0x9009, 0
s_ui_add_playlist:
    dw 0x52A0, 0x6B4C, 0x5355, 0
s_ui_add_queue:
    dw 0x52A0, 0x961F, 0x5217, 0
s_ui_favorite:
    dw 0x6536, 0x85CF, 0
s_ui_unfavorite:
    dw 0x53D6, 0x6D88, 0x6536, 0x85CF, 0
s_ui_batch_remove_playlist:
    dw 0x79FB, 0x51FA, 0x6B4C, 0x5355, 0
s_ui_batch_remove_queue:
    dw 0x79FB, 0x51FA, 0x961F, 0x5217, 0
s_ui_done:
    dw 0x5B8C, 0x6210, 0
s_ui_selected_fmt:
    dw 0x5DF2, 0x9009, 0x0020, 0x0025, 0x0064, 0x0020, 0x9879, 0
s_ico_checkmark:
    dw 0xE73E, 0

section .text

batch_reset:
    mov dword [rel g_multi_select], 0
    lea r8, [rel g_checked_tracks]
    xor r9d, r9d
.clr:
    cmp r9d, MAX_TRACKS
    jge .done
    mov byte [r8+r9], 0
    inc r9d
    jmp .clr
.done:
    ret

batch_clear_checks:
    lea r8, [rel g_checked_tracks]
    xor r9d, r9d
.clr:
    cmp r9d, MAX_TRACKS
    jge .done
    mov byte [r8+r9], 0
    inc r9d
    jmp .clr
.done:
    ret

batch_toggle_mode:
    sub rsp, 0x28
    cmp dword [rel g_multi_select], 0
    jne .off
    mov dword [rel g_multi_select], 1
    call batch_clear_checks
    call invalidate_window
    jmp .done
.off:
    call batch_reset
    call invalidate_window
.done:
    add rsp, 0x28
    ret

batch_exit_mode:
    sub rsp, 0x28
    call batch_reset
    call invalidate_window
    add rsp, 0x28
    ret

; 当前视图全部曲目是否都已勾选（eax=1/0）
batch_all_visible_selected:
    mov ecx, [rel g_view_count]
    test ecx, ecx
    jz .none
    xor edx, edx
    lea r8, [rel g_view_order]
    lea r9, [rel g_checked_tracks]
.loop:
    cmp edx, ecx
    jge .yes
    mov eax, [r8+rdx*4]
    cmp byte [r9+rax], 0
    je .none
    inc edx
    jmp .loop
.yes:
    mov eax, 1
    ret
.none:
    xor eax, eax
    ret

batch_toggle_all:
    sub rsp, 0x38
    call batch_all_visible_selected
    test eax, eax
    jnz .clear
    mov byte [rsp+0x20], 1
    jmp .apply
.clear:
    mov byte [rsp+0x20], 0
.apply:
    xor ecx, ecx
    lea r8, [rel g_view_order]
    lea r9, [rel g_checked_tracks]
.loop:
    cmp ecx, [rel g_view_count]
    jge .done
    mov eax, [r8+rcx*4]
    mov dl, byte [rsp+0x20]
    mov [r9+rax], dl
    inc ecx
    jmp .loop
.done:
    call invalidate_rows_region
    add rsp, 0x38
    ret

; 已勾选集合非空且全部已收藏返回 1，否则返回 0
batch_all_selected_favorited:
    xor eax, eax
    xor edx, edx
    mov ecx, TRACK_COUNT
    lea r8, [rel g_checked_tracks]
    lea r9, [rel g_tracks]
.loop:
    cmp ecx, [rel g_track_count]
    jge .done
    cmp byte [r8+rcx], 0
    je .next
    inc edx
    mov eax, ecx
    imul eax, TRACK_SIZE
    cmp byte [r9+rax+60], 0
    je .not_all
    mov eax, 1
.next:
    inc ecx
    jmp .loop
.not_all:
    xor eax, eax
    ret
.done:
    test edx, edx
    jz .not_all
    mov eax, 1
    ret

; Ctrl+A / 全选：强制全部置为已勾选，不切换取消
batch_select_all:
    sub rsp, 0x28
    xor ecx, ecx
    lea r8, [rel g_view_order]
    lea r9, [rel g_checked_tracks]
.loop:
    cmp ecx, [rel g_view_count]
    jge .done
    mov eax, [r8+rcx*4]
    mov byte [r9+rax], 1
    inc ecx
    jmp .loop
.done:
    call invalidate_rows_region
    add rsp, 0x28
    ret

; 已勾选且有效（导入）的曲目数，eax
batch_count_selected:
    xor eax, eax
    mov ecx, TRACK_COUNT
    lea r8, [rel g_checked_tracks]
.loop:
    cmp ecx, [rel g_track_count]
    jge .done
    cmp byte [r8+rcx], 0
    je .next
    inc eax
.next:
    inc ecx
    jmp .loop
.done:
    ret

; ecx=歌单索引；把全部勾选曲目加入该歌单，返回加入数量 eax
batch_add_to_playlist:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov dword [rsp+0x24], 0
    mov dword [rsp+0x28], TRACK_COUNT
.loop:
    mov eax, [rsp+0x28]
    cmp eax, [rel g_track_count]
    jge .done
    lea r8, [rel g_checked_tracks]
    cmp byte [r8+rax], 0
    je .next
    mov ecx, [rsp+0x20]
    mov edx, eax
    call playlist_add_track
    add [rsp+0x24], eax
.next:
    inc dword [rsp+0x28]
    jmp .loop
.done:
    call invalidate_window
    mov eax, [rsp+0x24]
    add rsp, 0x38
    ret

batch_add_queue:
    sub rsp, 0x38
    mov dword [rsp+0x20], TRACK_COUNT
.loop:
    mov eax, [rsp+0x20]
    cmp eax, [rel g_track_count]
    jge .done
    lea r8, [rel g_checked_tracks]
    cmp byte [r8+rax], 0
    je .next
    mov ecx, eax
    call queue_add_track
.next:
    inc dword [rsp+0x20]
    jmp .loop
.done:
    call invalidate_window
    add rsp, 0x38
    ret

batch_add_favorites:
    sub rsp, 0x38
    ; 已全部收藏则取消收藏，否则全部设为收藏
    call batch_all_selected_favorited
    test eax, eax
    jnz .clear
    mov byte [rsp+0x20], 1
    jmp .apply
.clear:
    mov byte [rsp+0x20], 0
.apply:
    mov ecx, TRACK_COUNT
.loop:
    cmp ecx, [rel g_track_count]
    jge .done
    lea r8, [rel g_checked_tracks]
    cmp byte [r8+rcx], 0
    je .next
    mov eax, ecx
    imul eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    add rax, rdx
    mov dl, byte [rsp+0x20]
    mov byte [rax+60], dl
.next:
    inc ecx
    jmp .loop
.done:
    cmp dword [rel g_view], VIEW_FAV
    jne .redraw
    call rebuild_view
    call layout_update
.redraw:
    call invalidate_window
    add rsp, 0x38
    ret

; 在当前用户歌单视图中批量移除已勾选曲目
batch_remove_from_playlist:
    sub rsp, 0x38
    mov eax, [rel g_view]
    sub eax, VIEW_USER_BASE
    js .done
    cmp eax, [rel g_user_playlist_count]
    jae .done
    mov [rsp+0x20], eax
    mov dword [rsp+0x24], TRACK_COUNT
.loop:
    mov eax, [rsp+0x24]
    cmp eax, [rel g_track_count]
    jge .finish
    lea r8, [rel g_checked_tracks]
    cmp byte [r8+rax], 0
    je .next
    mov ecx, [rsp+0x20]
    mov edx, eax
    call playlist_remove_track_raw
.next:
    inc dword [rsp+0x24]
    jmp .loop
.finish:
    ; 修复 R4/F-09：批量循环只改内存，结束时统一保存一次
    call playlists_save
    call batch_clear_checks
    call rebuild_view
    call layout_update
    call invalidate_window
.done:
    add rsp, 0x38
    ret

; 在当前播放队列视图中批量移除已勾选曲目
batch_remove_from_queue:
    sub rsp, 0x38
    cmp dword [rel g_view], VIEW_QUEUE
    jne .done
    mov dword [rsp+0x20], TRACK_COUNT
.loop:
    mov eax, [rsp+0x20]
    cmp eax, [rel g_track_count]
    jge .finish
    lea r8, [rel g_checked_tracks]
    cmp byte [r8+rax], 0
    je .next
    mov ecx, eax
    call queue_remove_track_raw
.next:
    inc dword [rsp+0x20]
    jmp .loop
.finish:
    ; 修复 R4/F-09：批量循环只改内存，结束时统一保存一次
    call queue_save_file
    call batch_clear_checks
    call rebuild_view
    call layout_update
    call invalidate_window
.done:
    add rsp, 0x38
    ret

show_batch_playlist_menu:
    sub rsp, 0x58
    call [__imp_CreatePopupMenu]
    test rax, rax
    jz .done
    mov [rsp+0x30], rax
    mov dword [rsp+0x48], 0
.loop:
    mov eax, [rsp+0x48]
    cmp eax, [rel g_user_playlist_count]
    jge .new_item
    mov edx, eax
    shl edx, 7
    lea r9, [rel g_user_playlist_names]
    add r9, rdx
    mov r8d, CMD_BATCH_PLAYLIST_BASE
    add r8d, eax
    mov rcx, [rsp+0x30]
    xor edx, edx
    call [__imp_AppendMenuW]
    inc dword [rsp+0x48]
    jmp .loop
.new_item:
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_BATCH_PLAYLIST_NEW
    lea r9, [rel s_new_playlist]
    call [__imp_AppendMenuW]
    lea rcx, [rsp+0x38]
    call [__imp_GetCursorPos]
    mov rcx, [rel g_hwnd]
    call [__imp_SetForegroundWindow]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, [rsp+0x38]
    mov r9d, [rsp+0x3C]
    mov rax, [rel g_hwnd]
    mov [rsp+0x20], rax
    mov qword [rsp+0x28], 0
    call [__imp_TrackPopupMenuEx]
    mov rcx, [rel g_hwnd]
    xor edx, edx
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_PostMessageW]
    mov rcx, [rsp+0x30]
    call [__imp_DestroyMenu]
.done:
    add rsp, 0x58
    ret

; 多项选择模式下绘制工具栏按钮与已选数量
draw_batch_toolbar:
    sub rsp, 0x38
    call batch_count_selected
    mov [rsp+0x20], eax
    lea rcx, [rel g_sel_count_buf]
    lea rdx, [rel s_ui_selected_fmt]
    mov r8d, eax
    xor eax, eax
    call [__imp_wsprintfW]
    SET_TEXT g_font_12, g_clr_text3, FLAG_LEFT, 26
    lea rcx, [rel g_sel_count_buf]
    mov edx, [rel g_batch_all_x]
    sub edx, 100
    mov r8d, [rel g_toolbarY]
    add r8d, 11
    mov r9d, 96
    call text_line
    call batch_all_visible_selected
    lea rcx, [rel s_ui_select_all]
    test eax, eax
    jz .all_text_ok
    lea rcx, [rel s_ui_select_none]
.all_text_ok:
    SET_TEXT g_font_12, g_clr_text2, FLAG_CENTER, 26
    mov edx, [rel g_batch_all_x]
    mov r8d, [rel g_toolbarY]
    add r8d, 11
    mov r9d, 78
    call text_line
    lea rcx, [rel s_ui_add_playlist]
    mov eax, [rel g_view]
    sub eax, VIEW_USER_BASE
    js .pl_label_ok
    cmp eax, [rel g_user_playlist_count]
    jae .pl_label_ok
    lea rcx, [rel s_ui_batch_remove_playlist]
.pl_label_ok:
    SET_TEXT g_font_12, g_clr_text2, FLAG_CENTER, 26
    mov edx, [rel g_batch_playlist_x]
    mov r8d, [rel g_toolbarY]
    add r8d, 11
    mov r9d, 78
    call text_line
    lea rcx, [rel s_ui_add_queue]
    cmp dword [rel g_view], VIEW_QUEUE
    jne .queue_label_ok
    lea rcx, [rel s_ui_batch_remove_queue]
.queue_label_ok:
    SET_TEXT g_font_12, g_clr_text2, FLAG_CENTER, 26
    mov edx, [rel g_batch_queue_x]
    mov r8d, [rel g_toolbarY]
    add r8d, 11
    mov r9d, 64
    call text_line
    call batch_all_selected_favorited
    lea rcx, [rel s_ui_favorite]
    test eax, eax
    jz .fav_label_ok
    lea rcx, [rel s_ui_unfavorite]
.fav_label_ok:
    SET_TEXT g_font_12, g_clr_text2, FLAG_CENTER, 26
    mov edx, [rel g_batch_fav_x]
    mov r8d, [rel g_toolbarY]
    add r8d, 11
    mov r9d, 54
    call text_line
    SET_TEXT g_font_12, g_clr_accent, FLAG_CENTER, 26
    lea rcx, [rel s_ui_done]
    mov edx, [rel g_batch_done_x]
    mov r8d, [rel g_toolbarY]
    add r8d, 11
    mov r9d, 58
    call text_line
    add rsp, 0x38
    ret
