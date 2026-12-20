bits 64
default rel

extern view_clamp_scroll
extern view_window_count
extern view_hit_slot
extern view_scroll_step
extern view_ensure_visible
extern __imp_ExitProcess

global Entry

%define INVALID 0xFFFFFFFF
%define DIR_UP 0
%define DIR_DOWN 1

section .bss
align 4
fail_count: resd 1

section .text

; Independent copies of the pre-integration list mappings.  They use only
; signed, in-capacity list values, matching the old production call sites.
old_clamp_scroll:
    mov eax, r8d
    test eax, eax
    jns .scroll_ok
    xor eax, eax
.scroll_ok:
    mov r9d, ecx
    test edx, edx
    jle .max_zero
    sub r9d, edx
    jns .max_ok
.max_zero:
    xor r9d, r9d
.max_ok:
    cmp eax, r9d
    jle .done
    mov eax, r9d
.done:
    ret

old_window_count:
    ; Input scroll is the old clamp result, as it is before production paint.
    mov eax, ecx
    sub eax, r8d
    cmp eax, edx
    jle .done
    mov eax, edx
.done:
    ret

old_hit_slot:
    test ecx, ecx
    jle .invalid
    test edx, edx
    jle .invalid
    test r8d, r8d
    js .invalid
    test r9d, r9d
    js .invalid
    cmp r9d, edx
    jae .invalid
    mov eax, r8d
    add eax, r9d
    jc .invalid
    cmp eax, ecx
    jae .invalid
    ret
.invalid:
    mov eax, INVALID
    ret

old_scroll_step:
    mov eax, [rsp+40]
    mov r10d, r8d
    test eax, eax
    jz .up
    add r10d, 3
    jmp .max_ready
.up:
    sub r10d, 3
.max_ready:
    mov r9d, ecx
    sub r9d, edx
    jns .clamp
.max_zero:
    xor r9d, r9d
.clamp:
    mov eax, r10d
    test eax, eax
    jns .lower_ok
    xor eax, eax
.lower_ok:
    cmp eax, r9d
    jle .done
    mov eax, r9d
.done:
    ret

old_ensure_visible:
    mov eax, r8d
    test edx, edx
    jle .done
    cmp r9d, eax
    jl .move_up
    add eax, edx
    cmp r9d, eax
    jl .restore
    mov eax, r9d
    sub eax, edx
    inc eax
    ret
.move_up:
    mov eax, r9d
    ret
.restore:
    mov eax, r8d
.done:
    ret

%macro EXPECT_SAME 0
    inc r13d
    cmp eax, r12d
    je %%ok
    cmp dword [rel fail_count], 0
    jne %%ok
    mov [rel fail_count], r13d
%%ok:
%endmacro

%macro EXPECT_VALUE 1
    inc r13d
    cmp eax, %1
    je %%ok
    cmp dword [rel fail_count], 0
    jne %%ok
    mov [rel fail_count], r13d
%%ok:
%endmacro

%macro CHECK_CLAMP 3
    mov ecx, %1
    mov edx, %2
    mov r8d, %3
    call old_clamp_scroll
    mov r12d, eax
    mov ecx, %1
    mov edx, %2
    mov r8d, %3
    call view_clamp_scroll
    EXPECT_SAME
%endmacro

%macro CHECK_WINDOW 3
    mov ecx, %1
    mov edx, %2
    mov r8d, %3
    call old_clamp_scroll
    mov r8d, eax
    call old_window_count
    mov r12d, eax
    mov ecx, %1
    mov edx, %2
    mov r8d, %3
    call view_window_count
    EXPECT_SAME
%endmacro

%macro CHECK_HIT 4
    mov ecx, %1
    mov edx, %2
    mov r8d, %3
    call old_clamp_scroll
    mov r8d, eax
    mov r9d, %4
    call old_hit_slot
    mov r12d, eax
    mov ecx, %1
    mov edx, %2
    mov r8d, %3
    mov r9d, %4
    call view_hit_slot
    EXPECT_SAME
%endmacro

%macro CHECK_STEP 4
    mov ecx, %1
    mov edx, %2
    mov r8d, %3
    mov r9d, 3
    mov dword [rsp+32], %4
    call old_scroll_step
    mov r12d, eax
    mov ecx, %1
    mov edx, %2
    mov r8d, %3
    mov r9d, 3
    mov dword [rsp+32], %4
    call view_scroll_step
    EXPECT_SAME
