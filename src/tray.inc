; ============================================================
; 系统托盘：图标、提示、右键菜单
; ============================================================
section .bss
g_nid           resb 1000
g_tray_added    resd 1

section .data
s_tray_hide_title:
    dw 0x5A92, 0x4F53, 0x64AD, 0x653E, 0x5668, 0
s_tray_hide_info:
    dw 0x5DF2, 0x6700, 0x5C0F, 0x5316, 0x5230, 0x6258, 0x76D8, 0xFF0C, 0x70B9, 0x51FB, 0x6258, 0x76D8, 0x56FE, 0x6807, 0x53EF, 0x6062, 0x590D, 0x64AD, 0x653E, 0x5668, 0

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
    mov rcx, rax
    xor edx, edx
    mov r8d, CMD_TRAY_SHOW
    lea r9, [rel s_tray_show]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TOGGLE_PLAY
    lea r9, [rel s_mi_playpause]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_PREV
    lea r9, [rel s_mi_prev]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_NEXT
    lea r9, [rel s_mi_next]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_EXIT
    lea r9, [rel s_mi_exit]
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
    jmp .done
.show:
    call tray_show_main
.done:
    add rsp, 0x58
    ret
