; ============================================================
;  M3U/M3U8 接入层（无弹窗核心 API + 歌单菜单入口）
;
; m3u_playlist_import(ecx=歌单槽, rdx=UT M3U 路径) -> M3U_PLAYLIST_*
; m3u_playlist_export(ecx=歌单槽, rdx=UT 目标路径) -> M3U_PLAYLIST_*
; m3u_playlist_import_selected(rcx=UT M3U 路径)
; m3u_playlist_export_selected(rcx=UT 目标路径)
;
; 导入只向已有歌单追加。先解析并验证全部条目：媒体必须真实存在且已经属于
; 现有媒体库；用现有 find_track_by_path（路径或 FileId）复用原槽，不新增曲库
; 或稳定身份。重复槽在整个目标歌单中去重，任何缺失/未知条目都整单拒绝。
; 候选超过 64 首也整单拒绝，绝不截断。提交使用 playlists_flush 原子写，失败
; 恢复原内存歌单。导出只读歌单，先完整序列化，再原子替换指定目标。
; 主歌单写成功后，稳定 ID 侧存失败返回独立警告，不撤销已保存的主文件。
;
; 无窗口调用者只调用上述 API，绝不触发 MessageBox。菜单包装器在独立函数中。
; ============================================================

%define M3U_PLAYLIST_OK                 0
%define M3U_PLAYLIST_ERR_ARGUMENT       1
%define M3U_PLAYLIST_ERR_PLAYLIST       2
%define M3U_PLAYLIST_ERR_EXTENSION      3
%define M3U_PLAYLIST_ERR_PATH           4
%define M3U_PLAYLIST_ERR_IO             5
%define M3U_PLAYLIST_ERR_TOO_LARGE      6
%define M3U_PLAYLIST_ERR_PARSE          7
%define M3U_PLAYLIST_ERR_RESOLVE        8
%define M3U_PLAYLIST_ERR_MISSING_FILE   9
%define M3U_PLAYLIST_ERR_UNKNOWN_TRACK 10
%define M3U_PLAYLIST_ERR_CAPACITY      11
%define M3U_PLAYLIST_ERR_EMPTY         12
%define M3U_PLAYLIST_ERR_SERIALIZE     13
%define M3U_PLAYLIST_ERR_WRITE         14
%define M3U_PLAYLIST_WARN_IDENTITY_SAVE 15

%define M3U_PLAYLIST_INPUT_MAX 1048576
%define M3U_PLAYLIST_DOC_BYTES 2097152
%define M3U_PLAYLIST_OUT_BYTES 524288

global m3u_playlist_import, m3u_playlist_export
global m3u_playlist_import_selected, m3u_playlist_export_selected
global m3u_playlist_ui_import_ctx, m3u_playlist_ui_export_ctx
global m3u_playlist_ui_import_selected, m3u_playlist_ui_export_selected
global g_m3u_playlist_last_status, g_m3u_playlist_last_core_status
global g_m3u_playlist_added, g_m3u_playlist_duplicates
global g_m3u_playlist_missing, g_m3u_playlist_untracked

; 供隔离集成夹具直接布置既有歌单/媒体库；不改变生产行为。
global g_tracks, g_track_count, g_user_playlist_count
global g_user_playlist_counts, g_user_playlist_tracks
global g_user_playlist_names, g_path_buf, g_view

section .bss
align 8
g_m3u_playlist_last_status       resd 1
g_m3u_playlist_last_core_status  resd 1
g_m3u_playlist_added             resd 1
g_m3u_playlist_duplicates        resd 1
g_m3u_playlist_missing           resd 1
g_m3u_playlist_untracked         resd 1

g_m3u_input_path     resb MEDIA_PATH_CAPACITY_CHARS*2
g_m3u_directory      resb MEDIA_PATH_CAPACITY_CHARS*2
g_m3u_entry_path     resb MEDIA_PATH_CAPACITY_CHARS*2
g_m3u_join_path      resb MEDIA_PATH_CAPACITY_CHARS*2
g_m3u_resolved_path  resb MEDIA_PATH_CAPACITY_CHARS*2
g_m3u_write_path     resb MEDIA_PATH_CAPACITY_CHARS*2
g_m3u_candidate      resd 64
g_m3u_old_tracks     resd 64
g_m3u_duration_chars resw 16
g_m3u_dialog_path    resb MEDIA_PATH_CAPACITY_CHARS*2
g_m3u_message        resb 512

alignb 16
g_m3u_input_buf      resb M3U_PLAYLIST_INPUT_MAX
alignb 16
g_m3u_doc            resb M3U_PLAYLIST_DOC_BYTES
alignb 16
g_m3u_out_buf        resb M3U_PLAYLIST_OUT_BYTES
g_m3u_ofn            resb 152

section .data
s_m3u_ext_m3u:
    dw '.', 'm', '3', 'u', 0
s_m3u_ext_m3u8:
    dw '.', 'm', '3', 'u', '8', 0
s_m3u_filter:
    dw 'M','3','U',' ','(','*','.','m','3','u',')',0
    dw '*','.','m','3','u',0
    dw 'M','3','U','8',' ','(','*','.','m','3','u','8',')',0
    dw '*','.','m','3','u','8',0
    dw 'A','l','l',' ','f','i','l','e','s',' ','(','*','.','*',')',0
    dw '*','.','*',0,0
s_m3u_open_title:
    dw 'I','m','p','o','r','t',' ','M','3','U','/', 'M','3','U','8',0
s_m3u_save_title:
    dw 'E','x','p','o','r','t',' ','M','3','U','8',0
s_m3u_default_ext:
    dw 'm','3','u','8',0
s_m3u_menu_import:
    dw 0x5BFC,0x5165,0x0020,'M','3','U','/','M','3','U','8',0x0020,0x5230,0x6B64,0x6B4C,0x5355,0
s_m3u_menu_export:
    dw 0x5BFC,0x51FA,0x6B64,0x6B4C,0x5355,0x4E3A,0x0020,'M','3','U','8',0

; 中文界面文案。
s_m3u_import_ok:
    dw 0x5BFC,0x5165,0x5B8C,0x6210,0xFF1A,0x65B0,0x589E,0x0020,'%','u',' ',0x9996,0xFF0C,0x91CD,0x590D,0x8DF3,0x8FC7,0x0020,'%','u',' ',0x9996,0x3002,0
s_m3u_export_ok:
    dw 0x5BFC,0x51FA,0x5B8C,0x6210,0x3002,0
s_m3u_err_bad_arg:
    dw 0x8C03,0x7528,0x53C2,0x6570,0x6216,0x8DEF,0x5F84,0x65E0,0x6548,0xFF0C,0x64CD,0x4F5C,0x5DF2,0x53D6,0x6D88,0x3002,0
s_m3u_err_no_playlist:
    dw 0x8BF7,0x5148,0x9009,0x4E2D,0x4E00,0x4E2A,0x5DF2,0x6709,0x7528,0x6237,0x6B4C,0x5355,0x3002,0
s_m3u_err_extension:
    dw 0x8BF7,0x9009,0x62E9,0x0020,'.','m','3','u',' ',0x6216,0x0020,'.','m','3','u','8',' ',0x6587,0x4EF6,0x3002,0
s_m3u_err_parse:
    dw 0x65E0,0x6CD5,0x89E3,0x6790,0x8BE5,0x0020,'M','3','U',0x6587,0x4EF6,0xFF1B,0x8BF7,0x68C0,0x67E5,0x0020,'U','T','F','-','8',' ',0x7F16,0x7801,0x548C,0x884C,0x683C,0x5F0F,0x3002,0
s_m3u_err_missing:
    dw 0x5BFC,0x5165,0x5DF2,0x62D2,0x7EDD,0xFF1A,0x6587,0x4EF6,0x4E2D,0x6709,0x4E0D,0x5B58,0x5728,0x6216,0x65E0,0x6CD5,0x8BBF,0x95EE,0x7684,0x5A92,0x4F53,0xFF0C,0x539F,0x6B4C,0x5355,0x672A,0x6539,0x53D8,0x3002,0
s_m3u_err_unknown:
    dw 0x5BFC,0x5165,0x5DF2,0x62D2,0x7EDD,0xFF1A,0x6709,0x5A92,0x4F53,0x5C1A,0x672A,0x5BFC,0x5165,0x5F53,0x524D,0x5A92,0x4F53,0x5E93,0xFF0C,0x8BF7,0x5148,0x624B,0x52A8,0x5BFC,0x5165,0xFF0C,0x539F,0x6B4C,0x5355,0x672A,0x6539,0x53D8,0x3002,0
s_m3u_err_capacity:
    dw 0x5BFC,0x5165,0x5DF2,0x62D2,0x7EDD,0xFF1A,0x7ED3,0x679C,0x5C06,0x8D85,0x8FC7,0x6BCF,0x6B4C,0x5355,0x0020,'6','4',' ',0x9996,0xFF0C,0x539F,0x6B4C,0x5355,0x672A,0x6539,0x53D8,0x3002,0
s_m3u_err_write:
    dw 0x5199,0x5165,0x5931,0x8D25,0xFF0C,0x539F,0x6587,0x4EF6,0x548C,0x5DF2,0x6709,0x6570,0x636E,0x672A,0x6539,0x53D8,0x3002,0
s_m3u_err_generic:
    dw 0x64CD,0x4F5C,0x5931,0x8D25,0xFF0C,0x539F,0x6570,0x636E,0x672A,0x6539,0x53D8,0x3002,0
s_m3u_warn_identity_save:
    dw 0x6B4C,0x5355,0x5DF2,0x5BFC,0x5165,0x5E76,0x4FDD,0x5B58,0xFF0C,0x4F46,0x7A33,0x5B9A,'I','D',0x4FA7,0x5B58,0x5199,0x5165,0x5931,0x8D25,0xFF1B,0x91CD,0x542F,0x540E,0x53EF,0x80FD,0x6309,0x65E7,0x987A,0x5E8F,0x56DE,0x9000,0xFF0C,0x8BF7,0x7A0D,0x540E,0x91CD,0x8BD5,0x4FDD,0x5B58,0x3002,0

section .text

; 单次 GetFullPathNameW；只用于调用者明确给出的 M3U/导出路径。
; rcx=输入 UT 路径, rdx=520 字符目标；eax=1 成功。
m3u_canonicalize_explicit:
    sub rsp, 0x28
    mov [rsp+0x20], rdx
    test rcx, rcx
    jz .fail
    test rdx, rdx
    jz .fail
    mov r8, rdx
    xor r9d, r9d
    mov edx, MEDIA_PATH_CAPACITY_CHARS
    call [__imp_GetFullPathNameW]
    test eax, eax
    jz .fail
    cmp eax, MEDIA_PATH_CAPACITY_CHARS
    jae .fail
    mov rdx, [rsp+0x20]
    mov word [rdx+rax*2], 0
    mov eax, 1
    add rsp, 0x28
    ret
.fail:
    mov rdx, [rsp+0x20]
    test rdx, rdx
    jz .done
    mov word [rdx], 0
.done:
    xor eax, eax
    add rsp, 0x28
    ret

; 仅接受 .m3u/.m3u8（ASCII 不区分大小写）。
m3u_path_has_m3u_extension:
    sub rsp, 0x28
    test rcx, rcx
    jz .no
    mov [rsp+0x20], rcx
    call [__imp_lstrlenW]
    mov rcx, [rsp+0x20]
    cmp eax, 5
    jb .maybe_m3u
    movzx edx, word [rcx+rax*2-10]
    cmp dx, '.'
    jne .maybe_m3u
    movzx edx, word [rcx+rax*2-8]
    or dx, 0x20
    cmp dx, 'm'
    jne .maybe_m3u
    movzx edx, word [rcx+rax*2-6]
    cmp dx, '3'
    jne .maybe_m3u
    movzx edx, word [rcx+rax*2-4]
    or dx, 0x20
    cmp dx, 'u'
    jne .maybe_m3u
    movzx edx, word [rcx+rax*2-2]
    cmp dx, '8'
    je .yes
