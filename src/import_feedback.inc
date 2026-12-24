; ============================================================
; : concise manual feedback and one aggregate batch summary
; ============================================================
; The summary contains counters and fixed labels only.  Media paths, names,
; tags and content never enter the buffer or a log file.

%ifndef IMPORT_FEEDBACK_INC
%define IMPORT_FEEDBACK_INC

IMPORT_FEEDBACK_BUF_CHARS equ 1024

section .bss align=2
g_import_feedback_buf resw IMPORT_FEEDBACK_BUF_CHARS

section .data
align 2
s_import_summary_total:
    dw 0x5BFC,0x5165,0x6C47,0x603B,0xFF1A,0x6210,0x529F,0x0020,0x0025,0x0064,0xFF0C,0x91CD
    dw 0x590D,0x8DF3,0x8FC7,0x0020,0x0025,0x0064,0xFF0C,0x5931,0x8D25,0x0020,0x0025,0x0064
    dw 0xFF0C,0x53D6,0x6D88,0x0020,0x0025,0x0064,0
s_import_summary_break:
    dw 0x000D,0x000A,0
s_import_summary_detail:
    dw 0x5206,0x7C7B,0xFF1A,0x66F2,0x5E93,0x6EE1,0x0020,0x0025,0x0064,0xFF0C,0x8DEF,0x5F84
    dw 0x0020,0x0025,0x0064,0xFF0C,0x6587,0x4EF6,0x0020,0x0025,0x0064,0xFF0C,0x683C,0x5F0F
    dw 0x002F,0x89E3,0x7801,0x0020,0x0025,0x0064,0xFF0C,0x0042,0x0041,0x0053,0x0053,0x0020
    dw 0x4E0D,0x53EF,0x7528,0x0020,0x0025,0x0064,0xFF0C,0x0049,0x002F,0x004F,0x002F,0x672A
    dw 0x77E5,0x0020,0x0025,0x0064,0
s_import_result_success:       dw 0x5BFC,0x5165,0x6210,0x529F,0
s_import_result_duplicate:     dw 0x6B4C,0x66F2,0x5DF2,0x5728,0x66F2,0x5E93,0x4E2D,0
s_import_result_full:          dw 0x5A92,0x4F53,0x5E93,0x5DF2,0x6EE1,0xFF0C,0x65E0,0x6CD5,0x7EE7,0x7EED,0x5BFC,0x5165,0
s_import_result_invalid:       dw 0x8DEF,0x5F84,0x65E0,0x6548,0
s_import_result_too_long:      dw 0x8DEF,0x5F84,0x8FC7,0x957F,0
s_import_result_missing:       dw 0x6587,0x4EF6,0x4E0D,0x5B58,0x5728,0
s_import_result_unreadable:    dw 0x6587,0x4EF6,0x4E0D,0x53EF,0x8BFB,0
s_import_result_format:        dw 0x683C,0x5F0F,0x4E0D,0x652F,0x6301,0x6216,0x65E0,0x6CD5,0x89E3,0x7801,0
s_import_result_decode:        dw 0x97F3,0x9891,0x89E3,0x7801,0x5931,0x8D25,0
s_import_result_bass:          dw 0x0042,0x0041,0x0053,0x0053,0x0020,0x64AD,0x653E,0x540E,0x7AEF,0x4E0D,0x53EF,0x7528,0
s_import_result_io:            dw 0x6587,0x4EF6,0x8BFB,0x53D6,0x5931,0x8D25,0
s_import_result_unknown:       dw 0x5BFC,0x5165,0x5931,0x8D25,0xFF08,0x672A,0x77E5,0x9519,0x8BEF,0xFF09,0

section .text

; ecx = IMPORT_RESULT_*. Return fixed UT text, never a path or media data.
import_feedback_message:
    cmp ecx, IMPORT_RESULT_SUCCESS
    je .success
    cmp ecx, IMPORT_RESULT_DUPLICATE
    je .duplicate
    cmp ecx, IMPORT_RESULT_LIBRARY_FULL
    je .full
    cmp ecx, IMPORT_RESULT_PATH_INVALID
    je .invalid
    cmp ecx, IMPORT_RESULT_PATH_TOO_LONG
    je .too_long
    cmp ecx, IMPORT_RESULT_FILE_MISSING
    je .missing
    cmp ecx, IMPORT_RESULT_FILE_UNREADABLE
    je .unreadable
    cmp ecx, IMPORT_RESULT_FORMAT_UNSUPPORTED
    je .format
    cmp ecx, IMPORT_RESULT_DECODE_FAILED
    je .decode
    cmp ecx, IMPORT_RESULT_BASS_UNAVAILABLE
    je .bass
    cmp ecx, IMPORT_RESULT_IO_ERROR
    je .io
    lea rax, [rel s_import_result_unknown]
    ret
.success:
    lea rax, [rel s_import_result_success]
    ret
.duplicate:
    lea rax, [rel s_import_result_duplicate]
    ret
.full:
    lea rax, [rel s_import_result_full]
    ret
.invalid:
    lea rax, [rel s_import_result_invalid]
    ret
.too_long:
    lea rax, [rel s_import_result_too_long]
    ret
.missing:
    lea rax, [rel s_import_result_missing]
    ret
.unreadable:
    lea rax, [rel s_import_result_unreadable]
    ret
.format:
    lea rax, [rel s_import_result_format]
    ret
.decode:
    lea rax, [rel s_import_result_decode]
    ret
.bass:
    lea rax, [rel s_import_result_bass]
    ret
.io:
    lea rax, [rel s_import_result_io]
    ret

