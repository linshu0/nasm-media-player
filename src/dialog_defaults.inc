; ============================================================
; D8：LRC/M3U 公共文件对话框的稳定初始目录与安全另存名。
; 这些辅助函数只构造内存中的建议值，不创建、删除或改写目标文件。
; ============================================================

; x64 OPENFILENAMEW 布局。每次公共对话框均从零初始化 152 字节，再显式写入
; 字段；lpstrInitialDir 在偏移 80，不占用标题(88)、Flags(96)或默认扩展名(104)。
DIALOG_OFN_BYTES              equ 152
DIALOG_OFN_HWND               equ 8
DIALOG_OFN_HINSTANCE          equ 16
DIALOG_OFN_FILTER             equ 24
DIALOG_OFN_FILE               equ 48
DIALOG_OFN_MAX_FILE           equ 56
DIALOG_OFN_INITIAL_DIR        equ 80
DIALOG_OFN_TITLE              equ 88
DIALOG_OFN_FLAGS              equ 96
DIALOG_OFN_DEFAULT_EXT        equ 104

DIALOG_SAFE_BASE_CHARS        equ 80
DIALOG_SAFE_NAME_CHARS        equ 128
DIALOG_NAME_SERIAL_BITS       equ 16

section .bss
align 4
g_dialog_name_serial          resd 1

section .data
s_dialog_default_lyrics:      dw 'l','y','r','i','c','s',0
s_dialog_default_playlist:    dw 'p','l','a','y','l','i','s','t',0
s_dialog_ext_lrc:             dw '.','l','r','c',0
s_dialog_ext_m3u8:            dw '.','m','3','u','8',0

section .text

; rcx=目标，eax=0..99；写入固定两位十进制并返回下一位置。
dialog_defaults_emit_2:
    mov r9d, eax
    mov eax, r9d
    xor edx, edx
    mov r8d, 10
    div r8d
    add al, '0'
    mov [rcx], al
    mov eax, edx
    add al, '0'
    mov [rcx+1], al
    lea rax, [rcx+2]
    ret

; rcx=源 UT、edx=源长度、r8=目标、r9d=目标内容容量（不含 NUL）。
; 返回 eax=写入的 UT 码元数。非法 UT 或空跨度返回 0。保留合法代理对；
; Windows 文件名非法字符替换为 '_'，首尾空格/点裁去，只做长度截断。
dialog_defaults_sanitize_span:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    sub rsp, 0x30
    mov r12, rcx
    mov r13d, edx
    mov rbx, r8
    mov dword [rsp+0x20], r9d
    test rcx, rcx
    jz .empty
    test r8, r8
    jz .empty
    test edx, edx
    jz .empty
    cmp r9d, 0
    jle .empty
    mov r8d, edx
    call media_utf16_validate_span
    test eax, eax
    jnz .empty
    xor esi, esi                         ; 源索引
    xor edi, edi                         ; 输出码元数
.copy:
    cmp esi, r13d
    jae .trim
    movzx eax, word [r12+rsi*2]
    ; 首部空格与点不进入文件名。
    test edi, edi
    jnz .not_leading
    cmp eax, ' '
    je .skip_one
    cmp eax, '.'
    je .skip_one
.not_leading:
    ; 文件名非法字符及控制字符均替换为下划线。
    cmp eax, 0x20
    jb .replace
    cmp eax, '<'
    je .replace
    cmp eax, '>'
    je .replace
    cmp eax, ':'
    je .replace
    cmp eax, '"'
    je .replace
    cmp eax, '/'
    je .replace
    cmp eax, '\'
    je .replace
    cmp eax, '|'
    je .replace
    cmp eax, '?'
    je .replace
    cmp eax, '*'
    je .replace
    jmp .ready_char
.replace:
    mov eax, '_'
.ready_char:
    ; 不在代理对中间截断；若这一对放不下，整对都舍弃。
    cmp eax, 0xD800
    jb .single
    cmp eax, 0xDBFF
    ja .single
    mov edx, [rsp+0x20]
    sub edx, edi
    cmp edx, 2
    jl .trim
    mov [rbx+rdi*2], ax
    movzx eax, word [r12+rsi*2+2]
    mov [rbx+rdi*2+2], ax
    add edi, 2
    add esi, 2
    jmp .copy
