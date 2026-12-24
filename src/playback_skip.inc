;  playback-failure skip state machine.
; Leaf-only module: it owns decision state and never opens audio, touches the
; filesystem, writes history, or creates UI.  Callers inject the candidate order
; and report the result of each real open/ChannelPlay attempt.

PLAYBACK_SKIP_MAX_TRACKS                 equ 256
PLAYBACK_SKIP_FEEDBACK_AUTOMATIC         equ 0
PLAYBACK_SKIP_FEEDBACK_MANUAL            equ 1

PLAYBACK_SKIP_REPEAT_ALL                 equ 0
PLAYBACK_SKIP_REPEAT_ONE                 equ 1
PLAYBACK_SKIP_REPEAT_NONE                equ 2

PLAYBACK_SKIP_STATUS_IDLE                equ 0
PLAYBACK_SKIP_STATUS_ACTIVE              equ 1
PLAYBACK_SKIP_STATUS_SUCCESS             equ 2
PLAYBACK_SKIP_STATUS_STOPPED             equ 3

PLAYBACK_SKIP_STOP_NONE                  equ 0
PLAYBACK_SKIP_STOP_SINGLE_REPEAT         equ 1
PLAYBACK_SKIP_STOP_END_OF_SEQUENCE       equ 2
PLAYBACK_SKIP_STOP_EXHAUSTED             equ 3
PLAYBACK_SKIP_STOP_NO_CANDIDATES         equ 4
PLAYBACK_SKIP_STOP_BACKEND_UNAVAILABLE   equ 5

; Stable per-track error codes.  Native BASS values are mapped into this small
; public set so callers/UI do not depend on a particular decoder build.
PLAYBACK_SKIP_ERROR_NONE                 equ 0
PLAYBACK_SKIP_ERROR_FILE_MISSING         equ 1
PLAYBACK_SKIP_ERROR_FILE_OPEN            equ 2
PLAYBACK_SKIP_ERROR_DECODER_OR_PLUGIN    equ 3
PLAYBACK_SKIP_ERROR_CORRUPT_STREAM       equ 4
PLAYBACK_SKIP_ERROR_CHANNEL_PLAY         equ 5
PLAYBACK_SKIP_ERROR_BACKEND              equ 6
PLAYBACK_SKIP_ERROR_UNKNOWN              equ 7

section .bss
align 4
g_playback_skip_cycle_active       resd 1
g_playback_skip_mode               resd 1
g_playback_skip_feedback_kind      resd 1
g_playback_skip_candidate_count    resd 1
g_playback_skip_candidate_pos      resd 1
g_playback_skip_cycle_attempts     resd 1
g_playback_skip_cycle_failures     resd 1
g_playback_skip_stop_reason        resd 1
g_playback_skip_last_error         resd 1
g_playback_skip_last_failed_track  resd 1
g_playback_skip_last_played_track  resd 1
g_playback_skip_summary_status     resd 1
g_playback_skip_candidates         resd PLAYBACK_SKIP_MAX_TRACKS
g_playback_skip_visited            resd PLAYBACK_SKIP_MAX_TRACKS/32
g_playback_skip_track_last_error   resd PLAYBACK_SKIP_MAX_TRACKS
g_playback_skip_track_fail_count   resd PLAYBACK_SKIP_MAX_TRACKS

section .data
s_playback_skip_manual_recovered:
    dw 0x624B,0x52A8,0x70B9,0x64AD,0x5931,0x8D25,0xFF0C,0x5DF2,0x64AD,0x653E,0x4E0B,0x4E00,0x66F2,0x0000
s_playback_skip_auto_recovered:
    dw 0x81EA,0x52A8,0x64AD,0x653E,0x5931,0x8D25,0xFF0C,0x5DF2,0x64AD,0x653E,0x4E0B,0x4E00,0x66F2,0x0000
s_playback_skip_manual_stopped:
    dw 0x624B,0x52A8,0x70B9,0x64AD,0x5931,0x8D25,0xFF0C,0x5DF2,0x505C,0x6B62,0x91CD,0x8BD5,0x0000
s_playback_skip_auto_stopped:
    dw 0x81EA,0x52A8,0x64AD,0x653E,0x5931,0x8D25,0xFF0C,0x5DF2,0x505C,0x6B62,0x91CD,0x8BD5,0x0000
