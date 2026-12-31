; ============================================================
; 歌单内导入：文件/文件夹导入为当前用户歌单的曲目
; ============================================================
; 仅在用户歌单视图（g_view >= VIEW_USER_BASE）下生效：
;   - 已存在于媒体库的曲目直接引用加入当前歌单（不重复入库）；
;   - 未入库的音频先静默导入媒体库，再加入当前歌单；
;   - 批尾保持当前歌单视图，显示歌单导入汇总；普通视图仍按原逻辑导入到媒体库。
; 目标歌单由菜单入口（CMD_OPEN / CMD_IMPORT_FOLDER）进入对话框前记录，
; 对话框返回并完成导入后复位为 -1。

%ifndef PLAYLIST_IMPORT_INC
%define PLAYLIST_IMPORT_INC

section .data
align 4
g_import_target_playlist dd -1       ; -1 = 普通导入；0..MAX_USER_PLAYLISTS-1 = 目标歌单

section .bss
g_pl_import_added    resd 1          ; 成功加入歌单（含新入库与库中已有引用）
g_pl_import_existing resd 1          ; 已在歌单中（未重复加入）
g_pl_import_failed   resd 1          ; 路径/格式/解码/容量等失败
g_pl_import_full     resd 1          ; 因歌单 64 首上限未加入

section .text

; 进入文件/文件夹选择前按当前视图记录目标歌单；非用户歌单视图保持 -1。
playlist_import_enter_from_view:
    mov eax, [rel g_view]
    cmp eax, VIEW_USER_BASE
    jb .off
    sub eax, VIEW_USER_BASE
    cmp eax, MAX_USER_PLAYLISTS
    jae .off
    cmp eax, [rel g_user_playlist_count]
    jae .off
    mov [rel g_import_target_playlist], eax
    ret
.off:
    mov dword [rel g_import_target_playlist], -1
    ret

playlist_import_leave:
    mov dword [rel g_import_target_playlist], -1
    ret

playlist_import_reset_counts:
    mov dword [rel g_pl_import_added], 0
    mov dword [rel g_pl_import_existing], 0
    mov dword [rel g_pl_import_failed], 0
    mov dword [rel g_pl_import_full], 0
    ret

; edx = 曲目索引；把该曲目加入目标歌单。
; 返回 1 = 已加入，0 = 已在歌单中，-1 = 索引无效或歌单已满（64 首）。
; 先扫描是否已存在，避免 playlist_add_track_raw 在满 64 首时把已存在项也判为满。
playlist_import_add_to_target:
    sub rsp, 0x38
    mov [rsp+0x20], edx
    mov ecx, [rel g_import_target_playlist]
    cmp ecx, [rel g_user_playlist_count]
    jae .invalid
    cmp ecx, MAX_USER_PLAYLISTS
    jae .invalid
    mov eax, ecx
    lea r8, [rel g_user_playlist_counts]
    mov edx, [r8+rax*4]
    cmp edx, 64
    jbe .count_ok
    mov edx, 64
.count_ok:
    mov r9d, ecx
    shl r9d, 8
    lea r10, [rel g_user_playlist_tracks]
    add r10, r9
    xor eax, eax
.scan:
    cmp eax, edx
    jge .add
    mov r11d, [rsp+0x20]
    cmp [r10+rax*4], r11d
    je .exists
    inc eax
    jmp .scan
.add:
    mov ecx, [rel g_import_target_playlist]
    mov edx, [rsp+0x20]
    call playlist_add_track_raw
    jmp .done
.exists:
    xor eax, eax
    jmp .done
.invalid:
    mov eax, -1
.done:
    add rsp, 0x38
    ret

; 保存歌单并把当前歌单视图刷新为新内容（单文件路径使用）。
playlist_import_commit:
    sub rsp, 0x28
    call playlists_save
    call rebuild_view
    call layout_update
    call invalidate_window
    add rsp, 0x28
    ret

; rcx = NUL-terminated path；把单个文件加入当前歌单并给出简短结果提示。
playlist_import_single_path:
    sub rsp, 0x58
    mov [rsp+0x20], rcx
    call find_track_by_path
    test eax, eax
    js .new_file
    ; 已在媒体库：直接引用加入当前歌单
    mov edx, eax
    call playlist_import_add_to_target
    cmp eax, 1
    jne .not_added
    call playlist_import_commit
    lea rdx, [rel s_pl_import_added]
    jmp .show_info
.not_added:
    test eax, eax
    jz .already_exists
    lea rdx, [rel s_pl_import_full]
    jmp .show_info
.already_exists:
    lea rdx, [rel s_pl_import_exists]
.show_info:
    xor ecx, ecx
    lea r8, [rel s_app_name]
    mov r9d, 0x40
    call [__imp_MessageBoxW]
    jmp .done
.new_file:
    ; 未入库：静默导入媒体库（成功后索引为 g_track_count-1），再加入歌单
    mov dword [rel g_import_silent], 1
    mov rcx, [rsp+0x20]
    call import_audio_path
    mov [rsp+0x24], eax
    mov dword [rel g_import_silent], 0
    cmp eax, IMPORT_RESULT_SUCCESS
    jne .import_failed
    call identity_runtime_flush
    call save_library
    mov edx, [rel g_track_count]
    dec edx
    call playlist_import_add_to_target
    cmp eax, 1
    jne .new_not_added
    call playlist_import_commit
    lea rdx, [rel s_pl_import_added]
    jmp .show_info
