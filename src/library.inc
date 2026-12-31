; ============================================================
; 媒体库持久化、批量导入
; ============================================================
global identity_capacity_feedback_record_batch, identity_capacity_feedback_clear_batch
global identity_capacity_feedback_batch_kind
global g_import_identity_capacity_full_count, g_import_identity_capacity_exhausted_count
global save_library_no_notify

section .bss
LIBRARY_BUF_BYTES equ 16 + MAX_TRACKS*(1040+4)
g_import_silent resd 1
g_library_load_preserve resd 1
g_import_identity_capacity_full_count      resd 1
g_import_identity_capacity_exhausted_count resd 1
g_library_path  resb MEDIA_PATH_CAPACITY_CHARS*2
g_library_buf   resb LIBRARY_BUF_BYTES
g_batch_path    resb MEDIA_PATH_CAPACITY_CHARS*2
g_batch_full_path resb MEDIA_PATH_CAPACITY_CHARS*2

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
    test eax, eax
    jz .fail
    lea rcx, [rel g_library_path]
    lea rdx, [rel s_library_file]
    call path_append
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

save_library:
    sub rsp, 0x28
    call save_library_no_notify
    test eax, eax
    jnz .done
    call notify_save_failure
    xor eax, eax
.done:
    add rsp, 0x28
    ret

; 不显示错误窗口的曲库写入核心。P1 把它放在身份册之后；
; 失败时由调用者恢复内存和身份册，不能直接退出而留下半个事务。
save_library_no_notify:
    push rdi
    push rsi
    sub rsp, 0x48
    call build_library_path
    test eax, eax
    jz .save_failed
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
    test eax, eax
    jnz .saved
.save_failed:
    xor eax, eax
.saved:
    add rsp, 0x48
    pop rsi
    pop rdi
    ret

load_library:
    sub rsp, 0x68
    mov dword [rel g_library_load_preserve], 0
    call build_library_path
    test eax, eax
    jz .done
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
    mov dword [rel g_library_load_preserve], 1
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
    mov dword [rel g_library_load_preserve], 0
    mov dword [rel g_import_silent], 0
    ; 旧 library.dat 逐条载入也作为一个批次，仅在解析结束后尝试写一次身份册。
    call identity_runtime_flush
    ; 启动载入不向用户弹窗；清掉载入期间可能累计的容量计数。
    call identity_capacity_feedback_clear_batch
    call save_library
    call queue_sync
    call rebuild_view
    call layout_update
    call invalidate_window
    jmp .done
.load_fail:
    mov dword [rel g_library_load_preserve], 0
    mov dword [rel g_import_silent], 0
    call identity_capacity_feedback_clear_batch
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
    cmp dword [rel g_import_target_playlist], 0
    jl .single_library
    call playlist_import_single_path
    jmp .done
.single_library:
    call import_audio_path
    jmp .done
.batch:
.batch_ok:
    mov eax, [rel g_track_count]
    mov [rsp+0x30], eax
    mov [rsp+0x28], r9
    lea rcx, [rel g_batch_path]
    lea rdx, [rel g_open_path]
    call path_copy
    test eax, eax
    jz .done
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
    test eax, eax
    jz .done
.slash_ok:
    call import_task_reset
    call import_result_reset_batch
    call import_progress_ui_begin
    mov dword [rel g_import_silent], 1
    cmp dword [rel g_import_target_playlist], 0
    jl .batch_no_pl_reset
    call playlist_import_reset_counts
.batch_no_pl_reset:
.batch_loop:
    call import_progress_ui_poll_cancel
    call import_task_should_cancel
    test eax, eax
    jnz .batch_done
    mov r9, [rsp+0x28]
    cmp word [r9], 0
    je .batch_done
    lea rcx, [rel g_batch_full_path]
    lea rdx, [rel g_batch_path]
    call path_copy
    test eax, eax
    jz .batch_path_failed
    lea rcx, [rel g_batch_full_path]
    mov rdx, [rsp+0x28]
    call path_append
    test eax, eax
    jz .batch_path_failed
    lea rcx, [rel g_batch_full_path]
    cmp dword [rel g_import_target_playlist], 0
    jl .batch_import_library
    call playlist_import_batch_path
    mov r9, [rsp+0x28]
    jmp .advance_name
.batch_import_library:
    call import_batch_audio_path
    mov r9, [rsp+0x28]
    jmp .advance_name
