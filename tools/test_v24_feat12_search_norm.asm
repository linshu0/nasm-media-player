bits 64
default rel

extern normalize_to_buffer
extern search_norm_contains
extern __imp_ExitProcess

global Entry

%define NORM_OK        1
%define NORM_EMPTY     0
%define NORM_TRUNCATED 2
%define NORM_INVALID  -1
%define GUARD_WORD     0xA55A

%macro EXPECT_EAX 1
    cmp eax, %1
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_DWORD 2
    cmp dword [rel %1], %2
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_WORD 2
    cmp word [rel %1], %2
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_WORD_ARRAY 3
    lea rsi, [rel %1]
    lea rdi, [rel %2]
    mov ecx, %3
    repe cmpsw
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

section .rdata
; Narrow rule check: ASCII/full-width letters, digits and symbols plus U+3000.
; Chinese and U+00C0 must stay unchanged.  There is deliberately no general
; Unicode NFC/NFKC normalization or general case folding in this feature.
mixed_input:
    dw 'A', 'b', 'Z', '7', '!'
    dw 0xFF21, 0xFF3A, 0xFF11, 0xFF10, 0xFF01, 0xFF5E
    dw 0x3000, 0x4E2D, 0x6587, 0x00C0
mixed_input_chars equ ($ - mixed_input) / 2

mixed_expected:
    dw 'a', 'b', 'z', '7', '!'
    dw 'a', 'z', '1', '0', '!', '~'
    dw 0x0020, 0x4E2D, 0x6587, 0x00C0
mixed_expected_chars equ ($ - mixed_expected) / 2

; U+1F3B5 MUSICAL NOTE is represented by one complete UTF-16 pair.
emoji_input:
    dw 'X', 0xD83C, 0xDFB5, 'Y'
emoji_input_chars equ ($ - emoji_input) / 2
emoji_expected:
    dw 'x', 0xD83C, 0xDFB5, 'y'

emoji_only:
    dw 0xD83C, 0xDFB5
emoji_only_chars equ ($ - emoji_only) / 2

isolated_high:
    dw 'A', 0xD83C
isolated_high_chars equ ($ - isolated_high) / 2
isolated_low:
    dw 'a', 0xDFB5
isolated_low_chars equ ($ - isolated_low) / 2
embedded_nul:
    dw 'a', 0x0000, 'b'
embedded_nul_chars equ ($ - embedded_nul) / 2

three_input:        dw 'A', 'B', 'C'
three_input_chars equ ($ - three_input) / 2
three_expected:     dw 'a', 'b', 0x0000
pair_expected:      dw 0xD83C, 0xDFB5, 0x0000
empty_expected:     dw 0x0000

; A 1140-unit, NUL-free source must yield the first 1023 units plus NUL.
long_input:         times 1140 dw 'A'
long_input_chars equ 1140

contains_hay:
    dw ' ', 0x4E2D, 0x6587, 0xFF21, 0xFF22, 0xFF23, 'X'
contains_hay_chars equ ($ - contains_hay) / 2
contains_ascii_needle: dw 'a', 'b', 'c'
contains_ascii_chars equ 3
contains_chinese: dw 0x4E2D, 0x6587
contains_chinese_chars equ 2
contains_missing: dw 0x4E2D, 0x4E2D
contains_missing_chars equ 2
contains_pair_needle: dw 0xD83C, 0xDFB5
contains_pair_chars equ 2

section .bss
align 16
out_len:       resd 1
out_buf:       resb 4096
source_copy:   resb 256
fail_count:    resd 1

section .text

fill_output:
    lea rdi, [rel out_buf]
    mov eax, GUARD_WORD
    mov ecx, 2048
    rep stosw
    ret

