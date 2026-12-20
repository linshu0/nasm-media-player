; ============================================================================
; 搜索增强 readonly search normalization core (embedded by production search)
;
; This is deliberately a narrow UTF-16 search rule, not a general Unicode
; normalizer.  It performs no general NFC/NFKC normalization and no general
; case folding.  It maps U+FF01..U+FF5E to ASCII, lowercases ASCII A..Z,
; maps U+3000 to U+0020, and preserves every other UTF-16 code point exactly.
; Surrogate pairs remain complete pairs; an isolated surrogate is invalid.
; ============================================================================

bits 64
default rel

%define SEARCH_NORM_CAP_UNITS 1024
%define SEARCH_NORM_OK        1
%define SEARCH_NORM_EMPTY     0
%define SEARCH_NORM_TRUNCATED 2
%define SEARCH_NORM_INVALID  -1

global normalize_to_buffer
global search_norm_contains

section .text

; ----------------------------------------------------------------------------
; normalize_to_buffer
;
; Windows x64 ABI:
;   rcx       = const UTF-16 code-unit array (source)
;   edx       = source length in UTF-16 code units
;   r8        = writable UTF-16 destination
;   r9d       = destination capacity in UTF-16 code units, including NUL
;   [rsp+40]  = optional DWORD length-output pointer at function entry; NULL
;               means no length output (the caller still supplies the stack
;               slot, as for any fifth Windows x64 argument)
;
; The caller's regular 32-byte home area plus initialized fifth-argument slot
; are required.  Source and destination ranges must not overlap.  The optional
; length destination must be NULL or point to an independent writable DWORD.
;
; The usable capacity is min(r9d, 1024), so the documented maximum is always
; 1023 output code units plus one terminating NUL.  Source is never written.
; A source code unit U+0000 is invalid because the output is a completed
; NUL-terminated UTF-16 string.
;
; Returns:
;    1  OK: complete normalized output and NUL were written
;    0  EMPTY: zero-length source; *outlen (when supplied) is 0
;    2  TRUNCATED: capacity was too small; dst contains a terminated prefix
;       (except cap == 0, where no destination bytes are written)
;   -1  INVALID: null argument, overlapping buffers, embedded NUL, or an
;       isolated surrogate.  For source-content errors with cap > 0, dst[0]
;       is NUL and *outlen is 0; no source bytes are changed.
;
; On TRUNCATED, *outlen is the number of stored units.  With cap > 0 it is
; always less than cap and dst[*outlen] is NUL; a surrogate pair is copied
; only when both units fit.  With cap == 0 no destination write occurs and
; *outlen remains 0.  *outlen is written for every call that passes the
; non-null source/destination checks.  The function is a leaf and preserves
; all Windows nonvolatile registers.
; ----------------------------------------------------------------------------
normalize_to_buffer:
    mov r10, [rsp+40]              ; fifth argument before changing rsp
    push rbx
    push rsi
    push rdi
    push r12
    push r13

    mov rbx, r10                   ; optional DWORD output pointer
    mov rsi, rcx                   ; source
    mov r12d, edx                  ; source code-unit length
    mov rdi, r8                    ; destination
    mov r13d, r9d                  ; caller capacity

    test rbx, rbx
    jz .outlen_ready
    mov dword [rbx], 0
.outlen_ready:
    test rsi, rsi
    jz .invalid_untouched
    test rdi, rdi
    jz .invalid_untouched

    ; Reject aliasing destination memory before any destination write.  A
    ; zero-capacity call writes no destination bytes and therefore has no
    ; output range to overlap.
    mov r10d, r13d
    cmp r10d, SEARCH_NORM_CAP_UNITS
    jbe .effective_cap_ready
    mov r10d, SEARCH_NORM_CAP_UNITS
.effective_cap_ready:
    test r10d, r10d
    jz .source_scan_start

    mov r8, rsi
    mov eax, r12d
    shl rax, 1
    add r8, rax                    ; source end
    mov r9, rdi
    mov eax, r10d
    shl rax, 1
    add r9, rax                    ; written destination range end
    cmp rsi, r9
    jae .source_scan_start
    cmp rdi, r8
    jb .invalid_untouched

.source_scan_start:
    ; Validate the complete source before emitting any prefix.  This makes an
    ; isolated surrogate a definite INVALID result even when it is past the
    ; point at which a smaller output would truncate.
    xor eax, eax
.source_scan:
    cmp eax, r12d
    jae .source_valid
    movzx edx, word [rsi+rax*2]
    test edx, edx
    jz .invalid_clear
    cmp edx, 0xD800
    jb .scan_one
    cmp edx, 0xDBFF
    jbe .scan_high
    cmp edx, 0xDFFF
    jbe .invalid_clear
.scan_one:
    inc eax
    jmp .source_scan
.scan_high:
    lea ecx, [eax+1]
    cmp ecx, r12d
    jae .invalid_clear
    movzx ecx, word [rsi+rcx*2]
    cmp ecx, 0xDC00
    jb .invalid_clear
    cmp ecx, 0xDFFF
    ja .invalid_clear
    add eax, 2
    jmp .source_scan

.source_valid:
    test r12d, r12d
    jnz .nonempty
    test r13d, r13d
    jz .return_empty
    mov word [rdi], 0
.return_empty:
    mov eax, SEARCH_NORM_EMPTY
    jmp .epilogue

.nonempty:
    test r10d, r10d
    jz .return_truncated_unwritten

    mov ecx, 0                     ; source index
    mov edx, 0                     ; output code-unit count
    mov r8d, r10d
    dec r8d                        ; output limit excluding terminator