.maybe_m3u:
    cmp eax, 4
    jb .no
    movzx edx, word [rcx+rax*2-8]
    cmp dx, '.'
    jne .no
    movzx edx, word [rcx+rax*2-6]
    or dx, 0x20
    cmp dx, 'm'
    jne .no
    movzx edx, word [rcx+rax*2-4]
    cmp dx, '3'
    jne .no
    movzx edx, word [rcx+rax*2-2]
    or dx, 0x20
    cmp dx, 'u'
    je .yes
    jmp .no
.yes:
    mov eax, 1
    add rsp, 0x28
    ret
.no:
    xor eax, eax
    add rsp, 0x28
    ret

; 从 core 的未终止 UTLE 区间复制到有界、带 NUL 的临时路径。
; rcx=目标, edx=字符容量, r8=源, r9d=字节数；eax=1 成功。
m3u_copy_range:
    push rdi
    push rsi
    test rcx, rcx
    jz .fail
    test edx, edx
    jz .fail
    test r8, r8
    jz .fail
    test r9d, r9d
    jz .fail
    test r9b, 1
    jnz .fail
    mov eax, r9d
    add rax, 2
    mov r10d, edx
    shl r10, 1
    cmp rax, r10
    ja .fail
    mov rdi, rcx
    mov rsi, r8
    mov ecx, r9d
    shr ecx, 1
    cld
    rep movsw
    mov word [rdi], 0
    mov eax, 1
    pop rsi
    pop rdi
    ret
.fail:
    test rcx, rcx
    jz .done
    test edx, edx
    jz .done
    mov word [rcx], 0
.done:
    xor eax, eax
    pop rsi
    pop rdi
    ret

; rcx=已规范化的 M3U 文件路径, rdx=目标；取得包含末尾分隔符的目录。
m3u_derive_directory:
    sub rsp, 0x38
    mov [rsp+0x20], rdx
    mov [rsp+0x28], rcx
    test rcx, rcx
    jz .fail
    test rdx, rdx
    jz .fail
    call [__imp_lstrlenW]
    test eax, eax
    jz .fail
    cmp eax, MEDIA_PATH_CAPACITY_CHARS-1
    ja .fail
    mov [rsp+0x30], eax
    xor r8d, r8d
.copy:
    mov r9, [rsp+0x28]
    mov ax, [r9+r8*2]
    mov r9, [rsp+0x20]
    mov [r9+r8*2], ax
    inc r8d
    cmp r8d, [rsp+0x30]
    jb .copy
    mov rdx, [rsp+0x20]
    mov eax, [rsp+0x30]
    mov word [rdx+rax*2], 0
    lea rcx, [rdx+rax*2]
.scan:
    cmp rcx, rdx
    jbe .fail
    sub rcx, 2
    mov ax, [rcx]
    cmp ax, '\'
    je .found
    cmp ax, '/'
    jne .scan
.found:
    add rcx, 2
    mov word [rcx], 0
    mov eax, 1
    add rsp, 0x38
    ret
.fail:
    mov rdx, [rsp+0x20]
    test rdx, rdx
    jz .done
    mov word [rdx], 0
.done:
    xor eax, eax
    add rsp, 0x38
    ret

; rcx=含末尾分隔符的规范目录, rdx=绝对/相对条目, r8=规范绝对路径目标。
; 相对条目只与 rcx 拼接；绝不把未解析相对路径直接交给进程当前目录。
m3u_resolve_media_path:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    xor esi, esi
    xor edi, edi
    xor ebx, ebx
    test rcx, rcx
    jz .fail
    test rdx, rdx
    jz .fail
    test r8, r8
    jz .fail
    mov rsi, r8
    mov rdi, rcx
    mov rbx, rdx
    mov rcx, rdx
    call [__imp_lstrlenW]
    test eax, eax
    jz .fail
    mov [rsp+0x20], eax
    movzx eax, word [rbx]
    cmp ax, '\'
    je .rooted
    cmp ax, '/'
    je .rooted
    movzx eax, word [rbx+2]
    cmp ax, ':'
    jne .relative
    cmp dword [rsp+0x20], 3
    jb .fail
    movzx eax, word [rbx+4]
    cmp ax, '\'
    je .absolute
    cmp ax, '/'
    je .absolute
    jmp .fail                         ; C:foo 是驱动相对路径，拒绝
.rooted:
    movzx eax, word [rbx+2]
    cmp ax, '\'
    je .absolute                     ; UNC 或扩展根路径
    cmp ax, '/'
    je .absolute
    mov ax, [rdi]
    mov word [rel g_m3u_join_path], ax
    mov word [rel g_m3u_join_path+2], ':'
    mov word [rel g_m3u_join_path+4], 0
    lea rcx, [rel g_m3u_join_path]
    mov rdx, rbx
    call path_append
    test eax, eax
    jz .fail
    lea rdx, [rel g_m3u_join_path]
    jmp .canonicalize
.relative:
    lea rcx, [rel g_m3u_join_path]
    mov rdx, rdi
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_m3u_join_path]
    mov rdx, rbx
    call path_append
    test eax, eax
    jz .fail
    lea rdx, [rel g_m3u_join_path]
    jmp .canonicalize
.absolute:
    mov rdx, rbx
.canonicalize:
    mov rcx, rdx
    mov edx, MEDIA_PATH_CAPACITY_CHARS
    mov r8, rsi
    xor r9d, r9d
    call [__imp_GetFullPathNameW]
    test eax, eax
    jz .fail
    cmp eax, MEDIA_PATH_CAPACITY_CHARS
    jae .fail
    mov word [rsi+rax*2], 0
    mov eax, 1
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret
.fail:
    test rsi, rsi
    jz .failed
    mov word [rsi], 0