.batch_path_failed:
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
    cmp dword [rel g_import_target_playlist], 0
    jl .batch_finish_library
    call finish_playlist_import
    jmp .done
.batch_finish_library:
    call finish_batch_import
.done:
    add rsp, 0x68
    ret

; ecx=identity_runtime_assign 返回码；仅供静默导入累计，不发起界面调用。
identity_capacity_feedback_record_batch:
    sub rsp, 0x28
    call identity_capacity_feedback_classify
    cmp eax, IDENTITY_CAPACITY_FEEDBACK_FULL
    je .full
    cmp eax, IDENTITY_CAPACITY_FEEDBACK_EXHAUSTED
    je .exhausted
    jmp .done
.full:
    inc dword [rel g_import_identity_capacity_full_count]
    jmp .done
.exhausted:
    inc dword [rel g_import_identity_capacity_exhausted_count]
.done:
    add rsp, 0x28
    ret

identity_capacity_feedback_clear_batch:
    mov dword [rel g_import_identity_capacity_full_count], 0
    mov dword [rel g_import_identity_capacity_exhausted_count], 0
    ret

; 返回 0=无、1=仅 FULL、2=仅 EXHAUSTED、3=两者均出现。
identity_capacity_feedback_batch_kind:
    xor eax, eax
    cmp dword [rel g_import_identity_capacity_full_count], 0
    je .without_full
    mov eax, IDENTITY_CAPACITY_FEEDBACK_FULL
    cmp dword [rel g_import_identity_capacity_exhausted_count], 0
    je .done
    mov eax, IDENTITY_CAPACITY_FEEDBACK_BOTH
    ret
.without_full:
    cmp dword [rel g_import_identity_capacity_exhausted_count], 0
    je .done
    mov eax, IDENTITY_CAPACITY_FEEDBACK_EXHAUSTED
.done:
    ret

; 批尾统一汇总已经包含身份册容量文本。此钩子只清理计数，保留原有
; 调用边界，不再创建第二个对话框。
identity_capacity_feedback_show_batch:
    call identity_capacity_feedback_clear_batch
    ret

; ecx=导入开始前的曲目数；完成批量导入并切到第一首新曲目
finish_batch_import:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov dword [rel g_import_silent], 0
    ; 批循环已到干净边界；先撤掉临时进度，让后续保存/提示期间保持原状态行。
    call import_progress_ui_end
    ; 所有静默导入共用批尾；只在实际有身份变化时执行一次原子写。
    call identity_runtime_flush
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
    mov ecx, PLAYBACK_INTENT_PLAY
    call playback_state_set_intent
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
    test eax, eax
    jnz .library_saved
    call notify_save_failure
.library_saved:
    call invalidate_window
    jmp .capacity_feedback
.failed:
    lea rdx, [rel s_import_no_new]
.capacity_feedback:
    ; 已先清 g_import_silent 并执行 flush。任务先封口，统一详情和旧总量
    ; 合计为批尾唯一一次界面汇总；随后仅清理身份容量计数。
    call import_task_finish
    call import_feedback_show_batch
    call identity_capacity_feedback_show_batch
.done:
    add rsp, 0x38
    ret

; rcx, rdx = UTF-16 路径；忽略 / 与 \ 及 ASCII 大小写比较，相等返回 1
paths_equal_w:
    mov r8d, MEDIA_PATH_MAX_CONTENT_CHARS
    jmp media_path_compare_bounded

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
    mov [rsp+0x30], rcx
    mov rdx, [rsp+0x28]
    call paths_equal_w
    test eax, eax
    jnz .found
    ; 文本命中保留原语义；文本不同时再以实际文件 ID 证明别名。
    mov rcx, [rsp+0x30]
    mov rdx, [rsp+0x28]
    call identity_same_file_w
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
    mov ecx, PLAYBACK_INTENT_PLAY
    call playback_state_set_intent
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
    call library_clear_transaction
    test eax, eax
    jz .committed
    cmp eax, 11
    je .rollback_failed
    call notify_save_failure
    jmp .done
.rollback_failed:
    xor ecx, ecx
    lea rdx, [rel s_clear_rollback_failed]
    lea r8, [rel s_app_name]
    mov r9d, 0x30
    call [__imp_MessageBoxW]
    jmp .done
.committed:
    call rebuild_view
    call layout_update
    call invalidate_window
.done:
    add rsp, 0x28
    ret
