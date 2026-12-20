bits 64
default rel

extern m3u_core_parse
extern m3u_core_serialize
extern __imp_ExitProcess

global Entry

%define M3U_OK 0
%define ERR_NULL 1
%define ERR_CAPACITY 2
%define ERR_LINE 3
%define ERR_MANY 4
%define ERR_UTF8 5
%define ERR_NUL 6
%define ERR_CONTROL 7
%define ERR_SYNTAX 8
%define DATA_START 4128

%macro EXPECT_RAX 1
    mov r11, %1
    cmp rax, r11
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_DWORD 2
    cmp dword [%1], %2
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_BYTES 2
    lea rdi, [rel %1]
    lea rsi, [rel %2]
    mov ecx, %2 %+ _size
    repe cmpsb
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

section .rdata
basic_input:
    db 0xEF, 0xBB, 0xBF
    db '#EXTM3U', 13, 10
    db '#EXTM3U8', 13, 10
    db '# ordinary comment', 13, 10
    db 13, 10
    db '#EXTINF:12.50,Alpha, Beta', 13, 10
    db 'C:\Music\A.mp3', 13, 10
    db 10
    db 'no_ext.mp3', 10
basic_input_size equ $ - basic_input

basic_expected:
    db '#EXTM3U', 13, 10
    db '#EXTINF:12.50,Alpha, Beta', 13, 10
    db 'C:\Music\A.mp3', 13, 10
    db 'no_ext.mp3', 13, 10
basic_expected_size equ $ - basic_expected

unicode_input:
    db '#EXTM3U', 10
    db '#EXTINF:1.25,', 0xE4, 0xB8, 0xAD, 0xE6, 0x96, 0x87, ',A', 10
    db 'D:\', 0xE9, 0x9F, 0xB3, 0xE4, 0xB9, 0x90, '\', 0xE6, 0xAD, 0x8C, '.flac', 10
unicode_input_size equ $ - unicode_input

unicode_expected:
    db '#EXTM3U', 13, 10
    db '#EXTINF:1.25,', 0xE4, 0xB8, 0xAD, 0xE6, 0x96, 0x87, ',A', 13, 10
    db 'D:\', 0xE9, 0x9F, 0xB3, 0xE4, 0xB9, 0x90, '\', 0xE6, 0xAD, 0x8C, '.flac', 13, 10
unicode_expected_size equ $ - unicode_expected

nul_input: db 'a', 0, 'b', 10
nul_input_size equ $ - nul_input
bad_utf8_input: db 0xC0, 0x80, 10
bad_utf8_input_size equ $ - bad_utf8_input
control_input: db 'a', 13, 'b', 10
control_input_size equ $ - control_input
overlong_input: times 2049 db 'a'
overlong_input_size equ $ - overlong_input
too_many_input: times 129 db 'a', 10
too_many_input_size equ $ - too_many_input
bad_duration_input: db '#EXTINF:1..2,x', 10, 'song.mp3', 10
bad_duration_input_size equ $ - bad_duration_input
pending_input: db '#EXTINF:1,x', 10
pending_input_size equ $ - pending_input

section .bss
align 16
out_a: resb 16384
out_b: resb 16384
serialized: resb 16384
serialized_b: resb 16384
fail_count: resd 1