.failed:
    xor eax, eax
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; 已存在、可查询属性且不是目录的常规路径返回 1。
m3u_existing_media_file:
    sub rsp, 0x28
    call [__imp_GetFileAttributesW]
    cmp eax, -1
    je .fail
    test eax, 0x10
    jnz .fail
    mov eax, 1
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

; 把以 NUL 结尾的 UT 字串追加到 g_m3u_doc 数据区（不写终止符）。
; rcx=字串, edx=允许的最大字节数；eax=0 成功，r8d=offset，r9d=bytes。
m3u_doc_append_wstr:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov [rsp+0x20], rdx
    mov rbx, rcx
    test rcx, rcx
    jz .bad
    call [__imp_lstrlenW]
    mov ecx, eax
    shl rcx, 1
    cmp ecx, [rsp+0x20]
    ja .bad
    test ecx, ecx
    jz .empty
    mov eax, [rel g_m3u_doc+16]
    mov edx, eax
    add rdx, rcx
    mov r8d, [rel g_m3u_doc+24]
    cmp rdx, r8
    ja .bad
    mov r8d, eax
    mov r9d, ecx
    lea rdi, [rel g_m3u_doc]
    add rdi, r8
    mov rsi, rbx
    shr ecx, 1
    cld
    rep movsw
    mov eax, r8d
    add eax, r9d
    mov [rel g_m3u_doc+16], eax
    xor eax, eax
    jmp .done
.empty:
    xor r8d, r8d
    xor r9d, r9d
    xor eax, eax
    jmp .done
.bad:
    mov eax, 1
    xor r8d, r8d
    xor r9d, r9d
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; ecx=无符号 32 位数，rdx=至少 24 字节目标；写 UT 十进制与 NUL。
m3u_format_uint32:
    mov r8, rdx
    lea r9, [r8+24]
    mov word [r9], 0
    mov eax, ecx
    mov ecx, 10
.digits:
    xor edx, edx
    div ecx
    add dl, '0'
    sub r9, 2
    mov [r9], dx
    test eax, eax
    jnz .digits
.copy:
    mov ax, [r9]
    test ax, ax
    jz .done
    mov [r8], ax
    add r8, 2
    add r9, 2
    jmp .copy
.done:
    mov word [r8], 0
    ret

; ============================================================
; 无窗口生产者 API：导入到明确歌单槽
; ============================================================
m3u_playlist_import:
    push rbx
    push rbp
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x88
    mov r12d, ecx
    mov rbp, rdx
    mov dword [rel g_m3u_playlist_last_status], 0
    mov dword [rel g_m3u_playlist_last_core_status], 0
    mov dword [rel g_m3u_playlist_added], 0
    mov dword [rel g_m3u_playlist_duplicates], 0
    mov dword [rel g_m3u_playlist_missing], 0
    mov dword [rel g_m3u_playlist_untracked], 0
    test rbp, rbp
    jz .bad_argument
    cmp r12d, [rel g_user_playlist_count]
    jae .bad_playlist
    cmp r12d, MAX_USER_PLAYLISTS
    jae .bad_playlist
    mov eax, r12d
    lea rdx, [rel g_user_playlist_counts]
    cmp dword [rdx+rax*4], 64
    ja .bad_playlist

    mov rcx, rbp
    lea rdx, [rel g_m3u_input_path]
    call m3u_canonicalize_explicit
    test eax, eax
    jz .path_error
    lea rcx, [rel g_m3u_input_path]
    call m3u_path_has_m3u_extension
    test eax, eax
    jz .bad_extension
    lea rcx, [rel g_m3u_input_path]
    lea rdx, [rel g_m3u_directory]
    call m3u_derive_directory
    test eax, eax
    jz .resolve_error

    ; 只打开这个明确路径，顺序读；固定上界避免把任意大文件读入进程。
    lea rcx, [rel g_m3u_input_path]
    mov edx, 0x80000000
    mov r8d, 1
    xor r9d, r9d
    mov qword [rsp+0x20], 3
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    mov rbx, rax
    cmp rax, -1
    je .io_error
    ; [rsp+0x40] 是空闲的 8 字节本地槽。完整检查 64 位长度；负数会因无符号
    ; 比较落在超限分支，只有 [1,M3U_PLAYLIST_INPUT_MAX] 才可转换为读取长度。
    mov rcx, rbx
    lea rdx, [rsp+0x40]
    call [__imp_GetFileSizeEx]
    test eax, eax
    jz .close_io
    mov rax, [rsp+0x40]
    test rax, rax
    jz .close_empty
    cmp rax, M3U_PLAYLIST_INPUT_MAX
    ja .close_large
    mov [rsp+0x78], eax
    mov rcx, rbx
    lea rdx, [rel g_m3u_input_buf]
    mov r8d, eax
    lea r9, [rsp+0x80]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    mov [rsp+0x84], eax
    mov rcx, rbx
    call [__imp_CloseHandle]
    cmp dword [rsp+0x84], 0
    je .io_error
    mov eax, [rsp+0x80]
    cmp eax, [rsp+0x78]
    jne .io_error
    lea rcx, [rel g_m3u_input_buf]
    mov edx, [rsp+0x78]
    lea r8, [rel g_m3u_doc]
    mov r9d, M3U_PLAYLIST_DOC_BYTES
    call m3u_core_parse
    mov [rel g_m3u_playlist_last_core_status], eax
    test eax, eax
    jnz .parse_error
    cmp dword [rel g_m3u_doc+8], 0
    je .empty_error

    ; 候选先复制目标歌单全部现有项；校验阶段从不修改生产歌单数组。
    xor r14d, r14d
    mov eax, r12d
    shl eax, 8
    lea r10, [rel g_user_playlist_tracks]
    add r10, rax
    mov eax, r12d
    lea r11, [rel g_user_playlist_counts]
    mov ecx, [r11+rax*4]
.copy_existing:
    cmp r14d, ecx
    jge .entries_start
    mov eax, [r10+r14*4]
    lea r11, [rel g_m3u_candidate]
    mov [r11+r14*4], eax
    inc r14d
    jmp .copy_existing

.entries_start:
    xor r13d, r13d
.entry_loop:
    cmp r13d, [rel g_m3u_doc+8]
    jge .entries_done
    mov eax, r13d
    shl eax, 5
    lea rbx, [rel g_m3u_doc+M3U_HEADER_SIZE]
    add rbx, rax
    mov r8d, [rbx+0]
    mov r9d, [rbx+4]
    lea r10, [rel g_m3u_doc]
    add r10, r8
    mov r8, r10
    lea rcx, [rel g_m3u_entry_path]
    mov edx, MEDIA_PATH_CAPACITY_CHARS
    call m3u_copy_range
    test eax, eax
    jz .resolve_error
    lea rcx, [rel g_m3u_directory]
    lea rdx, [rel g_m3u_entry_path]
    lea r8, [rel g_m3u_resolved_path]
    call m3u_resolve_media_path
    test eax, eax
    jz .resolve_error
    lea rcx, [rel g_m3u_resolved_path]
    call m3u_existing_media_file
    test eax, eax
    jnz .file_exists
    inc dword [rel g_m3u_playlist_missing]
    mov eax, M3U_PLAYLIST_ERR_MISSING_FILE
    jmp .return
.file_exists:
    lea rcx, [rel g_m3u_resolved_path]
    call find_track_by_path
    cmp eax, -1
    jne .track_found
    inc dword [rel g_m3u_playlist_untracked]
    mov eax, M3U_PLAYLIST_ERR_UNKNOWN_TRACK
    jmp .return
.track_found:
    mov ebx, eax
    xor edx, edx
.dedupe_loop:
    cmp edx, r14d
    jge .append_candidate
    lea r10, [rel g_m3u_candidate]
    cmp [r10+rdx*4], ebx
    je .duplicate
    inc edx
    jmp .dedupe_loop
.duplicate:
    inc dword [rel g_m3u_playlist_duplicates]
    jmp .next_entry
.append_candidate:
    cmp r14d, 64
    jae .capacity_error
    lea r10, [rel g_m3u_candidate]
    mov [r10+r14*4], ebx
    inc r14d
.next_entry:
    inc r13d
    jmp .entry_loop

.entries_done:
    mov eax, r12d
    lea r10, [rel g_user_playlist_counts]
    mov ecx, [r10+rax*4]
    mov r15d, r14d
    sub r15d, ecx
    mov [rel g_m3u_playlist_added], r15d
    test r15d, r15d
    jz .success
    mov [rsp+0x60], ecx             ; 目标歌单原计数

    ; 保存目标歌单前像，再提交候选。写失败时恢复整个固定槽。
    mov eax, r12d
    shl eax, 8
    lea rbx, [rel g_user_playlist_tracks]
    add rbx, rax
    lea rsi, [rbx]
    lea rdi, [rel g_m3u_old_tracks]
    mov ecx, 64
    cld
    rep movsd
    lea rsi, [rel g_m3u_candidate]
    mov rdi, rbx
    mov ecx, r14d
    rep movsd
    mov eax, r12d
    lea r10, [rel g_user_playlist_counts]
    mov [r10+rax*4], r14d
    call playlists_flush
    test eax, eax
    jnz .persisted
    lea rsi, [rel g_m3u_old_tracks]
    mov rdi, rbx
    mov ecx, 64
    rep movsd
    mov eax, r12d
    lea r10, [rel g_user_playlist_counts]
    mov ecx, [rsp+0x60]
    mov [r10+rax*4], ecx
    mov eax, M3U_PLAYLIST_ERR_WRITE
    jmp .return
.persisted:
    mov dword [rel g_playlist_identity_dirty], 1
    lea rcx, [rel g_playlists_buf]
    mov edx, [rel g_playlists_save_bytes]
    call playlist_identity_save
    test eax, eax
    jnz .identity_saved
    ; 主歌单已提交，侧存失败不回滚、不取消身份变更；保持 dirty 供后续重试。
    mov dword [rel g_playlist_identity_dirty], 1
    mov dword [rsp+0x68], M3U_PLAYLIST_WARN_IDENTITY_SAVE
    jmp .refresh_playlist
.identity_saved:
    mov dword [rsp+0x68], M3U_PLAYLIST_OK
.refresh_playlist:
    mov eax, r12d
    add eax, VIEW_USER_BASE
    cmp eax, [rel g_view]
    jne .just_redraw
    call rebuild_view
    call layout_update
.just_redraw:
    call invalidate_window
    mov eax, [rsp+0x68]
    jmp .return
.success:
    xor eax, eax
    jmp .return

.close_empty:
    mov rcx, rbx
    call [__imp_CloseHandle]
    jmp .empty_error
.close_large:
    mov rcx, rbx
    call [__imp_CloseHandle]
    mov eax, M3U_PLAYLIST_ERR_TOO_LARGE
    jmp .return
.close_io:
    mov rcx, rbx
    call [__imp_CloseHandle]
.io_error:
    mov eax, M3U_PLAYLIST_ERR_IO
    jmp .return

.bad_argument:
    mov eax, M3U_PLAYLIST_ERR_ARGUMENT
    jmp .return
.path_error:
    mov eax, M3U_PLAYLIST_ERR_PATH
    jmp .return
.bad_playlist:
    mov eax, M3U_PLAYLIST_ERR_PLAYLIST
    jmp .return
.bad_extension:
    mov eax, M3U_PLAYLIST_ERR_EXTENSION
    jmp .return
