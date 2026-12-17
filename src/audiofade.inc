; ============================================================
; 播放淡入淡出：20ms 定时器驱动音量系数
; ============================================================
section .bss
g_fade_enabled       resd 1
g_fade_active        resd 1
g_fade_target        resd 1
g_fade_vol           resd 1
g_fade_pause_pending resd 1
g_fade_timer_on      resd 1

section .text

fade_kill_timer:
    sub rsp, 0x28
    cmp dword [rel g_fade_timer_on], 0
    je .done
    mov rcx, [rel g_hwnd]
    test rcx, rcx
    jz .clear
    mov edx, 2
    call [__imp_KillTimer]
.clear:
    mov dword [rel g_fade_timer_on], 0
.done:
    add rsp, 0x28
    ret

fade_start_timer:
    sub rsp, 0x28
    cmp dword [rel g_fade_timer_on], 0
    jne .done
    mov rcx, [rel g_hwnd]
    test rcx, rcx
    jz .done
    mov edx, 2
    mov r8d, 20
    xor r9d, r9d
    call [__imp_SetTimer]
    mov dword [rel g_fade_timer_on], 1
.done:
    add rsp, 0x28
    ret

fade_reset:
    sub rsp, 0x28
    call fade_kill_timer
    mov dword [rel g_fade_active], 0
    mov dword [rel g_fade_target], 100
    mov dword [rel g_fade_vol], 100
    mov dword [rel g_fade_pause_pending], 0
    add rsp, 0x28
    ret

fade_toggle:
    sub rsp, 0x28
    xor dword [rel g_fade_enabled], 1
    cmp dword [rel g_fade_pause_pending], 0
    je .reset
    cmp dword [rel g_bass_stream], 0
    je .reset
    mov ecx, [rel g_bass_stream]
    call [rel g_pBASS_ChannelPause]
.reset:
    call fade_reset
    mov ecx, [rel g_bass_stream]
    test ecx, ecx
    jz .done
    call bass_apply_mute
.done:
    add rsp, 0x28
    ret

fade_begin_track:
    sub rsp, 0x28
    call fade_reset
    cmp dword [rel g_fade_enabled], 0
    je .done
    mov dword [rel g_fade_vol], 0
    mov dword [rel g_fade_target], 100
.done:
    add rsp, 0x28
    ret

fade_apply_volume:
    sub rsp, 0x28
    mov ecx, [rel g_bass_stream]
    test ecx, ecx
    jz .done
    call bass_apply_mute
.done:
    add rsp, 0x28
    ret

fade_start_in:
    sub rsp, 0x28
    mov dword [rel g_fade_pause_pending], 0
    cmp dword [rel g_fade_enabled], 0
    je .no_fade
    mov dword [rel g_fade_target], 100
    cmp dword [rel g_fade_vol], 100
    jge .at_full
    mov dword [rel g_fade_active], 1
    call fade_start_timer
    call fade_apply_volume
    jmp .done
.no_fade:
    mov dword [rel g_fade_vol], 100
    mov dword [rel g_fade_active], 0
    call fade_kill_timer
    call fade_apply_volume
    jmp .done
.at_full:
    mov dword [rel g_fade_active], 0
    call fade_apply_volume
.done:
    add rsp, 0x28
    ret

fade_start_out:
    sub rsp, 0x28
    mov eax, [rel g_bass_stream]
    test eax, eax
    jz .done
    cmp dword [rel g_fade_enabled], 0
    je .pause_now
    cmp dword [rel g_muted], 0
    jne .pause_now
    cmp dword [rel g_volume], 0
    jle .pause_now
    mov dword [rel g_fade_target], 0
    mov dword [rel g_fade_pause_pending], 1
    cmp dword [rel g_fade_vol], 0
    jle .pause_now
    mov dword [rel g_fade_active], 1
    call fade_start_timer
    call fade_apply_volume
    jmp .done
.pause_now:
    mov dword [rel g_fade_pause_pending], 0
    mov dword [rel g_fade_active], 0
    call fade_kill_timer
    mov ecx, [rel g_bass_stream]
    test ecx, ecx
    jz .done
    call [rel g_pBASS_ChannelPause]
.done:
    add rsp, 0x28
    ret

on_fade_timer:
    sub rsp, 0x28
    cmp dword [rel g_fade_active], 0
    je .stop
    mov eax, [rel g_fade_vol]
    mov edx, [rel g_fade_target]
    cmp eax, edx
    je .reached
    jl .up
    sub eax, 5
    cmp eax, edx
    jge .store
    mov eax, edx
    jmp .store
.up:
    add eax, 5
    cmp eax, edx
    jle .store
    mov eax, edx
.store:
    mov [rel g_fade_vol], eax
    call fade_apply_volume
    mov eax, [rel g_fade_vol]
    cmp eax, [rel g_fade_target]
    jne .done
.reached:
    cmp dword [rel g_fade_target], 0
    jne .finish
    cmp dword [rel g_fade_pause_pending], 0
    je .finish
    mov ecx, [rel g_bass_stream]
    test ecx, ecx
    jz .clear_pending
    call [rel g_pBASS_ChannelPause]
.clear_pending:
    mov dword [rel g_fade_pause_pending], 0
.finish:
    mov dword [rel g_fade_active], 0
    call fade_kill_timer
    jmp .done
.stop:
    call fade_kill_timer
.done:
    add rsp, 0x28
    ret
