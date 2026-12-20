bits 64
default rel

; FEAT-09 真实文件、无窗口集成夹具。运行器准备 cases/ 下的 M3U 与媒体文件，
; 本程序只调用核心 API，不创建窗口、不调用 MessageBox。退出码即首个失败阶段。

extern m3u_feat09_import, m3u_feat09_export
extern m3u_feat09_import_selected, m3u_feat09_export_selected
extern g_m3u_feat09_added, g_m3u_feat09_duplicates, g_m3u_feat09_missing
extern g_tracks, g_track_count, g_view, g_path_buf
extern g_user_playlist_count, g_user_playlist_counts, g_user_playlist_tracks
extern playlists_flush
extern __imp_ExitProcess, __imp_GetCurrentDirectoryW
extern __imp_lstrcpyW, __imp_lstrcatW, __imp_lstrlenW

global Feat09Entry

%define MAX_USER_PLAYLISTS 8
%define VIEW_USER_BASE 8
%define MAX_TRACKS 256
%define TRACK_SIZE 72

%macro EXPECT_EAX 2
    cmp eax, %2
    je %%ok
    mov ecx, %1
    call [__imp_ExitProcess]
%%ok:
%endmacro

%macro EXPECT_DWORD 3
    cmp dword [rel %2], %3
    je %%ok
    mov ecx, %1
    call [__imp_ExitProcess]
%%ok:
%endmacro

section .data
s_data_dir: dw 'd','a','t','a','\',0
s_missing_dir: dw 'n','o','_','s','u','c','h','_','d','i','r','\',0
s_cases_prefix: dw '\','c','a','s','e','s','\','m','e','d','i','a','\','t',0
s_title: dw 'S','o','n','g',0
s_title_zh:
    dw 'A','l','p','h','a',' ',0x4E2D,0x6587,0

s_basic:   dw 'c','a','s','e','s','\','b','a','s','i','c','.','m','3','u','8',0
s_missing: dw 'c','a','s','e','s','\','m','i','s','s','i','n','g','.','m','3','u',0
s_unknown: dw 'c','a','s','e','s','\','u','n','k','n','o','w','n','.','m','3','u','8',0
s_one63:   dw 'c','a','s','e','s','\','o','n','e','6','3','.','m','3','u','8',0
s_one64:   dw 'c','a','s','e','s','\','o','n','e','6','4','.','m','3','u','8',0
s_wrong:   dw 'c','a','s','e','s','\','w','r','o','n','g','.','t','x','t',0
s_export:  dw 'c','a','s','e','s','\','e','x','p','o','r','t','e','d','.','m','3','u','8',0
s_protect: dw 'c','a','s','e','s','\','p','r','o','t','e','c','t','e','d','.','m','3','u','8',0
s_blocked: dw 'c','a','s','e','s','\','b','l','o','c','k','e','d','.','m','3','u','8',0
s_playlist_file: dw 'd','a','t','a','\','p','l','a','y','l','i','s','t','s','.','d','a','t',0

section .bss
align 16
path_prefix: resb 520*2
path_pool:   resb 65*520*2

section .text

clear_playlists:
    push rdi
    lea rdi, [rel g_user_playlist_counts]
    xor eax, eax
    mov ecx, MAX_USER_PLAYLISTS
    cld
    rep stosd
    lea rdi, [rel g_user_playlist_tracks]
    mov ecx, MAX_USER_PLAYLISTS*64/2
    rep stosq
    mov dword [rel g_user_playlist_count], 0
    pop rdi
    ret

initialize_library:
    push rbx
    sub rsp, 0x20
    mov ecx, 520
    lea rdx, [rel path_prefix]
    call [__imp_GetCurrentDirectoryW]
    test eax, eax
    jz .fatal
    lea rcx, [rel path_prefix]
    lea rdx, [rel s_cases_prefix]
    call [__imp_lstrcatW]
    xor ebx, ebx
.loop:
    imul eax, ebx, 1040
    lea r10, [rel path_pool]
    add r10, rax
    mov [rsp+0x20], r10
    mov rcx, r10
    lea rdx, [rel path_prefix]
    call [__imp_lstrcpyW]
    mov rcx, [rsp+0x20]
    call [__imp_lstrlenW]
    mov r10, [rsp+0x20]
    lea r11, [r10+rax*2]
    mov eax, ebx
    xor edx, edx
    mov ecx, 10
    div ecx
    add al, '0'
    add dl, '0'
    mov [r11+0], al
    mov [r11+2], dl
    mov word [r11+4], '.'
    mov word [r11+6], 'w'
    mov word [r11+8], 'a'
    mov word [r11+10], 'v'
    mov word [r11+12], 0

    imul eax, ebx, TRACK_SIZE
    lea r10, [rel g_tracks]
    add r10, rax
    lea r11, [rel s_title]
    test ebx, ebx
    jnz .title_ready
    lea r11, [rel s_title_zh]
.title_ready:
    mov [r10+0], r11
    mov r11, [rsp+0x20]
    mov [r10+64], r11
    lea eax, [ebx+7]
    mov [r10+32], eax
    inc ebx
    cmp ebx, 65
    jl .loop
    mov dword [rel g_track_count], 65
    add rsp, 0x20
    pop rbx
    ret
.fatal:
    mov ecx, 1
    call [__imp_ExitProcess]

; ============================================================
Feat09Entry:
    sub rsp, 0x48
    call initialize_library
    call clear_playlists
    lea rcx, [rel g_path_buf]
    lea rdx, [rel s_data_dir]
    call [__imp_lstrcpyW]
    ; 11：BOM/CRLF/LF/UTF-8 中文 EXTINF、相对、绝对、相对 .. 与重复项。
    mov dword [rel g_user_playlist_count], 1
    xor ecx, ecx
    lea rdx, [rel s_basic]
    call m3u_feat09_import
    test eax, eax
    jz .basic_ok
    add eax, 30
    mov ecx, eax
    call [__imp_ExitProcess]
.basic_ok:
    EXPECT_DWORD 32, g_user_playlist_counts, 2
    EXPECT_DWORD 33, g_user_playlist_tracks, 0
    EXPECT_DWORD 34, g_user_playlist_tracks+4, 1
    EXPECT_DWORD 35, g_m3u_feat09_added, 2
    EXPECT_DWORD 36, g_m3u_feat09_duplicates, 1

    ; 12：缺失媒体必须报错且整单不改。
    xor ecx, ecx
    lea rdx, [rel s_missing]
    call m3u_feat09_import
    EXPECT_EAX 12, 9
    EXPECT_DWORD 12, g_user_playlist_counts, 2
    EXPECT_DWORD 12, g_m3u_feat09_missing, 1

    ; 13：文件存在但媒体库没有记录也不能静默忽略。
    xor ecx, ecx
    lea rdx, [rel s_unknown]
    call m3u_feat09_import
    EXPECT_EAX 13, 10
    EXPECT_DWORD 13, g_user_playlist_counts, 2

    ; 14：越界槽、未选中当前歌单、错误扩展名。
    mov ecx, 8
    lea rdx, [rel s_basic]
    call m3u_feat09_import
    EXPECT_EAX 14, 2
    mov dword [rel g_view], 0
    lea rcx, [rel s_basic]
    call m3u_feat09_import_selected
    EXPECT_EAX 14, 2
    lea rcx, [rel s_export]
    call m3u_feat09_export_selected
    EXPECT_EAX 14, 2
    mov dword [rel g_user_playlist_count], 2
    xor ecx, ecx
    lea rdx, [rel s_wrong]
    call m3u_feat09_import
    EXPECT_EAX 14, 3

    ; 15/16：导出当前歌单；再导入另一个空歌单完成真实文件 roundtrip。
    xor ecx, ecx
    lea rdx, [rel s_export]
    call m3u_feat09_export
    EXPECT_EAX 15, 0
    mov ecx, 1
    lea rdx, [rel s_export]
    call m3u_feat09_import
    EXPECT_EAX 16, 0
    EXPECT_DWORD 16, g_user_playlist_counts+4, 2
    EXPECT_DWORD 16, g_m3u_feat09_added, 2
    EXPECT_DWORD 16, g_user_playlist_tracks+256, 0
    EXPECT_DWORD 16, g_user_playlist_tracks+260, 1

    ; 17：再次导入同一文件时全部按目标歌单去重，不增长且不写盘。
    mov ecx, 1
    lea rdx, [rel s_export]
    call m3u_feat09_import
    EXPECT_EAX 17, 0
    EXPECT_DWORD 17, g_user_playlist_counts+4, 2
    EXPECT_DWORD 17, g_m3u_feat09_added, 0
    EXPECT_DWORD 17, g_m3u_feat09_duplicates, 2

    ; 18/19/20：63→64 接受，65 容量整单拒绝，满单重复仍安全去重。
    call clear_playlists
    mov dword [rel g_user_playlist_count], 1
    mov dword [rel g_user_playlist_counts], 63
    xor ecx, ecx
    lea rdx, [rel g_user_playlist_tracks]