.parse_error:
    mov eax, M3U_PLAYLIST_ERR_PARSE
    jmp .return
.empty_error:
    mov eax, M3U_PLAYLIST_ERR_EMPTY
    jmp .return
.resolve_error:
    mov eax, M3U_PLAYLIST_ERR_RESOLVE
    jmp .return
.capacity_error:
    mov eax, M3U_PLAYLIST_ERR_CAPACITY
.return:
    mov [rel g_m3u_playlist_last_status], eax
    add rsp, 0x88
    pop r15
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbp
    pop rbx
    ret

; ============================================================
; 无窗口生产者 API：把明确歌单槽导出到明确路径
; ============================================================
m3u_playlist_export:
    push rbx
    push rbp
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x68
    mov r12d, ecx
    mov rbp, rdx
    mov dword [rel g_m3u_playlist_last_status], 0
    mov dword [rel g_m3u_playlist_last_core_status], 0
    test rbp, rbp
    jz .bad_argument
    cmp r12d, [rel g_user_playlist_count]
    jae .bad_playlist
    cmp r12d, MAX_USER_PLAYLISTS
    jae .bad_playlist
    mov eax, r12d
    lea rdx, [rel g_user_playlist_counts]
    mov eax, [rdx+rax*4]
    test eax, eax
    jz .empty_playlist
    cmp eax, 64
    ja .bad_playlist

    mov rcx, rbp
    lea rdx, [rel g_m3u_write_path]
    call m3u_canonicalize_explicit
    test eax, eax
    jz .bad_argument

    lea rdi, [rel g_m3u_doc]
    xor eax, eax
    mov ecx, 4
    cld
    rep stosq
    mov dword [rel g_m3u_doc+0], M3U_MAGIC
    mov dword [rel g_m3u_doc+4], M3U_OK
    mov eax, r12d
    lea rdx, [rel g_user_playlist_counts]
    mov ecx, [rdx+rax*4]
    mov [rel g_m3u_doc+8], ecx
    mov dword [rel g_m3u_doc+12], M3U_HEADER_SIZE
    mov dword [rel g_m3u_doc+16], M3U_DATA_START
    mov dword [rel g_m3u_doc+20], M3U_VERSION
    mov dword [rel g_m3u_doc+24], M3U_PLAYLIST_DOC_BYTES
    mov dword [rel g_m3u_doc+28], 0

    xor r13d, r13d
.track_loop:
    cmp r13d, [rel g_m3u_doc+8]
    jge .serialize
    mov eax, r12d
    shl eax, 8
    lea r10, [rel g_user_playlist_tracks]
    add r10, rax
    mov ebx, [r10+r13*4]
    cmp ebx, MAX_TRACKS
    jae .bad_track
    cmp ebx, [rel g_track_count]
    jae .bad_track
    imul eax, ebx, TRACK_SIZE
    lea r15, [rel g_tracks]
    add r15, rax
    mov eax, r13d
    shl eax, 5
    lea r14, [rel g_m3u_doc+M3U_HEADER_SIZE]
    add r14, rax

    mov rcx, [r15+64]
    test rcx, rcx
    jz .path_error
    lea rdx, [rel g_m3u_resolved_path]
    call m3u_canonicalize_explicit
    test eax, eax
    jz .path_error
    lea rcx, [rel g_m3u_resolved_path]
    mov edx, M3U_MAX_LINE_BYTES*2
    call m3u_doc_append_wstr
    test eax, eax
    jnz .serialize_error
    mov [r14+0], r8d
    mov [r14+4], r9d

    mov rcx, [r15+0]
    test rcx, rcx
    jz .empty_title
    mov edx, M3U_MAX_LINE_BYTES*2
    call m3u_doc_append_wstr
    test eax, eax
    jnz .serialize_error
    mov [r14+8], r8d
    mov [r14+12], r9d
    jmp .duration
.empty_title:
    mov dword [r14+8], 0
    mov dword [r14+12], 0

.duration:
    mov ecx, [r15+32]
    lea rdx, [rel g_m3u_duration_chars]
    call m3u_format_uint32
    lea rcx, [rel g_m3u_duration_chars]
    mov edx, M3U_MAX_DURATION_BYTES*2
    call m3u_doc_append_wstr
    test eax, eax
    jnz .serialize_error
    mov [r14+16], r8d
    mov [r14+20], r9d
    mov dword [r14+24], M3U_FLAG_DURATION
    mov dword [r14+28], 0
    inc r13d
    jmp .track_loop

.serialize:
    lea rcx, [rel g_m3u_doc]
    lea rdx, [rel g_m3u_out_buf]
    mov r8d, M3U_PLAYLIST_OUT_BYTES
    call m3u_core_serialize
    test rax, rax
    jle .serialize_error_signed
    mov [rsp+0x60], eax
    lea rcx, [rel g_m3u_write_path]
    lea rdx, [rel g_m3u_out_buf]
    mov r8d, [rsp+0x60]
    call write_file_atomic
    test eax, eax
    jz .write_error
    xor eax, eax
    jmp .return

.serialize_error_signed:
    neg eax
    mov [rel g_m3u_playlist_last_core_status], eax
    jmp .serialize_error
.serialize_error:
    mov eax, M3U_PLAYLIST_ERR_SERIALIZE
    jmp .return
.path_error:
    mov eax, M3U_PLAYLIST_ERR_PATH
    jmp .return
.bad_track:
    mov eax, M3U_PLAYLIST_ERR_UNKNOWN_TRACK
    jmp .return
.write_error:
    mov eax, M3U_PLAYLIST_ERR_WRITE
    jmp .return
.empty_playlist:
    mov eax, M3U_PLAYLIST_ERR_EMPTY
    jmp .return
.bad_argument:
    mov eax, M3U_PLAYLIST_ERR_ARGUMENT
    jmp .return
.bad_playlist:
    mov eax, M3U_PLAYLIST_ERR_PLAYLIST
