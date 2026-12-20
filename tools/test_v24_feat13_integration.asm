bits 64
default rel

extern __imp_ExitProcess

; Assemble the production state core and its production deadline-to-interval
; helper into a windowless probe. No timer, window, audio device, or live clock
; is created; every scheduling decision below supplies a forged clock value.
%include "sleep_timer.inc"
%include "sleep_timer_integration.inc"

global Entry

%macro EXPECT_RAX 1
    cmp rax, %1
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

section .bss
align 4
fail_count: resd 1

section .text

Entry:
    sub rsp, 0x28

    ; Idle state schedules nothing.
    call sleep_timer_reset
    mov rdx, 123456
    call sleep_timer_interval_at_now
    EXPECT_RAX 0

    ; A real one-second arm at a forged base time yields an interval no greater
    ; than the remaining deadline at each subsequent forged clock value.
    mov ecx, 1
    mov rdx, 0x100000
    call sleep_timer_arm_seconds
    EXPECT_RAX 1

    mov rdx, 0x100001
    call sleep_timer_interval_at_now
    EXPECT_RAX 999
    mov rdx, 0x1003E7
    call sleep_timer_interval_at_now
    EXPECT_RAX 1
    mov rdx, 0x1003E8
    call sleep_timer_interval_at_now
    EXPECT_RAX 1

    ; The scheduler may ask at the boundary, but only the explicit core tick
    ; consumes the intent and requests STOP_NOW.
    mov rdx, 0x1003E7
    call sleep_timer_tick
    EXPECT_RAX 0
    mov rdx, 0x1003E8
    call sleep_timer_tick
    EXPECT_RAX SLEEP_TIMER_ACTION_STOP_NOW
    mov rdx, 0x1003E9
    call sleep_timer_tick
    EXPECT_RAX 0
    call sleep_timer_get_mode
    EXPECT_RAX 0

    ; Cancel is immediate and makes the production helper idle again.
    mov ecx, 1
    mov rdx, 5000
    call sleep_timer_arm_seconds
    mov ecx, 1
    call sleep_timer_set_end_of_track
    call sleep_timer_cancel
    mov rdx, 5001
    call sleep_timer_interval_at_now
    EXPECT_RAX 0

    ; End-of-track is decided by the track-end entry and consumed once.
    mov ecx, 1
    call sleep_timer_set_end_of_track
    mov rdx, 6001
    call sleep_timer_on_track_end
    EXPECT_RAX 1
    mov rdx, 6002
    call sleep_timer_on_track_end
    EXPECT_RAX 0

    ; A timed-only intent survives an early natural track end.
    mov ecx, 1
    mov rdx, 7000
    call sleep_timer_arm_seconds
    mov rdx, 7999
    call sleep_timer_on_track_end
    EXPECT_RAX 0
    call sleep_timer_get_mode
    EXPECT_RAX SLEEP_TIMER_MODE_TIMED
    mov rdx, 8000
    call sleep_timer_on_track_end
    EXPECT_RAX 1
    call sleep_timer_get_mode
    EXPECT_RAX 0

    mov ecx, dword [rel fail_count]
    call [__imp_ExitProcess]