s_playback_skip_idle:
    dw 0x65E0,0x64AD,0x653E,0x5931,0x8D25,0x0000
s_playback_skip_recovering:
    dw 0x64AD,0x653E,0x5931,0x8D25,0xFF0C,0x6B63,0x5728,0x5C1D,0x8BD5,0x4E0B,0x4E00,0x66F2,0x0000
s_playback_skip_backend_unavailable:
    dw 0x64AD,0x653E,0x7EC4,0x4EF6,0x4E0D,0x53EF,0x7528,0xFF0C,0x5DF2,0x505C,0x6B62,0x91CD,0x8BD5,0x0000

section .text

; ecx = PLAYBACK_SKIP_FEEDBACK_*; retained with the current recovery cycle.
playback_skip_set_feedback:
    xor eax, eax
    test ecx, ecx
    jz .store
    mov eax, PLAYBACK_SKIP_FEEDBACK_MANUAL
.store:
    mov [rel g_playback_skip_feedback_kind], eax
    ret

; ecx=mode, edx=current track, r8d=candidate array pointer, r9d=count.
; The candidate array is copied so later view/queue edits cannot change the
; decisions of an in-flight recovery.  Duplicate entries are retained: a failed
; track is de-duplicated by the visited bit, while the queue/order itself is
; never edited or compacted.
playback_skip_begin:
    mov dword [rel g_playback_skip_cycle_active], 1
    mov [rel g_playback_skip_mode], ecx
    mov dword [rel g_playback_skip_cycle_attempts], 0
    mov dword [rel g_playback_skip_cycle_failures], 0
    mov dword [rel g_playback_skip_stop_reason], PLAYBACK_SKIP_STOP_NONE
    mov dword [rel g_playback_skip_last_error], PLAYBACK_SKIP_ERROR_NONE
    mov dword [rel g_playback_skip_last_failed_track], -1
    mov dword [rel g_playback_skip_last_played_track], -1
    mov dword [rel g_playback_skip_summary_status], PLAYBACK_SKIP_STATUS_ACTIVE
    xor r10d, r10d
.clear_visited:
    cmp r10d, PLAYBACK_SKIP_MAX_TRACKS/32
    jae .copy_candidates
    lea rax, [rel g_playback_skip_visited]
    mov dword [rax+r10*4], 0
    inc r10d
    jmp .clear_visited
.copy_candidates:
    mov r11d, edx                   ; current track
    xor eax, eax                    ; accepted count
    xor r10d, r10d                  ; source index
    mov dword [rel g_playback_skip_candidate_pos], -1
.copy_loop:
    cmp r10d, r9d
    jae .copy_done
    cmp eax, PLAYBACK_SKIP_MAX_TRACKS
    jae .copy_done
    mov edx, [r8+r10*4]
    test edx, edx
    js .copy_next
    cmp edx, PLAYBACK_SKIP_MAX_TRACKS
    jae .copy_next
    lea rcx, [rel g_playback_skip_candidates]
    mov [rcx+rax*4], edx
    cmp dword [rel g_playback_skip_candidate_pos], -1
    jne .copy_increment
    cmp edx, r11d
    jne .copy_increment
    mov [rel g_playback_skip_candidate_pos], eax
.copy_increment:
    inc eax
.copy_next:
    inc r10d
    jmp .copy_loop
.copy_done:
    mov [rel g_playback_skip_candidate_count], eax
    cmp dword [rel g_playback_skip_candidate_pos], -1
    jne .done
    mov [rel g_playback_skip_candidate_pos], eax
.done:
    ret

; ecx=track, edx=PLAYBACK_SKIP_ERROR_*.  A candidate is visited at most once per cycle.
; The persistent per-track error and count still let a later explicit retry
; update diagnostics without adding history entries.
playback_skip_note_failure:
    xor eax, eax
    cmp dword [rel g_playback_skip_cycle_active], 0
    je .done
    test ecx, ecx
    js .done
    cmp ecx, PLAYBACK_SKIP_MAX_TRACKS
    jae .done
    lea r8, [rel g_playback_skip_visited]
    mov r9d, ecx
    shr r9d, 5
    mov r10d, ecx
    and r10d, 31
    bts dword [r8+r9*4], r10d
    jc .done                         ; already failed in this recovery cycle
    inc dword [rel g_playback_skip_cycle_attempts]
    inc dword [rel g_playback_skip_cycle_failures]
    mov [rel g_playback_skip_last_failed_track], ecx
    mov [rel g_playback_skip_last_error], edx
    lea r8, [rel g_playback_skip_track_last_error]
    mov [r8+rcx*4], edx
    lea r8, [rel g_playback_skip_track_fail_count]
    inc dword [r8+rcx*4]
    mov eax, 1
