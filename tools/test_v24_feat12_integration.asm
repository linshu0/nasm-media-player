bits 64
default rel

; FEAT-12 无窗口生产夹具：链接完整 mediaplayer.obj，只调用真实
; rebuild_view -> filter_view_by_search -> track_matches_search 与排序链。
; 不创建窗口、不调用消息框、不访问文件。

extern rebuild_view
extern g_tracks, g_track_count, g_view, g_view_count, g_view_order
extern g_sort_mode, g_sort_desc
extern g_queue_count, g_queue_order, g_history_count, g_history_order
extern g_user_playlist_count, g_user_playlist_counts, g_user_playlist_tracks
extern g_custom_count, g_custom_order
extern g_search_len, g_search_text
extern __imp_ExitProcess
extern __imp_lstrcpyW, __imp_lstrlenW

global Feat12Entry
global Feat12BenchEntry

%define MAX_TRACKS 256
%define TRACK_SIZE 72
%define MAX_USER_PLAYLISTS 8
%define VIEW_ALL 0
%define VIEW_FAV 2
%define VIEW_QUEUE 3
%define VIEW_HISTORY 4
%define VIEW_USER_BASE 8
%define BENCH_ITERATIONS 500

%macro CHECK_COUNT 2
    cmp dword [rel g_view_count], %2
    je %%ok
    mov ecx, %1
    call [__imp_ExitProcess]
%%ok:
%endmacro

%macro CHECK_DWORD 3
    cmp dword [rel %2], %3
    je %%ok
    mov ecx, %1
    call [__imp_ExitProcess]
%%ok:
%endmacro

%macro CHECK_ORDER 3
    cld
    lea rsi, [rel g_view_order]
    lea rdi, [rel %2]
    mov ecx, %3
    repe cmpsd
    je %%ok
    mov ecx, %1
    call [__imp_ExitProcess]
%%ok:
%endmacro

%macro SET_TRACK 6
    mov eax, %1
    imul eax, eax, TRACK_SIZE
    lea r10, [rel g_tracks]
    add r10, rax
    lea r11, [rel %2]
    mov [r10+0], r11
    lea r11, [rel %3]
    mov [r10+8], r11
    lea r11, [rel %4]
    mov [r10+16], r11
    lea r11, [rel %5]
    mov [r10+64], r11
    mov byte [r10+60], %6
%endmacro

section .data
align 4
empty_w: dw 0
ordinary_w: dw 'o','r','d','i','n','a','r','y',0

; 字段包含中英文、数字、符号和全角字符；规范化后应与 query 相同。
title_mixed:
    dw 'M','i','X','e','D',' ',0x4E2D,0x6587,' ',0xFF11,0xFF12,0xFF01,0
query_mixed:
    dw 'M','I','X','E','D',' ',0x4E2D,0x6587,' ',0xFF11,0xFF12,0xFF01,0
query_mixed_chars equ ($ - query_mixed) / 2 - 1

artist_fullwidth:
    dw 0x6B4C,0x624B,' ','F','u','l','l',0xFF11,0xFF12,0xFF13,0xFF01,0
query_fullwidth:
    dw 0x6B4C,0x624B,' ','F','U','L','L','1','2','3','!',0
album_alpha: dw 0x4E13,0x8F91,' ','A','l','p','h','a','_','4','2',0
query_alpha: dw 'A','L','P','H','A','_','4','2',0

path_fullwidth:
    dw 'C',':','\','M','u','s','i','c','\'
    dw 0xFF24,0xFF45,0xFF4D,0xFF4F,'\'
    dw 0xFF33,0xFF4F,0xFF4E,0xFF47,0xFF11,0xFF12,0xFF13
    dw '.',0xFF26,0xFF2C,0xFF21,0xFF23,0
query_path_folder: dw 'c',':','\','m','u','s','i','c','\','d','e','m','o','\',0
query_path_file: dw 's','o','n','g','1','2','3','.','f','l','a','c',0

