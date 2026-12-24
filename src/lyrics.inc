; ============================================================
; 歌词：lyrics.dat (UT LRC 文本) + 当前曲目解析缓存
; ============================================================
; 4096 字节是既有 lyrics.dat 每曲槽位；256 WCHAR 是运行期显示行容量。
LYRIC_RAW_BYTES     equ LYRIC_PERSISTENT_SLOT_BYTES
LYRIC_RAW_BYTES_OLD equ 8192
LYRIC_TOTAL_BYTES   equ 16 + MAX_TRACKS*LYRIC_RAW_BYTES
LYRIC_MAX_LINES     equ 64
LYRIC_LINE_CHARS    equ LYRIC_DISPLAY_LINE_CAPACITY_CHARS
LYRIC_LINE_STRIDE   equ 512
; 外部 LRC 只在内存中读取；单文件硬上限，避免坏文件耗尽进程地址空间。
LRC_FILE_MAX_BYTES  equ 1048576
LRC_WIDE_CAPACITY   equ LRC_FILE_MAX_BYTES+2

; 稳定归属侧存是歌词补充索引；旧 v3 文件仍是唯一歌词载荷。
%include "lyrics_identity.inc"

section .bss
g_lyrics_buf        resb LYRIC_TOTAL_BYTES
g_lyrics_path       resb MEDIA_PATH_CAPACITY_CHARS*2
g_lrc_count         resd 1
g_lrc_custom        resd 1
g_lrc_loaded        resd 1
g_lrc_dirty         resd 1
g_lrc_source        resd 1              ; 0=空，1=持久歌词，2=外部同名 LRC
g_lrc_file_path     resb MEDIA_PATH_CAPACITY_CHARS*2
g_lrc_cache_path    resb MEDIA_PATH_CAPACITY_CHARS*2
g_lrc_file_buf      resb LRC_FILE_MAX_BYTES
g_lrc_wide          resb LRC_WIDE_CAPACITY*2
g_lrc_external_buf  resb LRC_WIDE_CAPACITY*2
g_lrc_export_buf    resb (LRC_WIDE_CAPACITY*3)+4
g_lrc_import_backup resb LYRIC_RAW_BYTES
g_lrc_import_header_backup resb 16
g_lrc_io_status     resd 1
g_lrc_export_len    resd 1
g_lrc_dialog_path   resb MEDIA_PATH_CAPACITY_CHARS*2
g_lrc_initial_dir   resb MEDIA_PATH_CAPACITY_CHARS*2
g_lrc_ofn           resb 152
g_lrc_lines         resb LYRIC_MAX_LINES*16
g_lrc_strings       resb LYRIC_MAX_LINES*LYRIC_LINE_STRIDE

section .data
s_lrc_extension:
    dw '.', 'l', 'r', 'c', 0
s_lrc_utf8_bom:
    db 0xEF, 0xBB, 0xBF

section .text

global lyrics_save_no_notify
global lyrics_prepare_current, lyrics_cache_invalidate
global lyrics_build_external_path, lyrics_read_lrc_file
global lyrics_validate_lrc, lyrics_load_external_for_track
global lyrics_import_commit, lyrics_export_build
global g_lrc_source, g_lrc_file_buf, g_lrc_wide, g_lrc_export_buf
global g_lrc_export_len, g_lrc_io_status, g_lrc_cache_path
global lyrics_ui_import_ctx, lyrics_ui_export_ctx

lyrics_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_lyrics_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_lyrics_path]
    lea rdx, [rel s_lyrics_file]
    call path_append
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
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

lyrics_cache_invalidate:
    mov dword [rel g_lrc_loaded], -1
    mov dword [rel g_lrc_dirty], 1
    mov dword [rel g_lrc_source], 0
    ret

; rcx=源、rdx=目标；复制以 NUL 结尾的完整 UT 段（含终止符）。
lyrics_copy_wide_buffer:
    push rdi
    push rsi
    mov rsi, rcx
    mov rdi, rdx
.loop:
    mov ax, [rsi]
    mov [rdi], ax
    add rsi, 2
    add rdi, 2
    test ax, ax
    jnz .loop
    pop rsi
    pop rdi
    ret

; ecx=曲目槽。把真实曲目路径改成同目录同基本名的 .lrc 路径。
; 返回 eax=1；不访问磁盘，不改曲目记录。
lyrics_build_external_path:
    sub rsp, 0x38
    mov eax, ecx
    cmp eax, [rel g_track_count]
    jae .fail
    cmp eax, MAX_TRACKS
    jae .fail
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    mov rdx, [rdx+rax+64]
    test rdx, rdx
    jz .fail
    lea rcx, [rel g_lrc_file_path]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_lrc_file_path]
    call [__imp_lstrlenW]
    test eax, eax
    jle .fail
    mov [rsp+0x20], eax              ; 原长度
    mov dword [rsp+0x24], -1         ; 最后分隔符
    mov dword [rsp+0x28], -1         ; 最后扩展名点
    xor ecx, ecx
.scan:
    cmp ecx, eax
    jge .scan_done
    lea rdx, [rel g_lrc_file_path]
    movzx edx, word [rdx+rcx*2]
    cmp edx, '\\'
    je .separator
    cmp edx, '/'
    je .separator
    cmp edx, '.'
    jne .next
    mov [rsp+0x28], ecx
    jmp .next
.separator:
    mov [rsp+0x24], ecx
    mov dword [rsp+0x28], -1
.next:
    inc ecx
    jmp .scan
.scan_done:
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x28]
    test ecx, ecx
    js .cut_ready
    cmp ecx, [rsp+0x24]
    jle .cut_ready
    mov eax, ecx