.done:
    ret

; Return the next unvisited candidate in the copied order.  Repeat-all wraps;
; no-repeat walks only to the physical end; repeat-one never leaves a failed
; track.  EAX=-1 means the cycle must stop and g_playback_skip_stop_reason is set.
playback_skip_choose_next:
    cmp dword [rel g_playback_skip_cycle_active], 0
    je .inactive
    cmp dword [rel g_playback_skip_mode], PLAYBACK_SKIP_REPEAT_ONE
    je .single
    mov r8d, [rel g_playback_skip_candidate_count]
    test r8d, r8d
    jz .no_candidates
    mov r9d, [rel g_playback_skip_candidate_pos]
    xor r10d, r10d                  ; probes after current
.probe:
    cmp r10d, r8d
    jae .exhausted
    inc r9d
    cmp r9d, r8d
    jb .position_ready
    cmp dword [rel g_playback_skip_mode], PLAYBACK_SKIP_REPEAT_ALL
    jne .end_of_sequence
    xor r9d, r9d
.position_ready:
    lea r11, [rel g_playback_skip_candidates]
    mov ecx, [r11+r9*4]
    lea r11, [rel g_playback_skip_visited]
    mov edx, ecx
    shr edx, 5
    mov eax, ecx
    and eax, 31
    bt dword [r11+rdx*4], eax
    jc .next_probe
    mov [rel g_playback_skip_candidate_pos], r9d
    mov eax, ecx
    ret
.next_probe:
    inc r10d
    jmp .probe
.single:
    mov dword [rel g_playback_skip_stop_reason], PLAYBACK_SKIP_STOP_SINGLE_REPEAT
    mov dword [rel g_playback_skip_cycle_active], 0
    mov dword [rel g_playback_skip_summary_status], PLAYBACK_SKIP_STATUS_STOPPED
    mov eax, -1
    ret
.end_of_sequence:
    mov dword [rel g_playback_skip_stop_reason], PLAYBACK_SKIP_STOP_END_OF_SEQUENCE
    mov dword [rel g_playback_skip_cycle_active], 0
    mov dword [rel g_playback_skip_summary_status], PLAYBACK_SKIP_STATUS_STOPPED
    mov eax, -1
    ret
.exhausted:
    mov dword [rel g_playback_skip_stop_reason], PLAYBACK_SKIP_STOP_EXHAUSTED
    mov dword [rel g_playback_skip_cycle_active], 0
    mov dword [rel g_playback_skip_summary_status], PLAYBACK_SKIP_STATUS_STOPPED
    mov eax, -1
    ret
.no_candidates:
    mov dword [rel g_playback_skip_stop_reason], PLAYBACK_SKIP_STOP_NO_CANDIDATES
    mov dword [rel g_playback_skip_cycle_active], 0
    mov dword [rel g_playback_skip_summary_status], PLAYBACK_SKIP_STATUS_STOPPED
    mov eax, -1
    ret
.inactive:
    mov eax, -1
    ret

; ecx=track whose real open+ChannelPlay succeeded.  Clearing the active cycle is
; deliberately separate from candidate selection so history can be written by
; the caller only after this success signal.
playback_skip_mark_success:
    xor eax, eax
    cmp dword [rel g_playback_skip_cycle_active], 0
    je .done
    inc dword [rel g_playback_skip_cycle_attempts]
    mov [rel g_playback_skip_last_played_track], ecx
    mov dword [rel g_playback_skip_cycle_active], 0
    mov dword [rel g_playback_skip_stop_reason], PLAYBACK_SKIP_STOP_NONE
    mov dword [rel g_playback_skip_summary_status], PLAYBACK_SKIP_STATUS_SUCCESS
    mov eax, 1
.done:
    ret

