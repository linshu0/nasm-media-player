; ============================================================
; 系统托盘：图标、提示、右键菜单
; ============================================================
section .bss
g_nid           resb 1000
g_tray_added    resd 1
g_tray_sleep_text resb 256

section .data
s_tray_hide_title:
    dw 0x5A92, 0x4F53, 0x64AD, 0x653E, 0x5668, 0
s_tray_hide_info:
    dw 0x5DF2, 0x6700, 0x5C0F, 0x5316, 0x5230, 0x6258, 0x76D8, 0xFF0C, 0x70B9, 0x51FB, 0x6258, 0x76D8, 0x56FE, 0x6807, 0x53EF, 0x6062, 0x590D, 0x64AD, 0x653E, 0x5668, 0
s_tray_sleep_title:
    dw 0x7761, 0x7720, 0x5B9A, 0x65F6, 0x0000
s_tray_sleep_remaining:
    dw 0x7761, 0x7720, 0x5B9A, 0x65F6, 0xFF1A, 0x0025, 0x0075, 0x0020, 0x79D2, 0x540E, 0x505C, 0x6B62, 0x0000
s_tray_sleep_track_end_status:
    dw 0x7761, 0x7720, 0x5B9A, 0x65F6, 0xFF1A, 0x672C, 0x66F2, 0x7ED3, 0x675F, 0x540E, 0x505C, 0x6B62, 0x0000
s_tray_sleep_off_status:
    dw 0x7761, 0x7720, 0x5B9A, 0x65F6, 0xFF1A, 0x5173, 0x95ED, 0x0000
s_tray_sleep_cancel:
    dw 0x53D6, 0x6D88, 0x7761, 0x7720, 0x5B9A, 0x65F6, 0x0000
s_tray_sleep_15:
    dw 0x0031, 0x0035, 0x0020, 0x5206, 0x949F, 0x0000
s_tray_sleep_30:
    dw 0x0033, 0x0030, 0x0020, 0x5206, 0x949F, 0x0000
s_tray_sleep_60:
    dw 0x0036, 0x0030, 0x0020, 0x5206, 0x949F, 0x0000
s_tray_sleep_track_end:
    dw 0x672C, 0x66F2, 0x7ED3, 0x675F, 0x540E, 0x505C, 0x6B62, 0x0000

section .text

tray_init:
    sub rsp, 0x28
    lea rax, [rel g_nid]
    mov dword [rax], 976
    mov rcx, [rel g_hwnd]
    mov [rax+8], rcx
    mov dword [rax+16], 1
    mov dword [rax+20], 7
    mov dword [rax+24], TRAY_CALLBACK
    mov rcx, [rel g_hInst]
    mov edx, 101
    call [__imp_LoadIconW]
    test rax, rax
    jnz .have_icon
    xor ecx, ecx
    mov edx, 32512
    call [__imp_LoadIconW]
.have_icon:
    mov [rel g_nid+32], rax
    lea rcx, [rel g_nid+40]
    lea rdx, [rel s_app_name]
    mov r8d, 128
    call [__imp_lstrcpynW]
    xor ecx, ecx
    lea rdx, [rel g_nid]
    call [__imp_Shell_NotifyIconW]
    test eax, eax
    jz .done
    mov dword [rel g_tray_added], 1
.done:
    add rsp, 0x28
    ret

tray_shutdown:
    sub rsp, 0x28
    cmp dword [rel g_tray_added], 0
    je .done
    mov ecx, 2
    lea rdx, [rel g_nid]
    call [__imp_Shell_NotifyIconW]
    mov dword [rel g_tray_added], 0
.done:
    add rsp, 0x28
    ret

tray_show_main:
    sub rsp, 0x28
    mov rcx, [rel g_hwnd]
    call [__imp_IsIconic]
    test eax, eax
    jz .show
    mov rcx, [rel g_hwnd]
    mov edx, SW_RESTORE
    call [__imp_ShowWindow]
    jmp .front
.show:
    mov rcx, [rel g_hwnd]
    mov edx, SW_SHOW
    call [__imp_ShowWindow]
.front:
    mov rcx, [rel g_hwnd]
    call [__imp_SetForegroundWindow]
    call invalidate_window
    add rsp, 0x28
    ret

