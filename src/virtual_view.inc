bits 64
default rel

; 虚拟视图 virtual-view arithmetic model.
;
; This module is deliberately independent from the production list buffers.
; All inputs are uint32 dwords and every calculation is widened to 64 bits,
; so scroll + visible and scroll + delta cannot wrap before saturation.
;
; vv_max_scroll(total, visible) -> maximum legal window start
; vv_clamp_scroll(total, visible, scroll) -> scroll clamped to [0, max]
; vv_window_end(total, visible, scroll) -> exclusive end, at most total
; vv_hit_test(total, visible, scroll, row_offset) -> absolute index or INVALID
; vv_row_offset(total, visible, scroll, index) -> visible row slot or INVALID
; vv_scroll_step(total, visible, scroll, delta, direction) -> clamped scroll
; vv_ensure_visible(total, visible, scroll, selected) -> clamped scroll
;
; direction is passed as the fifth Win64 argument: 0 = up, 1 = down.
; Counts, scroll, offsets, indices and delta use uint32 bit patterns.  Thus -1
; is an out-of-range uint32 value and never reaches the arithmetic path.

%define VV_INVALID_INDEX 0xFFFFFFFF
%define VV_DIR_UP        0
%define VV_DIR_DOWN      1

global vv_max_scroll
global vv_clamp_scroll
global vv_window_end
global vv_hit_test
global vv_row_offset
global vv_scroll_step
global vv_ensure_visible

section .text

; Maximum legal start is max(total - visible, 0).
vv_max_scroll:
    mov ecx, ecx
    mov edx, edx
    mov r9, rcx
    mov r10, rdx
    cmp r10, r9
    jae .zero
    sub r9, r10
    mov eax, r9d
    ret
.zero:
    xor eax, eax
    ret

; Clamp an incoming start to the legal range.  The comparison is unsigned;
; an out-of-range value such as 0xffffffff therefore saturates downward.
vv_clamp_scroll:
    mov ecx, ecx
    mov edx, edx
    mov r8d, r8d
    mov r9, rcx
    mov r10, rdx
    cmp r10, r9
    jae .no_scroll
    sub r9, r10
    cmp r8, r9
    jbe .keep
    mov eax, r9d
    ret
.keep:
    mov eax, r8d
    ret
.no_scroll:
    xor eax, eax
    ret

; Exclusive window end uses a clamped start and never exceeds total.
vv_window_end:
    mov ecx, ecx
    mov edx, edx
    mov r8d, r8d
    mov r9, rcx
    mov r10, rdx
    mov r11, r8

    cmp r10, r9
    jae .zero_start
    sub r9, r10
    cmp r11, r9
    jbe .start_ready
    mov r11, r9
    jmp .start_ready
.zero_start:
    xor r11d, r11d
.start_ready:
    mov rax, r11
    add rax, r10
    cmp rax, rcx
    jbe .ready
    mov rax, rcx
.ready:
    ret

; Hit only an actually populated visible slot.  This also rejects offsets past
; the shortened tail when visible is larger than total.
vv_hit_test:
    mov ecx, ecx
    mov edx, edx
    mov r8d, r8d
    mov r9d, r9d
    mov r10, rcx
    mov r11, rdx
    test r10, r10
    jz .invalid
    test r11, r11
    jz .invalid
    cmp r9, r11
    jae .invalid

    mov rcx, r10
    cmp r11, rcx
    jae .max_zero
    sub rcx, r11
    cmp r8, rcx
    jbe .start_ready
    mov r8, rcx
    jmp .start_ready
.max_zero:
    xor r8d, r8d
.start_ready:
    mov rdx, r8
    add rdx, r11
    cmp rdx, r10
    jbe .end_ready
    mov rdx, r10
.end_ready:
    sub rdx, r8
    cmp r9, rdx
    jae .invalid
    lea rax, [r8+r9]
    mov eax, eax
    ret
.invalid:
    mov eax, VV_INVALID_INDEX
    ret

; Reverse mapping: return the slot only when index is in the current window.
vv_row_offset:
    mov ecx, ecx
    mov edx, edx
    mov r8d, r8d
    mov r9d, r9d
    mov r10, rcx
    mov r11, rdx
    test r11, r11
    jz .invalid
    cmp r9, r10
    jae .invalid

    mov rcx, r10
    cmp r11, rcx
    jae .max_zero
    sub rcx, r11
    cmp r8, rcx
    jbe .start_ready
    mov r8, rcx
    jmp .start_ready
.max_zero:
    xor r8d, r8d
.start_ready:
    mov rdx, r8
    add rdx, r11
    cmp rdx, r10
    jbe .end_ready
    mov rdx, r10
.end_ready:
    cmp r9, r8
    jb .invalid
    cmp r9, rdx
    jae .invalid
    mov rax, r9
    sub rax, r8
    mov eax, eax
    ret
.invalid:
    mov eax, VV_INVALID_INDEX
    ret

; Saturating one-step operation.  Invalid directions return the normalized
; current start rather than manufacturing an index sentinel.
vv_scroll_step:
    mov ecx, ecx
    mov edx, edx
    mov r8d, r8d
    mov r9d, r9d
    mov eax, dword [rsp+40]
    mov r10, rcx
    mov r11, r10
    cmp rdx, r11
    jae .max_zero
    sub r11, rdx
    cmp r8, r11
    jbe .start_ready
    mov r8, r11
    jmp .start_ready
.max_zero:
    xor r11d, r11d
    xor r8d, r8d
.start_ready:
    test eax, eax
    jz .up
    cmp eax, VV_DIR_DOWN
    jne .return_start
    add r8, r9
    cmp r8, r11
    jbe .return_start
    mov r8, r11
    jmp .return_start
.up:
    cmp r8, r9
    ja .subtract
    xor r8d, r8d
    jmp .return_start
.subtract:
    sub r8, r9
.return_start:
    mov eax, r8d
    ret

; Standard minimal movement to include selected.  Invalid selection or an
; empty viewport preserves the normalized current start.
vv_ensure_visible:
    mov ecx, ecx
    mov edx, edx
    mov r8d, r8d
    mov r9d, r9d
    mov r10, rcx
    mov r11, r10
    xor ecx, ecx
    cmp rdx, r11
    jae .max_ready
    mov rcx, r11
    sub rcx, rdx
.max_ready:
    cmp r8, rcx
    jbe .start_ready
    mov r8, rcx
.start_ready:
    test r10, r10
    jz .return_start
    test rdx, rdx
    jz .return_start
    cmp r9, r10
    jae .return_start

    cmp r9, r8
    jb .move_up
    mov rax, r8
    add rax, rdx
    cmp rax, r10
    jbe .end_ready
    mov rax, r10
.end_ready:
    cmp r9, rax
    jb .return_start
    mov rax, r9
    sub rax, rdx
    inc rax
    jmp .clamp_desired
.move_up:
    mov rax, r9
.clamp_desired:
    cmp rax, rcx
    jbe .desired_ready
    mov rax, rcx
.desired_ready:
    mov r8, rax
.return_start:
    mov eax, r8d
    ret
