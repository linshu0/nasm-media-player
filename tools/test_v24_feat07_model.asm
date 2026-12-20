; Windowless FEAT-07 production-helper fixture.  Candidate orders and outcomes
; are injected in memory; no BASS, filesystem, window, history store or Timer is
; touched.
bits 64
default rel

%include "feat07_skip.inc"
extern __imp_ExitProcess

global Entry

%assign checks 0
%macro EXPECT 1
    %assign checks checks+1
    cmp eax, %1
    je %%ok
    inc dword [rel failed]
    cmp dword [rel first_fail], 0
    jne %%ok
    mov dword [rel first_fail], checks
%%ok:
%endmacro

%macro EXPECT_MEM 2
    %assign checks checks+1
    cmp dword [rel %1], %2
    je %%ok
    inc dword [rel failed]
    cmp dword [rel first_fail], 0
    jne %%ok
    mov dword [rel first_fail], checks
%%ok:
%endmacro

section .bss
align 4
failed      resd 1
first_fail  resd 1
history_writes resd 1

section .data
normal_order  dd 10,11,12
bad_first     dd 10,11,12
all_bad       dd 20,21,22,23
single_one    dd 30,31
no_repeat     dd 40,41,42
repeat_all    dd 50,51,52
queue_dupes   dd 60,61,60,62
queue_saved   dd 60,61,60,62
random_start  dd 70,71,72
retry_same    dd 10

section .text

; ecx=error, edx=feedback kind, r8=current, r9d=order, r10*? not convenient as
; entry uses r9 pointer.  This test-only loop is expanded at call sites instead.
Entry:
    sub rsp, 0x28

    ; Normal first play succeeds: exactly one attempt and one history write.
    mov ecx, F07_FEEDBACK_MANUAL
    call feat07_skip_set_feedback
    mov ecx, F07_REPEAT_ALL
    mov edx, 10
    lea r8, [rel normal_order]
    mov r9d, 3
    call feat07_skip_begin
    mov ecx, 10
    call feat07_skip_mark_success
    inc dword [rel history_writes]
    EXPECT 1
    EXPECT_MEM g_feat07_cycle_attempts, 1
    EXPECT_MEM g_feat07_cycle_failures, 0
    EXPECT_MEM g_feat07_cycle_active, 0
    EXPECT_MEM g_feat07_summary_status, F07_STATUS_SUCCESS

    ; Missing first file: select the real next candidate and write history only
    ; after that candidate succeeds.
    mov dword [rel history_writes], 0
    mov ecx, F07_REPEAT_ALL
    mov edx, 10
    lea r8, [rel bad_first]
    mov r9d, 3
    call feat07_skip_begin
    mov ecx, 10
    mov edx, F07_ERROR_FILE_MISSING
    call feat07_skip_note_failure
    EXPECT 1
    call feat07_skip_choose_next
    EXPECT 11
    mov ecx, eax
    call feat07_skip_mark_success
    inc dword [rel history_writes]
    EXPECT 1
    EXPECT_MEM history_writes, 1
    EXPECT_MEM g_feat07_cycle_attempts, 2
    EXPECT_MEM g_feat07_cycle_failures, 1
    EXPECT_MEM g_feat07_track_last_error+10*4, F07_ERROR_FILE_MISSING
    EXPECT_MEM g_feat07_track_fail_count+10*4, 1

    ; Every candidate may fail once, including under repeat-all wrapping.  The
    ; visited set ends the cycle after count attempts and never wraps forever.
    mov dword [rel history_writes], 0
    mov ecx, F07_REPEAT_ALL
    mov edx, 20
    lea r8, [rel all_bad]
    mov r9d, 4
    call feat07_skip_begin
    mov r12d, 20
.all_bad_loop:
    mov ecx, r12d
    mov edx, F07_ERROR_DECODER_OR_PLUGIN
    call feat07_skip_note_failure
    call feat07_skip_choose_next
    test eax, eax
    js .all_bad_done
    mov r12d, eax
    jmp .all_bad_loop