; ecx=current track.  The shared audio backend is unavailable, so choosing
; another track cannot help.  Record only the current failure and terminate
; the recovery cycle with a distinct reason/status instead of walking all
; candidates.  The caller still owns the actual stream/timer rollback.
playback_skip_abort_backend_unavailable:
    cmp dword [rel g_playback_skip_cycle_active], 0
    je .already_stopped
    test ecx, ecx
    js .mark_stopped
    cmp ecx, PLAYBACK_SKIP_MAX_TRACKS
    jae .mark_stopped
    lea r8, [rel g_playback_skip_visited]
    mov r9d, ecx
    shr r9d, 5
    mov r10d, ecx
    and r10d, 31
    bts dword [r8+r9*4], r10d
    jc .mark_stopped
    inc dword [rel g_playback_skip_cycle_attempts]
    inc dword [rel g_playback_skip_cycle_failures]
    mov [rel g_playback_skip_last_failed_track], ecx
    mov dword [rel g_playback_skip_last_error], PLAYBACK_SKIP_ERROR_BACKEND
    lea r8, [rel g_playback_skip_track_last_error]
    mov dword [r8+rcx*4], PLAYBACK_SKIP_ERROR_BACKEND
    lea r8, [rel g_playback_skip_track_fail_count]
    inc dword [r8+rcx*4]
.mark_stopped:
    mov dword [rel g_playback_skip_cycle_active], 0
    mov dword [rel g_playback_skip_stop_reason], PLAYBACK_SKIP_STOP_BACKEND_UNAVAILABLE
    mov dword [rel g_playback_skip_summary_status], PLAYBACK_SKIP_STATUS_STOPPED
.already_stopped:
    ret

; ecx=native BASS_ErrorGetCode, edx=0 open / 1 ChannelPlay.
playback_skip_error_from_bass:
    test edx, edx
    jnz .play
    cmp ecx, 2                      ; BASS_ERROR_FILEOPEN
    je .file_open
    cmp ecx, 27                     ; BASS_ERROR_NOTFILE
    je .decoder
    cmp ecx, 41                     ; BASS_ERROR_FILEFORM
    je .decoder
    cmp ecx, 44                     ; BASS_ERROR_CODEC
    je .decoder
    cmp ecx, 38                     ; BASS_ERROR_DECODE
    je .corrupt
    mov eax, PLAYBACK_SKIP_ERROR_UNKNOWN
    ret
.file_open:
    mov eax, PLAYBACK_SKIP_ERROR_FILE_OPEN
    ret
.decoder:
    mov eax, PLAYBACK_SKIP_ERROR_DECODER_OR_PLUGIN
    ret
.corrupt:
    mov eax, PLAYBACK_SKIP_ERROR_CORRUPT_STREAM
    ret
.play:
    mov eax, PLAYBACK_SKIP_ERROR_CHANNEL_PLAY
    ret

; UI-facing label for the current bounded recovery result.  Returning text is
; side-effect free; callers decide where to render it and never open a modal.
playback_skip_status_text:
    cmp dword [rel g_playback_skip_summary_status], PLAYBACK_SKIP_STATUS_ACTIVE
    je .recovering
    cmp dword [rel g_playback_skip_summary_status], PLAYBACK_SKIP_STATUS_STOPPED
    je .stopped
    cmp dword [rel g_playback_skip_cycle_failures], 0
    je .idle
    cmp dword [rel g_playback_skip_feedback_kind], PLAYBACK_SKIP_FEEDBACK_MANUAL
    je .manual_recovered
    lea rax, [rel s_playback_skip_auto_recovered]
    ret
.manual_recovered:
    lea rax, [rel s_playback_skip_manual_recovered]
    ret
.stopped:
    cmp dword [rel g_playback_skip_stop_reason], PLAYBACK_SKIP_STOP_BACKEND_UNAVAILABLE
    je .backend_unavailable_text
    cmp dword [rel g_playback_skip_cycle_failures], 0
    je .idle
    cmp dword [rel g_playback_skip_feedback_kind], PLAYBACK_SKIP_FEEDBACK_MANUAL
    je .manual_stopped
    lea rax, [rel s_playback_skip_auto_stopped]
    ret
.manual_stopped:
    lea rax, [rel s_playback_skip_manual_stopped]
    ret
.idle:
    lea rax, [rel s_playback_skip_idle]
    ret
.backend_unavailable_text:
    lea rax, [rel s_playback_skip_backend_unavailable]
    ret
.recovering:
    lea rax, [rel s_playback_skip_recovering]
    ret