.new_not_added:
    call rebuild_view
    call layout_update
    call invalidate_window
    lea rdx, [rel s_pl_import_full]
    jmp .show_info
.import_failed:
    mov ecx, [rsp+0x24]
    call import_feedback_show_manual
.done:
    add rsp, 0x58
    ret

; rcx = NUL-terminated path；歌单批量导入的单个文件边界。
; 调用前 g_import_silent=1 且已调用 playlist_import_reset_counts。
; 返回 IMPORT_TASK_RESULT_*。
playlist_import_batch_path:
    sub rsp, 0x48
    mov [rsp+0x20], rcx
    call import_progress_ui_poll_cancel
    call import_task_should_cancel
    test eax, eax
    jnz .canceled
    mov rcx, [rsp+0x20]
    call import_task_begin_file
    test eax, eax
    jz .canceled
    call import_task_record_scanned
    mov rcx, [rsp+0x20]
    call find_track_by_path
    test eax, eax
    js .new_file
    ; 已在媒体库：直接引用加入当前歌单
    mov edx, eax
    call playlist_import_add_to_target
    cmp eax, 1
    jne .existing_not_added
    inc dword [rel g_pl_import_added]
    call import_task_record_skipped
    mov eax, IMPORT_TASK_RESULT_SKIPPED
    jmp .refresh
.existing_not_added:
    test eax, eax
    jz .already_in_playlist
    inc dword [rel g_pl_import_full]
    call import_task_record_skipped
    mov eax, IMPORT_TASK_RESULT_SKIPPED
    jmp .refresh
.already_in_playlist:
    inc dword [rel g_pl_import_existing]
    call import_task_record_skipped
    mov eax, IMPORT_TASK_RESULT_SKIPPED
    jmp .refresh
.new_file:
    mov rcx, [rsp+0x20]
    call import_audio_path
    test eax, eax
    jne .new_failed
    mov edx, [rel g_track_count]
    dec edx
    call playlist_import_add_to_target
    cmp eax, 1
    jne .new_not_added
    inc dword [rel g_pl_import_added]
    call import_task_record_imported
    mov eax, IMPORT_TASK_RESULT_IMPORTED
    jmp .refresh
.new_not_added:
    inc dword [rel g_pl_import_full]
    call import_task_record_imported
    mov eax, IMPORT_TASK_RESULT_IMPORTED
    jmp .refresh
.new_failed:
    inc dword [rel g_pl_import_failed]
    call import_task_record_failed
    mov eax, IMPORT_TASK_RESULT_FAILED
    jmp .refresh
.refresh:
    mov [rsp+0x28], eax
    call import_progress_ui_refresh
    mov eax, [rsp+0x28]
    jmp .done
.canceled:
    mov eax, IMPORT_TASK_RESULT_CANCELED
.done:
    add rsp, 0x48
    ret

; ecx = 导入开始前的曲目数；结束歌单批量导入，保持当前歌单视图并显示汇总。
finish_playlist_import:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov dword [rel g_import_silent], 0
    call import_progress_ui_end
    call identity_runtime_flush
    mov eax, [rel g_track_count]
    cmp eax, [rsp+0x20]
    jle .no_library_change
    call save_library
.no_library_change:
    cmp dword [rel g_pl_import_added], 0
    je .no_playlist_save
    call playlists_save
.no_playlist_save:
    call rebuild_view
    call layout_update
    call invalidate_window
    call import_task_finish
    call playlist_import_feedback_show
    add rsp, 0x38
    ret

; 一次歌单批量导入只显示一个固定文案汇总；不包含任何路径或标签内容。
playlist_import_feedback_show:
    sub rsp, 0x88
    lea rcx, [rsp+0x20]
    call import_task_snapshot
    mov eax, [rsp+0x20+IMPORT_TASK_SNAPSHOT_CANCELED]
    mov [rsp+0x60], eax
    lea rcx, [rel g_import_feedback_buf]
    lea rdx, [rel s_pl_import_summary_fmt]
    mov r8d, [rel g_pl_import_added]
    mov r9d, [rel g_pl_import_existing]
    mov eax, [rel g_pl_import_failed]
    mov [rsp+0x20], rax
    mov eax, [rsp+0x60]
    mov [rsp+0x28], rax
    xor eax, eax
    call [__imp_wsprintfW]
    cmp dword [rel g_pl_import_full], 0
    je .show
    lea rcx, [rel g_import_feedback_buf]
    lea rdx, [rel s_import_summary_break]
    call [__imp_lstrcatW]
    lea rcx, [rel g_import_feedback_buf]
    call [__imp_lstrlenW]
    lea rdx, [rel g_import_feedback_buf]
    lea rcx, [rdx+rax*2]
    lea rdx, [rel s_pl_import_full_line]
    mov r8d, [rel g_pl_import_full]
    xor eax, eax
    call [__imp_wsprintfW]
.show:
    xor ecx, ecx
    lea rdx, [rel g_import_feedback_buf]
    lea r8, [rel s_app_name]
    mov r9d, 0x40
    call [__imp_MessageBoxW]
    add rsp, 0x88
    ret

%endif
