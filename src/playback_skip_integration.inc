;  production glue.  The decision rules remain in playback_skip.inc; this
; file only snapshots the order that the existing Next command would follow and
; applies selected track IDs back to the player.

section .bss
align 4
g_playback_skip_candidate_stage resd PLAYBACK_SKIP_MAX_TRACKS
g_bass_start_auto_request resd 1

section .text

; ecx=PLAYBACK_SKIP_FEEDBACK_*.
; Queue view snapshots g_queue_order.  Other non-history views use the exact
; g_view_order that next_track uses.  When the current track is absent there,
; History view and the existing fallback use physical library order.
playback_skip_integration_prepare:
    sub rsp, 0x48
    mov [rsp+0x20], ecx

    cmp dword [rel g_view], VIEW_QUEUE
    je .queue_source
    cmp dword [rel g_view], VIEW_HISTORY
    je .library_source
    cmp dword [rel g_view_count], 0
    jle .library_source

    xor r10d, r10d
    mov r11d, [rel g_current]
    lea r8, [rel g_view_order]
.find_current:
    cmp r10d, [rel g_view_count]
    jae .library_source
    cmp r10d, MAX_TRACKS
    jae .library_source
    cmp [r8+r10*4], r11d
    je .view_source
    inc r10d
    jmp .find_current

.queue_source:
    lea r8, [rel g_queue_order]
    mov r9d, [rel g_queue_count]
    jmp .copy_source
.view_source:
    lea r8, [rel g_view_order]
    mov r9d, [rel g_view_count]
    jmp .copy_source

.library_source:
    lea r8, [rel g_playback_skip_candidate_stage]
    xor r9d, r9d
.library_loop:
    cmp r9d, [rel g_track_count]
    jae .snapshot_ready
    cmp r9d, MAX_TRACKS
    jae .snapshot_ready
    mov [r8+r9*4], r9d
    inc r9d
    jmp .library_loop

.copy_source:
    xor r10d, r10d                  ; accepted
    xor r11d, r11d                  ; source index
.copy_loop:
    cmp r11d, r9d
    jae .copy_done
    cmp r10d, MAX_TRACKS
    jae .copy_done
    mov eax, [r8+r11*4]
    test eax, eax
    js .copy_next
    cmp eax, [rel g_track_count]
    jge .copy_next
    cmp eax, MAX_TRACKS
    jge .copy_next
    lea rdx, [rel g_playback_skip_candidate_stage]
    mov [rdx+r10*4], eax
    inc r10d
.copy_next:
    inc r11d
    jmp .copy_loop
.copy_done:
    mov r9d, r10d

.snapshot_ready:
    mov [rsp+0x24], r9d
    mov ecx, [rsp+0x20]
    call playback_skip_set_feedback
    mov ecx, [rel g_repeat_mode]
    mov edx, [rel g_current]
    lea r8, [rel g_playback_skip_candidate_stage]
    mov r9d, [rsp+0x24]
    call playback_skip_begin
    add rsp, 0x48
    ret

; ecx=PLAYBACK_SKIP_ERROR_*, edx=PLAYBACK_SKIP_FEEDBACK_*.  Record the already rolled-back failure,
; choose one unvisited successor, and continue through the normal production
; attempt loop.  A stopped recovery clears the playback contract intent and the
; existing Timer owner sees no playback work to schedule.
playback_skip_integration_recover:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    mov ecx, edx
    call playback_skip_integration_prepare
    mov ecx, [rel g_current]
    mov edx, [rsp+0x20]
    call playback_skip_note_failure
    call playback_skip_choose_next
    test eax, eax
    js .stopped
    mov [rel g_current], eax
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    mov ecx, PLAYBACK_INTENT_PLAY
    call playback_state_set_intent
    call bass_start_current_cycle
    jmp .done
.stopped:
    xor ecx, ecx
    call playback_state_set_intent
    xor eax, eax
.done:
    add rsp, 0x38
    ret