.cut_ready:
    lea rdx, [rel g_lrc_file_path]
    mov word [rdx+rax*2], 0
    lea rcx, [rel g_lrc_file_path]
    lea rdx, [rel s_lrc_extension]
    call path_append
    test eax, eax
    jz .fail
    mov eax, 1
    add rsp, 0x38
    ret
.fail:
    xor eax, eax
    add rsp, 0x38
    ret

; rcx=完整 LRC 路径。完整读入后按 BOM 选择已有标签文本转换器：
; UT 无 BOM、UT BOM、UTLE BOM。成功时 g_lrc_wide 已带 NUL。
; eax=0 成功；1 缺失/打开失败；2 I/O/短读；3 超长；4 非法编码；5 空文件。
lyrics_read_lrc_file:
    sub rsp, 0x78
    mov [rsp+0x40], rcx
    mov dword [rel g_lrc_io_status], 1
    test rcx, rcx
    jz .done
    mov edx, 0x80000000
    mov r8d, 7
    xor r9d, r9d
    mov qword [rsp+0x20], 3
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .done
    mov [rsp+0x28], rax
    mov rcx, rax
    lea rdx, [rsp+0x30]
    call [__imp_GetFileSizeEx]
    test eax, eax
    jz .close_io
    cmp qword [rsp+0x30], 0
    je .close_empty
    cmp qword [rsp+0x30], LRC_FILE_MAX_BYTES
    ja .close_large
    mov eax, [rsp+0x30]
    mov [rsp+0x38], eax
    mov rcx, [rsp+0x28]
    lea rdx, [rel g_lrc_file_buf]
    mov r8d, eax
    lea r9, [rsp+0x44]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .close_io
    mov eax, [rsp+0x44]
    cmp eax, [rsp+0x38]
    jne .close_io
    mov rcx, [rsp+0x28]
    call [__imp_CloseHandle]
    mov qword [rsp+0x28], 0

    mov eax, [rsp+0x38]
    cmp eax, 3
    jb .check_utf16_bom
    lea rdx, [rel g_lrc_file_buf]
    cmp byte [rdx], 0xEF
    jne .check_utf16_bom
    cmp byte [rdx+1], 0xBB
    jne .check_utf16_bom
    cmp byte [rdx+2], 0xBF
    jne .check_utf16_bom
    mov ecx, CP_UTF8
    lea rdx, [rel g_lrc_file_buf+3]
    mov r8d, [rsp+0x38]
    sub r8d, 3
    lea r9, [rel g_lrc_wide]
    mov r10d, LRC_WIDE_CAPACITY
    call tag_mb_to_wide_len
    jmp .decode_result
.check_utf16_bom:
    mov eax, [rsp+0x38]
    cmp eax, 2
    jb .decode_utf8
    lea rdx, [rel g_lrc_file_buf]
    cmp byte [rdx], 0xFF
    jne .decode_utf8
    cmp byte [rdx+1], 0xFE
    jne .decode_utf8
    lea rcx, [rel g_lrc_file_buf]
    mov edx, [rsp+0x38]
    lea r8, [rel g_lrc_wide]
    mov r9d, 1
    mov r10d, LRC_WIDE_CAPACITY
    call tag_utf16_to_wide
    jmp .decode_result
.decode_utf8:
    mov ecx, CP_UTF8
    lea rdx, [rel g_lrc_file_buf]
    mov r8d, [rsp+0x38]
    ; tag_mb_to_wide_len 的 ecx 是代码页，严格标志在公共转换器内固定开启。
    lea r9, [rel g_lrc_wide]
    mov r10d, LRC_WIDE_CAPACITY
    call tag_mb_to_wide_len
.decode_result:
    test eax, eax
    jz .success
    cmp eax, TAG_CONVERT_EMPTY
    je .empty
    mov dword [rel g_lrc_io_status], 4
    jmp .done
.success:
    mov dword [rel g_lrc_io_status], 0
    xor eax, eax
    jmp .done
.close_large:
    mov dword [rel g_lrc_io_status], 3
    jmp .close_status
.close_empty:
    mov dword [rel g_lrc_io_status], 5
    jmp .close_status
.close_io:
    mov dword [rel g_lrc_io_status], 2
.close_status:
    mov rcx, [rsp+0x28]
    call [__imp_CloseHandle]
    mov eax, [rel g_lrc_io_status]
    jmp .done
.empty:
    mov dword [rel g_lrc_io_status], 5
.done:
    mov eax, [rel g_lrc_io_status]
    add rsp, 0x78
    ret

; rcx=已转换且以 NUL 终止的 UTLE LRC，edx=曲目时长（0.1 秒）。
; 先严格检查时间标签语法，再复用 lrc_parse 做排序、逐字/逐行文本保留。
; 返回 1 时解析缓存由本次内容产生；返回 0 时 g_lrc_count 清为 0。
lyrics_validate_lrc:
    push rdi
    sub rsp, 0x50
    mov [rsp+0x20], rcx
    mov [rsp+0x2C], edx
    mov dword [rel g_lrc_count], 0
    test rcx, rcx
    jz .invalid
    mov r8, rcx
    cmp word [r8], 0xFEFF
    jne .line_start
    add r8, 2
.line_start:
    mov dword [rsp+0x28], 0          ; 有效时间标签数
    cmp word [r8], 0
    je .scan_done
    mov [rsp+0x30], r8               ; 本行起点
    mov r9, r8
.find_end:
    movzx eax, word [r9]
    test eax, eax
    jz .have_end
    cmp eax, 0x0D
    je .have_end
    cmp eax, 0x0A
    je .have_end
    add r9, 2
    jmp .find_end
.have_end:
    mov [rsp+0x38], r9
    mov r10, [rsp+0x30]
.tag_loop:
    cmp r10, [rsp+0x38]
    jae .next_line
    cmp word [r10], '['
    jne .next_line
    mov r11, r10
    add r11, 2
.find_close:
    cmp r11, [rsp+0x38]
    jae .invalid
    cmp word [r11], ']'
    je .close_found
    add r11, 2
    jmp .find_close
.close_found:
    mov [rsp+0x40], r11
    cmp r11, r10
    jbe .invalid
    lea rax, [r10+2]
    cmp rax, r11
    jae .invalid
    movzx eax, word [r10+2]
    cmp eax, '0'
    jb .check_metadata
    cmp eax, '9'
    jbe .timed
.check_metadata:
    cmp eax, 'A'
    jb .maybe_lower
    cmp eax, 'Z'
    jbe .metadata
.maybe_lower:
    cmp eax, 'a'
    jb .invalid
    cmp eax, 'z'
    ja .invalid
.metadata:
    mov r10, [rsp+0x40]
    add r10, 2
    jmp .tag_loop
.timed:
    mov [rsp+0x48], r10
    lea rcx, [r10+2]
    mov rdx, r11
    call lyrics_strict_time_tag
    test eax, eax
    jz .invalid
    mov rcx, [rsp+0x48]
    add rcx, 2
    mov rdx, [rsp+0x40]
    call parse_lrc_time_span
    test eax, eax
    js .invalid
    inc dword [rsp+0x28]
    mov r10, [rsp+0x40]
    add r10, 2
    jmp .tag_loop
.next_line:
    mov r8, [rsp+0x38]
.skip_eol:
    movzx eax, word [r8]
    test eax, eax
    jz .scan_done
    cmp eax, 0x0D
    je .eol_inc
    cmp eax, 0x0A
    jne .line_start
.eol_inc:
    add r8, 2
    jmp .skip_eol
.scan_done:
    cmp dword [rsp+0x28], 0
    je .invalid
    mov rcx, [rsp+0x20]
    mov edx, [rsp+0x2C]
    call lrc_parse
    cmp dword [rel g_lrc_count], 0
    je .invalid
    mov eax, 1
    add rsp, 0x50
    pop rdi
    ret
.invalid:
    mov dword [rel g_lrc_count], 0
    xor eax, eax
    add rsp, 0x50
    pop rdi
    ret

; 校验一个 [...] 的完整时间语法；分钟和秒至少一位，秒不得超过 59。
; 允许 .xx 或兼容旧解析器的 :xx 小数，小数至少一位且只能含数字。
; 数值溢出仍由 parse_lrc_time_span 统一判断。
lyrics_strict_time_tag:
    mov r8, rcx
.minute:
    cmp r8, rdx
    jae .bad
    movzx eax, word [r8]
    cmp eax, '0'
    jb .minute_done
    cmp eax, '9'
    ja .minute_done
    add r8, 2
    jmp .minute
.minute_done:
    cmp r8, rcx
    je .bad
    cmp r8, rdx
    jae .bad
    cmp word [r8], ':'
    jne .bad
    add r8, 2
    xor r11d, r11d
    xor r9d, r9d
.second:
    cmp r8, rdx
    jae .second_done
    movzx eax, word [r8]
    cmp eax, '.'
    je .second_done
    cmp eax, ':'
    je .second_done
    cmp eax, '0'
    jb .bad
    cmp eax, '9'
    ja .bad
    sub eax, '0'
    imul r11d, r11d, 10
    add r11d, eax
    cmp r11d, 59
    ja .bad
    inc r9d
    add r8, 2
    jmp .second
.second_done:
    test r9d, r9d
    jz .bad
    cmp r8, rdx
    je .good
    add r8, 2                     ; . 或 : 兼容分隔
    cmp r8, rdx
    jae .bad
.fraction:
    cmp r8, rdx
    jae .good
    movzx eax, word [r8]
    cmp eax, '0'
    jb .bad
    cmp eax, '9'
    ja .bad
    add r8, 2
    jmp .fraction
.good:
    mov eax, 1
    ret
.bad:
    xor eax, eax
    ret

; ecx=曲目槽。成功返回 0，其他值是读取类别，6 表示有内容但不是合法 LRC。
; 本函数只更新解析缓存，不写 lyrics.dat 或侧存。
lyrics_load_external_for_track:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    call lyrics_build_external_path
    test eax, eax
    jz .bad_path
    lea rcx, [rel g_lrc_file_path]
    call lyrics_read_lrc_file
    test eax, eax
    jnz .done
    mov eax, [rsp+0x20]
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    mov edx, [rdx+rax+32]
    lea rcx, [rel g_lrc_wide]
    call lyrics_validate_lrc
    test eax, eax
    jz .invalid_lrc
    xor eax, eax
    jmp .done
.bad_path:
    mov dword [rel g_lrc_io_status], 1
    mov eax, 1
    jmp .done
.invalid_lrc:
    mov eax, 6
.done:
    add rsp, 0x38
    ret

