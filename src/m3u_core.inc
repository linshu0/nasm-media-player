bits 64
default rel

; 歌单导入导出 pure in-memory M3U/M3U8 core.  There are no imports, I/O calls,
; heap allocations, globals, or retained pointers to caller input.
;
; m3u_core_parse(src, src_bytes, output, output_bytes)
;   -> 0 on success, otherwise a positive M3U_ERR_* value.
; m3u_core_serialize(output, dst, dst_bytes)
;   -> serialized byte count on success, otherwise -M3U_ERR_*.
;
; Output layout (all offsets/lengths are bytes relative to output):
;   +00 magic 'M3UO'       +04 status       +08 entry count
;   +12 table offset (32)  +16 bytes used   +20 format version (1)
;   +24 parser output capacity             +28 reserved (0)
;   entries begin at +32; each entry is 32 bytes:
;   path offset, path bytes, title offset, title bytes,
;   duration offset, duration bytes, flags, reserved.
; Strings are un-terminated UTF-16LE.  Flag bit 0 records #EXTINF presence.

%define M3U_OK                      0
%define M3U_ERR_NULL                1
%define M3U_ERR_CAPACITY            2
%define M3U_ERR_LINE_TOO_LONG       3
%define M3U_ERR_TOO_MANY            4
%define M3U_ERR_BAD_UTF8            5
%define M3U_ERR_NUL                 6
%define M3U_ERR_CONTROL             7
%define M3U_ERR_SYNTAX              8
%define M3U_ERR_BAD_STRUCT          9

%define M3U_MAGIC                   0x4F55334D ; 'M3UO'
%define M3U_VERSION                 1
%define M3U_HEADER_SIZE             32
%define M3U_ENTRY_SIZE              32
%define M3U_MAX_ENTRIES             128
%define M3U_MAX_LINE_BYTES          2048
%define M3U_MAX_DURATION_BYTES      32
%define M3U_DATA_START              4128       ; header + 128 entries
%define M3U_FLAG_DURATION           1
%define M3U_MAX_UINT32              0xFFFFFFFF

global m3u_core_parse
global m3u_core_serialize

section .text

; Validate one line. rdi=start, rsi=end. eax=M3U_OK or a positive error.
m3u_validate_utf8:
    mov r8, rsi
    mov r9, rdi
.next:
    cmp r9, r8
    jae .ok
    movzx eax, byte [r9]
    test al, al
    jz .nul
    cmp al, 0x20
    jb .control
    cmp al, 0x7F
    je .control
    cmp al, 0x80
    jb .one
    cmp al, 0xC2
    jb .bad
    cmp al, 0xE0
    jb .two
    cmp al, 0xF0
    jb .three_prefix
    cmp al, 0xF5
    jb .four_prefix
    jmp .bad
.two:
    lea rcx, [r9+2]
    cmp rcx, r8
    ja .bad
    movzx edx, byte [r9+1]
    and dl, 0xC0
    cmp dl, 0x80
    jne .bad
    add r9, 2
    jmp .next
.three_prefix:
    lea rcx, [r9+3]
    cmp rcx, r8
    ja .bad
    movzx edx, byte [r9+1]
    movzx ecx, byte [r9+2]
    mov r10d, ecx
    and r10b, 0xC0
    cmp r10b, 0x80
    jne .bad
    cmp al, 0xE0
    jne .not_e0
    cmp dl, 0xA0
    jb .bad
.not_e0:
    cmp al, 0xED
    jne .not_ed
    cmp dl, 0xA0
    jae .bad
.not_ed:
    mov r10d, edx
    and r10b, 0xC0
    cmp r10b, 0x80
    jne .bad
    add r9, 3
    jmp .next
.four_prefix:
    lea rcx, [r9+4]
    cmp rcx, r8
    ja .bad
    movzx edx, byte [r9+1]
    movzx ecx, byte [r9+2]
    movzx r10d, byte [r9+3]
    mov r11d, ecx
    and r11b, 0xC0
    cmp r11b, 0x80
    jne .bad
    mov r11d, r10d
    and r11b, 0xC0
    cmp r11b, 0x80
    jne .bad
    cmp al, 0xF0
    jne .not_f0
    cmp dl, 0x90
    jb .bad