.copy_loop:
    cmp ecx, r12d
    jae .finish_complete
    movzx eax, word [rsi+rcx*2]
    cmp eax, 0xD800
    jb .single_unit
    cmp eax, 0xDBFF
    jbe .pair_unit

.single_unit:
    mov r9d, eax
    cmp eax, 0xFF01
    jb .check_ideographic_space
    cmp eax, 0xFF5E
    ja .check_ideographic_space
    sub r9d, 0xFEE0
.check_ideographic_space:
    cmp eax, 0x3000
    jne .check_ascii_upper
    mov r9d, 0x20
.check_ascii_upper:
    cmp r9d, 'A'
    jb .fit_single
    cmp r9d, 'Z'
    ja .fit_single
    add r9d, 0x20
.fit_single:
    cmp edx, r8d
    jae .return_truncated
    mov word [rdi+rdx*2], r9w
    inc edx
    inc ecx
    jmp .copy_loop

.pair_unit:
    lea r9d, [edx+2]
    cmp r9d, r8d
    ja .return_truncated
    mov r9d, eax
    mov r11d, eax                  ; keep high surrogate for clarity
    movzx eax, word [rsi+rcx*2+2]
    mov word [rdi+rdx*2], r11w
    mov word [rdi+rdx*2+2], ax
    add edx, 2
    add ecx, 2
    jmp .copy_loop

.finish_complete:
    mov word [rdi+rdx*2], 0
    test rbx, rbx
    jz .complete_no_len
    mov dword [rbx], edx
.complete_no_len:
    mov eax, SEARCH_NORM_OK
    jmp .epilogue

.return_truncated:
    mov word [rdi+rdx*2], 0
    test rbx, rbx
    jz .truncated_no_len
    mov dword [rbx], edx
.truncated_no_len:
    mov eax, SEARCH_NORM_TRUNCATED
    jmp .epilogue

.return_truncated_unwritten:
    mov eax, SEARCH_NORM_TRUNCATED
    jmp .epilogue

.invalid_clear:
    test r13d, r13d
    jz .invalid_untouched
    mov word [rdi], 0
.invalid_untouched:
    mov eax, SEARCH_NORM_INVALID

.epilogue:
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; ----------------------------------------------------------------------------
; search_norm_contains
;
; Windows x64 ABI:
;   rcx = const UTF-16 haystack, edx = haystack length in code units
;   r8  = const UTF-16 needle,   r9d = needle length in code units
; Returns eax = 1 when found, 0 when absent, -1 for INVALID or TRUNCATED.
;
; Both operands are normalized independently with the 1024-unit rule above.
; Exact code-unit comparison after that conversion gives ASCII and full-width
; case-insensitive matches while leaving Chinese, other Unicode, and combining
; sequences byte-for-unit stable (there is no general NFC/NFKC or casefold).
; An empty needle is found after both inputs normalize successfully (including
; an empty haystack).  Either normalization failing or truncating returns -1;
; a retained prefix is never matched as if it were the complete input.
; Matching starts on code-point boundaries and never compares half of a pair.
; ----------------------------------------------------------------------------
search_norm_contains:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    sub rsp, 0x1040

    mov rbx, rcx                   ; haystack source
    mov r12d, edx
    mov rdi, r8                    ; needle source
    mov r13d, r9d

    lea rcx, [rbx]
    mov edx, r12d
    lea r8, [rsp+0x28]
    mov r9d, SEARCH_NORM_CAP_UNITS
    lea rax, [rsp+0x1028]
    mov qword [rsp+0x20], rax
    call normalize_to_buffer
    mov dword [rsp+0x1030], eax    ; first result
    mov r12d, dword [rsp+0x1028]   ; normalized haystack length

    lea rcx, [rdi]
    mov edx, r13d
    lea r8, [rsp+0x828]
    mov r9d, SEARCH_NORM_CAP_UNITS
    lea rax, [rsp+0x1028]
    mov qword [rsp+0x20], rax
    call normalize_to_buffer
    mov dword [rsp+0x1034], eax    ; second result
    mov r13d, dword [rsp+0x1028]   ; normalized needle length

    ; Check both results so an empty needle still requires valid source data.
    mov eax, dword [rsp+0x1030]
    cmp eax, SEARCH_NORM_TRUNCATED
    je .contains_fail
    test eax, eax
    js .contains_fail
    mov eax, dword [rsp+0x1034]
    cmp eax, SEARCH_NORM_TRUNCATED
    je .contains_fail
    test eax, eax
    js .contains_fail

    test r13d, r13d
    jz .contains_found
    cmp r12d, r13d
    jb .contains_absent

    lea rbx, [rsp+0x28]            ; normalized haystack
    lea rsi, [rsp+0x828]           ; normalized needle
    mov edx, r12d
    sub edx, r13d                  ; greatest legal start index
    xor ecx, ecx
.start_loop:
    cmp ecx, edx
    ja .contains_absent
    movzx eax, word [rbx+rcx*2]
    cmp eax, 0xDC00
    jb .compare_at_start
    cmp eax, 0xDFFF
    jbe .next_start               ; never start inside a surrogate pair
.compare_at_start:
    xor r8d, r8d
.compare_loop:
    mov eax, ecx
    add eax, r8d
    movzx eax, word [rbx+rax*2]
    movzx r9d, word [rsi+r8*2]
    cmp eax, r9d
    jne .next_start
    inc r8d
    cmp r8d, r13d
    jb .compare_loop

.contains_found:
    mov eax, 1
    jmp .contains_epilogue
.next_start:
    inc ecx
    jmp .start_loop
.contains_absent:
    xor eax, eax
    jmp .contains_epilogue
.contains_fail:
    mov eax, -1
.contains_epilogue:
    add rsp, 0x1040
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret
