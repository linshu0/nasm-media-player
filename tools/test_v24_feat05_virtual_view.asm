bits 64
default rel

extern vv_max_scroll
extern vv_clamp_scroll
extern vv_window_end
extern vv_hit_test
extern vv_row_offset
extern vv_scroll_step
extern vv_ensure_visible
extern __imp_ExitProcess

global Entry

%define INVALID 0xFFFFFFFF
%define DIR_UP 0
%define DIR_DOWN 1

%macro EXPECT_EAX 1
    cmp eax, %1
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_NOT_EAX 1
    cmp eax, %1
    jne %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

section .bss
align 4
fail_count: resd 1

section .text
Entry:
    sub rsp, 40

    ; 10,000 entries x 16 visible rows: start, middle and maximum windows.
    mov ecx, 10000
    mov edx, 16
    call vv_max_scroll
    EXPECT_EAX 9984

    mov ecx, 10000
    mov edx, 16
    xor r8d, r8d
    call vv_clamp_scroll
    EXPECT_EAX 0
    mov ecx, 10000
    mov edx, 16
    mov r8d, 5000
    call vv_clamp_scroll
    EXPECT_EAX 5000
    mov ecx, 10000
    mov edx, 16
    mov r8d, 12000
    call vv_clamp_scroll
    EXPECT_EAX 9984

    mov ecx, 10000
    mov edx, 16
    xor r8d, r8d
    call vv_window_end
    EXPECT_EAX 16
    mov ecx, 10000
    mov edx, 16
    mov r8d, 5000
    call vv_window_end
    EXPECT_EAX 5016
    mov ecx, 10000
    mov edx, 16
    mov r8d, 9984
    call vv_window_end
    EXPECT_EAX 10000

    ; First, middle and last real click slots, plus a non-visible offset.
    mov ecx, 10000
    mov edx, 16
    xor r8d, r8d
    xor r9d, r9d
    call vv_hit_test
    EXPECT_EAX 0
    mov ecx, 10000
    mov edx, 16
    mov r8d, 5000
    mov r9d, 15
    call vv_hit_test
    EXPECT_EAX 5015
    mov ecx, 10000
    mov edx, 16
    mov r8d, 9984
    mov r9d, 15
    call vv_hit_test
    EXPECT_EAX 9999
    mov ecx, 10000
    mov edx, 16
    mov r8d, 9984
    mov r9d, 16
    call vv_hit_test
    EXPECT_EAX INVALID

    ; Forward offsets and inverse mapping use the same 16-row window.
    mov ecx, 10000
    mov edx, 16
    mov r8d, 5000
    mov r9d, 5015
    call vv_row_offset
    EXPECT_EAX 15
    mov ecx, 10000
    mov edx, 16
    mov r8d, 9984
    mov r9d, 9999
    call vv_row_offset
    EXPECT_EAX 15
    mov ecx, 10000
    mov edx, 16
    mov r8d, 5000
    mov r9d, 4999
    call vv_row_offset
    EXPECT_EAX INVALID

    ; Wheel-like steps saturate at both ends and accept a full uint32 delta.
    mov ecx, 10000
    mov edx, 16
    xor r8d, r8d
    mov r9d, 3
    mov dword [rsp+32], DIR_DOWN
    call vv_scroll_step
    EXPECT_EAX 3
    mov ecx, 10000
    mov edx, 16
    mov r8d, 5000
    mov r9d, 0xFFFFFFFF
    mov dword [rsp+32], DIR_UP
    call vv_scroll_step
    EXPECT_EAX 0
    mov ecx, 10000
    mov edx, 16
    mov r8d, 9984
    mov r9d, 0xFFFFFFFF
    mov dword [rsp+32], DIR_DOWN
    call vv_scroll_step
    EXPECT_EAX 9984
    mov ecx, 10000
    mov edx, 16
    mov r8d, 12000
    mov r9d, 1
    mov dword [rsp+32], DIR_UP
    call vv_scroll_step
    EXPECT_EAX 9983

    ; Minimal selection movement, including the clamped final window.
    mov ecx, 10000
    mov edx, 16
    xor r8d, r8d
    mov r9d, 500
    call vv_ensure_visible
    EXPECT_EAX 485
    mov ecx, 10000
    mov edx, 16
    xor r8d, r8d
    mov r9d, 9999
    call vv_ensure_visible
    EXPECT_EAX 9984
    mov ecx, 10000
    mov edx, 16
    mov r8d, 9984
    xor r9d, r9d
    call vv_ensure_visible
    EXPECT_EAX 0

    ; Empty total and empty viewport never divide, wrap or make a clickable row.
    xor ecx, ecx
    mov edx, 16
    call vv_max_scroll
    EXPECT_EAX 0
    mov ecx, 10
    xor edx, edx
    call vv_max_scroll
    EXPECT_EAX 10
    mov ecx, 10
    xor edx, edx
    mov r8d, 2
    call vv_window_end
    EXPECT_EAX 2
    mov ecx, 10
    xor edx, edx
    xor r8d, r8d
    xor r9d, r9d
    call vv_hit_test
    EXPECT_EAX INVALID

    ; A viewport taller than the collection exposes only total rows.
    mov ecx, 10
    mov edx, 16
    call vv_max_scroll
    EXPECT_EAX 0
    mov ecx, 10
    mov edx, 16
    mov r8d, 5
    call vv_window_end
    EXPECT_EAX 10
    mov ecx, 10
    mov edx, 16
    mov r8d, 5
    mov r9d, 9
    call vv_hit_test
    EXPECT_EAX 9
    mov ecx, 10
    mov edx, 16
    mov r8d, 5
    mov r9d, 10
    call vv_hit_test
    EXPECT_EAX INVALID

    ; Out-of-range scroll clamps before mapping; negative bit patterns fail.
    mov ecx, 10000
    mov edx, 16
    mov r8d, 0xFFFFFFF0
    call vv_clamp_scroll
    EXPECT_EAX 9984
    mov ecx, 10000
    mov edx, 16
    mov r8d, 0xFFFFFFF0
    call vv_window_end
    EXPECT_EAX 10000
    mov ecx, 10000
    mov edx, 16
    mov r8d, 0xFFFFFFF0
    mov r9d, 0xFFFFFFFF
    call vv_hit_test
    EXPECT_EAX INVALID
    mov ecx, 10000
    mov edx, 16
    xor r8d, r8d
    mov r9d, 10000
    call vv_row_offset
    EXPECT_EAX INVALID
    mov ecx, 10000
    mov edx, 16
    mov r8d, 9984
    mov r9d, 10000
    call vv_ensure_visible
    EXPECT_EAX 9984

    ; Full uint32 coordinates still cannot overflow end or a max-size step.
    mov ecx, 0xFFFFFFFF
    mov edx, 16
    call vv_max_scroll
    EXPECT_EAX 0xFFFFFFEF
    mov ecx, 0xFFFFFFFF
    mov edx, 16
    mov r8d, 0xFFFFFFFF
    call vv_window_end
    EXPECT_EAX 0xFFFFFFFF
    mov ecx, 0xFFFFFFFF
    mov edx, 16
    mov r8d, 0xFFFFFFEF
    mov r9d, 15
    call vv_hit_test
    EXPECT_EAX 0xFFFFFFFE
    mov ecx, 0xFFFFFFFF
    mov edx, 16
    mov r8d, 0xFFFFFFEF
    mov r9d, 0xFFFFFFFF
    mov dword [rsp+32], DIR_DOWN
    call vv_scroll_step
    EXPECT_EAX 0xFFFFFFEF

    ; The test's complete failure marker must not be zero for any assertion.
    mov eax, [rel fail_count]
    test eax, eax
    jz .exit
    mov eax, 1
.exit:
    mov ecx, eax
    call [rel __imp_ExitProcess]
    hlt
