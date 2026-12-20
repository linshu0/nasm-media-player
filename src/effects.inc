; ============================================================
; BASS_FX 音效：加载均衡器插件并维护 3 段 EQ 预设
; ============================================================
BASS_ATTR_FX_MIXER_FREQ      equ 1
BASS_FX_BFX_PEAKEQ           equ 0x10004

section .bss
g_bass_fx_hmod               resq 1
g_bass_fx_ok                 resd 1
g_pBASS_FX_GetVersion        resq 1
g_eq_preset                  resd 1
g_eq_fx_handle               resd 1

section .data
bass_fx_fn_getversion        db 'BASS_FX_GetVersion', 0
bass_fx_fn_tempocreate       db 'BASS_FX_TempoCreate', 0
eq_params:
    dd 0
    dd 0x40000000                ; fBandwidth = 2.0
    dd 0
    dd 0
    dd 0
    dd -1
eq_centers:
    dd 0x42C80000                ; 100 Hz
    dd 0x447A0000                ; 1 kHz
    dd 0x461C4000                ; 10 kHz
eq_gains:
    dd 0, 0, 0                   ; 关闭
    dd 0x40C00000, 0x40000000, 0x3F800000  ; 低音增强 +6/+2/+1 dB
    dd 0xBF800000, 0x40800000, 0x40000000  ; 人声 -1/+4/+2 dB
    dd 0, 0x3F800000, 0x40C00000           ; 高音增强 0/+1/+6 dB
    dd 0x40000000, 0x40400000, 0x40800000  ; 流行 +2/+3/+4 dB
flt_tenth:
    dd 0x3DCCCCCD                ; 0.1f
flt_ten:
    dd 0x41200000                ; 10.0f

section .text