.not_f0:
    cmp al, 0xF4
    jne .not_f4
    cmp dl, 0x90
    jae .bad
.not_f4:
    mov r11d, edx
    and r11b, 0xC0
    cmp r11b, 0x80
    jne .bad
    add r9, 4
    jmp .next
.one:
    inc r9
    jmp .next
.ok:
    xor eax, eax
    ret
.nul:
    mov eax, M3U_ERR_NUL
    ret
.control:
    mov eax, M3U_ERR_CONTROL
    ret
.bad:
    mov eax, M3U_ERR_BAD_UTF8
    ret

; Append validated UTF-8 as UTF-16LE.  rdi=start, rsi=byte length.
; Uses caller's rbp=used, r14=output, r15d=capacity.
; Returns eax=status, r10d=start offset, r11d=written bytes.  Callee-saved
; registers other than the established rbp contract are preserved.
m3u_append_utf8_as_utf16:
    mov rax, rsi
    shl rax, 1
    add rax, rbp
    mov rcx, r15
    cmp rax, rcx
    ja .capacity
    mov r10d, ebp
    mov r8d, ebp
    lea rsi, [rdi+rsi]
.loop:
    cmp rdi, rsi
    jae .done
    movzx eax, byte [rdi]
    cmp al, 0x80
    jb .ascii
    cmp al, 0xE0
    jb .two
    cmp al, 0xF0
    jb .three
    and eax, 7
    shl eax, 18
    movzx edx, byte [rdi+1]
    and edx, 0x3F
    shl edx, 12
    or eax, edx
    movzx edx, byte [rdi+2]
    and edx, 0x3F
    shl edx, 6
    or eax, edx
    movzx edx, byte [rdi+3]
    and edx, 0x3F
    or eax, edx
    sub eax, 0x10000
    mov edx, eax
    shr edx, 10
    or edx, 0xD800
    mov word [r14+r8], dx
    and eax, 0x3FF
    or eax, 0xDC00
    mov word [r14+r8+2], ax
    add r8, 4
    add rdi, 4
    jmp .loop
.ascii:
    mov word [r14+r8], ax
    add r8, 2
    inc rdi
    jmp .loop
.two:
    and eax, 0x1F
    shl eax, 6
    movzx edx, byte [rdi+1]
    and edx, 0x3F
    or eax, edx
    mov word [r14+r8], ax
    add r8, 2
    add rdi, 2
    jmp .loop
.three:
    and eax, 0x0F
    shl eax, 12
    movzx edx, byte [rdi+1]
    and edx, 0x3F
    shl edx, 6
    or eax, edx
    movzx edx, byte [rdi+2]
    and edx, 0x3F
    or eax, edx
    mov word [r14+r8], ax
    add r8, 2
    add rdi, 3
    jmp .loop
.done:
    mov ebp, r8d
    mov r11d, r8d
    sub r11d, r10d
    xor eax, eax
    ret
.capacity:
    mov eax, M3U_ERR_CAPACITY
    ret

; Parse a complete M3U/M3U8 byte buffer.
m3u_core_parse:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    sub rsp, 72
    mov [rsp+0], rcx                 ; input base (also initial cursor)
    mov [rsp+8], edx                 ; input length
    mov r14, r8
    mov r15d, r9d
    mov r12, rcx
    test r8, r8
    jz .ret_null
    cmp r9d, M3U_DATA_START
    jb .ret_capacity
    test rcx, rcx
    jnz .have_input
    test edx, edx
    jnz .ret_null
    lea r13, [rcx]
    jmp .input_ready
.have_input:
    mov eax, edx
    lea r13, [rcx+rax]