; 隐藏主窗口到托盘并释放后台位图
hide_to_tray:
    sub rsp, 0x28
    cmp dword [rel g_tray_added], 0
    je .done
    call paint_buffer_free
    lea rax, [rel g_nid]
    mov dword [rax+20], 0x10
    mov dword [rax+948], 1
    lea rcx, [rel g_nid+304]
    lea rdx, [rel s_tray_hide_info]
    mov r8d, 256
    call [__imp_lstrcpynW]
    lea rcx, [rel g_nid+820]
    lea rdx, [rel s_tray_hide_title]
    mov r8d, 64
    call [__imp_lstrcpynW]
    mov ecx, 1
    lea rdx, [rel g_nid]
    call [__imp_Shell_NotifyIconW]
    lea rax, [rel g_nid]
    mov dword [rax+20], 7
    mov rcx, [rel g_hwnd]
    xor edx, edx
    call [__imp_ShowWindow]
.done:
    add rsp, 0x28
    ret

; ecx = GetCursorPos 的 BOOL 返回；统一为 0/1，供隔离测试直接调用。
tray_cursor_ok:
    test ecx, ecx
    setnz al
    movzx eax, al
    ret

; ecx = 托盘回调鼠标消息
tray_callback:
    sub rsp, 0x58
    cmp ecx, 0x0202
    je .show
    cmp ecx, 0x0203
    je .show
    cmp ecx, 0x0205
    jne .done
    call [__imp_CreatePopupMenu]
    test rax, rax
    jz .done
    mov [rsp+0x30], rax
    mov qword [rsp+0x40], 0
    mov rcx, rax
    xor edx, edx
    mov r8d, CMD_TRAY_SHOW
    lea r9, [rel s_tray_show]
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    ; 睡眠定时子菜单：预置值只影响本次运行，状态行每次展开时按墙钟刷新。
    call [__imp_CreatePopupMenu]
    mov [rsp+0x40], rax
    test rax, rax
    jz .sleep_submenu_done
    call [__imp_GetTickCount64]
    mov [rsp+0x48], rax
    call sleep_timer_get_mode
    mov [rsp+0x50], eax
    test eax, SLEEP_TIMER_MODE_TIMED
    jz .sleep_status_no_timed
    mov rdx, [rsp+0x48]
    call sleep_timer_remaining_seconds
    lea rcx, [rel g_tray_sleep_text]
    lea rdx, [rel s_tray_sleep_remaining]
    mov r8d, eax
    call [__imp_wsprintfW]
    jmp .sleep_status_ready
.sleep_status_no_timed:
    lea rcx, [rel g_tray_sleep_text]
    lea rdx, [rel s_tray_sleep_off_status]
    test dword [rsp+0x50], SLEEP_TIMER_MODE_END_OF_TRACK
    jz .sleep_status_copy
    lea rdx, [rel s_tray_sleep_track_end_status]
.sleep_status_copy:
    mov r8d, 128
    call [__imp_lstrcpynW]
.sleep_status_ready:
    mov rcx, [rsp+0x40]
    mov edx, 1
    xor r8d, r8d
    lea r9, [rel g_tray_sleep_text]
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov rcx, [rsp+0x40]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov rcx, [rsp+0x40]
    xor edx, edx
    mov r8d, CMD_SLEEP_CANCEL
    lea r9, [rel s_tray_sleep_cancel]
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov rcx, [rsp+0x40]
    xor edx, edx
    mov r8d, CMD_SLEEP_15
    lea r9, [rel s_tray_sleep_15]
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov rcx, [rsp+0x40]
    xor edx, edx
    mov r8d, CMD_SLEEP_30
    lea r9, [rel s_tray_sleep_30]
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov rcx, [rsp+0x40]
    xor edx, edx
    mov r8d, CMD_SLEEP_60
    lea r9, [rel s_tray_sleep_60]
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov rcx, [rsp+0x40]
    xor edx, edx
    mov r8d, CMD_SLEEP_TRACK_END
    lea r9, [rel s_tray_sleep_track_end]
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov rcx, [rsp+0x30]
    mov edx, 0x10
    mov r8, [rsp+0x40]
    lea r9, [rel s_tray_sleep_title]
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov qword [rsp+0x40], 0
.sleep_submenu_done:
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TOGGLE_PLAY
    lea r9, [rel s_mi_playpause]
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_PREV
    lea r9, [rel s_mi_prev]
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_NEXT
    lea r9, [rel s_mi_next]
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_EXIT
    lea r9, [rel s_mi_exit]
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov qword [rsp+0x38], 0
    lea rcx, [rsp+0x38]
    call [__imp_GetCursorPos]
    mov ecx, eax
    call tray_cursor_ok
    test eax, eax
    jz .destroy_menu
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
.destroy_menu:
    mov rcx, [rsp+0x40]
    test rcx, rcx
    jz .destroy_top_menu
    call [__imp_DestroyMenu]
.destroy_top_menu:
    mov rcx, [rsp+0x30]
    call [__imp_DestroyMenu]
    jmp .done
.show:
    call tray_show_main
.done:
    add rsp, 0x58
    ret
