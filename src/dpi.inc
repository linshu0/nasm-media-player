; ============================================================
; DPI 适配：逻辑坐标与物理像素换算、GDI 映射模式
; 界面布局继续使用 96 DPI 逻辑坐标，绘制时统一按窗口 DPI 缩放。
; ============================================================
section .bss
g_dpi                  resd 1
g_dpi_override         resd 1
g_client_phys_w        resd 1
g_client_phys_h        resd 1
g_dpi_env_buf          resb 32
g_pGetDpiForSystem     resq 1
g_pGetDpiForWindow     resq 1

section .data
s_dpi_user32_dll:      dw 'us','er','32','.d','ll',0
s_dpi_shcore_dll:      dw 'sh','co','re','.d','ll',0
s_dpi_proc_context:    db 'SetProcessDpiAwarenessContext',0
s_dpi_proc_awareness:  db 'SetProcessDpiAwareness',0
s_dpi_proc_legacy:     db 'SetProcessDPIAware',0
s_dpi_proc_get_system: db 'GetDpiForSystem',0
s_dpi_proc_get_window: db 'GetDpiForWindow',0

section .text

; 修复 10F：DPI 相关较新 API 改为运行时解析，旧 Windows 10 不再因 PE 静态导入缺失而无法装载
; 顺序：SetProcessDpiAwarenessContext（1703+）→ SetProcessDpiAwareness（8.1+）→ SetProcessDPIAware（Vista+）
dpi_enable_awareness:
    sub rsp, 0x38
    mov qword [rsp+0x20], 0
    mov qword [rsp+0x28], 0
    mov dword [rsp+0x30], 0          ; 本次是否 LoadLibraryW(user32)
    mov dword [rsp+0x34], 0          ; 任一 awareness API 成功
    lea rcx, [rel s_dpi_user32_dll]
    call [__imp_GetModuleHandleW]
    test rax, rax
    jnz .have_user32
    lea rcx, [rel s_dpi_user32_dll]
    call [__imp_LoadLibraryW]
    test rax, rax
    jz .try_shcore
    mov dword [rsp+0x30], 1
.have_user32:
    mov [rsp+0x20], rax
    test rax, rax
    jz .try_shcore
    mov rcx, rax
    lea rdx, [rel s_dpi_proc_context]
    call [__imp_GetProcAddress]
    test rax, rax
    jz .try_shcore
    mov rcx, -4
    call rax
    test eax, eax
    jz .try_shcore
    jmp .success
.try_shcore:
    lea rcx, [rel s_dpi_shcore_dll]
    call [__imp_LoadLibraryW]
    test rax, rax
    jz .fallback_legacy
    mov [rsp+0x28], rax
    mov rcx, rax
    lea rdx, [rel s_dpi_proc_awareness]
    call [__imp_GetProcAddress]
    test rax, rax
    jz .shcore_no_proc
    mov ecx, 2
    call rax
    test eax, eax
    jns .success                    ; S_OK/S_FALSE 都表示 HRESULT 成功
.shcore_no_proc:
.fallback_legacy:
    mov rax, [rsp+0x20]
    test rax, rax
    jz .cleanup
    mov rcx, rax
    lea rdx, [rel s_dpi_proc_legacy]
    call [__imp_GetProcAddress]
    test rax, rax
    jz .cleanup
    call rax
    test eax, eax
    jz .cleanup
.success:
    mov dword [rsp+0x34], 1
.cleanup:
    mov rcx, [rsp+0x28]
    test rcx, rcx
    jz .cleanup_user32
    mov qword [rsp+0x28], 0
    call [__imp_FreeLibrary]
.cleanup_user32:
    cmp dword [rsp+0x30], 0
    je .return
    mov rcx, [rsp+0x20]
    test rcx, rcx
    jz .return
    mov qword [rsp+0x20], 0
    call [__imp_FreeLibrary]
.return:
    mov eax, [rsp+0x34]
.done:
    add rsp, 0x38
    ret

; ecx = DPI 候选值；只有现有 48..480 范围才交给窗口缩放逻辑。
dpi_value_valid:
    xor eax, eax
    cmp ecx, 48
    jb .done
    cmp ecx, 480
    ja .done
    mov eax, 1
.done:
    ret

; 读取系统 DPI；可用 MP_DPI_OVERRIDE 强制指定，仅用于离线测试
dpi_init:
    sub rsp, 0x38
    mov qword [rel g_pGetDpiForSystem], 0
    mov qword [rel g_pGetDpiForWindow], 0
    mov dword [rel g_dpi], 96
    mov dword [rel g_dpi_override], 0
    lea rcx, [rel s_dpi_user32_dll]
    call [__imp_GetModuleHandleW]
    test rax, rax
    jnz .u32_ok
    lea rcx, [rel s_dpi_user32_dll]
    call [__imp_LoadLibraryW]