.input_ready:
    mov dword [r14+0], M3U_MAGIC
    mov dword [r14+4], M3U_OK
    mov dword [r14+8], 0
    mov dword [r14+12], M3U_HEADER_SIZE
    mov dword [r14+16], M3U_DATA_START
    mov dword [r14+20], M3U_VERSION
    mov [r14+24], r15d
    mov dword [r14+28], 0
    xor ebx, ebx                     ; entry count
    mov ebp, M3U_DATA_START          ; output data cursor
    xor eax, eax
    mov [rsp+16], eax                ; pending title offset
    mov [rsp+20], eax                ; pending title length
    mov [rsp+24], eax                ; pending duration offset
    mov [rsp+28], eax                ; pending duration length
    mov [rsp+32], eax                ; pending flag

    ; A BOM is accepted only at byte zero of the input.
    cmp r12, r13
    jae .no_bom
    mov rax, r13
    sub rax, r12
    cmp rax, 3
    jb .no_bom
    cmp byte [r12], 0xEF
    jne .no_bom
    cmp byte [r12+1], 0xBB
    jne .no_bom
    cmp byte [r12+2], 0xBF
    jne .no_bom
    add r12, 3
.no_bom:
    cmp r12, r13
    jae .eof
.line:
    mov [rsp+40], r12                ; line start
    mov rdi, r12
.find_lf:
    cmp rdi, r13
    jae .line_no_lf
    cmp byte [rdi], 10
    je .line_with_lf
    inc rdi
    jmp .find_lf
.line_no_lf:
    mov rsi, r13
    mov r12, r13
    jmp .line_found
.line_with_lf:
    mov rsi, rdi
    lea r12, [rdi+1]
.line_found:
    mov [rsp+64], rsi                ; validated line end (before optional CR)
    mov rax, rsi
    sub rax, [rsp+40]
    cmp rax, M3U_MAX_LINE_BYTES
    ja .fail_line
    cmp rsi, [rsp+40]
    je .after_line
    cmp byte [rsi-1], 13
    jne .no_cr
    dec rsi