fav_title: dw 0x6536,0x85CF,0x6B4C,0
queue_title: dw 'Q','u','e','u','e',' ','S','o','n','g',0
history_title: dw 'H','i','s','t','o','r','y',' ','S','o','n','g',0
playlist_title: dw 'P','l','a','y','l','i','s','t',' ','S','o','n','g',0
safe_artist: dw 'S','a','f','e',' ','A','r','t','i','s','t',0
query_safe_artist: dw 's','a','f','e',' ','a','r','t','i','s','t',0
query_aaaa: dw 'a','a','a','a',0
invalid_field: dw 0xD800,0
query_invalid: dw 'i','n','v','a','l','i','d',0
query_with_bad_surrogate: dw 'A',0xD800,0

align 2
long_field_1024: times 1024 dw 'A'
                 dw 0
boundary_field_1023: times 1023 dw 'A'
                     dw 0

; 顺序夹具。
shared_a: dw 'S','h','a','r','e','d',' ','A',0
shared_b: dw 'S','h','a','r','e','d',' ','B',0
shared_c: dw 'S','h','a','r','e','d',' ','C',0
shared_d: dw 'S','h','a','r','e','d',' ','D',0
shared_e: dw 'S','h','a','r','e','d',' ','E',0
shared_f: dw 'S','h','a','r','e','d',' ','F',0
shared_g: dw 'S','h','a','r','e','d',' ','G',0
shared_h: dw 'S','h','a','r','e','d',' ','H',0
query_shared: dw 's','h','a','r','e','d',0
query_shared_f: dw 'S','H','A','R','E','D',' ','F',0
shared_path: dw 'C',':','\','S','o','n','g','s','\','s','h','a','r','e','d','.','f','l','a','c',0

sort_zulu: dw 'Z','u','l','u',' ','M','a','t','c','h',0
sort_alpha: dw 'A','l','p','h','a',' ','M','a','t','c','h',0
sort_beta: dw 'B','e','t','a',' ','M','a','t','c','h',0
sort_other: dw 'O','t','h','e','r',0
query_match: dw 'm','a','t','c','h',0

order_all12: dd 0,1,2,3,4,5,6,7,8,9,10,11
order_all8: dd 0,1,2,3,4,5,6,7
order_fav: dd 1,4
order_queue: dd 5,1,0
order_history: dd 6,5,0
order_playlist: dd 7,4,1
order_one5: dd 5
order_match_asc: dd 1,2,0
order_match_desc: dd 0,2,1
order_all_desc: dd 0,3,2,1
order_custom_filtered: dd 2,0,1
order_custom_all: dd 2,0,1,3

bench_query: dw 'b','e','n','c','h',' ','n','e','e','d','l','e',0
bench_field:
    dw 'A','B','C','D','E','F','G','H','1','2','3','4','-'
    dw 'x','y','z',' ','p','l','a','c','e','h','o','l','d','e','r',0

section .bss
align 16
; Fixture data remains solely in mediaplayer global storage.

section .text

reset_model:
    push rdi
    cld
    lea rdi, [rel g_tracks]
    xor eax, eax
    mov ecx, MAX_TRACKS*TRACK_SIZE/8
    rep stosq
    lea rdi, [rel g_view_order]
    mov ecx, MAX_TRACKS
    rep stosd
    lea rdi, [rel g_user_playlist_counts]
    mov ecx, MAX_USER_PLAYLISTS
    rep stosd
    lea rdi, [rel g_user_playlist_tracks]
    mov ecx, MAX_USER_PLAYLISTS*256/4
    rep stosd
    lea rdi, [rel g_search_text]
    mov ecx, 64*2/8
    rep stosq
    mov dword [rel g_track_count], 0
    mov dword [rel g_view], VIEW_ALL
    mov dword [rel g_view_count], 0
    mov dword [rel g_sort_mode], 0
    mov dword [rel g_sort_desc], 0
    mov dword [rel g_queue_count], 0
    mov dword [rel g_history_count], 0
    mov dword [rel g_user_playlist_count], 0
    mov dword [rel g_custom_count], 0
    mov dword [rel g_search_len], 0
    pop rdi
    ret