Entry:
    sub rsp, 40

    ; Mixed ASCII/full-width mappings, preservation, and optional outlen=NULL.
    call fill_output
    lea rcx, [rel mixed_input]
    mov edx, mixed_input_chars
    lea r8, [rel out_buf]
    mov r9d, 1024
    mov qword [rsp+32], 0
    call normalize_to_buffer
    EXPECT_EAX NORM_OK
    EXPECT_WORD_ARRAY out_buf, mixed_expected, mixed_expected_chars
    EXPECT_WORD out_buf+mixed_expected_chars*2, 0
    EXPECT_WORD out_buf+2048, GUARD_WORD

    ; Check the indexed output-length argument as well.
    call fill_output
    lea rcx, [rel mixed_input]
    mov edx, mixed_input_chars
    lea r8, [rel out_buf]
    mov r9d, 1024
    lea rax, [rel out_len]
    mov qword [rsp+32], rax
    call normalize_to_buffer
    EXPECT_EAX NORM_OK
    EXPECT_DWORD out_len, mixed_expected_chars

    ; A complete surrogate pair is preserved exactly.
    call fill_output
    lea rcx, [rel emoji_input]
    mov edx, emoji_input_chars
    lea r8, [rel out_buf]
    mov r9d, 8
    lea rax, [rel out_len]
    mov qword [rsp+32], rax
    call normalize_to_buffer
    EXPECT_EAX NORM_OK
    EXPECT_WORD_ARRAY out_buf, emoji_expected, emoji_input_chars
    EXPECT_DWORD out_len, emoji_input_chars

    ; A destination with one free unit cannot hold a pair: emit no half-pair.
    call fill_output
    lea rcx, [rel emoji_only]
    mov edx, emoji_only_chars
    lea r8, [rel out_buf]
    mov r9d, 2
    lea rax, [rel out_len]
    mov qword [rsp+32], rax
    call normalize_to_buffer
    EXPECT_EAX NORM_TRUNCATED
    EXPECT_DWORD out_len, 0
    EXPECT_WORD out_buf, 0
    EXPECT_WORD out_buf+2, GUARD_WORD

    ; Three units hold the complete pair plus its terminator.
    call fill_output
    lea rcx, [rel emoji_only]
    mov edx, emoji_only_chars
    lea r8, [rel out_buf]
    mov r9d, 3
    lea rax, [rel out_len]
    mov qword [rsp+32], rax
    call normalize_to_buffer
    EXPECT_EAX NORM_OK
    EXPECT_DWORD out_len, 2
    EXPECT_WORD_ARRAY out_buf, pair_expected, 3

    ; Both isolated-surrogate forms and an embedded NUL are rejected.
    lea rcx, [rel isolated_high]
    mov edx, isolated_high_chars
    lea r8, [rel out_buf]
    mov r9d, 16
    lea rax, [rel out_len]
    mov qword [rsp+32], rax
    call normalize_to_buffer
    EXPECT_EAX NORM_INVALID
    EXPECT_DWORD out_len, 0
    EXPECT_WORD out_buf, 0

    lea rcx, [rel isolated_low]
    mov edx, isolated_low_chars
    lea r8, [rel out_buf]
    mov r9d, 16
    lea rax, [rel out_len]
    mov qword [rsp+32], rax
    call normalize_to_buffer
    EXPECT_EAX NORM_INVALID

    lea rcx, [rel embedded_nul]
    mov edx, embedded_nul_chars
    lea r8, [rel out_buf]
    mov r9d, 16
    lea rax, [rel out_len]
    mov qword [rsp+32], rax
    call normalize_to_buffer
    EXPECT_EAX NORM_INVALID

    ; Ordinary truncation is a terminated prefix and never crosses cap.
    call fill_output
    lea rcx, [rel three_input]
    mov edx, three_input_chars
    lea r8, [rel out_buf]
    mov r9d, 3
    lea rax, [rel out_len]
    mov qword [rsp+32], rax
    call normalize_to_buffer
    EXPECT_EAX NORM_TRUNCATED
    EXPECT_DWORD out_len, 2
    EXPECT_WORD_ARRAY out_buf, three_expected, 3
    EXPECT_WORD out_buf+6, GUARD_WORD

    ; Empty source: EMPTY, including cap 0; cap 1 receives its terminator.
    call fill_output
    lea rcx, [rel mixed_input]
    xor edx, edx
    lea r8, [rel out_buf]
    mov r9d, 1
    lea rax, [rel out_len]
    mov qword [rsp+32], rax
    call normalize_to_buffer
    EXPECT_EAX NORM_EMPTY
    EXPECT_DWORD out_len, 0
    EXPECT_WORD_ARRAY out_buf, empty_expected, 1

    call fill_output
    lea rcx, [rel mixed_input]
    xor edx, edx
    lea r8, [rel out_buf]
    xor r9d, r9d
    lea rax, [rel out_len]
    mov qword [rsp+32], rax
    call normalize_to_buffer
    EXPECT_EAX NORM_EMPTY
    EXPECT_DWORD out_len, 0
    EXPECT_WORD out_buf, GUARD_WORD

    ; cap_zero is accepted by the test as an actual destination capacity.
    ; Nonempty cap 0 writes nothing; cap_one stores only its NUL terminator.
    call fill_output
    lea rcx, [rel three_input]
    mov edx, three_input_chars
    lea r8, [rel out_buf]
    xor r9d, r9d
    lea rax, [rel out_len]
    mov qword [rsp+32], rax
    call normalize_to_buffer
    EXPECT_EAX NORM_TRUNCATED
    EXPECT_DWORD out_len, 0
    EXPECT_WORD out_buf, GUARD_WORD

    call fill_output
    lea rcx, [rel three_input]
    mov edx, three_input_chars
    lea r8, [rel out_buf]
    mov r9d, 1
    lea rax, [rel out_len]
    mov qword [rsp+32], rax
    call normalize_to_buffer
    EXPECT_EAX NORM_TRUNCATED
    EXPECT_DWORD out_len, 0
    EXPECT_WORD out_buf, 0
    EXPECT_WORD out_buf+2, GUARD_WORD

    ; The long source is truncated to 1023 units, then terminated.
    call fill_output
    lea rcx, [rel long_input]
    mov edx, long_input_chars
    lea r8, [rel out_buf]
    mov r9d, 2048
    lea rax, [rel out_len]
    mov qword [rsp+32], rax
    call normalize_to_buffer
    EXPECT_EAX NORM_TRUNCATED
    EXPECT_DWORD out_len, 1023
    EXPECT_WORD out_buf, 'a'
    EXPECT_WORD out_buf+2044, 'a'
    EXPECT_WORD out_buf+2046, 0
    EXPECT_WORD out_buf+2048, GUARD_WORD

    ; Source is mutable test storage here, so read-only behavior is compared.
    ; source_copy contains the first 14 code units from mixed_input.
    lea rsi, [rel mixed_input]
    lea rdi, [rel source_copy]
    mov ecx, mixed_input_chars
    rep movsw
    lea rcx, [rel source_copy]
    mov edx, mixed_input_chars
    lea r8, [rel out_buf]
    mov r9d, 64
    lea rax, [rel out_len]
    mov qword [rsp+32], rax
    call normalize_to_buffer
    EXPECT_EAX NORM_OK
    EXPECT_WORD_ARRAY source_copy, mixed_input, mixed_input_chars

    ; same_buffer aliasing would modify source, so it is rejected unwritten.
    lea rsi, [rel three_input]
    lea rdi, [rel source_copy]
    mov ecx, three_input_chars
    rep movsw
    lea rcx, [rel source_copy]
    mov edx, three_input_chars
    mov r8, rcx
    mov r9d, 8
    lea rax, [rel out_len]
    mov qword [rsp+32], rax
    call normalize_to_buffer
    EXPECT_EAX NORM_INVALID
    EXPECT_WORD_ARRAY source_copy, three_input, three_input_chars
    EXPECT_DWORD out_len, 0

    ; Contains normalizes both sides: full-width ASCII matches lowercase ASCII,
    ; Chinese remains exact and is present after an ideographic-space mapping.
    lea rcx, [rel contains_hay]
    mov edx, contains_hay_chars
    lea r8, [rel contains_ascii_needle]
    mov r9d, contains_ascii_chars
    call search_norm_contains
    EXPECT_EAX 1

    lea rcx, [rel contains_hay]
    mov edx, contains_hay_chars
    lea r8, [rel contains_chinese]
    mov r9d, contains_chinese_chars
    call search_norm_contains
    EXPECT_EAX 1

    lea rcx, [rel contains_hay]
    mov edx, contains_hay_chars
    lea r8, [rel contains_missing]
    mov r9d, contains_missing_chars
    call search_norm_contains
    EXPECT_EAX 0

    ; Empty needle is found after both operands normalize; a nonempty needle
    ; in an empty haystack is absent.
    lea rcx, [rel contains_hay]
    mov edx, contains_hay_chars
    xor r8d, r8d
    xor r9d, r9d
    call search_norm_contains
    EXPECT_EAX NORM_INVALID

    lea rcx, [rel contains_hay]
    mov edx, contains_hay_chars
    lea r8, [rel contains_pair_needle]
    xor r9d, r9d
    call search_norm_contains
    EXPECT_EAX 1

    lea rcx, [rel contains_hay]
    xor edx, edx
    lea r8, [rel contains_pair_needle]
    mov r9d, contains_pair_chars
    call search_norm_contains
    EXPECT_EAX 0

    ; Truncating either match operand must not turn a prefix into a match.
    lea rcx, [rel long_input]
    mov edx, long_input_chars
    lea r8, [rel contains_ascii_needle]
    mov r9d, contains_ascii_chars
    call search_norm_contains
    EXPECT_EAX NORM_INVALID

    mov ecx, dword [rel fail_count]
    call [rel __imp_ExitProcess]
    hlt
