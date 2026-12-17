; ============================================================
; 音频标签读取：标题 / 艺术家 / 专辑
; ============================================================
BASS_TAG_ID3       equ 0
BASS_TAG_ID3V2     equ 1
BASS_TAG_OGG       equ 2
BASS_TAG_APE       equ 6
BASS_TAG_MP4       equ 7
BASS_TAG_MF        equ 13
BASS_TAG_RIFF_INFO equ 0x100
CP_ACP             equ 0
CP_UTF8            equ 65001

section .data
tag_key_title  db 'TITLE', 0
tag_key_artist db 'ARTIST', 0
tag_key_album  db 'ALBUM', 0
tag_key_inam   db 'INAM', 0
tag_key_iart   db 'IART', 0
tag_key_iprd   db 'IPRD', 0

section .text

; rcx=key, edx=keylen, r8=literal, r9d=literal len；忽略 ASCII 大小写
tag_key_match:
    cmp edx, r9d
    jne .no
    xor eax, eax
.loop:
    cmp eax, edx
    jge .yes
    movzx r10d, byte [rcx+rax]
    cmp r10d, 0x61
    jb .case_ok
    cmp r10d, 0x7A
    ja .case_ok
    sub r10d, 0x20
.case_ok:
    movzx r11d, byte [r8+rax]
    cmp r10d, r11d
    jne .no
    inc eax
    jmp .loop
.yes:
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

; ecx=codepage, rdx=NUL 结尾源, r8=目标, r9d=目标字符数
tag_mb_to_wide:
    sub rsp, 0x38
    mov [rsp+0x20], r8
    mov [rsp+0x28], r9
    mov r8, rdx
    mov r9d, -1
    xor edx, edx
    call [__imp_MultiByteToWideChar]
    add rsp, 0x38
    ret

; ecx=codepage, rdx=源, r8d=源字节数, r9=目标（最多 259 个字符）
tag_mb_to_wide_len:
    sub rsp, 0x38
    mov [rsp+0x20], r9
    mov qword [rsp+0x28], 260
    mov r9d, r8d
    mov r8, rdx
    xor edx, edx
    call [__imp_MultiByteToWideChar]
    mov rdx, [rsp+0x20]
    test eax, eax
    jle .zero
    cmp eax, 260
    jge .last
    mov word [rdx+rax*2], 0
    jmp .done
.last:
    mov word [rdx+259*2], 0
    jmp .done
.zero:
    mov word [rdx], 0
.done:
    add rsp, 0x38
    ret

; ecx=UTF-16 源, edx=字节数, r8=目标, r9d=编码（1 或 2）
tag_utf16_to_wide:
    mov r10d, r9d
    xor r11d, r11d
    cmp r10d, 1
    jne .check_be
    cmp edx, 2
    jl .finish_start
    movzx eax, word [rcx]
    cmp ax, 0xFEFF
    je .skip_le
    cmp ax, 0xFFFE
    je .skip_be
    jmp .scan
.skip_le:
    add rcx, 2
    sub edx, 2
    jmp .scan
.skip_be:
    add rcx, 2
    sub edx, 2
    mov r11d, 1
    jmp .scan
.check_be:
    cmp r10d, 2
    jne .finish_start
    mov r11d, 1
.scan:
    xor r10d, r10d
.scan_loop:
    cmp edx, 2
    jl .finish
    cmp r11d, 0
    jne .read_be
    movzx r9d, word [rcx]
    jmp .got_char
.read_be:
    movzx r9d, byte [rcx]
    shl r9d, 8
    movzx eax, byte [rcx+1]
    or r9d, eax
.got_char:
    test r9d, r9d
    jz .finish
    cmp r10d, 259
    jge .finish
    mov word [r8], r9w
    add r8, 2
    inc r10d
    add rcx, 2
    sub edx, 2
    jmp .scan_loop
.finish:
    mov word [r8], 0
    ret
.finish_start:
    mov word [r8], 0
    ret