.fill63:
    mov [rdx+rcx*4], ecx
    inc ecx
    cmp ecx, 63
    jl .fill63
    xor ecx, ecx
    lea rdx, [rel s_one63]
    call m3u_feat09_import
    EXPECT_EAX 18, 0
    EXPECT_DWORD 18, g_user_playlist_counts, 64
    EXPECT_DWORD 18, g_user_playlist_tracks+252, 63
    xor ecx, ecx
    lea rdx, [rel s_one64]
    call m3u_feat09_import
    EXPECT_EAX 19, 11
    EXPECT_DWORD 19, g_user_playlist_counts, 64
    EXPECT_DWORD 19, g_user_playlist_tracks+252, 63
    xor ecx, ecx
    lea rdx, [rel s_basic]
    call m3u_feat09_import
    EXPECT_EAX 20, 0
    EXPECT_DWORD 20, g_user_playlist_counts, 64
    EXPECT_DWORD 20, g_m3u_feat09_added, 0
    EXPECT_DWORD 20, g_m3u_feat09_duplicates, 3

    ; 21：空歌单导出与越界导出均明确拒绝。
    call clear_playlists
    mov dword [rel g_user_playlist_count], 1
    mov ecx, 1
    lea rdx, [rel s_export]
    call m3u_feat09_export
    EXPECT_EAX 21, 2
    xor ecx, ecx
    lea rdx, [rel s_export]
    call m3u_feat09_export
    EXPECT_EAX 21, 12

    ; 22：旧 playlists.dat 已成功写成 0 首；下一次目标目录不存在使写失败，
    ; 内存歌单必须回滚且原目录中的旧文件保持原样。
    call playlists_flush
    EXPECT_EAX 221, 1
    lea rcx, [rel g_path_buf]
    lea rdx, [rel s_missing_dir]
    call [__imp_lstrcpyW]
    call playlists_flush
    test eax, eax
    jz .missing_dir_confirmed
    mov ecx, 222
    call [__imp_ExitProcess]
.missing_dir_confirmed:
    xor ecx, ecx
    lea rdx, [rel s_basic]
    call m3u_feat09_import
    cmp eax, 14
    je .playlist_write_failed
    add eax, 220
    mov ecx, eax
    call [__imp_ExitProcess]
.playlist_write_failed:
    EXPECT_DWORD 224, g_user_playlist_counts, 0
    EXPECT_DWORD 225, g_user_playlist_tracks, 0
    lea rcx, [rel g_path_buf]
    lea rdx, [rel s_data_dir]
    call [__imp_lstrcpyW]

    ; 23：目标是一个已有目录，临时文件写入后替换目录必失败；目录内哨兵保留。
    mov dword [rel g_user_playlist_count], 1
    mov dword [rel g_user_playlist_counts], 2
    mov dword [rel g_user_playlist_tracks], 0
    mov dword [rel g_user_playlist_tracks+4], 1
    xor ecx, ecx
    lea rdx, [rel s_blocked]
    call m3u_feat09_export
    EXPECT_EAX 23, 14

    xor ecx, ecx
    call [__imp_ExitProcess]
