bits 64
default rel

%define MODE_NONE        0
%define MODE_TIMED       1
%define MODE_END         2
%define MODE_BOTH        3
%define ACTION_NONE      0
%define ACTION_STOP_NOW  2

extern g_sleep_timer_state
extern sleep_timer_reset
extern sleep_timer_arm_seconds
extern sleep_timer_set_end_of_track
extern sleep_timer_cancel
extern sleep_timer_deadline
extern sleep_timer_remaining_seconds
extern sleep_timer_get_mode
extern sleep_timer_tick
extern sleep_timer_on_track_end
extern __imp_ExitProcess

global Entry

%macro EXPECT_RAX 1
    mov r11, %1
    cmp rax, r11
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_STATE 1
    cmp dword [rel g_sleep_timer_state], %1
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

section .rdata
align 8
deadline_after_ten_seconds: dq 10500
deadline_after_two_seconds: dq 102000
deadline_after_five_seconds: dq 6000
unsigned_max: dq 0xFFFFFFFFFFFFFFFF

section .bss
align 4
fail_count: resd 1

section .text

Entry:
    sub rsp, 0x28

    ; Reset exposes a completely idle state through every read API.
    call sleep_timer_reset
    EXPECT_STATE MODE_NONE
    call sleep_timer_get_mode
    EXPECT_RAX MODE_NONE
    call sleep_timer_deadline
    EXPECT_RAX 0
    mov rdx, 123
    call sleep_timer_remaining_seconds
    EXPECT_RAX 0
    mov rdx, 123
    call sleep_timer_tick
    EXPECT_RAX ACTION_NONE
    mov rdx, 123
    call sleep_timer_on_track_end
    EXPECT_RAX 0

    ; End-of-track is an independent intent and rejects values other than 0/1.
    mov ecx, 1
    call sleep_timer_set_end_of_track
    EXPECT_RAX 1
    call sleep_timer_get_mode
    EXPECT_RAX MODE_END
    call sleep_timer_deadline
    EXPECT_RAX 0

    ; Invalid arm values preserve an existing intent.
    xor ecx, ecx
    xor edx, edx
    call sleep_timer_arm_seconds
    EXPECT_RAX 0
    mov ecx, 86401
    xor edx, edx
    call sleep_timer_arm_seconds
    EXPECT_RAX 0
    mov ecx, 0xFFFFFFFF
    xor edx, edx
    call sleep_timer_arm_seconds
    EXPECT_RAX 0
    EXPECT_STATE MODE_END
    call sleep_timer_deadline
    EXPECT_RAX 0

    mov ecx, 2
    call sleep_timer_set_end_of_track
    EXPECT_RAX 0
    EXPECT_STATE MODE_END

    call sleep_timer_cancel
    EXPECT_STATE MODE_NONE
    mov rdx, 123
    call sleep_timer_on_track_end
    EXPECT_RAX 0

    ; The inclusive 24-hour limit is accepted and produces the full deadline.
    call sleep_timer_reset
    mov ecx, 86400
    xor edx, edx
    call sleep_timer_arm_seconds
    EXPECT_RAX 1
    call sleep_timer_deadline
    EXPECT_RAX 86400000
    call sleep_timer_get_mode
    EXPECT_RAX MODE_TIMED
    call sleep_timer_cancel

    ; One-second countdown: positive fractional time rounds up; due is inclusive;
    ; STOP_NOW is delivered once and consumes the state.
    mov ecx, 1
    mov rdx, 1000
    call sleep_timer_arm_seconds
    EXPECT_RAX 1
    call sleep_timer_get_mode
    EXPECT_RAX MODE_TIMED
    call sleep_timer_deadline
    EXPECT_RAX 2000

    mov rdx, 1000
    call sleep_timer_remaining_seconds
    EXPECT_RAX 1
    mov rdx, 1001
    call sleep_timer_remaining_seconds
    EXPECT_RAX 1
    mov rdx, 1999
    call sleep_timer_remaining_seconds
    EXPECT_RAX 1
    mov rdx, 2000
    call sleep_timer_remaining_seconds
    EXPECT_RAX 0
    mov rdx, 2001
    call sleep_timer_remaining_seconds
    EXPECT_RAX 0

    mov rdx, 1999
    call sleep_timer_tick
    EXPECT_RAX ACTION_NONE
    EXPECT_STATE MODE_TIMED
    call sleep_timer_deadline
    EXPECT_RAX 2000
    mov rdx, 2000
    call sleep_timer_tick
    EXPECT_RAX ACTION_STOP_NOW
    EXPECT_STATE MODE_NONE
    call sleep_timer_deadline
    EXPECT_RAX 0
    mov rdx, 2000
    call sleep_timer_tick
    EXPECT_RAX ACTION_NONE
    mov rdx, 0xFFFFFFFFFFFFFFFF
    call sleep_timer_tick
    EXPECT_RAX ACTION_NONE

    ; Rolled-back supplied time cannot fire early. Remaining-time rounding is
    ; checked on both sides of a one-second boundary.
    mov ecx, 2
    mov rdx, 100000
    call sleep_timer_arm_seconds
    EXPECT_RAX 1
    mov rdx, 100000
    call sleep_timer_remaining_seconds
    EXPECT_RAX 2
    mov rdx, 100001
    call sleep_timer_remaining_seconds
    EXPECT_RAX 2
    mov rdx, 101001
    call sleep_timer_remaining_seconds
    EXPECT_RAX 1
    mov rdx, 101999
    call sleep_timer_remaining_seconds
    EXPECT_RAX 1
    mov rdx, 102000
    call sleep_timer_remaining_seconds
    EXPECT_RAX 0
    mov rdx, 95000
    call sleep_timer_remaining_seconds
    EXPECT_RAX 7
    mov rdx, 95000
    call sleep_timer_tick
    EXPECT_RAX ACTION_NONE
    EXPECT_STATE MODE_TIMED
    call sleep_timer_deadline
    EXPECT_RAX 102000
    mov rdx, 0
    call sleep_timer_tick
    EXPECT_RAX ACTION_NONE
    EXPECT_STATE MODE_TIMED
    mov rdx, 101999
    call sleep_timer_tick
    EXPECT_RAX ACTION_NONE
    mov rdx, 102000
    call sleep_timer_tick
    EXPECT_RAX ACTION_STOP_NOW
    EXPECT_STATE MODE_NONE

    ; Invalid re-arm, including arithmetic overflow, must not replace a valid
    ; deadline.
    mov ecx, 10
    mov rdx, 500
    call sleep_timer_arm_seconds
    EXPECT_RAX 1
    mov ecx, 0
    mov rdx, 0
    call sleep_timer_arm_seconds
    EXPECT_RAX 0
    mov ecx, 86401
    mov rdx, 0
    call sleep_timer_arm_seconds
    EXPECT_RAX 0
    mov ecx, 1
    mov rdx, 0xFFFFFFFFFFFFFFFF
    call sleep_timer_arm_seconds
    EXPECT_RAX 0
    EXPECT_STATE MODE_TIMED
    call sleep_timer_deadline
    EXPECT_RAX [rel deadline_after_ten_seconds]

    ; Exact boundary arithmetic is accepted (deadline UINT64_MAX); one
    ; millisecond closer to the boundary would wrap and is rejected.
    call sleep_timer_reset
    mov ecx, 1
    mov rdx, -1001
    call sleep_timer_arm_seconds
    EXPECT_RAX 1
    call sleep_timer_deadline
    EXPECT_RAX [rel unsigned_max]
    mov rdx, -1001
    call sleep_timer_remaining_seconds
    EXPECT_RAX 1
    mov ecx, 1
    mov rdx, -1000
    call sleep_timer_arm_seconds
    EXPECT_RAX 0
    call sleep_timer_deadline
    EXPECT_RAX [rel unsigned_max]
    mov rdx, -1000
    call sleep_timer_tick
    EXPECT_RAX ACTION_NONE
    mov rdx, -1
    call sleep_timer_tick
    EXPECT_RAX ACTION_STOP_NOW
    EXPECT_STATE MODE_NONE

    ; Timed and end-of-track intents compose into BOTH. Disabling end-of-track
    ; leaves the deadline alone, and invalid updates preserve the current mode.
    call sleep_timer_reset
    mov ecx, 5
    mov rdx, 1000
    call sleep_timer_arm_seconds
    EXPECT_RAX 1
    mov ecx, 1
    call sleep_timer_set_end_of_track
    EXPECT_RAX 1
    call sleep_timer_get_mode
    EXPECT_RAX MODE_BOTH
    call sleep_timer_deadline
    EXPECT_RAX [rel deadline_after_five_seconds]
    xor ecx, ecx
    call sleep_timer_set_end_of_track
    EXPECT_RAX 1
    call sleep_timer_get_mode
    EXPECT_RAX MODE_TIMED
    call sleep_timer_deadline
    EXPECT_RAX [rel deadline_after_five_seconds]
    mov ecx, 1
    call sleep_timer_set_end_of_track
    EXPECT_RAX 1
    mov ecx, 2
    call sleep_timer_set_end_of_track
    EXPECT_RAX 0
    mov ecx, 86401
    xor edx, edx
    call sleep_timer_arm_seconds
    EXPECT_RAX 0
    call sleep_timer_get_mode
    EXPECT_RAX MODE_BOTH
    call sleep_timer_deadline
    EXPECT_RAX [rel deadline_after_five_seconds]

    ; A natural track end before the timed deadline cannot fire a timed-only
    ; timer. With BOTH armed, the same early track end stops once and clears both.
    xor ecx, ecx
    call sleep_timer_set_end_of_track
    mov rdx, 5999
    call sleep_timer_on_track_end
    EXPECT_RAX 0
    EXPECT_STATE MODE_TIMED
    call sleep_timer_deadline
    EXPECT_RAX [rel deadline_after_five_seconds]
    mov ecx, 1
    call sleep_timer_set_end_of_track
    mov rdx, 5999
    call sleep_timer_tick
    EXPECT_RAX ACTION_NONE
    EXPECT_STATE MODE_BOTH
    mov rdx, 5999
    call sleep_timer_on_track_end
    EXPECT_RAX 1
    EXPECT_STATE MODE_NONE
    call sleep_timer_deadline
    EXPECT_RAX 0
    mov rdx, 5999
    call sleep_timer_on_track_end
    EXPECT_RAX 0
    mov rdx, 6000
    call sleep_timer_tick
    EXPECT_RAX ACTION_NONE

    ; With BOTH armed, a due tick has priority and consumes both intents.
    call sleep_timer_reset
    mov ecx, 5
    mov rdx, 1000
    call sleep_timer_arm_seconds
    mov ecx, 1
    call sleep_timer_set_end_of_track
    mov rdx, 6000
    call sleep_timer_tick
    EXPECT_RAX ACTION_STOP_NOW
    EXPECT_STATE MODE_NONE
    call sleep_timer_deadline
    EXPECT_RAX 0
    mov rdx, 6000
    call sleep_timer_tick
    EXPECT_RAX ACTION_NONE
    mov rdx, 6000
    call sleep_timer_on_track_end
    EXPECT_RAX 0

    ; End-of-track alone never fires from tick, fires once from its event, and
    ; cancel clears both intents without leaving a consumable action behind.
    call sleep_timer_reset
    mov ecx, 1
    call sleep_timer_set_end_of_track
    mov rdx, 0
    call sleep_timer_tick
    EXPECT_RAX ACTION_NONE
    mov rdx, 0xFFFFFFFFFFFFFFFF
    call sleep_timer_tick
    EXPECT_RAX ACTION_NONE
    EXPECT_STATE MODE_END
    mov rdx, 123
    call sleep_timer_on_track_end
    EXPECT_RAX 1
    EXPECT_STATE MODE_NONE
    mov rdx, 124
    call sleep_timer_on_track_end
    EXPECT_RAX 0

    mov ecx, 1
    call sleep_timer_set_end_of_track
    mov ecx, 9
    mov rdx, 42
    call sleep_timer_arm_seconds
    call sleep_timer_cancel
    EXPECT_STATE MODE_NONE
    call sleep_timer_deadline
    EXPECT_RAX 0
    mov rdx, 0xFFFFFFFFFFFFFFFF
    call sleep_timer_tick
    EXPECT_RAX ACTION_NONE
    mov rdx, 0xFFFFFFFFFFFFFFFF
    call sleep_timer_on_track_end
    EXPECT_RAX 0

    mov ecx, dword [rel fail_count]
    call [rel __imp_ExitProcess]
    hlt