; ecx=固定长度 ANSI 源, edx=长度, r8=目标
tag_fixed_ansi:
    sub rsp, 0x58
    mov [rsp+0x40], r8
    mov [rsp+0x48], rcx
    mov [rsp+0x50], edx
    lea r9, [rsp+0x20]
    mov r10, [rsp+0x48]
    mov ecx, [rsp+0x50]
    cmp ecx, 31
    jle .len_ok
    mov ecx, 31
.len_ok:
    xor eax, eax
.copy:
    cmp eax, ecx
    jge .copied
    mov dl, [r10+rax]
    test dl, dl
    jz .copied
    mov [r9+rax], dl
    inc eax
    jmp .copy
.copied:
    cmp eax, 0
    jle .trim_done
    cmp byte [r9+rax-1], 0x20
    jne .trim_done
    dec eax
    jmp .copied
.trim_done:
    mov byte [r9+rax], 0
    lea rdx, [rsp+0x20]
    mov r8, [rsp+0x40]
    mov ecx, CP_ACP
    mov r9d, 260
    call tag_mb_to_wide
    add rsp, 0x58
    ret

; rcx=TAG_ID3 指针, rdx=曲目记录
tag_parse_id3v1:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    mov [rsp+0x28], rdx
    cmp byte [rcx+3], 0
    je .artist
    lea rcx, [rcx+3]
    mov edx, 30
    mov r8, [rsp+0x28]
    mov r8, [r8]
    call tag_fixed_ansi
.artist:
    mov rcx, [rsp+0x20]
    cmp byte [rcx+33], 0
    je .album
    lea rcx, [rcx+33]
    mov edx, 30
    mov r8, [rsp+0x28]
    mov r8, [r8+8]
    call tag_fixed_ansi
.album:
    mov rcx, [rsp+0x20]
    cmp byte [rcx+63], 0
    je .done
    lea rcx, [rcx+63]
    mov edx, 30
    mov r8, [rsp+0x28]
    mov r8, [r8+16]
    call tag_fixed_ansi
.done:
    add rsp, 0x38
    ret

; rcx=UTF-8 key=value 列表, rdx=曲目记录, r8d=代码页
tag_parse_list:
    sub rsp, 0x48
    mov [rsp+0x20], rcx
    mov [rsp+0x28], rdx
    mov [rsp+0x40], r8d
.loop:
    mov r10, [rsp+0x20]
    cmp byte [r10], 0
    je .done
    mov [rsp+0x30], r10
    mov r11, r10
.key_scan:
    mov al, [r11]
    cmp al, '='
    je .key_found
    test al, al
    jz .no_eq
    inc r11
    jmp .key_scan
.key_found:
    mov rax, r11
    sub rax, [rsp+0x30]
    mov [rsp+0x44], eax
    inc r11
    mov [rsp+0x38], r11
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x44]
    lea r8, [rel tag_key_title]
    mov r9d, 5
    call tag_key_match
    test eax, eax
    jnz .title
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x44]
    lea r8, [rel tag_key_artist]
    mov r9d, 6
    call tag_key_match
    test eax, eax
    jnz .artist
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x44]
    lea r8, [rel tag_key_album]
    mov r9d, 5
    call tag_key_match
    test eax, eax
    jnz .album
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x44]
    lea r8, [rel tag_key_inam]
    mov r9d, 4
    call tag_key_match
    test eax, eax
    jnz .title
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x44]
    lea r8, [rel tag_key_iart]
    mov r9d, 4
    call tag_key_match
    test eax, eax
    jnz .artist
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x44]
    lea r8, [rel tag_key_iprd]
    mov r9d, 4
    call tag_key_match
    test eax, eax
    jnz .album
    jmp .next_value
.title:
    mov r8, [rsp+0x28]
    mov r8, [r8]
    jmp .copy_value
.artist:
    mov r8, [rsp+0x28]
    mov r8, [r8+8]
    jmp .copy_value