%endmacro

%macro CHECK_ENSURE 4
    mov ecx, %1
    mov edx, %2
    mov r8d, %3
    call old_clamp_scroll
    mov r8d, eax
    mov r9d, %4
    call old_ensure_visible
    mov r12d, eax
    mov ecx, %1
    mov edx, %2
    mov r8d, %3
    mov r9d, %4
    call view_ensure_visible
    EXPECT_SAME
%endmacro

Entry:
    sub rsp, 40
    xor r13d, r13d

    ; Totals stay at the production capacity boundaries: empty and 256.
    CHECK_CLAMP 0, 16, 0
    CHECK_CLAMP 0, 16, 7
    CHECK_CLAMP 256, 16, 0
    CHECK_CLAMP 256, 16, 240
    CHECK_CLAMP 256, 16, 241
    CHECK_CLAMP 256, 16, 0x7FFFFFFF
    CHECK_CLAMP 256, 16, 0xFFFFFFFF
    CHECK_CLAMP 256, 0, 256
    CHECK_CLAMP 256, 256, 1
    CHECK_CLAMP 256, 300, 10

    CHECK_WINDOW 0, 16, 0
    CHECK_WINDOW 256, 16, 0
    CHECK_WINDOW 256, 16, 239
    CHECK_WINDOW 256, 16, 240
    CHECK_WINDOW 256, 16, 255
    CHECK_WINDOW 256, 256, 0
    CHECK_WINDOW 256, 300, 10
    CHECK_WINDOW 256, 0, 255

    CHECK_HIT 0, 16, 0, 0
    CHECK_HIT 256, 256, 0, 255
    CHECK_HIT 256, 256, 0, 256
    CHECK_HIT 256, 16, 240, 15
    CHECK_HIT 256, 16, 240, 16
    CHECK_HIT 256, 16, 255, 15
    CHECK_HIT 256, 300, 10, 255
    CHECK_HIT 256, 300, 10, 256

    CHECK_STEP 0, 16, 0, DIR_DOWN
    CHECK_STEP 256, 16, 0, DIR_DOWN
    CHECK_STEP 256, 16, 239, DIR_DOWN
    CHECK_STEP 256, 16, 240, DIR_DOWN
    CHECK_STEP 256, 16, 2, DIR_UP
    CHECK_STEP 256, 16, 20, DIR_UP
    CHECK_STEP 256, 0, 255, DIR_DOWN
    CHECK_STEP 256, 16, 255, DIR_DOWN

    CHECK_ENSURE 0, 16, 0, 0
    CHECK_ENSURE 256, 16, 240, 240
    CHECK_ENSURE 256, 16, 240, 255
    CHECK_ENSURE 256, 16, 240, 239
    CHECK_ENSURE 256, 16, 0, 16
    CHECK_ENSURE 256, 300, 10, 255
    CHECK_ENSURE 256, 16, 255, 100

    ; An empty viewport keeps the current scroll, matching keyboard focus.
    mov ecx, 256
    mov edx, 0
    mov r8d, 7
    mov r9d, 5
    call old_ensure_visible
    mov r12d, eax
    mov ecx, 256
    mov edx, 0
    mov r8d, 7
    mov r9d, 5
    call view_ensure_visible
    EXPECT_SAME

    ; An out-of-range selection must preserve the normalized window start.
    mov ecx, 256
    mov edx, 16
    mov r8d, 240
    mov r9d, 256
    call view_ensure_visible
    EXPECT_VALUE 240

    ; Explicit boundary sentinels catch a production adapter that accidentally
    ; treats a negative signed request as a huge unsigned scroll.
    mov ecx, 256
    mov edx, 16
    mov r8d, 0xFFFFFFFF
    call view_clamp_scroll
    EXPECT_VALUE 0
    mov ecx, 256
    mov edx, 16
    mov r8d, 0xFFFFFFFF
    xor r9d, r9d
    call view_hit_slot
    EXPECT_VALUE INVALID

    mov eax, [rel fail_count]
    test eax, eax
    jz .exit
.exit:
    mov ecx, eax
    call [rel __imp_ExitProcess]
    hlt