set_query:
    sub rsp, 0x28
    mov [rsp+0x20], rcx
    lea rcx, [rel g_search_text]
    mov rdx, [rsp+0x20]
    call [__imp_lstrcpyW]
    lea rcx, [rel g_search_text]
    call [__imp_lstrlenW]
    mov [rel g_search_len], eax
    add rsp, 0x28
    ret

clear_query:
    mov dword [rel g_search_len], 0
    mov word [rel g_search_text], 0
    ret

init_base_model:
    sub rsp, 0x28
    call reset_model
    mov dword [rel g_track_count], 12
    SET_TRACK 0, title_mixed, ordinary_w, ordinary_w, empty_w, 0
    SET_TRACK 1, ordinary_w, artist_fullwidth, ordinary_w, empty_w, 0
    SET_TRACK 2, ordinary_w, ordinary_w, album_alpha, empty_w, 0
    SET_TRACK 3, ordinary_w, ordinary_w, ordinary_w, path_fullwidth, 0
    SET_TRACK 4, fav_title, ordinary_w, ordinary_w, empty_w, 1
    SET_TRACK 5, queue_title, ordinary_w, ordinary_w, empty_w, 0
    SET_TRACK 6, history_title, ordinary_w, ordinary_w, empty_w, 0
    SET_TRACK 7, playlist_title, ordinary_w, ordinary_w, empty_w, 0
    SET_TRACK 8, long_field_1024, empty_w, empty_w, empty_w, 0
    SET_TRACK 9, invalid_field, empty_w, empty_w, empty_w, 0
    SET_TRACK 10, invalid_field, safe_artist, empty_w, empty_w, 0
    SET_TRACK 11, boundary_field_1023, empty_w, empty_w, empty_w, 0
    add rsp, 0x28
    ret

init_view_model:
    sub rsp, 0x28
    call reset_model
    mov dword [rel g_track_count], 8
    SET_TRACK 0, shared_a, empty_w, empty_w, shared_path, 0
    SET_TRACK 1, shared_b, empty_w, empty_w, shared_path, 1
    SET_TRACK 2, shared_c, empty_w, empty_w, shared_path, 0
    SET_TRACK 3, shared_d, empty_w, empty_w, shared_path, 0
    SET_TRACK 4, shared_e, empty_w, empty_w, shared_path, 1
    SET_TRACK 5, shared_f, empty_w, empty_w, shared_path, 0
    SET_TRACK 6, shared_g, empty_w, empty_w, shared_path, 0
    SET_TRACK 7, shared_h, empty_w, empty_w, shared_path, 0

    mov dword [rel g_queue_count], 3
    mov dword [rel g_queue_order], 5
    mov dword [rel g_queue_order+4], 1
    mov dword [rel g_queue_order+8], 0
    mov dword [rel g_history_count], 3
    mov dword [rel g_history_order], 6
    mov dword [rel g_history_order+4], 5
    mov dword [rel g_history_order+8], 0
    mov dword [rel g_user_playlist_count], 1
    mov dword [rel g_user_playlist_counts], 3
    mov dword [rel g_user_playlist_tracks], 7
    mov dword [rel g_user_playlist_tracks+4], 4
    mov dword [rel g_user_playlist_tracks+8], 1
    add rsp, 0x28
    ret

init_sort_model:
    sub rsp, 0x28
    call reset_model
    mov dword [rel g_track_count], 4
    SET_TRACK 0, sort_zulu, empty_w, empty_w, empty_w, 0
    SET_TRACK 1, sort_alpha, empty_w, empty_w, empty_w, 0
    SET_TRACK 2, sort_beta, empty_w, empty_w, empty_w, 0
    SET_TRACK 3, sort_other, empty_w, empty_w, empty_w, 0
    add rsp, 0x28
    ret