effects_init:
    sub rsp, 0x38
    ; 修复 资源回滚：把 BASS_FX 句柄/函数指针/可用标记视为一个状态组统一回滚
    mov qword [rel g_bass_fx_hmod], 0
    mov qword [rel g_pBASS_FX_GetVersion], 0
    mov qword [rel g_pBASS_FX_TempoCreate], 0
    mov dword [rel g_bass_fx_ok], 0
    mov dword [rel g_eq_fx_handle], 0
    lea rcx, [rel g_plugin_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .done
    lea rcx, [rel g_plugin_path]
    lea rdx, [rel s_bass_fx_dll]
    call path_append
    test eax, eax
    jz .done
    lea rcx, [rel g_plugin_path]
    call [__imp_LoadLibraryW]
    test rax, rax
    jz .done
    mov [rel g_bass_fx_hmod], rax
    mov rcx, rax
    lea rdx, [rel bass_fx_fn_getversion]
    call [__imp_GetProcAddress]
    test rax, rax
    jz .fail_unload
    mov [rel g_pBASS_FX_GetVersion], rax
    mov rcx, [rel g_bass_fx_hmod]
    lea rdx, [rel bass_fx_fn_tempocreate]
    call [__imp_GetProcAddress]
    mov [rel g_pBASS_FX_TempoCreate], rax
    call [rel g_pBASS_FX_GetVersion]
    test eax, eax
    jz .fail_unload
    mov dword [rel g_bass_fx_ok], 1
    jmp .done
.fail_unload:
    mov rcx, [rel g_bass_fx_hmod]
    test rcx, rcx
    jz .fail_clear
    call [__imp_FreeLibrary]
.fail_clear:
    mov qword [rel g_bass_fx_hmod], 0
    mov qword [rel g_pBASS_FX_GetVersion], 0
    mov qword [rel g_pBASS_FX_TempoCreate], 0
    mov dword [rel g_bass_fx_ok], 0
.done:
    add rsp, 0x38
    ret

effects_shutdown:
    sub rsp, 0x28
    mov dword [rel g_bass_fx_ok], 0
    mov qword [rel g_pBASS_FX_GetVersion], 0
    mov qword [rel g_pBASS_FX_TempoCreate], 0
    mov dword [rel g_eq_fx_handle], 0
    mov rcx, [rel g_bass_fx_hmod]
    test rcx, rcx
    jz .done
    call [__imp_FreeLibrary]
    mov qword [rel g_bass_fx_hmod], 0
.done:
    add rsp, 0x28
    ret

; 将当前 EQ 预设应用到当前 BASS 流
effects_apply:
    sub rsp, 0x38
    cmp dword [rel g_bass_fx_ok], 0
    je .done
    cmp dword [rel g_bass_stream], 0
    je .done
    mov eax, [rel g_eq_preset]
    test eax, eax
    jnz .ensure_fx
    mov ecx, [rel g_eq_fx_handle]
    test ecx, ecx
    jz .done
    mov edx, ecx
    mov ecx, [rel g_bass_stream]
    call [rel g_pBASS_ChannelRemoveFX]
    mov dword [rel g_eq_fx_handle], 0
    jmp .done
.ensure_fx:
    mov ecx, [rel g_eq_fx_handle]
    test ecx, ecx
    jnz .have_fx
    mov ecx, [rel g_bass_stream]
    mov edx, BASS_FX_BFX_PEAKEQ
    xor r8d, r8d
    call [rel g_pBASS_ChannelSetFX]
    test eax, eax
    jz .done
    mov [rel g_eq_fx_handle], eax
.have_fx:
    mov eax, [rel g_eq_preset]
    mov [rsp+0x20], eax
    mov dword [rsp+0x24], 0
.band_loop:
    mov eax, [rsp+0x24]
    cmp eax, 3
    jge .done
    mov [rel eq_params], eax
    mov ecx, [rsp+0x24]
    lea rdx, [rel eq_centers]
    mov eax, [rdx+rcx*4]
    mov [rel eq_params+12], eax
    mov eax, [rsp+0x20]
    cmp eax, 5
    je .custom_gain
    imul eax, eax, 3
    add eax, [rsp+0x24]
    lea rdx, [rel eq_gains]
    mov ecx, [rdx+rax*4]
    jmp .gain_set
.custom_gain:
    mov eax, [rsp+0x24]
    lea rdx, [rel g_eq_custom_pos]
    mov ecx, [rdx+rax*4]
    sub ecx, 120
    cvtsi2ss xmm0, ecx
    mulss xmm0, [rel flt_tenth]
    movd ecx, xmm0
.gain_set:
    mov [rel eq_params+16], ecx
    mov ecx, [rel g_eq_fx_handle]
    lea rdx, [rel eq_params]
    call [rel g_pBASS_FXSetParameters]
    inc dword [rsp+0x24]
    jmp .band_loop
.done:
    add rsp, 0x38
    ret

; 把当前预设/自定义频段换算成 0..240 的滑块位置（-12.0 .. +12.0 dB）
; rcx = 3 dword 输出缓冲
eq_edit_positions:
    xor r9d, r9d
.band_loop:
    cmp r9d, 3
    jge .done
    mov eax, [rel g_eq_preset]
    cmp eax, 5
    je .custom
    cmp eax, 4
    ja .flat
    imul eax, eax, 3
    add eax, r9d
    lea rdx, [rel eq_gains]
    movss xmm0, [rdx+rax*4]
    mulss xmm0, [rel flt_ten]
    cvttss2si eax, xmm0
    add eax, 120
    jmp .clamp
.custom:
    lea rdx, [rel g_eq_custom_pos]
    mov eax, [rdx+r9*4]
    jmp .clamp
.flat:
    mov eax, 120
.clamp:
    cmp eax, 0
    jge .min_ok
    xor eax, eax
.min_ok:
    cmp eax, 240
    jle .max_ok
    mov eax, 240
.max_ok:
    mov [rcx+r9*4], eax
    inc r9d
    jmp .band_loop
.done:
    ret