section .text
Entry:
    sub rsp, 40

    ; CRLF/LF, BOM, both markers, comments/blanks, comma title and absent EXTINF.
    lea rcx, [rel basic_input]
    mov edx, basic_input_size
    lea r8, [rel out_a]
    mov r9d, 16384
    call m3u_core_parse
    EXPECT_RAX M3U_OK
    EXPECT_DWORD out_a+8, 2
    EXPECT_DWORD out_a+32+4, 28
    EXPECT_DWORD out_a+32+12, 22
    EXPECT_DWORD out_a+32+20, 10
    EXPECT_DWORD out_a+32+24, 1
    EXPECT_DWORD out_a+64+4, 20
    EXPECT_DWORD out_a+64+12, 0
    EXPECT_DWORD out_a+64+20, 0
    EXPECT_DWORD out_a+64+24, 0

    lea rcx, [rel out_a]
    lea rdx, [rel serialized]
    mov r8d, 16384
    call m3u_core_serialize
    EXPECT_RAX basic_expected_size
    EXPECT_BYTES serialized, basic_expected

    ; Serialized output reparses to the same normalized form.
    lea rcx, [rel serialized]
    mov edx, basic_expected_size
    lea r8, [rel out_b]
    mov r9d, 16384
    call m3u_core_parse
    EXPECT_RAX M3U_OK
    EXPECT_DWORD out_b+8, 2
    lea rcx, [rel out_b]
    lea rdx, [rel serialized_b]
    mov r8d, 16384
    call m3u_core_serialize
    EXPECT_RAX basic_expected_size
    EXPECT_BYTES serialized_b, basic_expected

    ; UTF-8 BMP text is emitted as UTF-16LE and serialized back as UTF-8.
    lea rcx, [rel unicode_input]
    mov edx, unicode_input_size
    lea r8, [rel out_a]
    mov r9d, 16384
    call m3u_core_parse
    EXPECT_RAX M3U_OK
    EXPECT_DWORD out_a+8, 1
    EXPECT_DWORD out_a+32+12, 8
    EXPECT_DWORD out_a+32+4, 24
    lea rcx, [rel out_a]
    lea rdx, [rel serialized]
    mov r8d, 16384
    call m3u_core_serialize
    EXPECT_RAX unicode_expected_size
    EXPECT_BYTES serialized, unicode_expected

    ; Input validation and defensive limits.
    lea rcx, [rel nul_input]
    mov edx, nul_input_size
    lea r8, [rel out_a]
    mov r9d, 16384
    call m3u_core_parse
    EXPECT_RAX ERR_NUL
    lea rcx, [rel bad_utf8_input]
    mov edx, bad_utf8_input_size
    lea r8, [rel out_a]
    mov r9d, 16384
    call m3u_core_parse
    EXPECT_RAX ERR_UTF8
    lea rcx, [rel control_input]
    mov edx, control_input_size
    lea r8, [rel out_a]
    mov r9d, 16384
    call m3u_core_parse
    EXPECT_RAX ERR_CONTROL
    lea rcx, [rel overlong_input]
    mov edx, overlong_input_size
    lea r8, [rel out_a]
    mov r9d, 16384
    call m3u_core_parse
    EXPECT_RAX ERR_LINE
    lea rcx, [rel too_many_input]
    mov edx, too_many_input_size
    lea r8, [rel out_a]
    mov r9d, 16384
    call m3u_core_parse
    EXPECT_RAX ERR_MANY
    lea rcx, [rel bad_duration_input]
    mov edx, bad_duration_input_size
    lea r8, [rel out_a]
    mov r9d, 16384
    call m3u_core_parse
    EXPECT_RAX ERR_SYNTAX
    lea rcx, [rel pending_input]
    mov edx, pending_input_size
    lea r8, [rel out_a]
    mov r9d, 16384
    call m3u_core_parse
    EXPECT_RAX ERR_SYNTAX

    lea rcx, [rel basic_input]
    mov edx, basic_input_size
    lea r8, [rel out_a]
    mov r9d, 100
    call m3u_core_parse
    EXPECT_RAX ERR_CAPACITY
    lea rcx, [rel basic_input]
    mov edx, basic_input_size
    xor r8d, r8d
    mov r9d, 16384
    call m3u_core_parse
    EXPECT_RAX ERR_NULL

    ; A corrupted title containing CR must never become a header line.
    lea rcx, [rel basic_input]
    mov edx, basic_input_size
    lea r8, [rel out_a]
    mov r9d, 16384
    call m3u_core_parse
    EXPECT_RAX M3U_OK
    mov eax, [rel out_a+32+8]
    lea rdx, [rel out_a]
    mov word [rdx+rax], 13
    lea rcx, [rel out_a]
    lea rdx, [rel serialized]
    mov r8d, 16384
    call m3u_core_serialize
    EXPECT_RAX -ERR_CONTROL

    mov ecx, dword [rel fail_count]
    call [rel __imp_ExitProcess]
    hlt
