; 睡眠定时 production integration helpers.
; State and actions remain in sleep_timer.inc; this module only converts the
; armed deadline to a scheduler interval using a caller-supplied clock value.

section .text

; rdx = current unsigned 64-bit monotonic time in milliseconds.
; Returns eax = milliseconds until the armed deadline, 0 when no timed intent
; exists, or 1 when the deadline has already been reached. The result is never
; greater than the remaining time for a future deadline.
sleep_timer_interval_at_now:
    sub rsp, 0x28
    mov [rsp+0x20], rdx
    call sleep_timer_get_mode
    test eax, SLEEP_TIMER_MODE_TIMED
    jz .none
    call sleep_timer_deadline
    mov rdx, [rsp+0x20]
    cmp rdx, rax
    jae .due
    sub rax, rdx
    add rsp, 0x28
    ret
.due:
    mov eax, 1
    add rsp, 0x28
    ret
.none:
    xor eax, eax
    add rsp, 0x28
    ret

