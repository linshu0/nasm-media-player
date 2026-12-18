; ============================================================
; 媒体库持久化、批量导入
; ============================================================
section .bss
LIBRARY_BUF_BYTES equ 16 + MAX_TRACKS*(1040+4)
g_import_silent resd 1
g_library_path  resb 1040
g_library_buf   resb LIBRARY_BUF_BYTES
g_batch_path    resb 1040
g_batch_full_path resb 1040

section .data
w_bom       dw 0xFEFF
w_crlf      dw 0x000D, 0x000A
w_backslash dw 0x005C, 0x0000

section .text

build_library_path:
    sub rsp, 0x28
    lea rcx, [rel g_library_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    lea rcx, [rel g_library_path]
    lea rdx, [rel s_library_file]
    call path_append
    add rsp, 0x28
    ret

save_library:
    push rdi
    push rsi
    sub rsp, 0x48
    call build_library_path
    lea rax, [rel g_library_buf]
    mov word [rax], 0xFEFF
    lea rax, [rax+2]
    mov [rsp+0x38], rax
    mov dword [rsp+0x40], TRACK_COUNT
.loop:
    mov eax, [rsp+0x40]
    cmp eax, [rel g_track_count]
    jge .built
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    add rdx, rax
    mov rsi, [rdx+64]
    test rsi, rsi
    jz .next
    mov rdi, [rsp+0x38]
    lea r8, [rel g_library_buf]
    add r8, LIBRARY_BUF_BYTES-2
.copy_path:
    cmp rdi, r8
    jae .next
    mov ax, [rsi]
    test ax, ax
    jz .append_eol
    mov [rdi], ax
    add rsi, 2
    add rdi, 2
    jmp .copy_path
.append_eol:
    lea r8, [rel g_library_buf]
    add r8, LIBRARY_BUF_BYTES-4
    cmp rdi, r8
    jae .next
    mov word [rdi], 0x000D
    mov word [rdi+2], 0x000A
    add rdi, 4
    mov [rsp+0x38], rdi
.next:
    inc dword [rsp+0x40]
    jmp .loop
.built:
    mov rdx, [rsp+0x38]
    lea rax, [rel g_library_buf]
    sub rdx, rax
    mov r8d, edx
    lea rcx, [rel g_library_path]
    lea rdx, [rel g_library_buf]
    call write_file_atomic
    add rsp, 0x48
    pop rsi
    pop rdi
    ret

load_library:
    sub rsp, 0x68
    call build_library_path
    lea rcx, [rel g_library_path]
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
    mov [rsp+0x38], rax
    mov dword [rsp+0x40], 0
    mov rcx, rax
    lea rdx, [rel g_library_buf]
    mov r8d, LIBRARY_BUF_BYTES-2
    lea r9, [rsp+0x40]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    mov [rsp+0x44], eax
    mov rcx, [rsp+0x38]
    call [__imp_CloseHandle]
    ; 修复 F-15：ReadFile 失败或 UTF-16 字节数为奇数时拒绝解析
    cmp dword [rsp+0x44], 0
    je .load_fail
    mov eax, [rsp+0x40]
    test eax, 1
    jnz .load_fail
    lea rdx, [rel g_library_buf]
    mov word [rdx+rax], 0
    mov dword [rel g_import_silent], 1
    lea r9, [rel g_library_buf]
    cmp word [r9], 0xFEFF
    jne .start
    add r9, 2
.start:
    mov [rsp+0x48], r9
    mov [rsp+0x50], r9
.loop:
    mov r9, [rsp+0x48]
    mov ax, [r9]
    test ax, ax
    jz .end
    cmp ax, 0x0D
    je .separator
    cmp ax, 0x0A
    je .separator
    add r9, 2
    mov [rsp+0x48], r9
    jmp .loop
.separator:
    mov word [r9], 0
    cmp r9, [rsp+0x50]
    jbe .after_line
    mov rcx, [rsp+0x50]
    call import_audio_path
.after_line:
    mov r9, [rsp+0x48]
    add r9, 2
.skip_separators:
    mov ax, [r9]
    cmp ax, 0x0D
    je .advance_extra_separator
    cmp ax, 0x0A
    je .advance_extra_separator
    jmp .separators_done
.advance_extra_separator:
    add r9, 2
    jmp .skip_separators
.separators_done:
    mov [rsp+0x48], r9
    mov [rsp+0x50], r9
    jmp .loop
.end:
    mov r9, [rsp+0x48]
    cmp r9, [rsp+0x50]
    jbe .no_leftover
    mov rcx, [rsp+0x50]
    call import_audio_path
.no_leftover:
    mov dword [rel g_import_silent], 0
    call save_library
    call queue_sync
    call rebuild_view
    call layout_update
    call invalidate_window
    jmp .done
.load_fail:
    mov dword [rel g_import_silent], 0
.done:
    add rsp, 0x68
    ret

; 对话框返回后：单文件走正常导入，多文件循环静默添加
process_import_selection:
    sub rsp, 0x68
    lea r9, [rel g_open_path]
    cmp word [r9], 0
    je .done
    mov [rsp+0x20], r9
.find_first:
    mov ax, [r9]
    test ax, ax
    jz .found_first
    add r9, 2
    jmp .find_first
.found_first:
    add r9, 2
    cmp word [r9], 0
    jne .batch
    lea rcx, [rel g_open_path]
    call import_audio_path
    jmp .done
.batch:
    cmp dword [rel g_track_count], MAX_TRACKS
    jl .batch_ok
    xor ecx, ecx
    lea rdx, [rel s_library_full]
    lea r8, [rel s_app_name]
    xor r9d, r9d
    call [__imp_MessageBoxW]
    jmp .done
.batch_ok:
    mov eax, [rel g_track_count]
    mov [rsp+0x30], eax
    mov [rsp+0x28], r9
    lea rcx, [rel g_batch_path]
    lea rdx, [rel g_open_path]
    call path_copy
    lea rcx, [rel g_batch_path]
    call [__imp_lstrlenW]
    test eax, eax
    jz .append_slash
    mov edx, eax
    lea rcx, [rel g_batch_path]
    movzx eax, word [rcx+rdx*2-2]
    cmp eax, 0x5C
    je .slash_ok
    cmp eax, 0x2F
    je .slash_ok
.append_slash:
    lea rcx, [rel g_batch_path]
    lea rdx, [rel w_backslash]
    call path_append
.slash_ok:
    mov dword [rel g_import_silent], 1
.batch_loop:
    mov r9, [rsp+0x28]
    cmp word [r9], 0
    je .batch_done
    lea rcx, [rel g_batch_full_path]
    lea rdx, [rel g_batch_path]
    call path_copy
    lea rcx, [rel g_batch_full_path]
    mov rdx, [rsp+0x28]
    call path_append
    lea rcx, [rel g_batch_full_path]
    call import_audio_path
    mov r9, [rsp+0x28]
.advance_name:
    mov ax, [r9]
    test ax, ax
    jz .name_end
    add r9, 2
    jmp .advance_name
.name_end:
    add r9, 2
    mov [rsp+0x28], r9
    jmp .batch_loop
.batch_done:
    mov ecx, [rsp+0x30]
    call finish_batch_import
.done:
    add rsp, 0x68
    ret

; ecx=导入开始前的曲目数；完成批量导入并切到第一首新曲目
finish_batch_import:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov dword [rel g_import_silent], 0
    mov eax, [rel g_track_count]
    cmp eax, [rsp+0x20]
    jle .failed
    call search_clear_state
    mov dword [rel g_view], 0
    call queue_sync
    call rebuild_view
    mov eax, [rsp+0x20]
    mov [rel g_current], eax
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    mov dword [rel g_playing], 1
    mov ecx, [rel g_visible_rows]
    cmp eax, ecx
    jl .no_scroll
    sub eax, ecx
    inc eax
    mov [rel g_scroll_top], eax
    jmp .scrolled
.no_scroll:
    mov dword [rel g_scroll_top], 0
.scrolled:
    call bass_start_current
    call save_library
    call invalidate_window
    jmp .done
.failed:
    xor ecx, ecx
    lea rdx, [rel s_import_no_new]
    lea r8, [rel s_app_name]
    xor r9d, r9d
    call [__imp_MessageBoxW]
.done:
    add rsp, 0x38
    ret

; rcx, rdx = UTF-16 路径；忽略 / 与 \ 及 ASCII 大小写比较，相等返回 1
paths_equal_w:
.loop:
    movzx eax, word [rcx]
    movzx r8d, word [rdx]
    test eax, eax
    jz .end
    test r8d, r8d
    jz .no
    cmp eax, 0x2F
    jne .n1
    mov eax, 0x5C
.n1:
    cmp r8d, 0x2F
    jne .n2
    mov r8d, 0x5C
.n2:
    cmp eax, 'A'
    jb .case2
    cmp eax, 'Z'
    ja .case2
    add eax, 0x20
.case2:
    cmp r8d, 'A'
    jb .cmp
    cmp r8d, 'Z'
    ja .cmp
    add r8d, 0x20
.cmp:
    cmp eax, r8d
    jne .no
    add rcx, 2
    add rdx, 2
    jmp .loop
.end:
    test r8d, r8d
    jnz .no
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

; rcx=完整路径；返回第一个匹配的导入曲目索引，找不到返回 -1
find_track_by_path:
    sub rsp, 0x38
    mov [rsp+0x28], rcx
    mov dword [rsp+0x20], TRACK_COUNT
.loop:
    mov eax, [rsp+0x20]
    cmp eax, [rel g_track_count]
    jge .not_found
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    add rdx, rax
    mov rcx, [rdx+64]
    test rcx, rcx
    jz .next
    mov rdx, [rsp+0x28]
    call paths_equal_w
    test eax, eax
    jnz .found
.next:
    inc dword [rsp+0x20]
    jmp .loop
.found:
    mov eax, [rsp+0x20]
    add rsp, 0x38
    ret
.not_found:
    mov eax, -1
    add rsp, 0x38
    ret

; ecx=已存在曲目索引；切到全部音乐并播放该曲目
play_existing_track:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    call search_clear_state
    mov dword [rel g_view], 0
    call queue_sync
    call rebuild_view
    mov eax, [rsp+0x20]
    mov [rel g_current], eax
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    mov dword [rel g_playing], 1
    mov ecx, [rel g_visible_rows]
    cmp eax, ecx
    jl .no_scroll
    sub eax, ecx
    inc eax
    mov [rel g_scroll_top], eax
    jmp .scrolled
.no_scroll:
    mov dword [rel g_scroll_top], 0
.scrolled:
    call bass_start_current
    call invalidate_window
    add rsp, 0x38
    ret

; 设置菜单里的“清空导入媒体库”
clear_import_library:
    sub rsp, 0x28
    xor ecx, ecx
    lea rdx, [rel s_clear_confirm]
    lea r8, [rel s_app_name]
    mov r9d, 0x34
    call [__imp_MessageBoxW]
    cmp eax, 6
    jne .done
    mov eax, [rel g_current]
    cmp eax, TRACK_COUNT
    jl .current_ok
    mov dword [rel g_current], 0
    mov dword [rel g_selected], 0
    mov dword [rel g_pos_tenths], 0
    mov dword [rel g_playing], 0
    call bass_release_stream
.current_ok:
    mov dword [rel g_track_count], TRACK_COUNT
    ; 修复 R1/F-06：清空导入槽位的元数据/歌词并释放封面缓存，避免新曲目复用下标串用旧数据
    call metadata_clear_imported
    call lyrics_clear_imported
    call cover_dispose
    call playlists_drop_removed_tracks
    call history_init
    mov eax, [rel g_selected]
    cmp eax, TRACK_COUNT
    jl .selected_ok
    mov eax, [rel g_current]
    mov [rel g_selected], eax
.selected_ok:
    call search_clear_state
    mov dword [rel g_view], 0
    call queue_sync
    call rebuild_view
    call layout_update
    call save_library
    call invalidate_window
.done:
    add rsp, 0x28
    ret