.album:
    mov r8, [rsp+0x28]
    mov r8, [r8+16]
.copy_value:
    mov rdx, [rsp+0x38]
    cmp byte [rdx], 0
    je .next_value
    mov ecx, [rsp+0x40]
    mov r9d, 260
    call tag_mb_to_wide
    jmp .next_value
.no_eq:
    inc r11
    mov [rsp+0x20], r11
    jmp .loop
.next_value:
    mov r11, [rsp+0x38]
.scan_value:
    cmp byte [r11], 0
    je .value_done
    inc r11
    jmp .scan_value
.value_done:
    inc r11
    mov [rsp+0x20], r11
    jmp .loop
.done:
    add rsp, 0x48
    ret

; ecx=流句柄, rdx=曲目记录；按优先级从低到高读取各标签源
read_tags_for_stream:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov [rsp+0x28], rdx
    ; RIFF INFO
    mov ecx, [rsp+0x20]
    mov edx, BASS_TAG_RIFF_INFO
    call [rel g_pBASS_ChannelGetTags]
    test rax, rax
    jz .id3v1
    mov rcx, rax
    mov rdx, [rsp+0x28]
    mov r8d, CP_ACP
    call tag_parse_list
.id3v1:
    mov ecx, [rsp+0x20]
    xor edx, edx
    call [rel g_pBASS_ChannelGetTags]
    test rax, rax
    jz .ape
    mov rcx, rax
    mov rdx, [rsp+0x28]
    call tag_parse_id3v1
.ape:
    mov ecx, [rsp+0x20]
    mov edx, BASS_TAG_APE
    call [rel g_pBASS_ChannelGetTags]
    test rax, rax
    jz .mp4
    mov rcx, rax
    mov rdx, [rsp+0x28]
    mov r8d, CP_UTF8
    call tag_parse_list
.mp4:
    mov ecx, [rsp+0x20]
    mov edx, BASS_TAG_MP4
    call [rel g_pBASS_ChannelGetTags]
    test rax, rax
    jz .mf
    mov rcx, rax
    mov rdx, [rsp+0x28]
    mov r8d, CP_UTF8
    call tag_parse_list
.mf:
    mov ecx, [rsp+0x20]
    mov edx, BASS_TAG_MF
    call [rel g_pBASS_ChannelGetTags]
    test rax, rax
    jz .ogg
    mov rcx, rax
    mov rdx, [rsp+0x28]
    mov r8d, CP_UTF8
    call tag_parse_list
.ogg:
    mov ecx, [rsp+0x20]
    mov edx, BASS_TAG_OGG
    call [rel g_pBASS_ChannelGetTags]
    test rax, rax
    jz .id3v2
    mov rcx, rax
    mov rdx, [rsp+0x28]
    mov r8d, CP_UTF8
    call tag_parse_list
.id3v2:
    mov ecx, [rsp+0x20]
    mov edx, BASS_TAG_ID3V2
    call [rel g_pBASS_ChannelGetTags]
    test rax, rax
    jz .done
    mov rcx, rax
    mov rdx, [rsp+0x28]
    call tag_parse_id3v2
.done:
    add rsp, 0x38
    ret

; ID3v2 标签解析：v2.2(TT2/TP1/TAL)、v2.3/v2.4(TIT2/TP1/TALB)、
; 扩展头、整体/帧级非同步、v2.4 数据长度指示符
tag_parse_id3v2:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x50
    mov qword [rsp+0x28], 0
    mov r12, rcx
    mov r13, rdx
    cmp byte [r12], 'I'
    jne .done
    cmp byte [r12+1], 'D'
    jne .done
    cmp byte [r12+2], '3'
    jne .done
    movzx ebx, byte [r12+3]
    cmp ebx, 2
    jb .done
    cmp ebx, 4
    ja .done
    movzx eax, byte [r12+5]
    mov [rsp+0x30], eax
    lea rcx, [r12+6]
    call tag_size_syncsafe
    cmp eax, 0x1000000            ; 标签声明长度上限 16 MiB，防止损坏/恶意文件越界读取
    ja .done
    lea r14, [r12+10]
    mov ecx, eax
    lea r15, [r14+rcx]
    ; 整体非同步：先对整个标签体去除 FF 00 填充，再按帧解析
    test dword [rsp+0x30], 0x80
    jz .body_sync_ok
    test eax, eax
    jz .done
    mov rcx, r14
    mov edx, eax
    call tag_unsync_dup
    test rax, rax
    jz .done
    mov [rsp+0x28], rax
    mov r14, rax
    mov ecx, edx
    lea r15, [r14+rcx]
    and dword [rsp+0x30], ~0x80