; ecx = IMPORT_RESULT_*. Show one short manual-import result. Batch callers
; never enter this function, so an aggregate run cannot become a popup storm.
import_feedback_show_manual:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    call import_feedback_message
    test rax, rax
    jz .done
    mov [rsp+0x28], rax
    xor ecx, ecx
    mov rdx, [rsp+0x28]
    lea r8, [rel s_app_name]
    mov r9d, 0x40                   ; MB_OK | MB_ICONINFORMATION
    cmp dword [rsp+0x20], IMPORT_RESULT_SUCCESS
    je .show
    cmp dword [rsp+0x20], IMPORT_RESULT_DUPLICATE
    je .show
    mov r9d, 0x30                  ; MB_OK | MB_ICONWARNING
.show:
    call [__imp_MessageBoxW]
.done:
    add rsp, 0x38
    ret

; Called once from finish_batch_import after import_task_finish.  's
; identity-capacity message is appended to this same dialog before the old
; cleanup hook clears its counters.
import_feedback_show_batch:
    sub rsp, 0xA8
    lea rcx, [rsp+0x20]             ; 32-byte  snapshot
    call import_task_snapshot

    mov eax, [rsp+0x20+IMPORT_TASK_SNAPSHOT_IMPORTED]
    mov [rsp+0x48], eax
    lea rcx, [rel g_import_feedback_buf]
    lea rdx, [rel s_import_summary_total]
    mov r8d, eax
    mov r9d, [rsp+0x20+IMPORT_TASK_SNAPSHOT_SKIPPED]
    mov eax, [rsp+0x20+IMPORT_TASK_SNAPSHOT_FAILED]
    mov [rsp+0x20], rax             ; fifth argument
    mov eax, [rsp+0x20+IMPORT_TASK_SNAPSHOT_CANCELED]
    mov [rsp+0x28], rax             ; sixth argument
    xor eax, eax                    ; variadic Win64: no vector arguments
    call [__imp_wsprintfW]

    lea rcx, [rel g_import_feedback_buf]
    lea rdx, [rel s_import_summary_break]
    call [__imp_lstrcatW]
    lea rcx, [rel g_import_feedback_buf]
    call [__imp_lstrlenW]
    lea rdx, [rel g_import_feedback_buf]
    lea rax, [rdx+rax*2]
    mov [rsp+0x88], rax

    ; Build the remaining arguments explicitly.  They are counters only.
    mov ecx, IMPORT_RESULT_PATH_INVALID
    call import_result_batch_count
    mov r10d, eax
    mov ecx, IMPORT_RESULT_PATH_TOO_LONG
    call import_result_batch_count
    add r10d, eax
    mov [rsp+0x58], r10

    mov ecx, IMPORT_RESULT_FILE_MISSING
    call import_result_batch_count
    mov r10d, eax
    mov ecx, IMPORT_RESULT_FILE_UNREADABLE
    call import_result_batch_count
    add r10d, eax
    mov [rsp+0x60], r10

    mov ecx, IMPORT_RESULT_FORMAT_UNSUPPORTED
    call import_result_batch_count
    mov r10d, eax
    mov ecx, IMPORT_RESULT_DECODE_FAILED
    call import_result_batch_count
    add r10d, eax
    mov [rsp+0x68], r10

    mov ecx, IMPORT_RESULT_BASS_UNAVAILABLE
    call import_result_batch_count
    mov [rsp+0x70], rax

    mov ecx, IMPORT_RESULT_IO_ERROR
    call import_result_batch_count
    mov r10d, eax
    mov ecx, IMPORT_RESULT_UNKNOWN
    call import_result_batch_count
    add r10d, eax
    mov [rsp+0x78], r10

    mov ecx, IMPORT_RESULT_LIBRARY_FULL
    call import_result_batch_count
    mov [rsp+0x50], rax
    mov rax, [rsp+0x60]
    mov [rsp+0x20], rax             ; 5th: file missing + unreadable
    mov rax, [rsp+0x68]
    mov [rsp+0x28], rax             ; 6th: format + decode
    mov rax, [rsp+0x70]
    mov [rsp+0x30], rax             ; 7th: BASS unavailable
    mov rax, [rsp+0x78]
    mov [rsp+0x38], rax             ; 8th: I/O + unknown
    mov rcx, [rsp+0x88]
    lea rdx, [rel s_import_summary_detail]
    mov r8, [rsp+0x50]
    mov r9, [rsp+0x58]
    xor eax, eax
    call [__imp_wsprintfW]

    cmp dword [rsp+0x48], 0
    jne .capacity
    lea rcx, [rel g_import_feedback_buf]
    lea rdx, [rel s_import_summary_break]
    call [__imp_lstrcatW]
    lea rcx, [rel g_import_feedback_buf]
    lea rdx, [rel s_import_no_new]
    call [__imp_lstrcatW]
.capacity:
    call identity_capacity_feedback_batch_kind
    test eax, eax
    jz .show
    mov [rsp+0x80], eax
    lea rcx, [rel g_import_feedback_buf]
    lea rdx, [rel s_import_summary_break]
    call [__imp_lstrcatW]
    lea rcx, [rel g_import_feedback_buf]
    mov edx, [rsp+0x80]
    call identity_capacity_feedback_message
    test rax, rax
    jz .show
    mov rdx, rax
    lea rcx, [rel g_import_feedback_buf]
    call [__imp_lstrcatW]

.show:
    xor ecx, ecx
    lea rdx, [rel g_import_feedback_buf]
    lea r8, [rel s_app_name]
    mov r9d, 0x40
    call [__imp_MessageBoxW]
    add rsp, 0xA8
    ret

%endif