.return:
    mov [rel g_m3u_playlist_last_status], eax
    add rsp, 0x68
    pop r15
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbp
    pop rbx
    ret

; “当前选中歌单”包装器只在 g_view 确为用户歌单槽时调用显式 API。
m3u_playlist_import_selected:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    mov eax, [rel g_view]
    sub eax, VIEW_USER_BASE
    js .not_selected
    cmp eax, [rel g_user_playlist_count]
    jae .not_selected
    cmp eax, MAX_USER_PLAYLISTS
    jae .not_selected
    mov ecx, eax
    mov rdx, rbx
    call m3u_playlist_import
    jmp .done
.not_selected:
    mov eax, M3U_PLAYLIST_ERR_PLAYLIST
    mov [rel g_m3u_playlist_last_status], eax
.done:
    add rsp, 0x20
    pop rbx
    ret

m3u_playlist_export_selected:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    mov eax, [rel g_view]
    sub eax, VIEW_USER_BASE
    js .not_selected
    cmp eax, [rel g_user_playlist_count]
    jae .not_selected
    cmp eax, MAX_USER_PLAYLISTS
    jae .not_selected
    mov ecx, eax
    mov rdx, rbx
    call m3u_playlist_export
    jmp .done
.not_selected:
    mov eax, M3U_PLAYLIST_ERR_PLAYLIST
    mov [rel g_m3u_playlist_last_status], eax
.done:
    add rsp, 0x20
    pop rbx
    ret

; ============================================================
; 仅由菜单命令调用的交互包装器。测试只链接/调用上面的无窗口 API。
; ============================================================
m3u_playlist_ui_import_ctx:
    push rdi
    sub rsp, 0x20
    mov eax, [rel g_ctx_playlist]
    cmp eax, [rel g_user_playlist_count]
    jae .bad_playlist
    cmp eax, MAX_USER_PLAYLISTS
    jae .bad_playlist
    lea rdi, [rel g_m3u_dialog_path]
    xor eax, eax
    mov ecx, MEDIA_PATH_CAPACITY_CHARS/4
    cld
    rep stosq
    lea rdi, [rel g_m3u_ofn]
    xor eax, eax
    mov ecx, DIALOG_OFN_BYTES/8
    rep stosq
    mov dword [rel g_m3u_ofn+0], 152
    mov rax, [rel g_hwnd]
    mov [rel g_m3u_ofn+8], rax
    mov rax, [rel g_hInst]
    mov [rel g_m3u_ofn+16], rax
    lea rax, [rel s_m3u_filter]
    mov [rel g_m3u_ofn+24], rax
    lea rax, [rel g_app_data_dir]
    mov [rel g_m3u_ofn+DIALOG_OFN_INITIAL_DIR], rax
    lea rax, [rel g_m3u_dialog_path]
    mov [rel g_m3u_ofn+DIALOG_OFN_FILE], rax
    mov dword [rel g_m3u_ofn+DIALOG_OFN_MAX_FILE], MEDIA_PATH_CAPACITY_CHARS
    lea rax, [rel s_m3u_open_title]
    mov [rel g_m3u_ofn+DIALOG_OFN_TITLE], rax
    mov dword [rel g_m3u_ofn+DIALOG_OFN_FLAGS], 0x0008180C
    lea rcx, [rel g_m3u_ofn]
    call [__imp_GetOpenFileNameW]
    test eax, eax
    jz .done
    mov ecx, [rel g_ctx_playlist]
    lea rdx, [rel g_m3u_dialog_path]
    call m3u_playlist_import
    mov ecx, eax
    call m3u_playlist_ui_show_import
    jmp .done
.bad_playlist:
    lea rdx, [rel s_m3u_err_no_playlist]
    xor ecx, ecx
    lea r8, [rel s_app_name]
    xor r9d, r9d
    call [__imp_MessageBoxW]
.done:
    add rsp, 0x20
    pop rdi
    ret

; Menu-level wrappers for the File menu: use the currently selected user
; playlist view instead of relying on a prior sidebar right-click context.
m3u_playlist_ui_import_selected:
    sub rsp, 0x28
    mov eax, [rel g_view]
    sub eax, VIEW_USER_BASE
    js .bad_playlist
    cmp eax, [rel g_user_playlist_count]
    jae .bad_playlist
    cmp eax, MAX_USER_PLAYLISTS
    jae .bad_playlist
    mov [rel g_ctx_playlist], eax
    call m3u_playlist_ui_import_ctx
    jmp .done
.bad_playlist:
    mov ecx, M3U_PLAYLIST_ERR_PLAYLIST
    call m3u_playlist_ui_show_import
.done:
    add rsp, 0x28
    ret