.single:
    cmp edi, [rsp+0x20]
    jae .trim
    mov [rbx+rdi*2], ax
    inc edi
.skip_one:
    inc esi
    jmp .copy
.trim:
    ; Windows 会吞掉尾部空格和点；在设计阶段主动裁去。
.trim_tail:
    test edi, edi
    jz .terminate
    movzx eax, word [rbx+rdi*2-2]
    cmp eax, ' '
    je .drop_tail
    cmp eax, '.'
    jne .terminate
.drop_tail:
    dec edi
    jmp .trim_tail
.terminate:
    mov word [rbx+rdi*2], 0
    mov eax, edi
    jmp .done
.empty:
    test rbx, rbx
    jz .no_zero
    mov word [rbx], 0
.no_zero:
    xor eax, eax
.done:
    add rsp, 0x30
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=完整曲目路径、rdx=安全基名目标；eax=1 表示得到非空基名。
; 只取最后一个路径分量并去掉其扩展名，不访问文件系统。
dialog_defaults_track_base:
    push rbx
    push r12
    push r13
    sub rsp, 0x40
    mov r12, rcx
    mov r13, rdx
    test rcx, rcx
    jz .fail
    test rdx, rdx
    jz .fail
    mov edx, MEDIA_PATH_MAX_CONTENT_CHARS
    lea r8, [rsp+0x30]
    call media_utf16_measure_bounded
    cmp eax, MEDIA_TEXT_OK
    jne .fail
    mov ebx, [rsp+0x30]                  ; 源长度
    xor ecx, ecx                         ; 起点
    mov edx, -1                          ; 末扩展名点
    xor eax, eax
.scan:
    cmp eax, ebx
    jae .scan_done
    movzx r8d, word [r12+rax*2]
    cmp r8d, '\'
    je .separator
    cmp r8d, '/'
    je .separator
    cmp r8d, '.'
    jne .next
    mov edx, eax
    jmp .next
.separator:
    lea ecx, [eax+1]
    mov edx, -1
.next:
    inc eax
    jmp .scan
.scan_done:
    mov eax, ebx                         ; 结束位置（不含）
    test edx, edx
    js .span_ready
    cmp edx, ecx
    jle .span_ready
    mov eax, edx
.span_ready:
    sub eax, ecx
    lea rcx, [r12+rcx*2]
    mov edx, eax
    mov r8, r13
    mov r9d, DIALOG_SAFE_BASE_CHARS
    call dialog_defaults_sanitize_span
    test eax, eax
    jz .fail
    mov eax, 1
    jmp .done
.fail:
    xor eax, eax
.done:
    add rsp, 0x40
    pop r13
    pop r12
    pop rbx
    ret

; rcx=歌单名、rdx=安全基名目标；歌单名中的路径符号按非法字符处理。
dialog_defaults_playlist_base:
    push rbx
    sub rsp, 0x30
    mov rbx, rdx
    test rcx, rcx
    jz .fail
    test rdx, rdx
    jz .fail
    mov [rsp+0x28], rcx
    mov edx, 63                          ; 既有歌单名槽为 64 WCHAR（63+终止符）
    lea r8, [rsp+0x20]
    call media_utf16_measure_bounded
    test eax, eax
    jnz .fail
    mov edx, [rsp+0x20]
    mov rcx, [rsp+0x28]
    mov r8, rbx
    mov r9d, DIALOG_SAFE_BASE_CHARS
    call dialog_defaults_sanitize_span
    test eax, eax
    jz .fail
    mov eax, 1
    jmp .done
.fail:
    test rbx, rbx
    jz .done
    mov word [rbx], 0
    xor eax, eax
.done:
    add rsp, 0x30
    pop rbx
    ret

