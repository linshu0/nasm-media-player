; ============================================================
; 系统托盘：图标、提示、右键菜单
; ============================================================
section .bss
g_nid           resb 1000
g_tray_added    resd 1
g_tray_version4 resd 1
g_tray_sleep_text resb 256

section .data
; AppendMenuW rejects odd-address UTF-16 strings on Windows; every menu
; label in this section is a WCHAR array and must stay 2-byte aligned.
align 2
s_tray_hide_title:
    dw 0x97F3, 0x4E50, 0x64AD, 0x653E, 0x5668, 0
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
    mov dword [rel g_tray_version4], 0
    lea rax, [rel g_nid]
    mov dword [rax], 976
    mov rcx, [rel g_hwnd]
    mov [rax+8], rcx
    mov dword [rax+16], 1
    mov dword [rax+20], 7
    mov dword [rax+24], TRAY_CALLBACK
    mov edx, 101
    cmp dword [rel g_theme_dark], 0
    je .tray_icon_id_ready
    mov edx, 102
.tray_icon_id_ready:
    mov rcx, [rel g_hInst]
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
    ; 在图标加入后请求版本 4 通知格式。失败时保留 legacy 兼容路径。
    mov dword [rel g_nid+816], NOTIFYICON_VERSION_4
    mov ecx, NIM_SETVERSION
    lea rdx, [rel g_nid]
    call [__imp_Shell_NotifyIconW]
    test eax, eax
    jz .version_set_failed
    mov dword [rel g_tray_version4], 1
    jmp .done
.version_set_failed:
    ; union 同时承载旧版 uTimeout；协商失败时恢复 0，避免影响后续气泡提示。
    mov dword [rel g_nid+816], 0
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
    mov dword [rel g_tray_version4], 0
    mov dword [rel g_nid+816], 0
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

; 将 legacy lParam 与版本 4 的 lParam/通知码归一化。
; ecx = wParam，edx = lParam；eax = 事件，r8d = 1 表示事件来自 lParam。
; 高位残留不参与比较；若 lParam 不是已知事件，再兼容事件码放在 wParam 的调用方。
tray_normalize_notification:
    mov eax, edx
    movzx eax, ax
    cmp eax, WM_CONTEXTMENU
    je .from_lparam
    cmp eax, 0x0200
    jb .check_nin
    cmp eax, 0x020D
    jbe .from_lparam
.check_nin:
    cmp eax, NIN_SELECT
    jb .from_wparam
    cmp eax, NIN_POPUPCLOSE
    jbe .from_lparam
.from_wparam:
    mov eax, ecx
    movzx eax, ax
    xor r8d, r8d
    cmp eax, WM_CONTEXTMENU
    je .done
    cmp eax, 0x0200
    jb .wparam_nin
    cmp eax, 0x020D
    jbe .done
.wparam_nin:
    cmp eax, NIN_SELECT
    jb .unknown
    cmp eax, NIN_POPUPCLOSE
    jbe .done
.unknown:
    xor eax, eax
.done:
    ret
.from_lparam:
    mov r8d, 1
    ret

; ecx = wParam，edx = lParam。只解释托盘回调，不创建窗口。
tray_callback:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov [rsp+0x28], edx
    call tray_normalize_notification
    cmp eax, WM_LBUTTONUP
    je .show
    cmp eax, WM_LBUTTONDBLCLK
    je .show
    cmp eax, NIN_SELECT
    je .show
    cmp eax, NIN_KEYSELECT
    je .show
    cmp eax, WM_RBUTTONUP
    je .menu
    cmp eax, WM_CONTEXTMENU
    jne .done
.menu:
    mov ecx, [rsp+0x20]
    xor edx, edx
    test r8d, r8d
    jz .menu_at_cursor
    cmp dword [rel g_tray_version4], 0
    jne .menu_with_wparam_coords
    cmp eax, WM_CONTEXTMENU
    jne .menu_at_cursor