m3u_playlist_ui_export_ctx:
    push rdi
    sub rsp, 0x20
    mov eax, [rel g_ctx_playlist]
    cmp eax, [rel g_user_playlist_count]
    jae .bad_playlist
    cmp eax, MAX_USER_PLAYLISTS
    jae .bad_playlist
    lea rdi, [rel g_m3u_dialog_path]
    xor eax, eax
    mov ecx, MEDIA_PATH_CAPACITY_CHARS/4
    cld
    rep stosq
    lea rdi, [rel g_m3u_ofn]
    xor eax, eax
    mov ecx, DIALOG_OFN_BYTES/8
    rep stosq
    mov dword [rel g_m3u_ofn+0], 152
    mov rax, [rel g_hwnd]
    mov [rel g_m3u_ofn+8], rax
    mov rax, [rel g_hInst]
    mov [rel g_m3u_ofn+16], rax
    lea rax, [rel s_m3u_filter]
    mov [rel g_m3u_ofn+24], rax
    lea rax, [rel g_app_data_dir]
    mov [rel g_m3u_ofn+DIALOG_OFN_INITIAL_DIR], rax
    lea rax, [rel g_m3u_dialog_path]
    mov [rel g_m3u_ofn+DIALOG_OFN_FILE], rax
    mov dword [rel g_m3u_ofn+DIALOG_OFN_MAX_FILE], MEDIA_PATH_CAPACITY_CHARS
    lea rax, [rel s_m3u_save_title]
    mov [rel g_m3u_ofn+DIALOG_OFN_TITLE], rax
    mov dword [rel g_m3u_ofn+DIALOG_OFN_FLAGS], 0x0008080A
    lea rax, [rel s_m3u_default_ext]
    mov [rel g_m3u_ofn+DIALOG_OFN_DEFAULT_EXT], rax
    mov eax, [rel g_ctx_playlist]
    shl eax, 7                           ; 每条歌单名槽 128 字节
    lea rcx, [rel g_user_playlist_names]
    add rcx, rax
    lea rdx, [rel g_m3u_dialog_path]
    call dialog_defaults_m3u_save_name
    test eax, eax
    jz .bad_path
    lea rcx, [rel g_m3u_ofn]
    call [__imp_GetSaveFileNameW]
    test eax, eax
    jz .done
    mov ecx, [rel g_ctx_playlist]
    lea rdx, [rel g_m3u_dialog_path]
    call m3u_playlist_export
    mov ecx, eax
    call m3u_playlist_ui_show_export
    jmp .done
.bad_playlist:
    lea rdx, [rel s_m3u_err_no_playlist]
    jmp .message
.bad_path:
    lea rdx, [rel s_m3u_err_bad_arg]
.message:
    xor ecx, ecx
    lea r8, [rel s_app_name]
    xor r9d, r9d
    call [__imp_MessageBoxW]
.done:
    add rsp, 0x20
    pop rdi
    ret

; Global File-menu wrappers: import/export the currently selected user playlist.
; They reuse the same dialogs as the sidebar right-click path and show the
; existing "select a user playlist" diagnostic when the current view is not one.
m3u_playlist_ui_export_selected:
    sub rsp, 0x28
    mov eax, [rel g_view]
    sub eax, VIEW_USER_BASE
    js .bad_playlist
    cmp eax, [rel g_user_playlist_count]
    jae .bad_playlist
    cmp eax, MAX_USER_PLAYLISTS
    jae .bad_playlist
    mov [rel g_ctx_playlist], eax
    call m3u_playlist_ui_export_ctx
    jmp .done
.bad_playlist:
    mov ecx, M3U_PLAYLIST_ERR_PLAYLIST
    call m3u_playlist_ui_show_export
.done:
    add rsp, 0x28
    ret

; ecx=核心 API 返回码；在菜单线程中格式化成功或明确失败原因。
m3u_playlist_ui_show_import:
    sub rsp, 0x38
    mov [rsp+0x28], ecx
    test ecx, ecx
    jz .success
    cmp ecx, M3U_PLAYLIST_WARN_IDENTITY_SAVE
    je .identity_warning
    jmp .error
.success:
    lea rcx, [rel g_m3u_message]
    lea rdx, [rel s_m3u_import_ok]
    mov r8d, [rel g_m3u_playlist_added]
    mov r9d, [rel g_m3u_playlist_duplicates]
    call [__imp_wsprintfW]
    lea rdx, [rel g_m3u_message]
    jmp .show
.error:
    mov eax, [rsp+0x28]
    cmp eax, M3U_PLAYLIST_ERR_PLAYLIST
    je .no_playlist
    cmp eax, M3U_PLAYLIST_ERR_EXTENSION
    je .extension
    cmp eax, M3U_PLAYLIST_ERR_PARSE
    je .parse
    cmp eax, M3U_PLAYLIST_ERR_MISSING_FILE
    je .missing
    cmp eax, M3U_PLAYLIST_ERR_UNKNOWN_TRACK
    je .unknown
    cmp eax, M3U_PLAYLIST_ERR_CAPACITY
    je .capacity
    cmp eax, M3U_PLAYLIST_ERR_WRITE
    je .write
    cmp eax, M3U_PLAYLIST_ERR_ARGUMENT
    je .bad_arg
    lea rdx, [rel s_m3u_err_generic]
    jmp .show
.no_playlist:
    lea rdx, [rel s_m3u_err_no_playlist]
    jmp .show
.extension:
    lea rdx, [rel s_m3u_err_extension]
    jmp .show
.parse:
    lea rdx, [rel s_m3u_err_parse]
    jmp .show
.missing:
    lea rdx, [rel s_m3u_err_missing]
    jmp .show
.unknown:
    lea rdx, [rel s_m3u_err_unknown]
    jmp .show
.capacity:
    lea rdx, [rel s_m3u_err_capacity]
    jmp .show
.write:
    lea rdx, [rel s_m3u_err_write]
    jmp .show
.bad_arg:
    lea rdx, [rel s_m3u_err_bad_arg]
    jmp .show
.identity_warning:
    lea rdx, [rel s_m3u_warn_identity_save]
.show:
    xor ecx, ecx
    lea r8, [rel s_app_name]
    mov r9d, 0x30
    call [__imp_MessageBoxW]
    add rsp, 0x38
    ret

m3u_playlist_ui_show_export:
    sub rsp, 0x28
    test ecx, ecx
    jnz .error
    lea rdx, [rel s_m3u_export_ok]
    jmp .show
.error:
    cmp ecx, M3U_PLAYLIST_ERR_PLAYLIST
    je .no_playlist
    cmp ecx, M3U_PLAYLIST_ERR_WRITE
    je .write
    lea rdx, [rel s_m3u_err_generic]
    jmp .show
.no_playlist:
    lea rdx, [rel s_m3u_err_no_playlist]
    jmp .show
.write:
    lea rdx, [rel s_m3u_err_write]
.show:
    xor ecx, ecx
    lea r8, [rel s_app_name]
    mov r9d, 0x30
    call [__imp_MessageBoxW]
    add rsp, 0x28
    ret
