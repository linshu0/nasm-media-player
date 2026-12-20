; 睡眠定时 minimal sleep-timer state core.
; Assembled and tested in isolation, then included by production without
; changing this pure core. Time is always supplied by the caller as unsigned
; 64-bit milliseconds, so the module makes no external calls.

bits 64
default rel

SLEEP_TIMER_MODE_NONE          equ 0
SLEEP_TIMER_MODE_TIMED         equ 1
SLEEP_TIMER_MODE_END_OF_TRACK  equ 2
SLEEP_TIMER_MODE_BOTH          equ 3

SLEEP_TIMER_ACTION_NONE             equ 0
SLEEP_TIMER_ACTION_FADE_START       equ 1
SLEEP_TIMER_ACTION_STOP_NOW         equ 2
SLEEP_TIMER_ACTION_STOP_AFTER_TRACK equ 3

SLEEP_TIMER_MAX_SECONDS equ 86400

; Public mode is also the two-bit state mask: TIMED=1, END_OF_TRACK=2.
global g_sleep_timer_state
global sleep_timer_reset
global sleep_timer_arm_seconds
global sleep_timer_set_end_of_track
global sleep_timer_cancel
global sleep_timer_deadline
global sleep_timer_remaining_seconds
global sleep_timer_get_mode
global sleep_timer_tick
global sleep_timer_on_track_end

section .rdata
align 4
sleep_timer_max_seconds_value: dd SLEEP_TIMER_MAX_SECONDS
sleep_timer_ms_per_second_value: dd 1000

section .bss
align 8
sleep_timer_deadline_ms: resq 1
g_sleep_timer_state: resd 1

section .text

; Initialize the state to NONE with no deadline. No callee-saved register is
; modified and no data outside this module is accessed.
sleep_timer_reset:
    mov dword [rel g_sleep_timer_state], SLEEP_TIMER_MODE_NONE
    mov qword [rel sleep_timer_deadline_ms], 0
    ret

; ecx=seconds (unsigned), rdx=current monotonic time in milliseconds.
; Returns eax=1 when accepted, otherwise eax=0 without changing state.
; A valid call replaces any existing timed deadline and preserves a separate
; end-of-track intent. Zero, values above 24 hours, and deadline wraparound
; are rejected.
sleep_timer_arm_seconds:
    xor eax, eax
    test ecx, ecx
    jz .done
    cmp ecx, dword [rel sleep_timer_max_seconds_value]
    ja .done

    mov r8d, ecx
    mov r9d, dword [rel sleep_timer_ms_per_second_value]
    imul r8d, r9d
    add r8, rdx
    jc .done

    mov qword [rel sleep_timer_deadline_ms], r8
    or dword [rel g_sleep_timer_state], SLEEP_TIMER_MODE_TIMED
    mov eax, 1
.done:
    ret

; ecx=0 disables and ecx=1 enables the independent end-of-track intent.
; Returns eax=1 when accepted, otherwise eax=0 without changing state.
; Changing this intent never changes an existing timed deadline.
sleep_timer_set_end_of_track:
    xor eax, eax
    cmp ecx, 1
    ja .done
    test ecx, ecx
    jz .disable
    or dword [rel g_sleep_timer_state], SLEEP_TIMER_MODE_END_OF_TRACK
    mov eax, 1
    ret
.disable:
    and dword [rel g_sleep_timer_state], ~SLEEP_TIMER_MODE_END_OF_TRACK
    mov eax, 1
.done:
    ret

; Cancel every timer intent. Returned actions already belong to the caller;
; this module retains no last-action state.
sleep_timer_cancel:
    mov dword [rel g_sleep_timer_state], SLEEP_TIMER_MODE_NONE
    mov qword [rel sleep_timer_deadline_ms], 0
    ret

; Returns rax=the armed absolute deadline, or zero when no timed intent exists.
sleep_timer_deadline:
    test dword [rel g_sleep_timer_state], SLEEP_TIMER_MODE_TIMED
    jz .none
    mov rax, qword [rel sleep_timer_deadline_ms]
    ret
.none:
    xor eax, eax
    ret

; rdx=current time. Returns rax=ceil((deadline-now)/1000), or zero when there
; is no deadline or it has been reached. A caller-supplied clock rollback can
; increase the displayed remainder but cannot make the timer fire early.
sleep_timer_remaining_seconds:
    test dword [rel g_sleep_timer_state], SLEEP_TIMER_MODE_TIMED
    jz .none
    mov rax, qword [rel sleep_timer_deadline_ms]
    cmp rdx, rax
    jae .none
    sub rax, rdx
    xor edx, edx
    mov ecx, dword [rel sleep_timer_ms_per_second_value]
    div rcx
    test rdx, rdx
    jz .rounded
    inc rax
.rounded:
    ret
.none:
    xor eax, eax
    ret

; Returns eax in NONE(0), TIMED(1), END_OF_TRACK(2), BOTH(3).
sleep_timer_get_mode:
    mov eax, dword [rel g_sleep_timer_state]
    and eax, SLEEP_TIMER_MODE_BOTH
    ret

; rdx=current time. Only a due timed intent can produce an action here.
; The first due tick consumes all intents and returns STOP_NOW(2); later ticks
; return NONE(0). End-of-track alone never triggers from this entry point.
; Comparing unsigned supplied times makes a rollback harmless.
sleep_timer_tick:
    xor eax, eax
    test dword [rel g_sleep_timer_state], SLEEP_TIMER_MODE_TIMED
    jz .done
    cmp rdx, qword [rel sleep_timer_deadline_ms]
    jb .done

    mov dword [rel g_sleep_timer_state], SLEEP_TIMER_MODE_NONE
    mov qword [rel sleep_timer_deadline_ms], 0
    mov eax, SLEEP_TIMER_ACTION_STOP_NOW
.done:
    ret

; rdx=current time at the current track's natural end. Returns eax=1 when the
; caller should stop and consumes every intent, otherwise eax=0. A due timed
; intent and an enabled end-of-track intent both request the same stop. A
; timed-only intent that is not due is preserved across track changes.
sleep_timer_on_track_end:
    xor eax, eax
    test dword [rel g_sleep_timer_state], SLEEP_TIMER_MODE_TIMED
    jz .check_end_of_track
    cmp rdx, qword [rel sleep_timer_deadline_ms]
    jae .stop_and_consume

.check_end_of_track:
    test dword [rel g_sleep_timer_state], SLEEP_TIMER_MODE_END_OF_TRACK
    jz .done

.stop_and_consume:
    mov dword [rel g_sleep_timer_state], SLEEP_TIMER_MODE_NONE
    mov qword [rel sleep_timer_deadline_ms], 0
    mov eax, 1
.done:
    ret