.no_cr:
    mov [rsp+64], rsi
    mov rdi, [rsp+40]
    call m3u_validate_utf8
    test eax, eax
    jnz .fail
    mov rdi, [rsp+40]
    cmp rsi, rdi
    je .after_line
    cmp byte [rdi], '#'
    jne .path_line

    ; "#EXTINF:" is the only directive that has an effect.  All other hash
    ; lines (including #EXTM3U and #EXTM3U8 markers) are comments.
    mov rax, rsi
    sub rax, rdi
    cmp rax, 8
    jb .after_line
    cmp dword [rdi], 0x54584523      ; #EXT
    jne .after_line
    cmp dword [rdi+4], 0x3A464E49    ; INF:
    jne .after_line
    cmp dword [rsp+32], 0
    jne .fail_syntax

    lea rdi, [rdi+8]                 ; duration start
    mov rdx, rdi
.find_comma:
    cmp rdx, rsi
    jae .fail_syntax
    cmp byte [rdx], ','
    je .found_comma
    inc rdx
    jmp .find_comma
.found_comma:
    mov rcx, rdx
    sub rcx, rdi
    test rcx, rcx
    jz .fail_syntax
    cmp rcx, M3U_MAX_DURATION_BYTES
    ja .fail_syntax
    mov [rsp+48], rdx                ; comma pointer
    mov [rsp+56], rcx                ; duration length
    ; Decimal grammar: [-]<digits>[.<digits>], both digit runs nonempty.
    ; rdi still points at the duration start; rdx is its exclusive end.
    mov rsi, rdx
    cmp byte [rdi], '-'
    jne .dur_first_digit
    inc rdi
    cmp rdi, rsi
    jae .fail_syntax
.dur_first_digit:
    cmp byte [rdi], '0'
    jb .fail_syntax
    cmp byte [rdi], '9'
    ja .fail_syntax
.dur_integer:
    inc rdi
    cmp rdi, rsi
    jae .dur_valid
    cmp byte [rdi], '.'
    je .dur_fraction
    cmp byte [rdi], '0'
    jb .fail_syntax
    cmp byte [rdi], '9'
    jbe .dur_integer
    jmp .fail_syntax
.dur_fraction:
    inc rdi
    cmp rdi, rsi
    jae .fail_syntax
.dur_fraction_loop:
    cmp byte [rdi], '0'
    jb .fail_syntax
    cmp byte [rdi], '9'
    ja .fail_syntax
    inc rdi
    cmp rdi, rsi
    jb .dur_fraction_loop
.dur_valid:
    ; Convert duration, then title (which may be empty).
    mov rdi, [rsp+48]
    sub rdi, [rsp+56]
    mov rsi, [rsp+56]
    call m3u_append_utf8_as_utf16
    test eax, eax
    jnz .fail
    mov [rsp+24], r10d
    mov [rsp+28], r11d
    mov rdi, [rsp+48]
    inc rdi
    mov rsi, [rsp+64]
    sub rsi, rdi
    xor eax, eax
    mov [rsp+16], eax
    mov [rsp+20], eax
    test rsi, rsi
    jz .metadata_ready
    call m3u_append_utf8_as_utf16
    test eax, eax
    jnz .fail
    mov [rsp+16], r10d
    mov [rsp+20], r11d
.metadata_ready:
    mov dword [rsp+32], M3U_FLAG_DURATION
    jmp .after_line

.path_line:
    cmp ebx, M3U_MAX_ENTRIES
    jae .fail_many
    ; Record the metadata before the append helper consumes volatile registers.
    mov [rsp+48], rdi                ; path source
    mov [rsp+56], rsi                ; path end
    mov rsi, rsi
    sub rsi, rdi
    call m3u_append_utf8_as_utf16
    test eax, eax
    jnz .fail
    mov r8d, r10d                    ; path offset
    mov r9d, r11d                    ; path bytes
    mov eax, ebx
    shl eax, 5
    lea rdx, [r14+rax+M3U_HEADER_SIZE]
    mov [rdx+0], r8d
    mov [rdx+4], r9d
    mov eax, [rsp+16]
    mov [rdx+8], eax
    mov eax, [rsp+20]
    mov [rdx+12], eax
    mov eax, [rsp+24]
    mov [rdx+16], eax
    mov eax, [rsp+28]
    mov [rdx+20], eax
    mov eax, [rsp+32]
    mov [rdx+24], eax
    mov dword [rdx+28], 0
    inc ebx
    xor eax, eax
    mov [rsp+16], eax
    mov [rsp+20], eax
    mov [rsp+24], eax
    mov [rsp+28], eax
    mov [rsp+32], eax

.after_line:
    ; r12 points past LF, or equals input end for a final unterminated line.
    cmp r12, r13
    jb .line
    jmp .eof

.eof:
    cmp dword [rsp+32], 0
    jne .fail_syntax
    mov dword [r14+4], M3U_OK
    mov [r14+8], ebx
    mov [r14+16], ebp
    xor eax, eax
    jmp .return
.fail_null:
    mov eax, M3U_ERR_NULL
    jmp .return
.ret_null:
    mov eax, M3U_ERR_NULL
    jmp .return
.ret_capacity:
    mov eax, M3U_ERR_CAPACITY
    jmp .return
.fail_line:
    mov eax, M3U_ERR_LINE_TOO_LONG
    jmp .fail
.fail_many:
    mov eax, M3U_ERR_TOO_MANY
    jmp .fail
.fail_syntax:
    mov eax, M3U_ERR_SYNTAX
.fail:
    mov dword [r14+8], 0
    mov [r14+16], ebp
    mov [r14+4], eax
.return:
    add rsp, 72
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret

; Validate UTF-16LE text and reject line separators/control injection.
; rdi=ptr, rsi=byte length. eax=status.
m3u_validate_utf16_line:
    test rsi, 1
    jnz .bad_struct
    lea r8, [rdi+rsi]
.loop:
    cmp rdi, r8
    jae .ok
    movzx eax, word [rdi]
    test ax, ax
    jz .nul
    cmp ax, 0x20
    jb .control
    cmp ax, 0x7F
    je .control
    cmp ax, 0x85
    je .control
    cmp ax, 0x2028
    je .control
    cmp ax, 0x2029
    je .control
    cmp ax, 0xD800
    jb .next
    cmp ax, 0xDBFF
    ja .not_high
    lea rcx, [rdi+4]
    cmp rcx, r8
    ja .bad_struct
    movzx edx, word [rdi+2]
    cmp dx, 0xDC00
    jb .bad_struct
    cmp dx, 0xDFFF
    ja .bad_struct
    add rdi, 4
    jmp .loop
.not_high:
    cmp ax, 0xDFFF
    jbe .bad_struct
.next:
    add rdi, 2
    jmp .loop
.ok:
    xor eax, eax
    ret
.nul:
    mov eax, M3U_ERR_NUL
    ret
.control:
    mov eax, M3U_ERR_CONTROL
    ret
.bad_struct:
    mov eax, M3U_ERR_BAD_STRUCT
    ret

; Serializer-side duration grammar for stored UTF-16LE text.
; rdi=ptr, rsi=bytes. eax=status.
m3u_validate_utf16_duration:
    test rsi, 1
    jnz .bad
    test rsi, rsi
    jz .bad
    lea r8, [rdi+rsi]
    cmp word [rdi], '-'
    jne .first
    add rdi, 2
    cmp rdi, r8
    jae .bad
.first:
    movzx eax, word [rdi]
    cmp ax, '0'
    jb .bad
    cmp ax, '9'
    ja .bad
.integer:
    add rdi, 2
    cmp rdi, r8
    jae .ok
    movzx eax, word [rdi]
    cmp ax, '.'
    je .fraction
    cmp ax, '0'
    jb .bad
    cmp ax, '9'
    jbe .integer
    jmp .bad
.fraction:
    add rdi, 2
    cmp rdi, r8
    jae .bad
.fraction_loop:
    movzx eax, word [rdi]
    cmp ax, '0'
    jb .bad
    cmp ax, '9'
    ja .bad
    add rdi, 2
    cmp rdi, r8
    jb .fraction_loop
.ok:
    xor eax, eax
    ret
.bad:
    mov eax, M3U_ERR_BAD_STRUCT
    ret

; Append a literal byte string to serializer destination.
; rdi=src, esi=len; rbp=used, r14=dst, r15d=capacity.
m3u_append_literal:
    mov eax, esi
    add rax, rbp
    mov rcx, r15
    cmp rax, rcx
    ja .capacity
    mov edx, esi
.copy:
    test edx, edx
    jz .copied
    movzx eax, byte [rdi]
    mov byte [r14+rbp], al
    inc rdi
    inc rbp
    dec edx
    jmp .copy
.copied:
    xor eax, eax
    ret
.capacity:
    mov eax, M3U_ERR_CAPACITY
    ret

; Append validated UTF-16LE text as UTF-8. rdi=src, rsi=bytes.
m3u_append_utf16_as_utf8:
    mov rax, rsi
    shr rax, 1
    lea rax, [rax+rax*2]
    add rax, rbp
    mov rcx, r15
    cmp rax, rcx
    ja .capacity
    lea r8, [rdi+rsi]
.unit:
    cmp rdi, r8
    jae .done
    movzx eax, word [rdi]
    add rdi, 2
    cmp eax, 0x80
    jb .one
    cmp eax, 0x800
    jb .two
    cmp eax, 0xD800
    jb .three
    ; Serializer validation already established a high/low pair.
    movzx edx, word [rdi]
    add rdi, 2
    sub eax, 0xD800
    shl eax, 10
    sub edx, 0xDC00
    or eax, edx
    add eax, 0x10000
    mov edx, eax
    shr edx, 18
    or dl, 0xF0
    mov byte [r14+rbp], dl
    inc rbp
    mov edx, eax
    shr edx, 12
    and dl, 0x3F
    or dl, 0x80
    mov byte [r14+rbp], dl
    inc rbp
    mov edx, eax
    shr edx, 6
    and dl, 0x3F
    or dl, 0x80
    mov byte [r14+rbp], dl
    inc rbp
    and al, 0x3F
    or al, 0x80
    mov byte [r14+rbp], al
    inc rbp
    jmp .unit
.one:
    mov byte [r14+rbp], al
    inc rbp
    jmp .unit
.two:
    mov edx, eax
    shr edx, 6
    or dl, 0xC0
    mov byte [r14+rbp], dl
    inc rbp
    and al, 0x3F
    or al, 0x80
    mov byte [r14+rbp], al
    inc rbp
    jmp .unit
.three:
    mov edx, eax
    shr edx, 12
    or dl, 0xE0
    mov byte [r14+rbp], dl
    inc rbp
    mov edx, eax
    shr edx, 6
    and dl, 0x3F
    or dl, 0x80
    mov byte [r14+rbp], dl
    inc rbp
    and al, 0x3F
    or al, 0x80
    mov byte [r14+rbp], al
    inc rbp
    jmp .unit
.done:
    xor eax, eax
    ret
.capacity:
    mov eax, M3U_ERR_CAPACITY
    ret

; Validate a range in the output arena.  r8d=offset, r9d=bytes,
; edx=minimum bytes.  Returns eax=status and preserves r12-r15/rbx/rbp.
m3u_check_range:
    test r9d, r9d
    jnz .nonempty
    test edx, edx
    jnz .bad
    test r8d, r8d
    jnz .bad
    xor eax, eax
    ret
.nonempty:
    test r9b, 1
    jnz .bad
    cmp r9d, edx
    jb .bad_range
    cmp r8d, M3U_DATA_START
    jb .bad
    mov eax, r8d
    add rax, r9
    mov rcx, M3U_MAX_UINT32
    cmp rax, rcx
    ja .bad
    cmp eax, dword [r12+16]
    ja .bad
    xor eax, eax
    ret
.bad_range:
    mov eax, M3U_ERR_BAD_STRUCT
    ret
.bad:
    mov eax, M3U_ERR_BAD_STRUCT
    ret

m3u_core_serialize:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    sub rsp, 40
    mov r12, rcx
    mov r14, rdx
    mov r15d, r8d
    test r12, r12
    jz .ser_ret_null
    test rdx, rdx
    jz .ser_ret_null
    cmp dword [r12+0], M3U_MAGIC
    jne .ser_bad
    cmp dword [r12+20], M3U_VERSION
    jne .ser_bad
    cmp dword [r12+12], M3U_HEADER_SIZE
    jne .ser_bad
    mov ebx, [r12+8]
    cmp ebx, M3U_MAX_ENTRIES
    ja .ser_bad
    cmp dword [r12+16], M3U_DATA_START
    jb .ser_bad
    mov eax, [r12+16]
    cmp eax, [r12+24]
    ja .ser_bad

    ; Validate every descriptor and every string before writing any bytes.
    xor r13d, r13d
.validate_entry:
    cmp r13d, ebx
    jae .validated
    mov eax, r13d
    shl eax, 5
    lea rcx, [r12+rax+M3U_HEADER_SIZE]
    mov [rsp+0], rcx
    mov dword [rsp+8], 0             ; validation stage
    mov r8d, [rcx+0]
    mov r9d, [rcx+4]
    mov edx, 2
    call m3u_check_range
    test eax, eax
    jnz .ser_fail
    mov rcx, [rsp+0]
    cmp dword [rcx+4], M3U_MAX_LINE_BYTES * 2
    ja .ser_bad
    mov r8d, [rcx+0]
    cmp word [r12+r8], '#'
    je .ser_bad

    mov r8d, [rcx+8]
    mov r9d, [rcx+12]
    xor edx, edx
    test r9d, r9d
    jz .title_empty
    mov edx, 2
.title_empty:
    call m3u_check_range
    test eax, eax
    jnz .ser_fail
    mov rcx, [rsp+0]
    cmp dword [rcx+12], M3U_MAX_LINE_BYTES * 2
    ja .ser_bad

    mov rcx, [rsp+0]
    mov r8d, [rcx+16]
    mov r9d, [rcx+20]
    xor edx, edx
    test r9d, r9d
    jz .duration_empty
    mov edx, 2
.duration_empty:
    call m3u_check_range
    test eax, eax
    jnz .ser_fail
    mov rcx, [rsp+0]
    cmp dword [rcx+20], M3U_MAX_DURATION_BYTES * 2
    ja .ser_bad

    mov rcx, [rsp+0]
    mov eax, [rcx+24]
    test eax, ~M3U_FLAG_DURATION
    jnz .ser_bad
    test eax, M3U_FLAG_DURATION
    jnz .requires_duration
    cmp dword [rcx+20], 0
    jne .ser_bad
    cmp dword [rcx+12], 0
    jne .ser_bad
    jmp .strings_validate
.requires_duration:
    cmp dword [rcx+20], 2
    jb .ser_bad
.strings_validate:
    mov rcx, [rsp+0]
    mov eax, [rcx+0]
    lea rdi, [r12+rax]
    mov esi, [rcx+4]
    call m3u_validate_utf16_line
    test eax, eax
    jnz .ser_fail
    mov rcx, [rsp+0]
    cmp dword [rcx+12], 0
    je .validate_duration
    mov rdi, r12
    mov eax, [rcx+8]
    lea rdi, [rdi+rax]
    mov esi, [rcx+12]
    call m3u_validate_utf16_line
    test eax, eax
    jnz .ser_fail
.validate_duration:
    mov rcx, [rsp+0]
    cmp dword [rcx+20], 0
    je .next_validate
    mov rdi, r12
    mov eax, [rcx+16]
    lea rdi, [rdi+rax]
    mov esi, [rcx+20]
    call m3u_validate_utf16_line
    test eax, eax
    jnz .ser_fail
    mov rcx, [rsp+0]
    mov rdi, r12
    mov eax, [rcx+16]
    lea rdi, [rdi+rax]
    mov esi, [rcx+20]
    call m3u_validate_utf16_duration
    test eax, eax
    jnz .ser_fail
.next_validate:
    inc r13d
    jmp .validate_entry

.validated:
    xor ebp, ebp
    lea rdi, [rel ser_header]
    mov esi, ser_header_size
    call m3u_append_literal
    test eax, eax
    jnz .ser_fail
    xor r13d, r13d
.write_entry:
    cmp r13d, ebx
    jae .ser_done
    mov eax, r13d
    shl eax, 5
    lea rcx, [r12+rax+M3U_HEADER_SIZE]
    mov [rsp+0], rcx
    test dword [rcx+24], M3U_FLAG_DURATION
    jz .write_path
    lea rdi, [rel ser_extinf]
    mov esi, ser_extinf_size
    call m3u_append_literal
    test eax, eax
    jnz .ser_fail
    mov rcx, [rsp+0]
    mov rdi, r12
    mov eax, [rcx+16]
    lea rdi, [rdi+rax]
    mov esi, [rcx+20]
    call m3u_append_utf16_as_utf8
    test eax, eax
    jnz .ser_fail
    lea rdi, [rel ser_comma]
    mov esi, 1
    call m3u_append_literal
    test eax, eax
    jnz .ser_fail
    mov rcx, [rsp+0]
    cmp dword [rcx+12], 0
    je .metadata_crlf
    mov rdi, r12
    mov eax, [rcx+8]
    lea rdi, [rdi+rax]
    mov esi, [rcx+12]
    call m3u_append_utf16_as_utf8
    test eax, eax
    jnz .ser_fail
.metadata_crlf:
    lea rdi, [rel ser_crlf]
    mov esi, 2
    call m3u_append_literal
    test eax, eax
    jnz .ser_fail
.write_path:
    mov rcx, [rsp+0]
    mov rdi, r12
    mov eax, [rcx+0]
    lea rdi, [rdi+rax]
    mov esi, [rcx+4]
    call m3u_append_utf16_as_utf8
    test eax, eax
    jnz .ser_fail
    lea rdi, [rel ser_crlf]
    mov esi, 2
    call m3u_append_literal
    test eax, eax
    jnz .ser_fail
    inc r13d
    jmp .write_entry
.ser_done:
    mov rax, rbp
    jmp .ser_return
.ser_bad:
    mov eax, M3U_ERR_BAD_STRUCT
    jmp .ser_fail
.ser_fail:
    neg rax
    jmp .ser_return
.ser_ret_null:
    mov rax, -M3U_ERR_NULL
.ser_return:
    add rsp, 40
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret

section .rdata
ser_header: db '#EXTM3U', 13, 10
ser_header_size equ $ - ser_header
ser_extinf: db '#EXTINF:'
ser_extinf_size equ $ - ser_extinf
ser_comma: db ','
ser_crlf: db 13, 10
