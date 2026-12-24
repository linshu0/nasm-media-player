; ============================================================
; 桌面歌词：独立置顶小窗口，显示当前歌词行
; ============================================================
section .bss
g_wc_lyrics             resb 80
g_lyrics_hwnd           resq 1
g_desktop_lyrics_text   resb 1024

section .text

desktop_lyrics_register:
    sub rsp, 0x28
    mov dword [rel g_wc_lyrics], 80
    mov dword [rel g_wc_lyrics+4], 0x000B
    lea rax, [rel LyricsWndProc]
    mov [rel g_wc_lyrics+8], rax
    mov dword [rel g_wc_lyrics+16], 0
    mov dword [rel g_wc_lyrics+20], 0
    mov rax, [rel g_hInst]
    mov [rel g_wc_lyrics+24], rax
    mov qword [rel g_wc_lyrics+32], 0
    xor ecx, ecx
    mov edx, 32512
    call [__imp_LoadCursorW]
    mov [rel g_wc_lyrics+40], rax
    mov qword [rel g_wc_lyrics+48], 0
    mov qword [rel g_wc_lyrics+56], 0
    lea rax, [rel s_class_lyrics]
    mov [rel g_wc_lyrics+64], rax
    mov qword [rel g_wc_lyrics+72], 0
    lea rcx, [rel g_wc_lyrics]
    call [__imp_RegisterClassExW]
    add rsp, 0x28
    ret

desktop_lyrics_create:
    sub rsp, 0x98
    mov dword [rsp+0x60], 0
    mov dword [rsp+0x64], 0
    mov dword [rsp+0x68], 0
    mov dword [rsp+0x6C], 0
    mov ecx, 0x30
    xor edx, edx
    lea r8, [rsp+0x60]
    xor r9d, r9d
    call [__imp_SystemParametersInfoW]
    test eax, eax
    jnz .have_rect
    mov dword [rsp+0x60], 0
    mov dword [rsp+0x64], 0
    xor ecx, ecx
    call [__imp_GetSystemMetrics]
    mov [rsp+0x68], eax
    mov ecx, 1
    call [__imp_GetSystemMetrics]
    mov [rsp+0x6C], eax
.have_rect:
    mov eax, [rsp+0x68]
    sub eax, [rsp+0x60]
    mov edx, 760
    cmp edx, eax
    jle .width_ok
    mov edx, eax
    sub edx, 40
    cmp edx, 320
    jge .width_ok
    mov edx, 320
.width_ok:
    mov [rsp+0x30], edx
    mov dword [rsp+0x38], 64
    mov eax, [rsp+0x68]
    sub eax, [rsp+0x60]
    sub eax, [rsp+0x30]
    sar eax, 1
    add eax, [rsp+0x60]
    mov [rsp+0x20], eax
    mov eax, [rsp+0x6C]
    sub eax, [rsp+0x38]
    sub eax, 80
    mov ecx, [rsp+0x64]
    add ecx, 20
    cmp eax, ecx
    jge .y_ok
    mov eax, ecx
.y_ok:
    mov [rsp+0x28], eax
    mov qword [rsp+0x40], 0
    mov qword [rsp+0x48], 0
    mov rax, [rel g_hInst]
    mov [rsp+0x50], rax
    mov qword [rsp+0x58], 0
    mov rcx, 0x08000088
    lea rdx, [rel s_class_lyrics]
    lea r8, [rel s_lyrics_window_title]
    mov r9d, 0x80000000
    call [__imp_CreateWindowExW]
    mov [rel g_lyrics_hwnd], rax
    add rsp, 0x98
    ret

desktop_lyrics_sync:
    sub rsp, 0x28
    cmp dword [rel g_desktop_lyrics_enabled], 0
    je .hide
    cmp qword [rel g_lyrics_hwnd], 0
    jne .show
    call desktop_lyrics_create
    cmp qword [rel g_lyrics_hwnd], 0
    je .done
.show:
    call desktop_lyrics_update
    mov rcx, [rel g_lyrics_hwnd]
    mov edx, 4
    call [__imp_ShowWindow]
    mov rcx, [rel g_lyrics_hwnd]
    call [__imp_UpdateWindow]
    jmp .done
.hide:
    mov rcx, [rel g_lyrics_hwnd]
    test rcx, rcx
    jz .done
    xor edx, edx
    call [__imp_ShowWindow]
.done:
    add rsp, 0x28
    ret

desktop_lyrics_refresh:
    sub rsp, 0x28
    mov rcx, [rel g_lyrics_hwnd]
    test rcx, rcx
    jz .done
    xor edx, edx
    xor r8d, r8d
    call [__imp_InvalidateRect]
.done:
    add rsp, 0x28
    ret

desktop_lyrics_shutdown:
    sub rsp, 0x28
    mov rcx, [rel g_lyrics_hwnd]
    test rcx, rcx
    jz .done
    call [__imp_DestroyWindow]
    mov qword [rel g_lyrics_hwnd], 0
.done:
    add rsp, 0x28
    ret