.body_sync_ok:
    cmp ebx, 2
    je .frames
    test dword [rsp+0x30], 0x40
    jz .frames
    lea rcx, [r14+4]
    cmp rcx, r15
    ja .done
    mov rcx, r14
    cmp ebx, 3
    je .ext23
    call tag_size_syncsafe
    cmp eax, 6
    jb .done
    lea r14, [r14+rax]
    jmp .ext_check
.ext23:
    call tag_size_be
    cmp eax, 6
    jb .done
    lea r14, [r14+4+rax]
.ext_check:
    cmp r14, r15
    ja .done
.frames:
    cmp r14, r15
    jae .done
    cmp ebx, 2
    je .frame22
    lea rax, [r14+10]
    cmp rax, r15
    ja .done
    cmp byte [r14], 0
    je .done
    lea rcx, [r14+4]
    cmp ebx, 4
    je .f24_size
    call tag_size_be
    jmp .size_ok
.f24_size:
    call tag_size_syncsafe
.size_ok:
    mov [rsp+0x34], eax
    test eax, eax
    jz .done
    lea rcx, [r14+10]
    mov edx, eax
    add rcx, rdx
    cmp rcx, r15
    ja .done
    mov dword [rsp+0x4C], 10
    mov qword [rsp+0x40], 0
    lea rcx, [r14+10]
    mov [rsp+0x38], rcx
    mov [rsp+0x48], eax
    xor edx, edx
    cmp ebx, 4
    jne .v4_flags_done
    movzx edx, byte [r14+9]
.v4_flags_done:
    test edx, 1
    jz .no_dli
    cmp dword [rsp+0x48], 4
    jb .advance
    add qword [rsp+0x38], 4
    sub dword [rsp+0x48], 4
.no_dli:
    mov ecx, [rsp+0x30]
    test ecx, 0x80
    jnz .need_unsync
    test edx, 2
    jz .body_ready
.need_unsync:
    mov rcx, [rsp+0x38]
    mov edx, [rsp+0x48]
    call tag_unsync_dup
    test rax, rax
    jz .advance
    mov [rsp+0x40], rax
    mov [rsp+0x38], rax
    mov [rsp+0x48], edx
.body_ready:
    mov eax, [r14]
    cmp eax, 0x32544954      ; TIT2
    je .title
    cmp eax, 0x31455054      ; TP1
    je .artist
    cmp eax, 0x424C4154      ; TALB
    je .album
    jmp .free_advance
.title:
    mov rsi, [r13]
    jmp .decode
.artist:
    mov rsi, [r13+8]
    jmp .decode
.album:
    mov rsi, [r13+16]
.decode:
    mov r10d, [rsp+0x48]
    cmp r10d, 1
    jb .free_advance
    mov rdx, [rsp+0x38]
    movzx eax, byte [rdx]
    inc rdx
    dec r10d
    test eax, eax
    je .latin
    cmp eax, 1
    je .u16le
    cmp eax, 2
    je .u16be
    cmp eax, 3
    je .utf8
    jmp .free_advance
.latin:
    mov ecx, 28591
    mov r8d, r10d
    mov r9, rsi
    call tag_mb_to_wide_len
    jmp .free_advance
.utf8:
    mov ecx, CP_UTF8
    mov r8d, r10d
    mov r9, rsi
    call tag_mb_to_wide_len
    jmp .free_advance
.u16le:
    mov r11d, 1
    jmp .u16
.u16be:
    mov r11d, 2
.u16:
    mov rcx, rdx
    mov edx, r10d
    mov r8, rsi
    mov r9d, r11d
    call tag_utf16_to_wide
.free_advance:
    mov rcx, [rsp+0x40]
    test rcx, rcx
    jz .advance
    call [__imp_GlobalFree]
.advance:
    mov eax, [rsp+0x34]
    mov ecx, [rsp+0x4C]
    lea r14, [r14+rcx]
    add r14, rax
    jmp .frames
.frame22:
    lea rax, [r14+6]
    cmp rax, r15
    ja .done
    cmp byte [r14], 0
    je .done
    lea rcx, [r14+3]
    call tag_size_be24
    mov [rsp+0x34], eax
    test eax, eax
    jz .done
    lea rcx, [r14+6]
    mov edx, eax
    add rcx, rdx
    cmp rcx, r15
    ja .done
    mov dword [rsp+0x4C], 6
    mov qword [rsp+0x40], 0
    lea rcx, [r14+6]
    mov [rsp+0x38], rcx
    mov [rsp+0x48], eax
    test dword [rsp+0x30], 0x80
    jz .f22_match
    mov rcx, [rsp+0x38]
    mov edx, [rsp+0x48]
    call tag_unsync_dup
    test rax, rax
    jz .advance
    mov [rsp+0x40], rax
    mov [rsp+0x38], rax
    mov [rsp+0x48], edx
.f22_match:
    cmp byte [r14], 'T'
    jne .free_advance
    movzx eax, byte [r14+1]
    movzx edx, byte [r14+2]
    cmp eax, 'T'
    jne .f22_tp1
    cmp edx, '2'
    je .title
    jmp .free_advance
.f22_tp1:
    cmp eax, 'P'
    jne .f22_tal
    cmp edx, '1'
    je .artist
    jmp .free_advance
.f22_tal:
    cmp eax, 'A'
    jne .free_advance
    cmp edx, 'L'
    je .album
    jmp .free_advance
.done:
    mov rcx, [rsp+0x28]
    test rcx, rcx
    jz .done_ret
    call [__imp_GlobalFree]
.done_ret:
    add rsp, 0x50
    pop r15
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; 3 字节大端帧长度；rcx=指针，返回 eax
tag_size_be24:
    movzx eax, byte [rcx]
    shl eax, 16
    movzx edx, byte [rcx+1]
    shl edx, 8
    or eax, edx
    movzx edx, byte [rcx+2]
    or eax, edx
    ret

; 复制并去除 0xFF 0x00 非同步填充；rcx=源, edx=长度 -> rax=新缓冲, edx=新长度
tag_unsync_dup:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov esi, edx
    mov ecx, 0x40
    mov edx, esi
    call [__imp_GlobalAlloc]
    test rax, rax
    jz .fail
    mov rdi, rax
    xor eax, eax
    xor r9d, r9d
.loop:
    cmp r9d, esi
    jge .done
    movzx r10d, byte [rbx+r9]
    inc r9d
    cmp r10d, 0xFF
    jne .store
    cmp r9d, esi
    jge .store
    cmp byte [rbx+r9], 0
    jne .store
    inc r9d
.store:
    mov [rdi+rax], r10b
    inc eax
    jmp .loop
.done:
    mov edx, eax
    mov rax, rdi
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret
.fail:
    xor eax, eax
    xor edx, edx
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

tag_size_be:
    movzx eax, byte [rcx]
    shl eax, 24
    movzx edx, byte [rcx+1]
    shl edx, 16
    or eax, edx
    movzx edx, byte [rcx+2]
    shl edx, 8
    or eax, edx
    movzx edx, byte [rcx+3]
    or eax, edx
    ret

tag_size_syncsafe:
    movzx eax, byte [rcx]
    and eax, 0x7F
    shl eax, 21
    movzx edx, byte [rcx+1]
    and edx, 0x7F
    shl edx, 14
    or eax, edx
    movzx edx, byte [rcx+2]
    and edx, 0x7F
    shl edx, 7
    or eax, edx
    movzx edx, byte [rcx+3]
    and edx, 0x7F
    or eax, edx
    ret

; rcx=路径；返回格式标签（未知返回 0）
audio_format_label:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    mov r8, rcx
.find_end:
    cmp word [r8], 0
    je .at_end
    add r8, 2
    jmp .find_end
.at_end:
    mov r9, r8
.back:
    cmp r9, rcx
    jbe .none
    sub r9, 2
    mov ax, [r9]
    cmp ax, '.'
    je .dot
    cmp ax, 0x5C
    je .none
    cmp ax, '/'
    je .none
    jmp .back
.dot:
    mov [rsp+0x28], r9
    mov rcx, [rsp+0x28]
    lea rdx, [rel s_ext_mp3]
    call [__imp_lstrcmpiW]
    test eax, eax
    jz .is_mp3
    mov rcx, [rsp+0x28]
    lea rdx, [rel s_ext_wav]
    call [__imp_lstrcmpiW]
    test eax, eax
    jz .is_wav
    mov rcx, [rsp+0x28]
    lea rdx, [rel s_ext_flac]
    call [__imp_lstrcmpiW]
    test eax, eax
    jz .is_flac
    mov rcx, [rsp+0x28]
    lea rdx, [rel s_ext_ogg]
    call [__imp_lstrcmpiW]
    test eax, eax
    jz .is_ogg
    mov rcx, [rsp+0x28]
    lea rdx, [rel s_ext_m4a]
    call [__imp_lstrcmpiW]
    test eax, eax
    jz .is_m4a
    mov rcx, [rsp+0x28]
    lea rdx, [rel s_ext_aac]
    call [__imp_lstrcmpiW]
    test eax, eax
    jz .is_aac
    mov rcx, [rsp+0x28]
    lea rdx, [rel s_ext_wma]
    call [__imp_lstrcmpiW]
    test eax, eax
    jz .is_wma
    mov rcx, [rsp+0x28]
    lea rdx, [rel s_ext_ape]
    call [__imp_lstrcmpiW]
    test eax, eax
    jz .is_ape
    mov rcx, [rsp+0x28]
    lea rdx, [rel s_ext_opus]
    call [__imp_lstrcmpiW]
    test eax, eax
    jz .is_opus
    mov rcx, [rsp+0x28]
    lea rdx, [rel s_ext_aiff]
    call [__imp_lstrcmpiW]
    test eax, eax
    jz .is_aiff
    mov rcx, [rsp+0x28]
    lea rdx, [rel s_ext_aif]
    call [__imp_lstrcmpiW]
    test eax, eax
    jz .is_aiff
    jmp .none
.is_mp3:
    lea rax, [rel s_fmt_mp3]
    jmp .ret
.is_wav:
    lea rax, [rel s_fmt_wav]
    jmp .ret
.is_flac:
    lea rax, [rel s_fmt_flac]
    jmp .ret
.is_ogg:
    lea rax, [rel s_fmt_ogg]
    jmp .ret
.is_m4a:
    lea rax, [rel s_fmt_m4a]
    jmp .ret
.is_aac:
    lea rax, [rel s_fmt_aac]
    jmp .ret
.is_wma:
    lea rax, [rel s_fmt_wma]
    jmp .ret
.is_ape:
    lea rax, [rel s_fmt_ape]
    jmp .ret
.is_opus:
    lea rax, [rel s_fmt_opus]
    jmp .ret
.is_aiff:
    lea rax, [rel s_fmt_aiff]
    jmp .ret
.none:
    xor eax, eax
.ret:
    add rsp, 0x38
    ret