; lyrics.dat v3：16 字节头 + MAX_TRACKS 条 4096 字节记录；
; 兼容读取 v2（44 条 × 4096）与 v1（44 条 × 8192）并迁移到 0 基布局，不预清零整块缓冲
lyrics_load:
    push rdi
    push rsi
    sub rsp, 0x78
    mov qword [rsp+0x38], 0
    mov dword [rsp+0x60], 0          ; 仅精确完整的磁盘 v3 可解释侧存
    call lyrics_build_path
    test eax, eax
    jz .done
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
    test eax, eax
    jz .close_invalid
    cmp dword [rsp+0x48], 16
    jb .close_invalid
    lea rdx, [rel g_lyrics_buf]
    cmp dword [rdx], 0x4352594C
    jne .close_invalid
    mov eax, [rdx+4]
    cmp eax, 2
    je .read_v2
    cmp eax, 3
    je .read_v3
    cmp eax, 1
    jne .close_invalid
    ; v1 -> v3：顺序读取旧 44 条 8192 字节记录，跳过前 12 条，其余截断写入新 0..31 槽
    mov ecx, 0x40
    mov edx, LYRIC_RAW_BYTES_OLD
    call [__imp_GlobalAlloc]
    test rax, rax
    jz .close_invalid
    mov [rsp+0x38], rax
    mov dword [rsp+0x50], 0
.v1_loop:
    mov eax, [rsp+0x50]
    cmp eax, LEGACY_MAX_TRACKS
    jge .v1_done
    mov dword [rsp+0x48], 0
    mov rcx, [rsp+0x40]
    mov rdx, [rsp+0x38]
    mov r8d, LYRIC_RAW_BYTES_OLD
    lea r9, [rsp+0x48]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .v1_read_fail
    mov ecx, [rsp+0x48]
    test ecx, ecx
    jz .v1_next
    cmp ecx, LYRIC_RAW_BYTES_OLD
    jb .v1_read_fail
    mov eax, [rsp+0x50]
    cmp eax, LEGACY_TRACKS
    jb .v1_next
    sub eax, LEGACY_TRACKS
    cmp ecx, LYRIC_RAW_BYTES
    jbe .v1_len_ok
    mov ecx, LYRIC_RAW_BYTES
.v1_len_ok:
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
    ; 清零 32..MAX_TRACKS-1 槽并写回版本 3
    lea rdi, [rel g_lyrics_buf]
    add rdi, 16 + (LEGACY_MAX_TRACKS - LEGACY_TRACKS)*LYRIC_RAW_BYTES
    mov ecx, (MAX_TRACKS - (LEGACY_MAX_TRACKS - LEGACY_TRACKS))*LYRIC_RAW_BYTES/8
    xor eax, eax
    cld
    rep stosq
    lea rax, [rel g_lyrics_buf]
    mov dword [rax+4], 3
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
    test eax, eax
    jz .close_invalid
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    ; 修复 ：v2 必须覆盖 44×4096 字节记录区
    cmp dword [rsp+0x48], LEGACY_MAX_TRACKS*LYRIC_RAW_BYTES
    jb .invalid_closed
    ; v2 -> v3：旧 44 条记录中导入曲目位于 12..43，前移到 0..31，尾部清零
    lea rsi, [rel g_lyrics_buf]
    add rsi, 16 + LEGACY_TRACKS*LYRIC_RAW_BYTES
    lea rdi, [rel g_lyrics_buf]
    add rdi, 16
    xor r8d, r8d
.v2_copy:
    cmp r8d, LEGACY_MAX_TRACKS - LEGACY_TRACKS
    jge .v2_copy_done
    mov ecx, LYRIC_RAW_BYTES/8
    cld
    rep movsq
    inc r8d
    jmp .v2_copy
.v2_copy_done:
    lea rdi, [rel g_lyrics_buf]
    add rdi, 16 + (LEGACY_MAX_TRACKS - LEGACY_TRACKS)*LYRIC_RAW_BYTES
    mov ecx, (MAX_TRACKS - (LEGACY_MAX_TRACKS - LEGACY_TRACKS))*LYRIC_RAW_BYTES/8
    xor eax, eax
    cld
    rep stosq
    lea rax, [rel g_lyrics_buf]
    mov dword [rax+4], 3
    jmp .done
.read_v3:
    mov dword [rsp+0x48], 0
    mov rcx, [rsp+0x40]
    lea rdx, [rel g_lyrics_buf]
    add rdx, 16
    mov r8d, LYRIC_TOTAL_BYTES-16
    lea r9, [rsp+0x48]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .close_invalid
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    ; 修复 ：v3 必须覆盖完整 256×4096 字节记录区
    cmp dword [rsp+0x48], LYRIC_TOTAL_BYTES-16
    jb .invalid_closed
    mov dword [rsp+0x60], 1
    jmp .done
.v1_read_fail:
    mov rcx, [rsp+0x38]
    test rcx, rcx
    jz .v1_rf_close
    call [__imp_GlobalFree]
    mov qword [rsp+0x38], 0
.v1_rf_close:
.close_invalid:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    jmp .clear_invalid_buf
.invalid_closed:
.clear_invalid_buf:
    lea rdi, [rel g_lyrics_buf]
    xor eax, eax
    mov ecx, LYRIC_TOTAL_BYTES/8
    cld
    rep stosq
.done:
    ; 先保留旧文件解析结果；侧存在临时域完成整域重排，失败时原槽结果不变。
    lea rcx, [rel g_lyrics_buf]
    mov edx, LYRIC_TOTAL_BYTES
    mov r8d, [rsp+0x60]
    call lyrics_identity_load
    ; g_lrc_loaded/g_lrc_dirty 只是解析缓存标记，不是持久化 dirty。
    mov dword [rel g_lrc_loaded], -1
    mov dword [rel g_lrc_dirty], 1
    add rsp, 0x78
    pop rsi
    pop rdi
    ret

