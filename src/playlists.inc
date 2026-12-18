; ============================================================
; 用户歌单：创建、添加曲目、持久化（v2 增加自定义封面路径）
; ============================================================
PLAYLIST_REC_SIZE_V1 equ 388
PLAYLIST_REC_SIZE_V2 equ 908
PLAYLIST_COVER_BYTES equ 520
PLAYLIST_VERSION equ 3
PLAYLISTS_BUF_BYTES equ 12 + MAX_USER_PLAYLISTS*PLAYLIST_REC_SIZE_V2

section .bss
g_user_playlist_count resd 1
g_user_playlist_counts resd MAX_USER_PLAYLISTS
g_user_playlist_names resb MAX_USER_PLAYLISTS*128
g_user_playlist_covers resb MAX_USER_PLAYLISTS*PLAYLIST_COVER_BYTES
g_user_playlist_tracks resd MAX_USER_PLAYLISTS*64
g_playlists_path resb 1040
g_playlists_buf resb PLAYLISTS_BUF_BYTES

section .data
playlist_magic   dd 0x4C50504D
playlist_version dd PLAYLIST_VERSION
s_mi_playlist_cover:
    dw 0x8BBE, 0x7F6E, 0x5C01, 0x9762, 0
s_mi_playlist_cover_clear:
    dw 0x6E05, 0x9664, 0x5C01, 0x9762, 0

section .text

build_playlists_path:
    sub rsp, 0x28
    lea rcx, [rel g_playlists_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    lea rcx, [rel g_playlists_path]
    lea rdx, [rel s_playlists_file]
    call path_append
    add rsp, 0x28
    ret

; ecx=歌单索引；过滤超出当前媒体库的曲目索引
playlist_compact:
    cmp ecx, [rel g_user_playlist_count]
    jae .done
    mov eax, ecx
    lea r8, [rel g_user_playlist_counts]
    mov edx, [r8+rax*4]
    cmp edx, 64
    jle .count_ok
    mov edx, 64
.count_ok:
    mov r9d, ecx
    shl r9d, 8
    lea r10, [rel g_user_playlist_tracks]
    add r10, r9
    xor r9d, r9d
    xor eax, eax
.loop:
    cmp eax, edx
    jge .store
    mov r11d, [r10+rax*4]
    cmp r11d, TRACK_COUNT
    jb .skip
    cmp r11d, [rel g_track_count]
    jae .skip
    mov [r10+r9*4], r11d
    inc r9d
.skip:
    inc eax
    jmp .loop
.store:
    mov eax, ecx
    mov [r8+rax*4], r9d
.done:
    ret

playlists_save:
    push rdi
    push rsi
    sub rsp, 0x68
    lea rax, [rel g_playlists_buf]
    mov dword [rax], 0x4C50504D
    mov dword [rax+4], PLAYLIST_VERSION
    mov ecx, [rel g_user_playlist_count]
    mov [rax+8], ecx
    mov dword [rsp+0x40], 0
.rec_loop:
    mov eax, [rsp+0x40]
    cmp eax, [rel g_user_playlist_count]
    jge .built
    imul ecx, eax, PLAYLIST_REC_SIZE_V2
    lea rdi, [rel g_playlists_buf]
    add rdi, 12
    add rdi, rcx
    mov edx, eax
    shl edx, 7
    lea rsi, [rel g_user_playlist_names]
    add rsi, rdx
    mov ecx, 32
    cld
    rep movsd
    mov eax, [rsp+0x40]
    imul edx, eax, PLAYLIST_COVER_BYTES
    lea rsi, [rel g_user_playlist_covers]
    add rsi, rdx
    mov ecx, PLAYLIST_COVER_BYTES/4
    rep movsd
    mov eax, [rsp+0x40]
    lea rdx, [rel g_user_playlist_counts]
    mov ecx, [rdx+rax*4]
    mov [rdi], ecx
    add rdi, 4
    mov eax, [rsp+0x40]
    shl eax, 8
    lea rsi, [rel g_user_playlist_tracks]
    add rsi, rax
    mov ecx, 64
    rep movsd
    inc dword [rsp+0x40]
    jmp .rec_loop
.built:
    mov eax, [rel g_user_playlist_count]
    imul eax, eax, PLAYLIST_REC_SIZE_V2
    add eax, 12
    mov [rsp+0x48], eax
    call build_playlists_path
    lea rcx, [rel g_playlists_path]
    lea rdx, [rel g_playlists_buf]
    mov r8d, [rsp+0x48]
    call write_file_atomic
.done:
    add rsp, 0x68
    pop rsi
    pop rdi
    ret

playlists_load:
    push rdi
    push rsi
    sub rsp, 0x68
    call playlist_covers_dispose_all
    lea rdi, [rel g_user_playlist_covers]
    xor eax, eax
    mov ecx, (MAX_USER_PLAYLISTS*PLAYLIST_COVER_BYTES)/4
    cld
    rep stosd
    call build_playlists_path
    lea rcx, [rel g_playlists_path]
    mov edx, 0x80000000
    mov r8d, 1
    xor r9d, r9d
    mov qword [rsp+0x20], 3
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .no_file
    mov [rsp+0x40], rax
    mov dword [rsp+0x48], 0
    mov rcx, rax
    lea rdx, [rel g_playlists_buf]
    mov r8d, PLAYLISTS_BUF_BYTES
    lea r9, [rsp+0x48]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .read_fail
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    mov eax, [rsp+0x48]
    cmp eax, 12
    jb .no_file
    lea rdx, [rel g_playlists_buf]
    cmp dword [rdx], 0x4C50504D
    jne .no_file
    mov ecx, [rdx+4]
    cmp ecx, 1
    je .ver1
    cmp ecx, 2
    je .ver2
    cmp ecx, 3
    jne .no_file
.ver2:
    mov [rsp+0x38], ecx
    mov dword [rsp+0x3C], PLAYLIST_REC_SIZE_V2
    jmp .ver_ok
.ver1:
    mov dword [rsp+0x38], 1
    mov dword [rsp+0x3C], PLAYLIST_REC_SIZE_V1
.ver_ok:
    ; 修复 F-22：校验实际字节数覆盖 12 + count×record_size，拒绝截断文件
    lea rdx, [rel g_playlists_buf]
    mov eax, [rdx+8]
    cmp eax, MAX_USER_PLAYLISTS
    jle .count_limit
    mov eax, MAX_USER_PLAYLISTS
.count_limit:
    mov ecx, eax
    imul ecx, [rsp+0x3C]
    add ecx, 12
    cmp [rsp+0x48], ecx
    jb .no_file
    mov [rsp+0x4C], eax
    mov [rel g_user_playlist_count], eax
    mov dword [rsp+0x54], 0
.record_loop:
    mov eax, [rsp+0x54]
    cmp eax, [rsp+0x4C]
    jge .done
    mov ecx, [rsp+0x3C]
    imul ecx, eax
    lea rdx, [rel g_playlists_buf]
    add rdx, 12
    add rdx, rcx
    mov [rsp+0x58], rdx
    mov eax, [rsp+0x54]
    shl eax, 7
    lea rdi, [rel g_user_playlist_names]
    add rdi, rax
    mov [rsp+0x60], rdi
    mov rsi, [rsp+0x58]
    mov ecx, 32
    cld
    rep movsd
    mov rdi, [rsp+0x60]
    mov word [rdi+126], 0
    cmp dword [rsp+0x38], 2
    jb .no_cover
    mov eax, [rsp+0x54]
    imul eax, eax, PLAYLIST_COVER_BYTES
    lea rdi, [rel g_user_playlist_covers]
    add rdi, rax
    mov rsi, [rsp+0x58]
    add rsi, 128
    mov ecx, PLAYLIST_COVER_BYTES/4
    rep movsd
    mov eax, [rsp+0x54]
    imul eax, eax, PLAYLIST_COVER_BYTES
    lea rdi, [rel g_user_playlist_covers]
    add rdi, rax
    mov word [rdi+518], 0
.no_cover:
    mov rsi, [rsp+0x58]
    cmp dword [rsp+0x38], 2
    jb .count_v1
    add rsi, 648
    jmp .count_ok2
.count_v1:
    add rsi, 128
.count_ok2:
    mov [rsp+0x60], rsi
    mov eax, [rsi]
    cmp eax, 64
    jle .src_count_ok
    mov eax, 64
.src_count_ok:
    mov edx, [rsp+0x54]
    lea rcx, [rel g_user_playlist_counts]
    mov [rcx+rdx*4], eax
    mov eax, [rsp+0x54]
    shl eax, 8
    lea rdi, [rel g_user_playlist_tracks]
    add rdi, rax
    mov rsi, [rsp+0x60]
    add rsi, 4
    mov ecx, 64
    rep movsd
    ; v1/v2 曲目索引基于 12 首演示曲目：>=12 减 12，<12 置无效，再由 compact 过滤
    cmp dword [rsp+0x38], 3
    jae .migrated
    mov eax, [rsp+0x54]
    shl eax, 8
    lea r8, [rel g_user_playlist_tracks]
    add r8, rax
    xor ecx, ecx
.migrate_loop:
    cmp ecx, 64
    jge .migrated
    mov eax, [r8+rcx*4]
    cmp eax, LEGACY_TRACKS
    jb .migrate_invalid
    sub eax, LEGACY_TRACKS
    mov [r8+rcx*4], eax
    jmp .migrate_next
.migrate_invalid:
    mov dword [r8+rcx*4], 0xFFFFFFFF
.migrate_next:
    inc ecx
    jmp .migrate_loop
.migrated:
    mov ecx, [rsp+0x54]
    call playlist_compact
    inc dword [rsp+0x54]
    jmp .record_loop
.done:
    add rsp, 0x68
    pop rsi
    pop rdi
    ret
.read_fail:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
.no_file:
    mov dword [rel g_user_playlist_count], 0
    add rsp, 0x68
    pop rsi
    pop rdi
    ret

new_user_playlist:
    sub rsp, 0x38
    mov ecx, 0
    mov edx, [rel g_user_playlist_count]
    call dialog_prompt_playlist_name
    test eax, eax
    jz .done
    lea rcx, [rel g_prompt_result]
    call playlist_create_named
    cmp eax, 0
    jl .full
    mov [rsp+0x20], eax
    call search_clear_state
    mov ecx, [rsp+0x20]
    add ecx, VIEW_USER_BASE
    call set_view
    jmp .done
.full:
    xor ecx, ecx
    lea rdx, [rel s_playlist_full]
    lea r8, [rel s_app_name]
    xor r9d, r9d
    call [__imp_MessageBoxW]
.done:
    add rsp, 0x38
    ret

; rcx = 歌单名称，返回索引或 -1
playlist_create_named:
    sub rsp, 0x38
    mov [rsp+0x30], rcx
    mov eax, [rel g_user_playlist_count]
    cmp eax, MAX_USER_PLAYLISTS
    jae .full
    mov [rsp+0x24], eax
    mov edx, eax
    shl edx, 7
    lea rcx, [rel g_user_playlist_names]
    add rcx, rdx
    mov rdx, [rsp+0x30]
    xor r9d, r9d
.name_copy_loop:
    cmp r9d, 63
    jae .name_copy_end
    movzx eax, word [rdx+r9*2]
    test eax, eax
    jz .name_copy_end
    mov [rcx+r9*2], ax
    inc r9d
    jmp .name_copy_loop
.name_copy_end:
    mov word [rcx+r9*2], 0
    mov eax, [rsp+0x24]
    shl eax, 7
    lea rdx, [rel g_user_playlist_names]
    add rdx, rax
    cmp word [rdx], 0
    jne .named
    mov rcx, rdx
    lea rdx, [rel s_playlist_name_fmt]
    mov r8d, [rsp+0x24]
    inc r8d
    call [__imp_wsprintfW]
.named:
    mov eax, [rsp+0x24]
    lea rdx, [rel g_user_playlist_counts]
    mov dword [rdx+rax*4], 0
    imul eax, eax, PLAYLIST_COVER_BYTES
    lea rdx, [rel g_user_playlist_covers]
    mov word [rdx+rax], 0
    mov ecx, [rsp+0x24]
    call playlist_cover_dispose_index
    inc dword [rel g_user_playlist_count]
    call playlists_save
    mov eax, [rsp+0x24]
    add rsp, 0x38
    ret
.full:
    mov eax, -1
    add rsp, 0x38
    ret

; ecx=歌单索引, edx=曲目索引；返回 1=加入，0=重复/失败
playlist_add_track:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    cmp ecx, [rel g_user_playlist_count]
    jae .fail
    cmp edx, TRACK_COUNT
    jb .fail
    cmp edx, [rel g_track_count]
    jae .fail
    mov eax, ecx
    shl eax, 8
    lea r8, [rel g_user_playlist_tracks]
    add r8, rax
    mov ecx, [rsp+0x20]
    lea r9, [rel g_user_playlist_counts]
    mov edx, [r9+rcx*4]
    cmp edx, 64
    jae .fail
    xor eax, eax
.scan:
    cmp eax, edx
    jge .append
    mov ecx, [r8+rax*4]
    cmp ecx, [rsp+0x24]
    je .fail
    inc eax
    jmp .scan
.append:
    mov eax, [rsp+0x24]
    mov [r8+rdx*4], eax
    inc edx
    mov ecx, [rsp+0x20]
    lea r9, [rel g_user_playlist_counts]
    mov [r9+rcx*4], edx
    call playlists_save
    mov eax, [rsp+0x20]
    add eax, VIEW_USER_BASE
    cmp eax, [rel g_view]
    jne .just_redraw
    call rebuild_view
    call layout_update
.just_redraw:
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.fail:
    xor eax, eax
    add rsp, 0x38
    ret

playlists_drop_removed_tracks:
    sub rsp, 0x38
    mov dword [rsp+0x20], 0
.loop:
    mov ecx, [rsp+0x20]
    cmp ecx, [rel g_user_playlist_count]
    jge .save
    call playlist_compact
    inc dword [rsp+0x20]
    jmp .loop
.save:
    call playlists_save
    add rsp, 0x38
    ret

; ecx = 歌单索引；选择图片作为歌单侧栏封面
playlist_pick_cover:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    cmp ecx, [rel g_user_playlist_count]
    jae .done
    call open_image_dialog
    test eax, eax
    jz .done
    ; 修复 R2/F-07：持久化字段仅 260 字符，超限时明确拒绝而不是静默截断
    lea rcx, [rel g_open_path]
    call [__imp_lstrlenW]
    cmp eax, 259
    jg .too_long
    mov eax, [rsp+0x20]
    imul eax, eax, PLAYLIST_COVER_BYTES
    lea rcx, [rel g_user_playlist_covers]
    add rcx, rax
    lea rdx, [rel g_open_path]
    mov r8d, 260
    call [__imp_lstrcpynW]
    mov ecx, [rsp+0x20]
    call playlist_cover_dispose_index
    call playlists_save
    call invalidate_window
    jmp .done
.too_long:
    xor ecx, ecx
    lea rdx, [rel s_path_too_long]
    lea r8, [rel s_app_name]
    mov r9d, 0x30
    call [__imp_MessageBoxW]
.done:
    add rsp, 0x38
    ret

; ecx = 歌单索引；清除自定义封面，恢复默认色块
playlist_clear_cover:
    sub rsp, 0x28
    cmp ecx, [rel g_user_playlist_count]
    jae .done
    mov eax, ecx
    imul eax, eax, PLAYLIST_COVER_BYTES
    lea rdx, [rel g_user_playlist_covers]
    mov word [rdx+rax], 0
    call playlist_cover_dispose_index
    call playlists_save
    call invalidate_window
.done:
    add rsp, 0x28
    ret

; ecx = 歌单索引
playlist_rename:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    cmp ecx, [rel g_user_playlist_count]
    jae .done
    mov ecx, 1
    mov edx, [rsp+0x20]
    call dialog_prompt_playlist_name
    test eax, eax
    jz .done
    cmp word [rel g_prompt_result], 0
    je .done
    mov eax, [rsp+0x20]
    shl eax, 7
    lea rcx, [rel g_user_playlist_names]
    add rcx, rax
    lea rdx, [rel g_prompt_result]
    mov r8d, 64
    call [__imp_lstrcpynW]
    call playlists_save
    call rebuild_view
    call layout_update
    call invalidate_window
.done:
    add rsp, 0x38
    ret

; ecx = 歌单索引
playlist_delete:
    sub rsp, 0x48
    mov [rsp+0x20], ecx
    cmp ecx, [rel g_user_playlist_count]
    jae .done
    mov eax, [rel g_user_playlist_count]
    mov [rsp+0x24], eax
    mov eax, [rel g_view]
    mov [rsp+0x28], eax
    xor ecx, ecx
    lea rdx, [rel s_playlist_delete_confirm]
    lea r8, [rel s_app_name]
    mov r9d, 0x34
    call [__imp_MessageBoxW]
    cmp eax, 6
    jne .done
    call playlist_covers_dispose_all
    mov dword [rsp+0x2C], 0
    mov eax, [rsp+0x24]
    dec eax
    mov [rsp+0x30], eax
.shift_loop:
    mov eax, [rsp+0x2C]
    cmp eax, [rsp+0x30]
    jge .after_shift
    ; copy name i+1 -> i
    mov edx, eax
    inc edx
    shl edx, 7
    lea r8, [rel g_user_playlist_names]
    add r8, rdx
    mov ecx, eax
    shl ecx, 7
    lea r9, [rel g_user_playlist_names]
    add r9, rcx
    mov rcx, r9
    mov rdx, r8
    call [__imp_lstrcpyW]
    ; count
    mov eax, [rsp+0x2C]
    lea r8, [rel g_user_playlist_counts]
    mov edx, [r8+rax*4+4]
    mov [r8+rax*4], edx
    ; tracks 64 dwords
    shl eax, 8
    lea r8, [rel g_user_playlist_tracks]
    add r8, rax
    lea r9, [r8+256]
    xor ecx, ecx
.track_copy:
    mov edx, [r9+rcx*4]
    mov [r8+rcx*4], edx
    inc ecx
    cmp ecx, 64
    jl .track_copy
    ; cover path next -> current
    mov edx, [rsp+0x2C]
    inc edx
    imul edx, edx, PLAYLIST_COVER_BYTES
    lea r8, [rel g_user_playlist_covers]
    add r8, rdx
    mov ecx, [rsp+0x2C]
    imul ecx, ecx, PLAYLIST_COVER_BYTES
    lea r9, [rel g_user_playlist_covers]
    add r9, rcx
    mov rcx, r9
    mov rdx, r8
    call [__imp_lstrcpyW]
    inc dword [rsp+0x2C]
    jmp .shift_loop
.after_shift:
    mov eax, [rsp+0x30]
    mov [rel g_user_playlist_count], eax
    lea r8, [rel g_user_playlist_counts]
    mov dword [r8+rax*4], 0
    imul eax, eax, PLAYLIST_COVER_BYTES
    lea r9, [rel g_user_playlist_covers]
    mov word [r9+rax], 0
    call playlists_save
    ; 调整当前视图
    mov eax, [rsp+0x28]
    sub eax, VIEW_USER_BASE
    test eax, eax
    js .not_playlist_view
    cmp eax, [rsp+0x24]
    jge .not_playlist_view
    cmp eax, [rsp+0x20]
    je .deleted_current
    ja .shift_view
    jmp .not_playlist_view
.deleted_current:
    xor ecx, ecx
    call set_view
    jmp .done
.shift_view:
    mov ecx, [rsp+0x28]
    dec ecx
    call set_view
    jmp .done
.not_playlist_view:
    call invalidate_window
.done:
    add rsp, 0x48
    ret

; ecx=歌单索引, edx=曲目索引
; 仅修改内存的歌单移除（不写盘、不重建视图）；eax=1 已移除，0 未找到
; 修复 R4/F-09：供批量移除循环复用
playlist_remove_track_raw:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    cmp ecx, [rel g_user_playlist_count]
    jae .not_found
    mov eax, ecx
    shl eax, 8
    lea r8, [rel g_user_playlist_tracks]
    add r8, rax
    lea r9, [rel g_user_playlist_counts]
    mov ecx, [r9+rcx*4]
    test ecx, ecx
    jz .not_found
    xor eax, eax
.find:
    cmp eax, ecx
    jge .not_found
    cmp [r8+rax*4], edx
    je .found
    inc eax
    jmp .find
.found:
    mov edx, eax
.shift:
    inc edx
    cmp edx, ecx
    jge .finish
    mov r10d, [r8+rdx*4]
    mov r11d, edx
    dec r11d
    mov [r8+r11*4], r10d
    jmp .shift
.finish:
    dec ecx
    mov eax, [rsp+0x20]
    lea r9, [rel g_user_playlist_counts]
    mov [r9+rax*4], ecx
    mov eax, 1
    add rsp, 0x38
    ret
.not_found:
    xor eax, eax
    add rsp, 0x38
    ret

playlist_remove_track:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    call playlist_remove_track_raw
    test eax, eax
    jz .done
    call playlists_save
    mov eax, [rsp+0x20]
    add eax, VIEW_USER_BASE
    cmp eax, [rel g_view]
    jne .redraw
    call rebuild_view
    call layout_update
.redraw:
    call invalidate_window
.done:
    add rsp, 0x38
    ret

; ecx=歌单索引, edx=曲目索引, r8d=-1 上移 / +1 下移
playlist_move_track:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    mov [rsp+0x28], r8d
    cmp ecx, [rel g_user_playlist_count]
    jae .done
    mov eax, ecx
    shl eax, 8
    lea r9, [rel g_user_playlist_tracks]
    add r9, rax
    lea r10, [rel g_user_playlist_counts]
    mov r11d, [r10+rcx*4]
    test r11d, r11d
    jz .done
    xor eax, eax
.find:
    cmp eax, r11d
    jge .done
    cmp [r9+rax*4], edx
    je .found
    inc eax
    jmp .find
.found:
    mov ecx, eax
    add eax, [rsp+0x28]
    test eax, eax
    js .done
    cmp eax, r11d
    jge .done
    mov edx, [r9+rax*4]
    mov r8d, [r9+rcx*4]
    mov [r9+rax*4], r8d
    mov [r9+rcx*4], edx
    call playlists_save
    mov eax, [rsp+0x20]
    add eax, VIEW_USER_BASE
    cmp eax, [rel g_view]
    jne .redraw
    call rebuild_view
    call layout_update
.redraw:
    call invalidate_window
.done:
    add rsp, 0x38
    ret