.all_bad_done:
    EXPECT_MEM g_feat07_cycle_attempts, 4
    EXPECT_MEM g_feat07_cycle_failures, 4
    EXPECT_MEM g_feat07_cycle_active, 0
    EXPECT_MEM g_feat07_stop_reason, F07_STOP_EXHAUSTED
    EXPECT_MEM g_feat07_summary_status, F07_STATUS_STOPPED
    EXPECT_MEM history_writes, 0

    ; Repeat-one retries a failed single track zero additional times even when
    ; the current view contains other tracks.
    mov ecx, F07_REPEAT_ONE
    mov edx, 30
    lea r8, [rel single_one]
    mov r9d, 2
    call feat07_skip_begin
    mov ecx, 30
    mov edx, F07_ERROR_CHANNEL_PLAY
    call feat07_skip_note_failure
    call feat07_skip_choose_next
    EXPECT -1
    EXPECT_MEM g_feat07_cycle_attempts, 1
    EXPECT_MEM g_feat07_stop_reason, F07_STOP_SINGLE_REPEAT
    EXPECT_MEM g_feat07_track_last_error+30*4, F07_ERROR_CHANNEL_PLAY

    ; Repeat-none never wraps from the end of the list back to the first bad
    ; track.  It has no hidden infinite traversal path.
    mov ecx, F07_REPEAT_NONE
    mov edx, 41
    lea r8, [rel no_repeat]
    mov r9d, 3
    call feat07_skip_begin
    mov ecx, 41
    mov edx, F07_ERROR_FILE_OPEN
    call feat07_skip_note_failure
    call feat07_skip_choose_next
    EXPECT 42
    mov ecx, 42
    mov edx, F07_ERROR_CORRUPT_STREAM
    call feat07_skip_note_failure
    call feat07_skip_choose_next
    EXPECT -1
    EXPECT_MEM g_feat07_cycle_attempts, 2
    EXPECT_MEM g_feat07_stop_reason, F07_STOP_END_OF_SEQUENCE

    ; Repeat-all/list-loop can wrap once, stops at the first good successor,
    ; and remains bounded by the original candidate count.
    mov ecx, F07_REPEAT_ALL
    mov edx, 52
    lea r8, [rel repeat_all]
    mov r9d, 3
    call feat07_skip_begin
    mov ecx, 52
    mov edx, F07_ERROR_FILE_OPEN
    call feat07_skip_note_failure
    call feat07_skip_choose_next
    EXPECT 50
    mov ecx, eax
    mov edx, F07_ERROR_BACKEND
    call feat07_skip_note_failure
    call feat07_skip_choose_next
    EXPECT 51
    mov ecx, eax
    call feat07_skip_mark_success
    EXPECT_MEM g_feat07_cycle_attempts, 3
    EXPECT_MEM g_feat07_cycle_failures, 2

    ; Queue view uses a snapshot in exact queue order.  Duplicate occurrences
    ; stay in that order (nothing is removed/compacted), while the visited bit
    ; prevents the failed track from being attempted twice in this cycle.
    mov ecx, F07_REPEAT_ALL
    mov edx, 60
    lea r8, [rel queue_dupes]
    mov r9d, 4
    call feat07_skip_begin
    mov ecx, 60
    mov edx, F07_ERROR_FILE_MISSING
    call feat07_skip_note_failure
    call feat07_skip_choose_next
    EXPECT 61
    mov ecx, eax
    mov edx, F07_ERROR_DECODER_OR_PLUGIN
    call feat07_skip_note_failure
    call feat07_skip_choose_next
    EXPECT 62
    mov ecx, eax
    call feat07_skip_mark_success
    EXPECT_MEM g_feat07_track_fail_count+60*4, 1
    xor ecx, ecx
.queue_compare:
    cmp ecx, 4
    jae .queue_done
    lea rax, [rel g_feat07_candidates]
    mov edx, [rax+rcx*4]
    lea rax, [rel queue_saved]
    cmp edx, [rax+rcx*4]
    je .queue_next
    inc dword [rel failed]
.queue_next:
    inc ecx
    jmp .queue_compare
.queue_done:

    ; A one-shot random command is only an injected starting position.  Failure
    ; recovery follows the current list from there; it has no persistent random
    ; priority that could revisit an arbitrary bad track.
    mov ecx, F07_REPEAT_ALL
    mov edx, 71
    lea r8, [rel random_start]
    mov r9d, 3
    call feat07_skip_begin
    mov ecx, 71
    mov edx, F07_ERROR_FILE_OPEN
    call feat07_skip_note_failure
    call feat07_skip_choose_next
    EXPECT 72

    ; A later explicit retry refreshes count and last error but still produces
    ; no history item until success.
    mov dword [rel history_writes], 0
    mov ecx, F07_REPEAT_ONE
    mov edx, 10
    lea r8, [rel retry_same]
    mov r9d, 1
    call feat07_skip_begin
    mov ecx, 10
    mov edx, F07_ERROR_FILE_OPEN
    call feat07_skip_note_failure
    EXPECT_MEM g_feat07_track_fail_count+10*4, 2
    EXPECT_MEM g_feat07_track_last_error+10*4, F07_ERROR_FILE_OPEN
    EXPECT_MEM history_writes, 0

    ; Native error mapping covers open/decoder/corrupt/ChannelPlay distinctions.
    mov ecx, 2
    xor edx, edx
    call feat07_error_from_bass
    EXPECT F07_ERROR_FILE_OPEN
    mov ecx, 27
    xor edx, edx
    call feat07_error_from_bass
    EXPECT F07_ERROR_DECODER_OR_PLUGIN
    mov ecx, 41
    xor edx, edx
    call feat07_error_from_bass
    EXPECT F07_ERROR_DECODER_OR_PLUGIN
    mov ecx, 44
    xor edx, edx
    call feat07_error_from_bass
    EXPECT F07_ERROR_DECODER_OR_PLUGIN
    mov ecx, 38
    xor edx, edx
    call feat07_error_from_bass
    EXPECT F07_ERROR_CORRUPT_STREAM
    mov ecx, 99
    mov edx, 1
    call feat07_error_from_bass
    EXPECT F07_ERROR_CHANNEL_PLAY

    ; Manual and automatic failures expose distinct non-modal status text.
    mov dword [rel g_feat07_summary_status], F07_STATUS_STOPPED
    mov dword [rel g_feat07_cycle_failures], 1
    mov ecx, F07_FEEDBACK_MANUAL
    call feat07_skip_set_feedback
    call feat07_skip_status_text
    mov [rel manual_text], rax
    mov ecx, F07_FEEDBACK_AUTOMATIC
    call feat07_skip_set_feedback
    call feat07_skip_status_text
    cmp rax, [rel manual_text]
    jne .text_ok
    inc dword [rel failed]
.text_ok:

    ; ExitProcess observes eax only; fold all assertions into the process code.
    mov ecx, [rel failed]
    test ecx, ecx
    jnz .exit
    xor ecx, ecx
.exit:
    call [rel __imp_ExitProcess]

section .bss
manual_text resq 1