; rcx=已有安全基名、rdx=固定扩展名；追加本地时间、tick、PID 和进程内序号。
; 返回 eax=1。调用目标固定为 MEDIA_PATH_CAPACITY_CHARS WCHAR 的对话框缓冲。
dialog_defaults_append_unique:
    push rbx
    push r12
    sub rsp, 0x58
    mov rbx, rcx
    mov r12, rdx
    xor edx, edx
.find_end:
    cmp edx, DIALOG_SAFE_BASE_CHARS
    jae .have_end
    cmp word [rbx+rdx*2], 0
    je .have_end
    inc edx
    jmp .find_end
.have_end:
    lea rbx, [rbx+rdx*2]
    mov word [rbx], '_'
    add rbx, 2
    lea rcx, [rsp+0x30]
    call [__imp_GetLocalTime]
    ; yyyy（年份拆成两个两位段）。
    movzx eax, word [rsp+0x30]           ; wYear
    xor edx, edx
    mov r8d, 100
    div r8d
    mov dword [rsp+0x48], edx
    mov rcx, rbx
    call dialog_defaults_emit_2
    mov rbx, rax
    mov ecx, [rsp+0x48]
    mov eax, ecx
    mov rcx, rbx
    call dialog_defaults_emit_2
    mov rbx, rax
    mov word [rbx], '-'
    add rbx, 2
    movzx eax, word [rsp+0x38]           ; wMonth
    mov rcx, rbx
    call dialog_defaults_emit_2
    mov rbx, rax
    movzx eax, word [rsp+0x3A]           ; wDay
    mov rcx, rbx
    call dialog_defaults_emit_2
    mov rbx, rax
    mov word [rbx], '-'
    add rbx, 2
    movzx eax, word [rsp+0x40]           ; wHour
    mov rcx, rbx
    call dialog_defaults_emit_2
    mov rbx, rax
    movzx eax, word [rsp+0x42]           ; wMinute
    mov rcx, rbx
    call dialog_defaults_emit_2
    mov rbx, rax
    movzx eax, word [rsp+0x44]           ; wSecond
    mov rcx, rbx
    call dialog_defaults_emit_2
    mov rbx, rax
    mov word [rbx], '-'
    add rbx, 2
    ; 单调 tick 的低 32 位提供跨进程/跨秒重开差异。
    call [__imp_GetTickCount64]
    mov r10d, eax
    mov ecx, 8
.tick_hex:
    rol r10d, 4
    mov eax, r10d
    and eax, 15
    cmp eax, 10
    jb .tick_digit
    add eax, 'A'-10
    jmp .tick_store
.tick_digit:
    add eax, '0'
.tick_store:
    mov [rbx], al
    add rbx, 2
    dec ecx
    jnz .tick_hex
    mov word [rbx], '-'
    add rbx, 2
    ; PID 补足跨进程同日/同 tick 时的名称空间。
    call [__imp_GetCurrentProcessId]
    mov r10d, eax
    mov ecx, 8
.pid_hex:
    rol r10d, 4
    mov eax, r10d
    and eax, 15
    cmp eax, 10
    jb .pid_digit
    add eax, 'A'-10
    jmp .pid_store
.pid_digit:
    add eax, '0'
.pid_store:
    mov [rbx], al
    add rbx, 2
    dec ecx
    jnz .pid_hex
    mov word [rbx], '-'
    add rbx, 2
    inc dword [rel g_dialog_name_serial]
    mov eax, [rel g_dialog_name_serial]
    mov r10d, eax
    mov ecx, DIALOG_NAME_SERIAL_BITS/4
.serial_hex:
    rol r10d, 4
    mov eax, r10d
    and eax, 15
    cmp eax, 10
    jb .serial_digit
    add eax, 'A'-10
    jmp .serial_store
.serial_digit:
    add eax, '0'
.serial_store:
    mov [rbx], al
    add rbx, 2
    dec ecx
    jnz .serial_hex
.append_ext:
    movzx eax, word [r12]
    test eax, eax
    jz .terminate
    mov [rbx], ax
    add r12, 2
    add rbx, 2
    jmp .append_ext
.terminate:
    mov word [rbx], 0
    mov eax, 1
    add rsp, 0x58
    pop r12
    pop rbx
    ret

; rcx=当前曲目路径、rdx=另存名目标。失败时也给出 lyrics_<唯一后缀>.lrc。
dialog_defaults_lrc_save_name:
    push rbx
    push r12
    sub rsp, 0xD8
    mov r12, rcx
    mov rbx, rdx
    lea rdx, [rsp+0x20]
    mov rcx, r12
    call dialog_defaults_track_base
    test eax, eax
    jnz .base_ready
    lea rcx, [rsp+0x20]
    lea rdx, [rel s_dialog_default_lyrics]
    mov r8d, DIALOG_SAFE_BASE_CHARS+1
    call [__imp_lstrcpynW]
.base_ready:
    lea rcx, [rsp+0x20]
    mov rdx, rbx
    lea r8, [rel s_dialog_ext_lrc]
    call dialog_defaults_append_unique_with_ext
    add rsp, 0xD8
    pop r12
    pop rbx
    ret

; M3U 导出名：歌单安全基名 + 唯一后缀 + .m3u8。
dialog_defaults_m3u_save_name:
    push rbx
    push r12
    sub rsp, 0xD8
    mov r12, rcx
    mov rbx, rdx
    lea rdx, [rsp+0x20]
    mov rcx, r12
    call dialog_defaults_playlist_base
    test eax, eax
    jnz .base_ready
    lea rcx, [rsp+0x20]
    lea rdx, [rel s_dialog_default_playlist]
    mov r8d, DIALOG_SAFE_BASE_CHARS+1
    call [__imp_lstrcpynW]
.base_ready:
    lea rcx, [rsp+0x20]
    mov rdx, rbx
    lea r8, [rel s_dialog_ext_m3u8]
    call dialog_defaults_append_unique_with_ext
    add rsp, 0xD8
    pop r12
    pop rbx
    ret

; 公共入口：rcx=安全基名、rdx=名目标、r8=扩展名。
dialog_defaults_append_unique_with_ext:
    push rbx
    sub rsp, 0x30
    mov rbx, rdx
    mov [rsp+0x20], r8
    mov rdx, rcx
    mov rcx, rbx
    mov r8d, MEDIA_PATH_CAPACITY_CHARS
    call [__imp_lstrcpynW]
    mov rcx, rbx
    mov rdx, [rsp+0x20]
    call dialog_defaults_append_unique
    add rsp, 0x30
    pop rbx
    ret

; rcx=曲目完整路径、rdx=父目录目标；保留末分隔符，支持盘符根和 UNC。
; eax=1 表示得到非空父目录。无路径分隔符时返回 0，由调用者回退应用目录。
dialog_defaults_parent_dir:
    push rbx
    push r12
    push r13
    sub rsp, 0x30
    mov r12, rcx
    mov r13, rdx
    test rcx, rcx
    jz .fail
    test rdx, rdx
    jz .fail
    mov edx, MEDIA_PATH_MAX_CONTENT_CHARS
    lea r8, [rsp+0x20]
    call media_utf16_measure_bounded
    test eax, eax
    jnz .fail
    mov ebx, [rsp+0x20]
    xor ecx, ecx
    mov edx, -1
.scan:
    cmp ecx, ebx
    jae .scan_done
    movzx eax, word [r12+rcx*2]
    cmp eax, '\'
    je .separator
    cmp eax, '/'
    jne .next
.separator:
    lea edx, [ecx+1]                    ; 包含分隔符
.next:
    inc ecx
    jmp .scan
.scan_done:
    test edx, edx
    jle .fail
    xor ecx, ecx
.copy:
    cmp ecx, edx
    jae .terminate
    mov ax, [r12+rcx*2]
    mov [r13+rcx*2], ax
    inc ecx
    jmp .copy
.terminate:
    mov word [r13+rcx*2], 0
    mov eax, 1
    jmp .done
.fail:
    test r13, r13
    jz .no_zero
    mov word [r13], 0
.no_zero:
    xor eax, eax
.done:
    add rsp, 0x30
    pop r13
    pop r12
    pop rbx
    ret