lyrics_save:
    sub rsp, 0x28
    call lyrics_save_core
    test eax, eax
    jnz .done
    call notify_save_failure
    xor eax, eax
.done:
    add rsp, 0x28
    ret

;   事务入口；旧 DAT 成功后仍会尝试稳定归属侧存并公布其结果。
lyrics_save_no_notify:
    sub rsp, 0x28
    call lyrics_save_core
    add rsp, 0x28
    ret

lyrics_save_core:
    sub rsp, 0x68
    lea rax, [rel g_lyrics_buf]
    mov dword [rax], 0x4352594C
    mov dword [rax+4], 3
    mov dword [rax+8], 0
    mov dword [rax+12], 0
    call lyrics_build_path
    test eax, eax
    jz .save_failed
    lea rcx, [rel g_lyrics_path]
    lea rdx, [rel g_lyrics_buf]
    mov r8d, LYRIC_TOTAL_BYTES
    call write_file_atomic
    test eax, eax
    jnz .saved
.save_failed:
    xor eax, eax
    jmp .done
.saved:
    ; 旧 DATA 成功后只补充稳定归属快照；侧存失败不改变普通保存的成功语义。
    lea rcx, [rel g_lyrics_buf]
    mov edx, LYRIC_TOTAL_BYTES
    call lyrics_identity_save
    mov eax, 1
.done:
    add rsp, 0x68
    ret

; 清空导入曲目槽位的原始歌词记录并持久化（修复 R1/）
lyrics_clear_imported:
    push rdi
    sub rsp, 0x30
    mov eax, TRACK_COUNT
    imul eax, eax, LYRIC_RAW_BYTES
    lea rdi, [rel g_lyrics_buf]
    add rdi, 16
    add rdi, rax
    mov ecx, MAX_TRACKS - TRACK_COUNT
    imul ecx, ecx, LYRIC_RAW_BYTES
    shr ecx, 3
    xor eax, eax
    cld
    rep stosq
    mov dword [rel g_lrc_loaded], -1
    mov dword [rel g_lrc_dirty], 1
    call lyrics_save
    add rsp, 0x30
    pop rdi
    ret

; 解析 [mm:ss.xx] 时间标签内容，rcx=内容起点，rdx=内容终点
; 返回 eax=以 0.1 秒为单位的时间，非法返回 -1
parse_lrc_time_span:
    mov r8, rcx
    mov r9, rdx
    xor r11, r11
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
    movzx rax, al
    imul r11, r11, 10
    add r11, rax
    cmp r11, 0x7fffffff
    ja .invalid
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
    xor rcx, rcx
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
    movzx rax, al
    imul rcx, rcx, 10
    add rcx, rax
    cmp rcx, 0x7fffffff
    ja .invalid
    inc r10d
    add r8, 2
    jmp .sec_loop
.sec_end:
    test r10d, r10d
    jz .invalid
    imul r11, r11, 60
    add r11, rcx
    ; 返回值是 0.1 秒的有符号 32 位值。先判断乘 10 前的整数部分，
    ; 避免畸形长数字回绕成正时间后被 lrc_parse 当作有效标签。
    cmp r11, 214748364
    ja .invalid
    imul r11, r11, 10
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
    cmp eax, 0x7fffffff
    ja .invalid
.ok:
    ret
.invalid:
    mov eax, -1
    ret

; rcx=原始文本，edx=曲目时长（0.1 秒）
lrc_parse:
    sub rsp, 0x98
    mov [rsp+0x20], rcx
    mov [rsp+0x90], edx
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
        mov eax, [rsp+0x90]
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
    cmp eax, [rel g_track_count]
    jae .clear
    cmp eax, MAX_TRACKS
    jae .clear
    mov [rsp+0x20], eax
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    mov rdx, [rdx+rax+64]
    mov [rsp+0x28], rdx
    test rdx, rdx
    jz .clear
    mov eax, [rsp+0x20]
    cmp eax, [rel g_lrc_loaded]
    jne .reparse
    cmp dword [rel g_lrc_dirty], 0
    jne .reparse
    ; 同一槽也可能因 Relink 或  压缩而换了真实路径；路径参与缓存键。
    lea rcx, [rel g_lrc_cache_path]
    mov rdx, [rsp+0x28]
    call [__imp_lstrcmpiW]
    test eax, eax
    jz .done
.reparse:
    mov eax, [rsp+0x20]
    mov [rel g_lrc_loaded], eax
    lea rcx, [rel g_lrc_cache_path]
    mov rdx, [rsp+0x28]
    mov r8d, MEDIA_PATH_CAPACITY_CHARS
    call [__imp_lstrcpynW]
    mov dword [rel g_lrc_dirty], 0
    mov dword [rel g_lrc_count], 0
    mov dword [rel g_lrc_custom], 0
    mov dword [rel g_lrc_source], 0
    mov ecx, eax
    mov ecx, [rsp+0x20]
    call lyrics_raw_for_index
    cmp word [rax], 0
    je .try_external
    mov rcx, rax
    mov eax, [rsp+0x20]
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    add rdx, rax
    mov edx, [rdx+32]
    call lrc_parse
    cmp dword [rel g_lrc_count], 0
    je .done
    mov dword [rel g_lrc_source], 1
    mov dword [rel g_lrc_custom], 1
    jmp .done
.try_external:
    cmp dword [rel g_settings_auto_lrc], 0
    je .done
    mov ecx, [rsp+0x20]
    call lyrics_load_external_for_track
    test eax, eax
    jnz .external_failed
    lea rcx, [rel g_lrc_wide]
    lea rdx, [rel g_lrc_external_buf]
    call lyrics_copy_wide_buffer
    mov dword [rel g_lrc_source], 2
    mov dword [rel g_lrc_custom], 1
    jmp .done