.u32_ok:
    mov [rsp+0x20], rax
    test rax, rax
    jz .resolve_done
    mov rcx, rax
    lea rdx, [rel s_dpi_proc_get_system]
    call [__imp_GetProcAddress]
    mov [rel g_pGetDpiForSystem], rax
    mov rcx, [rsp+0x20]
    lea rdx, [rel s_dpi_proc_get_window]
    call [__imp_GetProcAddress]
    mov [rel g_pGetDpiForWindow], rax
.resolve_done:
    mov rax, [rel g_pGetDpiForSystem]
    test rax, rax
    jz .fallback_dpi
    call rax
    mov [rsp+0x30], eax
    mov ecx, eax
    call dpi_value_valid
    test eax, eax
    jz .fallback_dpi
    mov eax, [rsp+0x30]
    mov [rel g_dpi], eax
    jmp .check_env
.fallback_dpi:
    ; 旧系统回退：GetDC(NULL) + GetDeviceCaps(LOGPIXELSX)
    xor ecx, ecx
    call [__imp_GetDC]
    test rax, rax
    jz .check_env
    mov [rsp+0x28], rax
    mov rcx, rax
    mov edx, 88
    call [__imp_GetDeviceCaps]
    mov [rsp+0x30], eax
    xor ecx, ecx
    mov rdx, [rsp+0x28]
    call [__imp_ReleaseDC]
    mov eax, [rsp+0x30]
    mov ecx, eax
    call dpi_value_valid
    test eax, eax
    jz .check_env
    mov eax, [rsp+0x30]
    mov [rel g_dpi], eax
.check_env:
    lea rcx, [rel s_dpi_env]
    lea rdx, [rel g_dpi_env_buf]
    mov r8d, 31
    call [__imp_GetEnvironmentVariableW]
    test eax, eax
    jz .done
    lea rdx, [rel g_dpi_env_buf]
    xor eax, eax
.parse:
    movzx ecx, word [rdx]
    test ecx, ecx
    jz .parsed
    sub ecx, '0'
    cmp ecx, 9
    ja .done
    imul eax, eax, 10
    add eax, ecx
    add rdx, 2
    jmp .parse
.parsed:
    cmp eax, 48
    jb .done
    cmp eax, 480
    ja .done
    mov [rel g_dpi], eax
    mov dword [rel g_dpi_override], 1
.done:
    add rsp, 0x38
    ret

; 窗口创建/移动后按实际窗口 DPI 校正（测试覆盖时不覆盖）
dpi_refresh_window:
    sub rsp, 0x28
    cmp dword [rel g_dpi_override], 0
    jne .done
    mov rax, [rel g_pGetDpiForWindow]
    test rax, rax
    jz .done
    mov rcx, [rel g_hwnd]
    test rcx, rcx
    jz .done
    call rax
    test eax, eax
    jz .done
    cmp eax, 48
    jb .done
    cmp eax, 480
    ja .done
    mov [rel g_dpi], eax
.done:
    add rsp, 0x28
    ret

; ecx=logical，返回 eax=physical
dpi_scale_value:
    mov eax, ecx
    imul eax, [rel g_dpi]
    cdq
    mov ecx, 96
    idiv ecx
    ret

; ecx=physical，返回 eax=logical
dpi_unscale_value:
    mov eax, ecx
    imul eax, eax, 96
    cdq
    mov ecx, [rel g_dpi]
    idiv ecx
    ret

; 从窗口客户区更新物理/逻辑尺寸（不触发 layout_update 或重绘）
client_metrics_refresh:
    sub rsp, 0x28
    mov rcx, [rel g_hwnd]
    lea rdx, [rel g_rc]
    call [__imp_GetClientRect]
    mov eax, [rel g_rc+8]
    mov [rel g_client_phys_w], eax
    mov ecx, eax
    call dpi_unscale_value
    mov [rel g_clientW], eax
    mov eax, [rel g_rc+12]
    mov [rel g_client_phys_h], eax
    mov ecx, eax
    call dpi_unscale_value
    mov [rel g_clientH], eax
    add rsp, 0x28
    ret

; rcx=HDC：建立 96 逻辑单位 -> g_dpi 物理像素的映射
dpi_mapping_apply:
    sub rsp, 0x38
    mov [rsp+0x30], rcx
    mov edx, 8
    call [__imp_SetMapMode]
    mov rcx, [rsp+0x30]
    mov edx, 96
    mov r8d, 96
    xor r9d, r9d
    call [__imp_SetWindowExtEx]
    mov rcx, [rsp+0x30]
    mov edx, [rel g_dpi]
    mov r8d, edx
    xor r9d, r9d
    call [__imp_SetViewportExtEx]
    add rsp, 0x38
    ret

; rcx=HDC：恢复 MM_TEXT（用于 GDI+ 与最终 BitBlt）
dpi_mapping_reset:
    sub rsp, 0x28
    mov edx, 1
    call [__imp_SetMapMode]
    add rsp, 0x28
    ret
