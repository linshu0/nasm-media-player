bits 64
default rel

; 虚拟视图 production adapter for the pure virtual-view arithmetic model.
;
; Production list state remains bounded by the existing buffers and
; MAX_TRACKS.  These helpers only translate that state into the model's
; unsigned arguments and retain the old signed-edge behavior at public entry
; points.  They allocate no row array and do not own any list state.

%ifndef VV_PRODUCTION_LINKED
extern vv_max_scroll
extern vv_clamp_scroll
extern vv_window_end
extern vv_hit_test
extern vv_row_offset
extern vv_scroll_step
extern vv_ensure_visible
%endif

global view_clamp_scroll
global view_window_count
global view_hit_slot
global view_scroll_step
global view_ensure_visible

section .text

; rcx=total, edx=visible, r8d=requested scroll; eax=clamped scroll.
; Negative public inputs keep their old safe lower-bound meaning.
view_clamp_scroll:
    test ecx, ecx
    jns .total_ok
    xor ecx, ecx
.total_ok:
    test edx, edx
    jns .visible_ok
    xor edx, edx
.visible_ok:
    test r8d, r8d
    jns .scroll_ok
    xor r8d, r8d
.scroll_ok:
    test edx, edx
    jnz .delegate
    xor eax, eax
    ret
.delegate:
    jmp vv_clamp_scroll

; rcx=total, edx=visible, r8d=scroll; eax=number of populated visible rows.
view_window_count:
    sub rsp, 0x38
    test ecx, ecx
    jns .total_ok
    xor ecx, ecx
.total_ok:
    test edx, edx
    jns .visible_ok
    xor edx, edx
.visible_ok:
    test r8d, r8d
    jns .scroll_ok
    xor r8d, r8d
.scroll_ok:
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    mov [rsp+0x28], r8d
    call vv_clamp_scroll
    mov [rsp+0x2C], eax
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    mov r8d, [rsp+0x28]
    call vv_window_end
    sub eax, [rsp+0x2C]
    add rsp, 0x38
    ret

; rcx=total, edx=visible, r8d=scroll, r9d=row offset;
; eax=absolute view index, or VV_INVALID_INDEX.
view_hit_slot:
    test ecx, ecx
    js .invalid
    test edx, edx
    jle .invalid
    test r8d, r8d
    js .invalid
    test r9d, r9d
    js .invalid
    jmp vv_hit_test
.invalid:
    mov eax, 0xFFFFFFFF
    ret

; rcx=total, edx=visible, r8d=scroll, r9d=delta, fifth arg=direction.
view_scroll_step:
    test ecx, ecx
    jns .total_ok
    xor ecx, ecx
.total_ok:
    test edx, edx
    jns .visible_ok
    xor edx, edx
.visible_ok:
    test r8d, r8d
    jns .scroll_ok
    xor r8d, r8d
.scroll_ok:
    jmp vv_scroll_step

; rcx=total, edx=visible, r8d=scroll, r9d=selected view index.
view_ensure_visible:
    test ecx, ecx
    jns .total_ok
    xor ecx, ecx
.total_ok:
    test edx, edx
    jns .visible_ok
    xor edx, edx
.visible_ok:
    test r8d, r8d
    jns .scroll_ok
    xor r8d, r8d
.scroll_ok:
    jmp vv_ensure_visible