.external_failed:
    ; 外部文件缺失、超长、损坏或非法时只留下空显示，绝不写持久歌词。
    mov dword [rel g_lrc_count], 0
    mov dword [rel g_lrc_custom], 0
    mov dword [rel g_lrc_source], 0
    jmp .done
.clear:
    mov dword [rel g_lrc_loaded], -1
    mov dword [rel g_lrc_dirty], 1
    mov dword [rel g_lrc_count], 0
    mov dword [rel g_lrc_custom], 0
    mov dword [rel g_lrc_source], 0
.done:
    add rsp, 0x48
    ret

lyrics_mark_dirty:
    mov dword [rel g_lrc_loaded], -1
    mov dword [rel g_lrc_dirty], 1
    mov dword [rel g_lrc_source], 0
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

; ecx=曲目槽；使用已完整读取、解码并验证的 g_lrc_wide 替换持久槽。
; 返回 0 成功、1 参数/空/超出 4096 字节槽、2 DAT 写失败、
; 3 侧存失败且 DAT 已回滚、4 侧存失败且回滚 DAT 也失败。
lyrics_import_commit:
    push rdi
    push rsi
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    cmp ecx, [rel g_track_count]
    jae .bad
    cmp ecx, MAX_TRACKS
    jae .bad
    lea rcx, [rel g_lrc_wide]
    call [__imp_lstrlenW]
    test eax, eax
    jle .bad
    cmp eax, (LYRIC_RAW_BYTES/2)-1
    ja .bad
    mov [rsp+0x24], eax
    mov ecx, [rsp+0x20]
    call lyrics_raw_for_index
    mov [rsp+0x28], rax
    lea rdi, [rel g_lrc_import_header_backup]
    lea rsi, [rel g_lyrics_buf]
    mov ecx, 2
    cld
    rep movsq
    lea rdi, [rel g_lrc_import_backup]
    mov rsi, [rsp+0x28]
    mov ecx, LYRIC_RAW_BYTES/8
    cld
    rep movsq
    mov rdi, [rsp+0x28]
    xor eax, eax
    mov ecx, LYRIC_RAW_BYTES/8
    rep stosq
    mov rdi, [rsp+0x28]
    lea rsi, [rel g_lrc_wide]
    mov ecx, [rsp+0x24]
    inc ecx
    rep movsw
    call lyrics_cache_invalidate
    call lyrics_save_core
    test eax, eax
    jz .dat_failed
    mov eax, [rel g_lyrics_identity_save_status]
    cmp eax, LYRICS_IDS_SAVE_ACTIVE
    je .success
    cmp eax, LYRICS_IDS_SAVE_BARRIER
    je .success
    ; 普通歌词编辑仍把侧存视为补充索引；手工导入则必须在返回成功前
    ; 证明摘要已更新（或按既有契约写成明确屏障）。
    mov rcx, [rsp+0x28]
    call lyrics_import_restore_record
    call lyrics_build_path
    test eax, eax
    jz .rollback_failed
    lea rcx, [rel g_lyrics_path]
    lea rdx, [rel g_lyrics_buf]
    mov r8d, LYRIC_TOTAL_BYTES
    call write_file_atomic
    test eax, eax
    jz .rollback_failed
    mov eax, 3
    jmp .done
.dat_failed:
    mov rcx, [rsp+0x28]
    call lyrics_import_restore_record
    mov eax, 2
    jmp .done
.rollback_failed:
    mov eax, 4
    jmp .done
.success:
    xor eax, eax
    jmp .done
.bad:
    call lyrics_cache_invalidate
    mov eax, 1
.done:
    add rsp, 0x38
    pop rsi
    pop rdi
    ret

lyrics_import_restore_record:
    push rdi
    push rsi
    sub rsp, 8
    mov rdi, rcx
    lea rsi, [rel g_lrc_import_backup]
    mov ecx, LYRIC_RAW_BYTES/8
    cld
    rep movsq
    mov rax, [rel g_lrc_import_header_backup]
    mov [rel g_lyrics_buf], rax
    mov rax, [rel g_lrc_import_header_backup+8]
    mov [rel g_lyrics_buf+8], rax
    call lyrics_cache_invalidate
    add rsp, 8
    pop rsi
    pop rdi
    ret

; ecx=曲目槽。持久槽非空时优先；持久为空时重新读取并验证同名 LRC。
; 成功后 g_lrc_export_buf 为带 UT BOM 的完整内容，g_lrc_export_len 为字节数。
; 返回 0 成功、1 无歌词、2 外部缺失/损坏/非法、3 UT 输出容量失败。
lyrics_export_build:
    push rbp
    push r14
    push r15
    push rdi
    push rsi
    sub rsp, 0x40
    mov [rsp+0x20], ecx
    mov dword [rel g_lrc_export_len], 0
    cmp ecx, [rel g_track_count]
    jae .no_lyrics
    cmp ecx, MAX_TRACKS
    jae .no_lyrics
    call lyrics_raw_for_index
    cmp word [rax], 0
    je .external
    ; 用成熟 UT 转换器同步完成代理项配对验证。
    mov rcx, rax
    mov edx, LYRIC_RAW_BYTES
    lea r8, [rel g_lrc_wide]
    mov r9d, 1
    mov r10d, LRC_WIDE_CAPACITY
    call tag_utf16_to_wide
    test eax, eax
    jnz .external_invalid
    jmp .encode