; 返回当前曲目当前时间对应的歌词字符串指针；没有则返回 0
lyrics_current_line:
    sub rsp, 0x58
    call lyrics_prepare_current
    mov dword [rsp+0x40], 0
    mov qword [rsp+0x48], 0
    cmp dword [rel g_lrc_custom], 0
    je .from_track
    mov eax, [rel g_lrc_count]
    mov [rsp+0x40], eax
    lea rax, [rel g_lrc_lines]
    mov [rsp+0x48], rax
    jmp .have_lines
.from_track:
    call current_track
    mov ecx, [rax+36]
    mov [rsp+0x40], ecx
    mov rax, [rax+40]
    mov [rsp+0x48], rax
.have_lines:
    mov ecx, [rsp+0x40]
    test ecx, ecx
    jz .none
    mov r8, [rsp+0x48]
    test r8, r8
    jz .none
    mov dword [rsp+0x50], -1
    xor ecx, ecx
.scan:
    cmp ecx, [rsp+0x40]
    jge .scan_done
    mov eax, ecx
    shl eax, 4
    lea rdx, [r8+rax]
    mov eax, [rdx]
    cmp eax, [rel g_pos_tenths]
    jg .scan_done
    mov [rsp+0x50], ecx
    inc ecx
    jmp .scan
.scan_done:
    mov eax, [rsp+0x50]
    cmp eax, 0
    jl .none
    shl eax, 4
    add rax, [rsp+0x48]
    mov rax, [rax+8]
    test rax, rax
    jz .none
    jmp .done
.none:
    xor eax, eax
.done:
    add rsp, 0x58
    ret

desktop_lyrics_update:
    sub rsp, 0x48
    cmp qword [rel g_lyrics_hwnd], 0
    je .done
    call lyrics_current_line
    test rax, rax
    jnz .have_line
    lea rax, [rel s_desktop_no_lyrics]
.have_line:
    mov [rsp+0x40], rax
    lea rcx, [rel g_desktop_lyrics_text]
    mov rdx, rax
    call [__imp_lstrcmpiW]
    test eax, eax
    jz .done
    lea rcx, [rel g_desktop_lyrics_text]
    mov rdx, [rsp+0x40]
    mov r8d, 512
    call [__imp_lstrcpynW]
    mov rcx, [rel g_lyrics_hwnd]
    xor edx, edx
    xor r8d, r8d
    call [__imp_InvalidateRect]
.done:
    add rsp, 0x48
    ret

lyrics_window_paint:
    sub rsp, 0xC8
    mov [rsp+0x40], rcx
    lea rdx, [rsp+0x70]
    call [__imp_BeginPaint]
    test rax, rax
    jz .done
    mov [rsp+0x48], rax
    mov rcx, [rsp+0x40]
    lea rdx, [rsp+0x60]
    call [__imp_GetClientRect]
    mov ecx, [rel g_clr_card]
    call [__imp_CreateSolidBrush]
    mov [rsp+0x58], rax
    test rax, rax
    jz .no_fill
    mov rcx, [rsp+0x48]
    lea rdx, [rsp+0x60]
    mov r8, rax
    call [__imp_FillRect]
    mov rcx, [rsp+0x58]
    call [__imp_DeleteObject]
.no_fill:
    mov rcx, [rsp+0x48]
    mov rdx, [rel g_font_bold_20]
    call [__imp_SelectObject]
    mov [rsp+0x50], rax
    mov rcx, [rsp+0x48]
    mov edx, 1
    call [__imp_SetBkMode]
    mov rcx, [rsp+0x48]
    mov edx, [rel g_clr_text]
    call [__imp_SetTextColor]
    mov rcx, [rsp+0x48]
    lea rdx, [rel g_desktop_lyrics_text]
    mov r8d, -1
    lea r9, [rsp+0x60]
    mov dword [rsp+0x20], 0x8825
    call [__imp_DrawTextW]
    mov rcx, [rsp+0x48]
    mov rdx, [rsp+0x50]
    call [__imp_SelectObject]
    mov rcx, [rsp+0x40]
    lea rdx, [rsp+0x70]
    call [__imp_EndPaint]
.done:
    add rsp, 0xC8
    ret

LyricsWndProc:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x40
    mov r12, rcx
    mov r13d, edx
    mov r14, r8
    mov r15, r9
    cmp r13d, 0x0084
    je .hittest
    cmp r13d, 0x0021
    je .mouseactivate
    cmp r13d, 0x0014
    je .erase
    cmp r13d, 0x000F
    je .paint
    cmp r13d, 0x0010
    je .close
    cmp r13d, 0x0002
    je .destroy
    mov rcx, r12
    mov edx, r13d
    mov r8, r14
    mov r9, r15
    call [__imp_DefWindowProcW]
    jmp .ret
.hittest:
    mov eax, 2
    jmp .ret
.mouseactivate:
    mov eax, 3
    jmp .ret
.erase:
    mov eax, 1
    jmp .ret
.close:
    xor eax, eax
    jmp .ret
.destroy:
    cmp r12, [rel g_lyrics_hwnd]
    jne .zero
    mov qword [rel g_lyrics_hwnd], 0
.zero:
    xor eax, eax
    jmp .ret
.paint:
    mov rcx, r12
    call lyrics_window_paint
    xor eax, eax
.ret:
    add rsp, 0x40
    pop r15
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret
