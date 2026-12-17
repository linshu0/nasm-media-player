; ============================================================
; 歌词：lyrics.dat (UTF-16 LRC 文本) + 当前曲目解析缓存
; ============================================================
LYRIC_RAW_BYTES     equ 4096
LYRIC_RAW_BYTES_OLD equ 8192
LYRIC_TOTAL_BYTES   equ 16 + MAX_TRACKS*LYRIC_RAW_BYTES
LYRIC_MAX_LINES     equ 64
LYRIC_LINE_CHARS    equ 256
LYRIC_LINE_STRIDE   equ 512

section .bss
g_lyrics_buf        resb LYRIC_TOTAL_BYTES
g_lyrics_path       resb 1040
g_lrc_count         resd 1
g_lrc_custom        resd 1
g_lrc_loaded        resd 1
g_lrc_dirty         resd 1
g_lrc_lines         resb LYRIC_MAX_LINES*16
g_lrc_strings       resb LYRIC_MAX_LINES*LYRIC_LINE_STRIDE

section .text

lyrics_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_lyrics_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    lea rcx, [rel g_lyrics_path]
    lea rdx, [rel s_lyrics_file]
    call path_append
    add rsp, 0x28
    ret

; ecx=曲目索引；返回该曲目原始歌词文本指针
lyrics_raw_for_index:
    mov eax, ecx
    imul eax, eax, LYRIC_RAW_BYTES
    lea rdx, [rel g_lyrics_buf]
    add rdx, 16
    add rax, rdx
    ret

; lyrics.dat v2：16 字节头 + MAX_TRACKS 条 4096 字节记录；
; 兼容读取 v1（每条 8192 字节）并迁移到新布局，不预清零整块缓冲
lyrics_load:
    push rdi
    push rsi
    sub rsp, 0x78
    mov qword [rsp+0x38], 0
    call lyrics_build_path
    lea rcx, [rel g_lyrics_path]
    mov edx, 0x80000000
    mov r8d, 1
    xor r9d, r9d
    mov qword [rsp+0x20], 3
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .done
    mov [rsp+0x40], rax
    mov dword [rsp+0x48], 0
    mov rcx, rax
    lea rdx, [rel g_lyrics_buf]
    mov r8d, 16
    lea r9, [rsp+0x48]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    cmp dword [rsp+0x48], 16
    jb .close_invalid
    lea rdx, [rel g_lyrics_buf]
    cmp dword [rdx], 0x4352594C
    jne .close_invalid
    mov eax, [rdx+4]
    cmp eax, 2
    je .read_v2
    cmp eax, 1
    jne .close_invalid
    ; v1 -> v2：逐条读取旧 8192 字节记录，截断复制前 4096 字节
    mov ecx, 0x40
    mov edx, LYRIC_RAW_BYTES_OLD
    call [__imp_GlobalAlloc]
    test rax, rax
    jz .close_invalid
    mov [rsp+0x38], rax
    mov dword [rsp+0x50], 0
.v1_loop:
    mov eax, [rsp+0x50]
    cmp eax, MAX_TRACKS
    jge .v1_done
    mov dword [rsp+0x48], 0
    mov rcx, [rsp+0x40]
    mov rdx, [rsp+0x38]
    mov r8d, LYRIC_RAW_BYTES_OLD
    lea r9, [rsp+0x48]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    mov ecx, [rsp+0x48]
    test ecx, ecx
    jz .v1_next
    cmp ecx, LYRIC_RAW_BYTES
    jbe .v1_len_ok
    mov ecx, LYRIC_RAW_BYTES
.v1_len_ok:
    mov eax, [rsp+0x50]
    imul eax, eax, LYRIC_RAW_BYTES
    lea rdi, [rel g_lyrics_buf]
    add rdi, 16
    add rdi, rax
    mov rsi, [rsp+0x38]
    cld
    rep movsb
.v1_next:
    inc dword [rsp+0x50]
    jmp .v1_loop
.v1_done:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    mov rcx, [rsp+0x38]
    call [__imp_GlobalFree]
    mov qword [rsp+0x38], 0
    lea rax, [rel g_lyrics_buf]
    mov dword [rax+4], 2
    jmp .done
.read_v2:
    mov dword [rsp+0x48], 0
    mov rcx, [rsp+0x40]
    lea rdx, [rel g_lyrics_buf]
    add rdx, 16
    mov r8d, LYRIC_TOTAL_BYTES-16
    lea r9, [rsp+0x48]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    jmp .done
.close_invalid:
    lea rdi, [rel g_lyrics_buf]
    xor eax, eax
    mov ecx, 2
    cld
    rep stosq
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
.done:
    mov dword [rel g_lrc_loaded], -1
    mov dword [rel g_lrc_dirty], 1
    add rsp, 0x78
    pop rsi
    pop rdi
    ret

lyrics_save:
    sub rsp, 0x68
    lea rax, [rel g_lyrics_buf]
    mov dword [rax], 0x4352594C
    mov dword [rax+4], 2
    mov dword [rax+8], 0
    mov dword [rax+12], 0
    call lyrics_build_path
    lea rcx, [rel g_lyrics_path]
    lea rdx, [rel g_lyrics_buf]
    mov r8d, LYRIC_TOTAL_BYTES
    call write_file_atomic
    add rsp, 0x68
    ret

; 解析 [mm:ss.xx] 时间标签内容，rcx=内容起点，rdx=内容终点
; 返回 eax=以 0.1 秒为单位的时间，非法返回 -1
parse_lrc_time_span:
    mov r8, rcx
    mov r9, rdx
    xor r11d, r11d
    xor r10d, r10d
.min_loop:
    cmp r8, r9
    jae .invalid
    movzx eax, word [r8]
    cmp eax, '0'
    jb .min_end
    cmp eax, '9'
    ja .min_end
    sub eax, '0'
    imul r11d, r11d, 10
    add r11d, eax
    inc r10d
    add r8, 2
    jmp .min_loop
.min_end:
    test r10d, r10d
    jz .invalid
    cmp r8, r9
    jae .invalid
    cmp word [r8], ':'
    jne .invalid
    add r8, 2
    xor ecx, ecx
    xor r10d, r10d
.sec_loop:
    cmp r8, r9
    jae .sec_end
    movzx eax, word [r8]
    cmp eax, '0'
    jb .sec_end
    cmp eax, '9'
    ja .sec_end
    sub eax, '0'
    imul ecx, ecx, 10
    add ecx, eax
    inc r10d
    add r8, 2
    jmp .sec_loop
.sec_end:
    test r10d, r10d
    jz .invalid
    imul r11d, r11d, 60
    add r11d, ecx
    imul r11d, r11d, 10
    mov eax, r11d
    cmp r8, r9
    jae .ok
    movzx edx, word [r8]
    cmp edx, '.'
    je .frac
    cmp edx, ':'
    jne .ok
.frac:
    add r8, 2
    cmp r8, r9
    jae .ok
    movzx edx, word [r8]
    cmp edx, '0'
    jb .ok
    cmp edx, '9'
    ja .ok
    sub edx, '0'
    add eax, edx
.ok:
    ret
.invalid:
    mov eax, -1
    ret

; rcx=原始文本，edx=曲目时长（0.1 秒）
lrc_parse:
    sub rsp, 0x98
    mov [rsp+0x20], rcx
    mov [rsp+0x24], edx
    mov dword [rsp+0x28], 0
    mov dword [rsp+0x2C], 0
    mov dword [rsp+0x6C], 0
    mov [rsp+0x30], rcx
    cmp word [rcx], 0xFEFF
    jne .lines
    add qword [rsp+0x30], 2
.lines:
    mov r8, [rsp+0x30]
    movzx eax, word [r8]
    test eax, eax
    jz .parse_done
    ; 找行尾
    mov r9, r8
.line_end_loop:
    movzx eax, word [r9]
    test eax, eax
    jz .line_end_found
    cmp eax, 0x0D
    je .line_end_found
    cmp eax, 0x0A
    je .line_end_found
    add r9, 2
    jmp .line_end_loop
.line_end_found:
    mov [rsp+0x38], r9
    ; 解析行首连续的 [...] 标签（一行可带多个时间标签）
    mov r10, r8
    mov [rsp+0x40], r10
    mov dword [rsp+0x68], 0
.tag_loop:
    mov r9, [rsp+0x38]
    cmp r10, r9
    jae .tags_done
    cmp word [r10], '['
    jne .tags_done
    mov r11, r10
    add r11, 2
.find_close:
    cmp r11, r9
    jae .tag_no_close
    cmp word [r11], ']'
    je .tag_close
    add r11, 2
    jmp .find_close
.tag_close:
    mov [rsp+0x60], r11
    mov rcx, r10
    add rcx, 2
    mov rdx, r11
    call parse_lrc_time_span
    cmp eax, 0
    jl .tag_advance
    mov edx, [rsp+0x68]
    cmp edx, 6
    jge .tag_advance
    lea r10, [rsp+0x80]
    mov [r10+rdx*4], eax
    inc dword [rsp+0x68]
.tag_advance:
    mov r10, [rsp+0x60]
    add r10, 2
    mov [rsp+0x40], r10
    jmp .tag_loop
.tag_no_close:
    mov [rsp+0x40], r10
.tags_done:
    mov r10, [rsp+0x40]
    cmp r10, [rsp+0x38]
    jae .next_line
    ; 复制文本（文本槽位独立计数，便于多个时间标签共享同一行文本）
    mov eax, [rsp+0x6C]
    cmp eax, LYRIC_MAX_LINES
    jge .parse_done
    imul eax, eax, LYRIC_LINE_STRIDE
    lea r11, [rel g_lrc_strings]
    add r11, rax
    mov [rsp+0x50], r11
    inc dword [rsp+0x6C]
    mov r8, [rsp+0x40]
    mov r9, [rsp+0x38]
    xor ecx, ecx
.copy_loop:
    cmp r8, r9
    jae .copy_done
    movzx eax, word [r8]
    test eax, eax
    jz .copy_done
    cmp ecx, LYRIC_LINE_CHARS-1
    jge .copy_done
    mov [r11+rcx*2], ax
    inc ecx
    add r8, 2
    jmp .copy_loop
.copy_done:
    mov word [r11+rcx*2], 0
    test ecx, ecx
    jz .next_line
    ; 每个时间标签生成一行（共享文本）；没有时间标签则写一行 time=-1
    mov eax, [rsp+0x68]
    test eax, eax
    jnz .emit_timed
    mov eax, [rsp+0x28]
    cmp eax, LYRIC_MAX_LINES
    jge .parse_done
    shl eax, 4
    lea r11, [rel g_lrc_lines]
    add r11, rax
    mov dword [r11], -1
    mov dword [r11+4], 0
    mov rax, [rsp+0x50]
    mov [r11+8], rax
    inc dword [rsp+0x28]
    jmp .next_line
.emit_timed:
    mov dword [rsp+0x64], 0
.emit_loop:
    mov eax, [rsp+0x64]
    cmp eax, [rsp+0x68]
    jge .emit_done
    mov ecx, [rsp+0x28]
    cmp ecx, LYRIC_MAX_LINES
    jge .parse_done
    mov edx, eax
    lea r10, [rsp+0x80]
    mov eax, [r10+rdx*4]
    mov edx, [rsp+0x28]
    shl edx, 4
    lea r11, [rel g_lrc_lines]
    add r11, rdx
    mov [r11], eax
    mov dword [r11+4], 0
    mov rax, [rsp+0x50]
    mov [r11+8], rax
    inc dword [rsp+0x28]
    inc dword [rsp+0x64]
    jmp .emit_loop
.emit_done:
    mov dword [rsp+0x2C], 1
.next_line:
    mov r8, [rsp+0x38]
.skip_sep:
    movzx eax, word [r8]
    test eax, eax
    jz .sep_done
    cmp eax, 0x0D
    je .sep_inc
    cmp eax, 0x0A
    je .sep_inc
    jmp .sep_done
.sep_inc:
    add r8, 2
    jmp .skip_sep
.sep_done:
    mov [rsp+0x30], r8
    jmp .lines
.parse_done:
    mov ecx, [rsp+0x28]
    test ecx, ecx
    jz .finished
    cmp dword [rsp+0x2C], 0
    jne .fill_untimed
    ; 没有时间标签：按曲目时长平均分布
    xor r8d, r8d
.dist_loop:
    cmp r8d, ecx
    jge .sort
    mov eax, [rsp+0x24]
    imul eax, r8d
    xor edx, edx
    div ecx
    mov r9d, r8d
    shl r9d, 4
    lea r10, [rel g_lrc_lines]
    add r10, r9
    mov [r10], eax
    inc r8d
    jmp .dist_loop
.fill_untimed:
    xor r8d, r8d
    mov r9d, 0
.fill_loop:
    cmp r8d, ecx
    jge .sort
    mov eax, r8d
    shl eax, 4
    lea r10, [rel g_lrc_lines]
    add r10, rax
    mov eax, [r10]
    cmp eax, 0
    jge .fill_keep
    mov [r10], r9d
    jmp .fill_next
.fill_keep:
    mov r9d, eax
.fill_next:
    inc r8d
    jmp .fill_loop
.sort:
    ; 按时间插入排序
    mov dword [rsp+0x58], 1
.sort_outer:
    mov eax, [rsp+0x58]
    cmp eax, ecx
    jge .finished
    ; 把当前行复制到临时区
    mov edx, eax
    shl edx, 4
    lea r10, [rel g_lrc_lines]
    add r10, rdx
    mov rax, [r10]
    mov [rsp+0x70], rax
    mov rax, [r10+8]
    mov [rsp+0x78], rax
    mov r8d, [rsp+0x58]
    dec r8d
.sort_inner:
    cmp r8d, 0
    jl .sort_place
    mov edx, r8d
    shl edx, 4
    lea r11, [rel g_lrc_lines]
    add r11, rdx
    mov eax, [r11]
    cmp eax, [rsp+0x70]
    jle .sort_place
    mov rdx, [r11]
    mov [r11+16], rdx
    mov rdx, [r11+8]
    mov [r11+24], rdx
    dec r8d
    jmp .sort_inner
.sort_place:
    inc r8d
    mov edx, r8d
    shl edx, 4
    lea r11, [rel g_lrc_lines]
    add r11, rdx
    mov rax, [rsp+0x70]
    mov [r11], rax
    mov rax, [rsp+0x78]
    mov [r11+8], rax
    inc dword [rsp+0x58]
    jmp .sort_outer
.finished:
    mov eax, [rsp+0x28]
    mov [rel g_lrc_count], eax
    add rsp, 0x98
    ret

lyrics_prepare_current:
    sub rsp, 0x48
    mov eax, [rel g_current]
    cmp eax, [rel g_lrc_loaded]
    jne .reparse
    cmp dword [rel g_lrc_dirty], 0
    je .done
.reparse:
    mov dword [rel g_lrc_loaded], eax
    mov dword [rel g_lrc_dirty], 0
    mov dword [rel g_lrc_count], 0
    mov dword [rel g_lrc_custom], 0
    mov ecx, eax
    call lyrics_raw_for_index
    cmp word [rax], 0
    je .done
    mov rcx, rax
    mov eax, [rel g_current]
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    add rdx, rax
    mov edx, [rdx+32]
    call lrc_parse
    cmp dword [rel g_lrc_count], 0
    je .done
    mov dword [rel g_lrc_custom], 1
.done:
    add rsp, 0x48
    ret

lyrics_mark_dirty:
    mov dword [rel g_lrc_loaded], -1
    mov dword [rel g_lrc_dirty], 1
    ret

lyrics_export_builtin_to_raw:
    sub rsp, 0x88
    mov [rsp+0x70], ecx
    call lyrics_raw_for_index
    mov [rsp+0x30], rax
    cmp word [rax], 0
    jne .done
    mov eax, [rsp+0x70]
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    add rdx, rax
    mov [rsp+0x38], rdx
    mov ecx, [rdx+36]
    mov [rsp+0x50], ecx
    test ecx, ecx
    jz .done
    mov rdx, [rdx+40]
    mov [rsp+0x40], rdx
    mov dword [rsp+0x54], 0
    mov rax, [rsp+0x30]
    mov [rsp+0x48], rax
.loop:
    mov eax, [rsp+0x54]
    cmp eax, [rsp+0x50]
    jge .done
    mov eax, [rsp+0x54]
    shl rax, 4
    add rax, [rsp+0x40]
    mov eax, [rax]
    mov ecx, 600
    xor edx, edx
    div ecx
    mov [rsp+0x58], eax
    mov eax, edx
    xor edx, edx
    mov ecx, 10
    div ecx
    mov [rsp+0x5C], eax
    mov [rsp+0x60], edx
    mov eax, [rsp+0x54]
    shl rax, 4
    add rax, [rsp+0x40]
    mov rax, [rax+8]
    mov [rsp+0x68], rax
    mov rcx, [rsp+0x48]
    lea rdx, [rel s_lrc_line_fmt]
    mov r8d, [rsp+0x58]
    mov r9d, [rsp+0x5C]
    mov eax, [rsp+0x60]
    mov [rsp+0x20], rax
    mov rax, [rsp+0x68]
    mov [rsp+0x28], rax
    call [__imp_wsprintfW]
    movsxd rax, eax
    add rax, rax
    add [rsp+0x48], rax
    inc dword [rsp+0x54]
    jmp .loop
.done:
    add rsp, 0x88
    ret