.external:
    mov eax, [rsp+0x20]
    cmp eax, [rel g_current]
    jne .no_lyrics
    cmp eax, [rel g_lrc_loaded]
    jne .no_lyrics
    cmp dword [rel g_lrc_dirty], 0
    jne .no_lyrics
    cmp dword [rel g_lrc_source], 2
    jne .no_lyrics
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    mov rdx, [rdx+rax+64]
    test rdx, rdx
    jz .no_lyrics
    lea rcx, [rel g_lrc_cache_path]
    call [__imp_lstrcmpiW]
    test eax, eax
    jnz .no_lyrics
    lea rcx, [rel g_lrc_external_buf]
    lea rdx, [rel g_lrc_wide]
    call lyrics_copy_wide_buffer
.encode:
    lea rcx, [rel g_lrc_wide]
    cmp word [rcx], 0
    je .no_lyrics
    call [__imp_lstrlenW]
    test eax, eax
    jle .no_lyrics
    mov [rsp+0x24], eax
    lea rdx, [rel g_lrc_export_buf]
    mov byte [rdx], 0xEF
    mov byte [rdx+1], 0xBB
    mov byte [rdx+2], 0xBF
    lea r14, [rdx+3]
    xor ebp, ebp
    mov r15d, LRC_WIDE_CAPACITY*3
    lea rdi, [rel g_lrc_wide]
    mov esi, [rsp+0x24]
    shl esi, 1
    call m3u_append_utf16_as_utf8
    test eax, eax
    jnz .capacity
    lea eax, [ebp+3]
    mov [rel g_lrc_export_len], eax
    xor eax, eax
    jmp .done
.capacity:
    mov eax, 3
    jmp .done
.external_invalid:
    mov eax, 2
    jmp .done
.no_lyrics:
    mov eax, 1
.done:
    add rsp, 0x40
    pop rsi
    pop rdi
    pop r15
    pop r14
    pop rbp
    ret

; 内部显示包装：rcx=消息，rdx=标题，r8d=MessageBox 标志。
lyrics_ui_message:
    sub rsp, 0x28
    mov [rsp+0x20], r8d
    mov r8, rdx
    mov rdx, rcx
    xor ecx, ecx
    mov r9d, [rsp+0x20]
    call [__imp_MessageBoxW]
    add rsp, 0x28
    ret

; 手工导入入口。确认前已完成读取、转换、语法检查和 lrc_parse；取消或
; 任一失败均不替换旧持久槽。
lyrics_ui_import_ctx:
    push rdi
    sub rsp, 0x30
    mov eax, [rel g_ctx_track]
    mov [rsp+0x20], eax
    cmp eax, [rel g_track_count]
    jae .done
    lea rdi, [rel g_lrc_dialog_path]
    xor eax, eax
    mov ecx, MEDIA_PATH_CAPACITY_CHARS/4
    cld
    rep stosq
    lea rdi, [rel g_lrc_ofn]
    xor eax, eax
    mov ecx, DIALOG_OFN_BYTES/8
    rep stosq
    mov dword [rel g_lrc_ofn+0], 152
    mov rax, [rel g_hwnd]
    mov [rel g_lrc_ofn+8], rax
    mov rax, [rel g_hInst]
    mov [rel g_lrc_ofn+16], rax
    lea rax, [rel s_lrc_filter]
    mov [rel g_lrc_ofn+24], rax
    ; LRC 导入优先定位在当前曲目所在目录；无有效父目录时回退到应用数据目录。
    mov eax, [rsp+0x20]
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    mov rcx, [rdx+rax+64]
    lea rdx, [rel g_lrc_initial_dir]
    call dialog_defaults_parent_dir
    test eax, eax
    jnz .initial_dir_ready
    lea rcx, [rel g_lrc_initial_dir]
    lea rdx, [rel g_app_data_dir]
    mov r8d, MEDIA_PATH_CAPACITY_CHARS
    call [__imp_lstrcpynW]
.initial_dir_ready:
    lea rax, [rel g_lrc_initial_dir]
    mov [rel g_lrc_ofn+DIALOG_OFN_INITIAL_DIR], rax
    lea rax, [rel g_lrc_dialog_path]
    mov [rel g_lrc_ofn+DIALOG_OFN_FILE], rax
    mov dword [rel g_lrc_ofn+DIALOG_OFN_MAX_FILE], MEDIA_PATH_CAPACITY_CHARS
    lea rax, [rel s_lrc_open_title]
    mov [rel g_lrc_ofn+DIALOG_OFN_TITLE], rax
    mov dword [rel g_lrc_ofn+DIALOG_OFN_FLAGS], 0x0008180C
    lea rcx, [rel g_lrc_ofn]
    call [__imp_GetOpenFileNameW]
    test eax, eax
    jz .done
    lea rcx, [rel g_lrc_dialog_path]
    call lyrics_read_lrc_file
    test eax, eax
    jnz .read_failed
    mov eax, [rsp+0x20]
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    mov edx, [rdx+rax+32]
    lea rcx, [rel g_lrc_wide]
    call lyrics_validate_lrc
    test eax, eax
    jz .invalid
    lea rcx, [rel g_lrc_wide]
    call [__imp_lstrlenW]
    test eax, eax
    jle .invalid
    cmp eax, (LYRIC_RAW_BYTES/2)-1
    ja .too_long_persist
    ; 用一条明确的确认覆盖旧持久歌词；默认按钮为“否”。
    xor ecx, ecx
    lea rdx, [rel s_lrc_confirm_import]
    lea r8, [rel s_lrc_import_title]
    mov r9d, 0x124
    call [__imp_MessageBoxW]
    cmp eax, 6
    jne .cancelled
    mov ecx, [rsp+0x20]
    call lyrics_import_commit
    test eax, eax
    jnz .commit_failed
    call lyrics_cache_invalidate
    lea rcx, [rel s_lrc_import_ok]
    lea rdx, [rel s_lrc_import_title]
    xor r8d, r8d
    call lyrics_ui_message
    jmp .done
