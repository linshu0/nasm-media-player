; Thin  production glue. All statistics and persistence decisions stay in
; history_stats.inc/history_stats_store.inc; this file supplies application
; paths, stable IDs, monotonic time and playback lifecycle calls.

extern history_stats_store_reset_runtime
extern history_stats_store_set_path
extern history_stats_store_mark_io_blocked
extern history_stats_store_load_file
extern history_stats_store_save
extern history_stats_store_begin
extern history_stats_store_set_playing
extern history_stats_store_tick
extern history_stats_store_finish
extern history_stats_store_cancel

global history_stats_integration_init
global history_stats_integration_begin_current
global history_stats_integration_playing_changed
global history_stats_integration_tick
global history_stats_integration_finish
global history_stats_integration_failed
global history_stats_integration_shutdown

section .data
s_history_stats_file:
    dw 'h','i','s','t','o','r','y','_','s','t','a','t','s','_','v','1','.','d','a','t',0

section .bss
alignb 8
g_history_stats_path resb MEDIA_PATH_CAPACITY_CHARS*2

section .text

history_stats_integration_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_history_stats_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .done
    lea rcx, [rel g_history_stats_path]
    lea rdx, [rel s_history_stats_file]
    call path_append
.done:
    add rsp, 0x28
    ret

; Called once after the application root and single-instance gate are ready.
history_stats_integration_init:
    sub rsp, 0x28
    call history_stats_store_reset_runtime
    call history_stats_integration_build_path
    test eax, eax
    jz .path_failed
    lea rcx, [rel g_history_stats_path]
    call history_stats_store_set_path
    test eax, eax
    jz .path_failed
    call history_stats_store_load_file
    add rsp, 0x28
    ret
.path_failed:
    call history_stats_store_mark_io_blocked
    add rsp, 0x28
    ret

; Stable  identity when available. A high-bit slot token is a
; deterministic fallback for legacy/unassigned rows and cannot collide with the
; positive identity book IDs.
history_stats_integration_current_track_id:
    sub rsp, 0x28
    mov eax, [rel g_current]
    mov [rsp+0x24], eax
    test eax, eax
    js .fallback
    cmp eax, [rel g_track_count]
    jge .fallback
    cmp eax, MAX_TRACKS
    jae .fallback
    mov ecx, eax
    lea rdx, [rsp+0x20]
    call identity_runtime_get_track_id
    test eax, eax
    jnz .fallback
    mov rax, [rsp+0x20]
    test rax, rax
    jnz .done
.fallback:
    mov eax, [rsp+0x24]
    test eax, eax
    js .fail
    inc eax
    mov rax, rax
    bts rax, 63
    jmp .done
.fail:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

; Call only after BASS_ChannelPlay succeeded. The store treats a repeated call
; for the same active ID as resume and starts a fresh token after finish/stop.
history_stats_integration_begin_current:
    sub rsp, 0x48
    call playback_state_read
    test eax, eax
    jz .fail
    call history_stats_integration_current_track_id
    test rax, rax
    jz .fail
    mov [rsp+0x20], rax
    call current_track
    mov ecx, [rax+32]                 ; library duration is whole seconds
    mov eax, 1000
    imul rax, rcx
    mov [rsp+0x28], rax
    call [rel __imp_GetTickCount64]
    mov r8, rax
    mov rdx, [rsp+0x28]
    mov rcx, [rsp+0x20]
    call history_stats_store_begin
    add rsp, 0x48
    ret
.fail:
    xor eax, eax
    add rsp, 0x48
    ret

; The compatibility argument is retained for callers and tests.  Statistics
; always take the value from the shared contract after a real BASS transition.
history_stats_integration_playing_changed:
    sub rsp, 0x38
    call playback_state_read
    mov [rsp+0x20], eax
    call [rel __imp_GetTickCount64]
    mov rdx, rax
    mov ecx, [rsp+0x20]
    call history_stats_store_set_playing
    add rsp, 0x38
    ret

history_stats_integration_tick:
    sub rsp, 0x28
    call playback_state_read
    test eax, eax
    jz .done
    call [rel __imp_GetTickCount64]
    mov rcx, rax
    call history_stats_store_tick
.done:
    add rsp, 0x28
    ret

history_stats_integration_finish:
    sub rsp, 0x28
    call [rel __imp_GetTickCount64]
    mov rcx, rax
    call history_stats_store_finish
    add rsp, 0x28
    ret

history_stats_integration_failed:
    sub rsp, 0x28
    call history_stats_store_cancel
    add rsp, 0x28
    ret

; Normal WM_DESTROY path: finalize the real playing segment, then one no-dialog
; atomic save. A rejected load remains blocked and a failed write leaves old data.
history_stats_integration_shutdown:
    sub rsp, 0x28
    call history_stats_integration_finish
    call history_stats_store_save
    add rsp, 0x28
    ret