set_surrogate_query:
    mov dword [rel g_search_len], 2
    mov word [rel g_search_text], 'A'
    mov word [rel g_search_text+2], 0xD800
    mov word [rel g_search_text+4], 0
    ret

set_too_long_query:
    ; 长度等于缓冲容量时生产代码必须在读取缓冲前拒绝。
    mov dword [rel g_search_len], 64
    mov word [rel g_search_text], 'A'
    mov word [rel g_search_text+2], 0
    ret

Feat12Entry:
    sub rsp, 0x28

    ; 1：混合中文/英文/数字/符号、全角与 ASCII 双向匹配。
    call init_base_model
    lea rcx, [rel query_mixed]
    call set_query
    call rebuild_view
    CHECK_COUNT 11, 1
    CHECK_DWORD 12, g_view_order, 0
    CHECK_DWORD 13, g_search_len, query_mixed_chars
    cmp word [rel g_search_text], 'M'
    je .raw_first_ok
    mov ecx, 14
    call [__imp_ExitProcess]
.raw_first_ok:
    cmp word [rel g_search_text+query_mixed_chars*2-2], 0xFF01
    je .raw_last_ok
    mov ecx, 15
    call [__imp_ExitProcess]
.raw_last_ok:

    lea rcx, [rel query_fullwidth]
    call set_query
    call rebuild_view
    CHECK_COUNT 16, 1
    CHECK_DWORD 17, g_view_order, 1
    lea rcx, [rel query_alpha]
    call set_query
    call rebuild_view
    CHECK_COUNT 18, 1
    CHECK_DWORD 19, g_view_order, 2
    lea rcx, [rel query_path_folder]
    call set_query
    call rebuild_view
    CHECK_COUNT 20, 1
    CHECK_DWORD 21, g_view_order, 3
    lea rcx, [rel query_path_file]
    call set_query
    call rebuild_view
    CHECK_COUNT 22, 1
    CHECK_DWORD 23, g_view_order, 3

    ; 2：精确容量内长字段可匹配；超容量字段与查询保守无匹配。
    lea rcx, [rel query_aaaa]
    call set_query
    call rebuild_view
    CHECK_COUNT 24, 1
    CHECK_DWORD 25, g_view_order, 11
    lea rcx, [rel query_safe_artist]
    call set_query
    call rebuild_view
    CHECK_COUNT 26, 1
    CHECK_DWORD 27, g_view_order, 10
    call set_surrogate_query
    call rebuild_view
    CHECK_COUNT 28, 0
    call set_too_long_query
    call rebuild_view
    CHECK_COUNT 29, 0
    CHECK_DWORD 30, g_search_len, 64

    ; 3：空查询恢复完整原视图。
    call clear_query
    call rebuild_view
    CHECK_COUNT 31, 12
    CHECK_ORDER 32, order_all12, 12

    ; 4：收藏/队列/历史/用户歌单都接入同一过滤，清空各自恢复。
    call init_view_model
    lea rcx, [rel query_shared]
    call set_query
    mov dword [rel g_view], VIEW_ALL
    call rebuild_view
    CHECK_COUNT 40, 8
    CHECK_ORDER 41, order_all8, 8
    mov dword [rel g_view], VIEW_FAV
    call rebuild_view
    CHECK_COUNT 42, 2
    CHECK_ORDER 43, order_fav, 2
    mov dword [rel g_view], VIEW_QUEUE
    call rebuild_view
    CHECK_COUNT 44, 3
    CHECK_ORDER 45, order_queue, 3
    mov dword [rel g_view], VIEW_HISTORY
    call rebuild_view
    CHECK_COUNT 46, 3
    CHECK_ORDER 47, order_history, 3
    mov dword [rel g_view], VIEW_USER_BASE
    call rebuild_view
    CHECK_COUNT 48, 3
    CHECK_ORDER 49, order_playlist, 3

    lea rcx, [rel query_shared_f]
    call set_query
    mov dword [rel g_view], VIEW_ALL
    call rebuild_view
    CHECK_COUNT 50, 1
    CHECK_ORDER 51, order_one5, 1
    mov dword [rel g_view], VIEW_FAV
    call rebuild_view
    CHECK_COUNT 52, 0
    mov dword [rel g_view], VIEW_QUEUE
    call rebuild_view
    CHECK_COUNT 53, 1
    CHECK_DWORD 54, g_view_order, 5
    mov dword [rel g_view], VIEW_HISTORY
    call rebuild_view
    CHECK_COUNT 55, 1
    CHECK_DWORD 56, g_view_order, 5
    mov dword [rel g_view], VIEW_USER_BASE
    call rebuild_view
    CHECK_COUNT 57, 0

    mov dword [rel g_view], VIEW_FAV
    call clear_query
    call rebuild_view
    CHECK_COUNT 58, 2
    CHECK_ORDER 59, order_fav, 2
    mov dword [rel g_view], VIEW_QUEUE
    call rebuild_view
    CHECK_COUNT 60, 3
    CHECK_ORDER 61, order_queue, 3
    mov dword [rel g_view], VIEW_USER_BASE
    call rebuild_view
    CHECK_COUNT 62, 3
    CHECK_ORDER 63, order_playlist, 3

    ; 5：搜索后仍按标题升/降序排序；清空保留排序模式和完整顺序。
    call init_sort_model
    lea rcx, [rel query_match]
    call set_query
    mov dword [rel g_sort_mode], 1
    mov dword [rel g_sort_desc], 0
    call rebuild_view
    CHECK_COUNT 70, 3
    CHECK_ORDER 71, order_match_asc, 3
    mov dword [rel g_sort_desc], 1
    call rebuild_view
    CHECK_COUNT 72, 3
    CHECK_ORDER 73, order_match_desc, 3
    call clear_query
    call rebuild_view
    CHECK_COUNT 74, 4
    CHECK_ORDER 75, order_all_desc, 4
    lea rcx, [rel query_match]
    call set_query
    call rebuild_view
    CHECK_ORDER 76, order_match_desc, 3

    ; 6：自定义顺序排序也保持过滤一致性。
    mov dword [rel g_sort_mode], 6
    mov dword [rel g_sort_desc], 0
    mov dword [rel g_custom_count], 4
    mov dword [rel g_custom_order], 2
    mov dword [rel g_custom_order+4], 0
    mov dword [rel g_custom_order+8], 1
    mov dword [rel g_custom_order+12], 3
    call rebuild_view
    CHECK_COUNT 80, 3
    CHECK_ORDER 81, order_custom_filtered, 3
    call clear_query
    call rebuild_view
    CHECK_COUNT 82, 4
    CHECK_ORDER 83, order_custom_all, 4

    xor ecx, ecx
    call [__imp_ExitProcess]

Feat12BenchEntry:
    sub rsp, 0x28
    xor ebx, ebx
.fill:
    mov eax, ebx
    imul eax, eax, TRACK_SIZE
    lea r10, [rel g_tracks]
    add r10, rax
    lea r11, [rel bench_field]
    mov [r10+0], r11
    mov [r10+8], r11
    mov [r10+16], r11
    mov [r10+64], r11
    inc ebx
    cmp ebx, MAX_TRACKS
    jb .fill
    mov dword [rel g_track_count], MAX_TRACKS
    mov dword [rel g_view], VIEW_ALL
    mov dword [rel g_sort_mode], 0
    lea rcx, [rel bench_query]
    call set_query
    mov ebx, BENCH_ITERATIONS
.iterate:
    call rebuild_view
    cmp dword [rel g_view_count], 0
    je .next
    mov ecx, 90
    call [__imp_ExitProcess]
.next:
    dec ebx
    jnz .iterate
    xor ecx, ecx
    call [__imp_ExitProcess]