.cancelled:
    call lyrics_cache_invalidate
    jmp .done
.read_failed:
    ; 1 缺失/打开失败，2 I/O/短读，3 超长，4 非法编码，5 空。
    cmp eax, 3
    je .too_large
    cmp eax, 4
    je .bad_encoding
    cmp eax, 5
    je .empty
    lea rcx, [rel s_lrc_err_io]
    jmp .show_error
.too_large:
    lea rcx, [rel s_lrc_err_large]
    jmp .show_error
.bad_encoding:
    lea rcx, [rel s_lrc_err_encoding]
    jmp .show_error
.empty:
    lea rcx, [rel s_lrc_err_empty]
    jmp .show_error
.invalid:
    call lyrics_cache_invalidate
    lea rcx, [rel s_lrc_err_invalid]
    jmp .show_error
.too_long_persist:
    call lyrics_cache_invalidate
    lea rcx, [rel s_lrc_err_persist]
    jmp .show_error
.commit_failed:
    cmp eax, 3
    je .side_failed
    cmp eax, 4
    je .rollback
    lea rcx, [rel s_lrc_err_save]
    jmp .show_error
.side_failed:
    lea rcx, [rel s_lrc_err_side]
    jmp .show_error
.rollback:
    lea rcx, [rel s_lrc_err_rollback]
.show_error:
    lea rdx, [rel s_lrc_import_title]
    xor r8d, r8d
    call lyrics_ui_message
.done:
    add rsp, 0x30
    pop rdi
    ret

; 导出当前曲目选择：持久优先，持久为空则外部同名 LRC。完整 UT BOM
; 内容先构造成功，再打开保存框；建议名使用唯一安全名，空歌词不创建文件。
lyrics_ui_export_ctx:
    push rdi
    sub rsp, 0x30
    mov eax, [rel g_ctx_track]
    mov [rsp+0x20], eax
    cmp eax, [rel g_track_count]
    jae .done
    mov ecx, eax
    call lyrics_export_build
    test eax, eax
    jnz .build_failed
    ; 另存建议名基于当前曲目安全基名并带唯一后缀；只写对话框缓冲。
    mov eax, [rsp+0x20]
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    mov rcx, [rdx+rax+64]
    lea rdx, [rel g_lrc_dialog_path]
    call dialog_defaults_lrc_save_name
    test eax, eax
    jz .done
    lea rdi, [rel g_lrc_ofn]
    xor eax, eax
    mov ecx, DIALOG_OFN_BYTES/8
    cld
    rep stosq
    mov dword [rel g_lrc_ofn+0], 152
    mov rax, [rel g_hwnd]
    mov [rel g_lrc_ofn+8], rax
    mov rax, [rel g_hInst]
    mov [rel g_lrc_ofn+16], rax
    lea rax, [rel s_lrc_filter]
    mov [rel g_lrc_ofn+24], rax
    lea rax, [rel g_app_data_dir]
    mov [rel g_lrc_ofn+DIALOG_OFN_INITIAL_DIR], rax
    lea rax, [rel g_lrc_dialog_path]
    mov [rel g_lrc_ofn+DIALOG_OFN_FILE], rax
    mov dword [rel g_lrc_ofn+DIALOG_OFN_MAX_FILE], MEDIA_PATH_CAPACITY_CHARS
    lea rax, [rel s_lrc_save_title]
    mov [rel g_lrc_ofn+DIALOG_OFN_TITLE], rax
    mov dword [rel g_lrc_ofn+DIALOG_OFN_FLAGS], 0x0008080A
    lea rax, [rel s_lrc_default_ext]
    mov [rel g_lrc_ofn+DIALOG_OFN_DEFAULT_EXT], rax
    lea rcx, [rel g_lrc_ofn]
    call [__imp_GetSaveFileNameW]
    test eax, eax
    jz .cancelled
    lea rcx, [rel g_lrc_dialog_path]
    lea rdx, [rel g_lrc_export_buf]
    mov r8d, [rel g_lrc_export_len]
    call write_file_atomic
    test eax, eax
    jz .write_failed
    call lyrics_cache_invalidate
    lea rcx, [rel s_lrc_export_ok]
    lea rdx, [rel s_lrc_export_title]
    xor r8d, r8d
    call lyrics_ui_message
    jmp .done
.build_failed:
    mov [rsp+0x24], eax
    call lyrics_cache_invalidate
    mov eax, [rsp+0x24]
    cmp eax, 1
    je .empty
    cmp eax, 2
    je .invalid
    lea rcx, [rel s_lrc_err_encode]
    jmp .show_error
.empty:
    lea rcx, [rel s_lrc_err_no_export]
    jmp .show_error
.invalid:
    lea rcx, [rel s_lrc_err_bad_external]
    jmp .show_error
.write_failed:
    call lyrics_cache_invalidate
    lea rcx, [rel s_lrc_err_export_write]
.show_error:
    lea rdx, [rel s_lrc_export_title]
    xor r8d, r8d
    call lyrics_ui_message
    jmp .done
.cancelled:
    call lyrics_cache_invalidate
.done:
    add rsp, 0x30
    pop rdi
    ret