.menu_with_wparam_coords:
    mov edx, 1
.menu_at_cursor:
    call tray_popup_menu
    jmp .done
.show:
    call tray_show_main
.done:
    add rsp, 0x38
    ret

; ecx = wParam 中打包的屏幕坐标，edx != 0 时使用它，否则查询光标。
tray_popup_menu:
    sub rsp, 0x78
    mov [rsp+0x58], ecx
    mov [rsp+0x60], edx
    mov qword [rsp+0x38], 0
    mov dword [rsp+0x64], 0
    test edx, edx
    jz .build_menu
    movsx eax, word [rsp+0x58]
    mov [rsp+0x38], eax
    mov eax, [rsp+0x58]
    sar eax, 16
    mov [rsp+0x3C], eax
    mov dword [rsp+0x64], 1
.build_menu:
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
    ; 睡眠定时使用顶层菜单组：状态行每次展开时按墙钟刷新，避免嵌套子菜单
    ; 构建失败时连带整个右键菜单不可用。
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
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
    mov rcx, [rsp+0x30]
    mov edx, 1
    xor r8d, r8d
    lea r9, [rel g_tray_sleep_text]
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
    mov r8d, CMD_SLEEP_CANCEL
    lea r9, [rel s_tray_sleep_cancel]
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_SLEEP_15
    lea r9, [rel s_tray_sleep_15]
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_SLEEP_30
    lea r9, [rel s_tray_sleep_30]
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_SLEEP_60
    lea r9, [rel s_tray_sleep_60]
    call [__imp_AppendMenuW]
    test eax, eax
    jz .destroy_menu
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_SLEEP_TRACK_END
    lea r9, [rel s_tray_sleep_track_end]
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
    cmp dword [rsp+0x64], 0
    jne .coords_ready
    lea rcx, [rsp+0x38]
    call [__imp_GetCursorPos]
    mov ecx, eax
    call tray_cursor_ok
    test eax, eax
    jz .destroy_menu
.coords_ready:
    mov rcx, [rel g_hwnd]
    call [__imp_SetForegroundWindow]
    mov rcx, [rsp+0x30]
    mov edx, TPM_RIGHTBUTTON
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
.done:
    add rsp, 0x78
    ret

; 按当前主题为窗口和托盘选择浅色/深色图标资源（101 浅 / 102 深）。
; theme_apply 末尾调用：启动第二次调用时设置窗口图标；主题切换或
; WM_SETTINGCHANGE 时同时更新窗口标题栏/任务栏图标与托盘图标。
theme_refresh_icons:
    sub rsp, 0x38
    cmp qword [rel g_hwnd], 0
    jne .has_target
    cmp dword [rel g_tray_added], 0
    je .done
.has_target:
    mov edx, 101
    cmp dword [rel g_theme_dark], 0
    je .icon_id_ok
    mov edx, 102
.icon_id_ok:
    mov rcx, [rel g_hInst]
    call [__imp_LoadIconW]
    test rax, rax
    jz .done
    mov [rsp+0x20], rax
    mov rcx, [rel g_hwnd]
    test rcx, rcx
    jz .tray
    mov edx, WM_SETICON
    mov r8d, 1                    ; ICON_BIG
    mov r9, [rsp+0x20]
    call [__imp_SendMessageW]
    mov rcx, [rel g_hwnd]
    mov edx, WM_SETICON
    xor r8d, r8d                  ; ICON_SMALL
    mov r9, [rsp+0x20]
    call [__imp_SendMessageW]
.tray:
    cmp dword [rel g_tray_added], 0
    je .done
    mov rax, [rsp+0x20]
    mov [rel g_nid+32], rax
    mov ecx, NIM_MODIFY
    lea rdx, [rel g_nid]
    call [__imp_Shell_NotifyIconW]
.done:
    add rsp, 0x38
    ret
