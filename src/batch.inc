; ============================================================
; 批量勾选与批量操作（加入歌单 / 队列 / 收藏）
; ============================================================
section .bss
g_multi_select      resd 1
g_checked_tracks    resb MAX_TRACKS
g_btn_multi_x       resd 1
g_batch_all_x       resd 1
g_batch_playlist_x  resd 1
g_batch_queue_x     resd 1
g_batch_fav_x       resd 1
g_batch_done_x      resd 1
g_sel_count_buf     resb 64
g_batch_feedback_buf resb 160
g_batch_favorites_path resb MEDIA_PATH_CAPACITY_CHARS*2
g_batch_favorites_buf resb 16 + MAX_TRACKS*8
g_batch_favorite_flags resb MAX_TRACKS

section .data
s_ui_multi:
    dw 0x591A, 0x9009, 0
s_ui_select_all:
    dw 0x5168, 0x9009, 0
s_ui_select_none:
    dw 0x53D6, 0x6D88, 0x5168, 0x9009, 0
s_ui_add_playlist:
    dw 0x52A0, 0x6B4C, 0x5355, 0
s_ui_add_queue:
    dw 0x52A0, 0x961F, 0x5217, 0
s_ui_favorite:
    dw 0x6536, 0x85CF, 0
s_ui_unfavorite:
    dw 0x53D6, 0x6D88, 0x6536, 0x85CF, 0
s_ui_batch_remove_playlist:
    dw 0x79FB, 0x51FA, 0x6B4C, 0x5355, 0
s_ui_batch_remove_queue:
    dw 0x79FB, 0x51FA, 0x961F, 0x5217, 0
s_ui_done:
    dw 0x5B8C, 0x6210, 0
s_ui_selected_fmt:
    dw 0x5DF2, 0x9009, 0x0020, 0x0025, 0x0064, 0x0020, 0x9879, 0
s_ico_checkmark:
    dw 0xE73E, 0
s_batch_favorites_file:
    dw 'b','a','t','c','h','_','f','a','v','o','r','i','t','e','s','_','v','1','.','d','a','t',0
s_batch_result_fmt:
    dw 0x6210, 0x529F, ' ', '%', 'd', ' ', 0x5931, 0x8D25, ' ', '%', 'd', ' ', 0x8DF3, 0x8FC7, ' ', '%', 'd'
    dw ' ', ' ', 'C', 't', 'r', 'l', '+', 'Z', 0x64A4, 0x9500, 0
s_batch_undo_ok:
    dw 0x5DF2, 0x64A4, 0x9500, 0x4E0A, 0x4E00, 0x6B21, 0x6279, 0x91CF, 0x64CD, 0x4F5C, 0
s_batch_undo_failed:
    dw 0x64A4, 0x9500, 0x5931, 0x8D25, 0xFF0C, 0x8BB0, 0x5F55, 0x5DF2, 0x4FDD, 0x7559, 0

section .text

; ---------- 批量撤销 事务暂存与结果 ----------
batch_begin_stage:
    mov dword [rel g_batch_stage_changed_count], 0
    mov dword [rel g_batch_stage_snapshot_count], 0
    mov dword [rel g_batch_stage_snapshot_after_count], 0
    mov dword [rel g_batch_outcome_count], 0
    ret

; 从 g_batch_outcomes 生成一次批结束汇总；返回方向保持调用前寄存器不变。
batch_finish_outcomes:
    sub rsp, 0x28
    lea rcx, [rel g_batch_outcomes]
    mov edx, [rel g_batch_outcome_count]
    lea r8, [rel g_batch_result_success]
    call batch_model_count_outcomes
    mov ecx, [rel g_batch_result_success]
    mov edx, [rel g_batch_result_fail]
    mov r8d, [rel g_batch_result_skip]
    call batch_model_publish_result
    add rsp, 0x28
    ret

; 保存失败：把暂存成功全部改为失败，再发布完整汇总。
batch_reject_staged_successes:
    sub rsp, 0x28
    mov ecx, [rel g_batch_outcome_count]
    call batch_model_reject_saved_successes
    call batch_finish_outcomes
    add rsp, 0x28
    ret

; rcx=目标 DWORD 数组，rdx=源，r8d=条数。
batch_copy_slots:
    xor eax, eax
.loop:
    cmp eax, r8d
    jge .done
    mov r9d, [rdx+rax*4]
    mov [rcx+rax*4], r9d
    inc eax
    jmp .loop
.done:
    ret

; ecx=动作类型，edx=歌单索引；把当前成功事务的暂存区和元数据发布为最近撤销。
batch_publish_undo_stage:
    sub rsp, 0x48
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    mov r8d, [rel g_batch_stage_changed_count]
    xor eax, eax
.id_loop:
    cmp eax, r8d
    jge .copy_flags
    lea r11, [rel g_batch_stage_ids]
    mov r9, [r11+rax*8]
    lea r11, [rel g_batch_undo_ids]
    mov [r11+rax*8], r9
    inc eax
    jmp .id_loop
.copy_flags:
    mov r9d, [rel g_batch_stage_changed_count]
    xor eax, eax
.flag_loop:
    cmp eax, r9d
    jge .snapshots
    lea r11, [rel g_batch_stage_old_flags]
    mov r10b, [r11+rax]
    lea r11, [rel g_batch_undo_old_flags]
    mov [r11+rax], r10b
    inc eax
    jmp .flag_loop
.snapshots:
    mov r8d, [rel g_batch_stage_snapshot_count]
    xor eax, eax
.snapshot_before_loop:
    cmp eax, r8d
    jge .snapshot_after_start
    lea r11, [rel g_batch_stage_snapshot_before]
    mov r9d, [r11+rax*4]
    lea r11, [rel g_batch_undo_snapshot_before]
    mov [r11+rax*4], r9d
    inc eax
    jmp .snapshot_before_loop
.snapshot_after_start:
    mov r8d, [rel g_batch_stage_snapshot_after_count]
    xor eax, eax
.snapshot_after_loop:
    cmp eax, r8d
    jge .metadata
    lea r11, [rel g_batch_stage_snapshot_after]
    mov r10d, [r11+rax*4]
    lea r11, [rel g_batch_undo_snapshot_after]
    mov [r11+rax*4], r10d
    inc eax
    jmp .snapshot_after_loop
.metadata:
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    mov r8d, [rel g_batch_stage_changed_count]
    mov r9d, [rel g_batch_stage_snapshot_count]
    call batch_model_publish_undo
    test eax, eax
    jz .done
    mov edx, [rel g_batch_stage_snapshot_after_count]
    mov [rel g_batch_undo_snapshot_after_count], edx
.done:
    add rsp, 0x48
    ret

; 歌单主文件成功即视为批量事务已提交；稳定 ID 侧存仍尽力更新，
; 侧存失败只影响后续按 ID 解析，不把已原子提交的主文件伪装成未保存。
batch_save_playlists_transaction:
    sub rsp, 0x28
    mov dword [rel g_playlist_identity_dirty], 1
    call playlists_flush
    test eax, eax
    jz .done
    lea rcx, [rel g_playlists_buf]
    mov edx, [rel g_playlists_save_bytes]
    call playlist_identity_save
    mov eax, 1
.done:
    add rsp, 0x28
    ret

batch_favorites_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_batch_favorites_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .done
    lea rcx, [rel g_batch_favorites_path]
    lea rdx, [rel s_batch_favorites_file]
    call path_append
.done:
    add rsp, 0x28
    ret

; 批量收藏的独立稳定 ID 侧存。格式：magic/version/count/reserved，随后 QWORD ID。
batch_favorites_save:
    sub rsp, 0x58
    lea r10, [rel g_batch_favorites_buf]
    mov dword [r10], 0x46564142
    mov dword [r10+4], 1
    mov dword [r10+8], 0
    mov dword [r10+12], 0
    xor ecx, ecx
    mov dword [rsp+0x30], TRACK_COUNT
.gather:
    mov eax, [rsp+0x30]
    cmp eax, [rel g_track_count]
    jge .write
    imul eax, eax, TRACK_SIZE
    lea r10, [rel g_tracks]
    cmp byte [r10+rax+60], 0
    je .next
    mov ecx, [rsp+0x30]
    lea rdx, [rsp+0x38]
    call identity_runtime_get_track_id
    test eax, eax
    jnz .fail
    mov ecx, [rel g_batch_favorites_buf+8]
    cmp ecx, MAX_TRACKS
    jae .fail
    mov rax, [rsp+0x38]
    lea r10, [rel g_batch_favorites_buf]
    mov [r10+16+rcx*8], rax
    inc dword [r10+8]
.next:
    inc dword [rsp+0x30]
    jmp .gather
.write:
    call batch_favorites_build_path
    test eax, eax
    jz .fail
    mov r8d, [rel g_batch_favorites_buf+8]
    shl r8d, 3
    add r8d, 16
    lea rcx, [rel g_batch_favorites_path]
    lea rdx, [rel g_batch_favorites_buf]
    call write_file_atomic
    jmp .done
.fail:
    xor eax, eax
.done:
    add rsp, 0x58
    ret

; 启动时把侧存收藏按稳定 ID 投回当前槽。缺失/损坏/未知 ID 全部无弹窗忽略。
batch_favorites_load:
    sub rsp, 0x68
    call batch_favorites_build_path
    test eax, eax
    jz .fail
    lea rcx, [rel g_batch_favorites_path]
    mov edx, 0x80000000
    mov r8d, 1
    xor r9d, r9d
    mov qword [rsp+0x20], 3
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .fail
    mov [rsp+0x40], rax
    mov rcx, rax
    xor edx, edx
    call [__imp_GetFileSize]
    cmp edx, 0
    jne .close_fail
    mov [rsp+0x48], eax
    cmp eax, 16
    jb .close_fail
    cmp eax, 16+MAX_TRACKS*8
    ja .close_fail
    mov rcx, [rsp+0x40]
    lea rdx, [rel g_batch_favorites_buf]
    mov r8d, eax
    lea r9, [rsp+0x4c]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    mov [rsp+0x50], eax
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    cmp dword [rsp+0x50], 0
    je .fail
    mov eax, [rsp+0x4c]
    cmp eax, [rsp+0x48]
    jne .fail
    lea r10, [rel g_batch_favorites_buf]
    cmp dword [r10], 0x46564142
    jne .fail
    cmp dword [r10+4], 1
    jne .fail
    mov ecx, [r10+8]
    cmp ecx, MAX_TRACKS
    ja .fail
    lea eax, [ecx*8+16]
    cmp eax, [rsp+0x48]
    jne .fail
    mov dword [rsp+0x54], 0
.resolve:
    mov eax, [rsp+0x54]
    cmp eax, ecx
    jge .success
    mov ecx, eax
    lea r10, [rel g_batch_favorites_buf]
    mov rcx, [r10+16+rcx*8]
    lea rdx, [rsp+0x58]
    call identity_runtime_resolve_id
    test eax, eax
    jnz .next
    mov eax, [rsp+0x58]
    cmp eax, TRACK_COUNT
    jb .next
    cmp eax, [rel g_track_count]
    jae .next
    imul eax, eax, TRACK_SIZE
    lea r10, [rel g_tracks]
    mov byte [r10+rax+60], 1
.next:
    inc dword [rsp+0x54]
    lea r10, [rel g_batch_favorites_buf]
    mov ecx, [r10+8]
    jmp .resolve
.success:
    mov eax, 1
    jmp .done
.close_fail:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
.fail:
    xor eax, eax
.done:
    add rsp, 0x68
    ret

; rcx=QWORD 稳定 ID 数组，rdx=旧收藏字节数组，r8d=条数。
; 仅用于回退收藏事务；解析失败的旧记录按不可逆处理，不猜槽位。
batch_restore_favorite_flags:
    sub rsp, 0x58
    mov [rsp+0x20], rcx
    mov [rsp+0x28], rdx
    mov [rsp+0x30], r8d
    mov dword [rsp+0x34], 0
.loop:
    mov eax, [rsp+0x34]
    cmp eax, [rsp+0x30]
    jge .done
    mov r10, [rsp+0x20]
    mov rcx, [r10+rax*8]
    lea rdx, [rsp+0x38]
    call identity_runtime_resolve_id
    test eax, eax
    jnz .next
    mov eax, [rsp+0x38]
    imul eax, eax, TRACK_SIZE
    lea r10, [rel g_tracks]
    mov ecx, [rsp+0x34]
    mov r10, [rsp+0x28]
    mov dl, [r10+rcx]
    lea r10, [rel g_tracks]
    mov [r10+rax+60], dl
.next:
    inc dword [rsp+0x34]
    jmp .loop
.done:
    add rsp, 0x58
    ret

; rcx=QWORD ID 数组，edx=统一目标收藏值，r8d=条数；供撤销失败时恢复事务后状态。
batch_set_favorite_flags:
    sub rsp, 0x58
    mov [rsp+0x20], rcx
    mov [rsp+0x28], edx
    mov [rsp+0x2c], r8d
    mov dword [rsp+0x30], 0
.loop:
    mov eax, [rsp+0x30]
    cmp eax, [rsp+0x2c]
    jge .done
    mov r10, [rsp+0x20]
    mov rcx, [r10+rax*8]
    lea rdx, [rsp+0x38]
    call identity_runtime_resolve_id
    test eax, eax
    jnz .next
    mov eax, [rsp+0x38]
    imul eax, eax, TRACK_SIZE
    lea r10, [rel g_tracks]
    mov cl, [rsp+0x28]
    mov [r10+rax+60], cl
.next:
    inc dword [rsp+0x30]
    jmp .loop
.done:
    add rsp, 0x58
    ret

batch_reset:
    mov dword [rel g_multi_select], 0
    lea r8, [rel g_checked_tracks]
    xor r9d, r9d
.clr:
    cmp r9d, MAX_TRACKS
    jge .done
    mov byte [r8+r9], 0
    inc r9d
    jmp .clr
.done:
    ret

batch_clear_checks:
    lea r8, [rel g_checked_tracks]
    xor r9d, r9d
.clr:
    cmp r9d, MAX_TRACKS
    jge .done
    mov byte [r8+r9], 0
    inc r9d
    jmp .clr
.done:
    ret

batch_toggle_mode:
    sub rsp, 0x28
    cmp dword [rel g_multi_select], 0
    jne .off
    mov dword [rel g_multi_select], 1
    call batch_clear_checks
    call invalidate_window
    jmp .done
.off:
    call batch_reset
    call invalidate_window
.done:
    add rsp, 0x28
    ret

batch_exit_mode:
    sub rsp, 0x28
    call batch_reset
    call invalidate_window
    add rsp, 0x28
    ret

; 当前视图全部曲目是否都已勾选（eax=1/0）
batch_all_visible_selected:
    mov ecx, [rel g_view_count]
    test ecx, ecx
    jz .none
    xor edx, edx
    lea r8, [rel g_view_order]
    lea r9, [rel g_checked_tracks]
.loop:
    cmp edx, ecx
    jge .yes
    mov eax, [r8+rdx*4]
    cmp byte [r9+rax], 0
    je .none
    inc edx
    jmp .loop
.yes:
    mov eax, 1
    ret
.none:
    xor eax, eax
    ret

batch_toggle_all:
    sub rsp, 0x38
    call batch_all_visible_selected
    test eax, eax
    jnz .clear
    mov byte [rsp+0x20], 1
    jmp .apply
.clear:
    mov byte [rsp+0x20], 0
.apply:
    xor ecx, ecx
    lea r8, [rel g_view_order]
    lea r9, [rel g_checked_tracks]
.loop:
    cmp ecx, [rel g_view_count]
    jge .done
    mov eax, [r8+rcx*4]
    mov dl, byte [rsp+0x20]
    mov [r9+rax], dl
    inc ecx
    jmp .loop
.done:
    call invalidate_rows_region
    add rsp, 0x38
    ret

; 已勾选集合非空且全部已收藏返回 1，否则返回 0
batch_all_selected_favorited:
    xor eax, eax
    xor edx, edx
    mov ecx, TRACK_COUNT
    lea r8, [rel g_checked_tracks]
    lea r9, [rel g_tracks]
.loop:
    cmp ecx, [rel g_track_count]
    jge .done
    cmp byte [r8+rcx], 0
    je .next
    inc edx
    mov eax, ecx
    imul eax, TRACK_SIZE
    cmp byte [r9+rax+60], 0
    je .not_all
    mov eax, 1
.next:
    inc ecx
    jmp .loop
.not_all:
    xor eax, eax
    ret
.done:
    test edx, edx
    jz .not_all
    mov eax, 1
    ret

; Ctrl+A / 全选：强制全部置为已勾选，不切换取消
batch_select_all:
    sub rsp, 0x28
    xor ecx, ecx
    lea r8, [rel g_view_order]
    lea r9, [rel g_checked_tracks]
.loop:
    cmp ecx, [rel g_view_count]
    jge .done
    mov eax, [r8+rcx*4]
    mov byte [r9+rax], 1
    inc ecx
    jmp .loop
.done:
    call invalidate_rows_region
    add rsp, 0x28
    ret

; 已勾选且有效（导入）的曲目数，eax
batch_count_selected:
    xor eax, eax
    mov ecx, TRACK_COUNT
    lea r8, [rel g_checked_tracks]
.loop:
    cmp ecx, [rel g_track_count]
    jge .done
    cmp byte [r8+rcx], 0
    je .next
    inc eax
.next:
    inc ecx
    jmp .loop
.done:
    ret

; ecx=歌单索引；把全部勾选曲目加入该歌单。一次保存，成功才发布撤销。
batch_add_to_playlist:
    sub rsp, 0x98
    mov [rsp+0x20], ecx
    cmp ecx, [rel g_user_playlist_count]
    jae .bad_target
    call batch_begin_stage
    ; 已建立目标的有效性由上面的边界保证；保存失败时可整段恢复。
    mov eax, [rsp+0x20]
    shl eax, 8
    lea rdx, [rel g_user_playlist_tracks]
    add rdx, rax
    lea rcx, [rel g_batch_stage_snapshot_before]
    mov eax, [rsp+0x20]
    lea r10, [rel g_user_playlist_counts]
    mov r8d, [r10+rax*4]
    call batch_copy_slots
    mov eax, [rsp+0x20]
    lea r10, [rel g_user_playlist_counts]
    mov eax, [r10+rax*4]
    mov [rel g_batch_stage_snapshot_count], eax
    mov dword [rsp+0x24], TRACK_COUNT
.loop:
    mov eax, [rsp+0x24]
    cmp eax, [rel g_track_count]
    jge .committed_in_memory
    lea r8, [rel g_checked_tracks]
    cmp byte [r8+rax], 0
    je .next
    mov ecx, [rsp+0x20]
    mov edx, eax
    call playlist_add_track_raw
    cmp eax, 1
    je .added
    test eax, eax
    jz .mark_skip
    mov edx, BATCH_OUTCOME_FAIL
    jmp .store_outcome
.mark_skip:
    mov edx, BATCH_OUTCOME_SKIP
    jmp .store_outcome
.added:
    mov ecx, [rsp+0x24]
    lea rdx, [rsp+0x30]
    call identity_runtime_get_track_id
    test eax, eax
    jz .remember_added
    ; 没有稳定 ID 的实例不能可靠撤销，立即撤回本项并明确计失败。
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    call playlist_remove_track_raw
    mov edx, BATCH_OUTCOME_FAIL
    jmp .store_outcome
.remember_added:
    mov eax, [rel g_batch_stage_changed_count]
    cmp eax, MAX_TRACKS
    jae .store_outcome_fail
    mov r9, [rsp+0x30]
    lea r11, [rel g_batch_stage_ids]
    mov [r11+rax*8], r9
    inc dword [rel g_batch_stage_changed_count]
    mov edx, BATCH_OUTCOME_SUCCESS
    jmp .store_outcome
.store_outcome_fail:
    mov edx, BATCH_OUTCOME_FAIL
.store_outcome:
    mov eax, [rel g_batch_outcome_count]
    lea r9, [rel g_batch_outcomes]
    mov [r9+rax*4], edx
    inc dword [rel g_batch_outcome_count]
.next:
    inc dword [rsp+0x24]
    jmp .loop
.committed_in_memory:
    cmp dword [rel g_batch_stage_changed_count], 0
    je .finish
    call batch_save_playlists_transaction
    test eax, eax
    jz .save_failed
    ; 保存后序列就是撤销前必须再次核对的 after 快照。
    mov eax, [rsp+0x20]
    shl eax, 8
    lea rdx, [rel g_user_playlist_tracks]
    add rdx, rax
    lea rcx, [rel g_batch_stage_snapshot_after]
    mov eax, [rsp+0x20]
    lea r10, [rel g_user_playlist_counts]
    mov r8d, [r10+rax*4]
    call batch_copy_slots
    mov eax, [rsp+0x20]
    lea r10, [rel g_user_playlist_counts]
    mov eax, [r10+rax*4]
    mov [rel g_batch_stage_snapshot_after_count], eax
    mov ecx, BATCH_UNDO_ADD_PLAYLIST
    mov edx, [rsp+0x20]
    call batch_publish_undo_stage
    jmp .finish
.save_failed:
    call batch_reject_staged_successes
    mov eax, [rsp+0x20]
    shl eax, 8
    lea rcx, [rel g_user_playlist_tracks]
    add rcx, rax
    lea rdx, [rel g_batch_stage_snapshot_before]
    mov r8d, [rel g_batch_stage_snapshot_count]
    call batch_copy_slots
    mov eax, [rsp+0x20]
    lea r10, [rel g_user_playlist_counts]
    mov edx, [rel g_batch_stage_snapshot_count]
    mov [r10+rax*4], edx
    jmp .refresh
.finish:
    call batch_finish_outcomes
.refresh:
    call invalidate_window
    mov eax, [rel g_batch_result_success]
    add rsp, 0x98
    ret
.bad_target:
    ; 目标不存在时所有有效勾选项都失败，不触碰旧撤销。
    call batch_begin_stage
    mov dword [rsp+0x24], TRACK_COUNT
.bad_loop:
    mov eax, [rsp+0x24]
    cmp eax, [rel g_track_count]
    jge .bad_done
    lea r10, [rel g_checked_tracks]
    cmp byte [r10+rax], 0
    je .bad_next
    mov eax, [rel g_batch_outcome_count]
    lea r10, [rel g_batch_outcomes]
    mov dword [r10+rax*4], BATCH_OUTCOME_FAIL
    inc dword [rel g_batch_outcome_count]
.bad_next:
    inc dword [rsp+0x24]
    jmp .bad_loop
.bad_done:
    call batch_finish_outcomes
    xor eax, eax
    add rsp, 0x98
    ret

batch_add_queue:
    sub rsp, 0x98
    call batch_begin_stage
    mov eax, [rel g_queue_dirty]
    mov [rsp+0x38], eax
    lea rdx, [rel g_queue_order]
    lea rcx, [rel g_batch_stage_snapshot_before]
    mov r8d, [rel g_queue_count]
    call batch_copy_slots
    mov eax, [rel g_queue_count]
    mov [rel g_batch_stage_snapshot_count], eax
    mov dword [rsp+0x24], TRACK_COUNT
.loop:
    mov eax, [rsp+0x24]
    cmp eax, [rel g_track_count]
    jge .committed_in_memory
    lea r8, [rel g_checked_tracks]
    cmp byte [r8+rax], 0
    je .next
    mov ecx, [rsp+0x24]
    call queue_add_track_raw
    cmp eax, 1
    je .added
    test eax, eax
    jz .mark_skip
    mov edx, BATCH_OUTCOME_FAIL
    jmp .store_outcome
.mark_skip:
    mov edx, BATCH_OUTCOME_SKIP
    jmp .store_outcome
.added:
    mov ecx, [rsp+0x24]
    lea rdx, [rsp+0x30]
    call identity_runtime_get_track_id
    test eax, eax
    jz .remember_added
    mov ecx, [rsp+0x24]
    call queue_remove_track_raw
    mov edx, BATCH_OUTCOME_FAIL
    jmp .store_outcome
.remember_added:
    mov eax, [rel g_batch_stage_changed_count]
    cmp eax, MAX_TRACKS
    jae .store_outcome_fail
    mov r9, [rsp+0x30]
    lea r11, [rel g_batch_stage_ids]
    mov [r11+rax*8], r9
    inc dword [rel g_batch_stage_changed_count]
    mov edx, BATCH_OUTCOME_SUCCESS
    jmp .store_outcome
.store_outcome_fail:
    mov edx, BATCH_OUTCOME_FAIL
.store_outcome:
    mov eax, [rel g_batch_outcome_count]
    lea r9, [rel g_batch_outcomes]
    mov [r9+rax*4], edx
    inc dword [rel g_batch_outcome_count]
.next:
    inc dword [rsp+0x24]
    jmp .loop
.committed_in_memory:
    cmp dword [rel g_batch_stage_changed_count], 0
    jne .have_changes
    mov eax, [rsp+0x38]
    mov [rel g_queue_dirty], eax
    jmp .finish
.have_changes:
    mov dword [rel g_queue_dirty], 1
    call queue_save_file_no_notify
    test eax, eax
    jz .save_failed
    lea rcx, [rel g_batch_stage_snapshot_after]
    lea rdx, [rel g_queue_order]
    mov r8d, [rel g_queue_count]
    call batch_copy_slots
    mov eax, [rel g_queue_count]
    mov [rel g_batch_stage_snapshot_after_count], eax
    mov ecx, BATCH_UNDO_ADD_QUEUE
    xor edx, edx
    call batch_publish_undo_stage
    jmp .finish
.save_failed:
    call batch_reject_staged_successes
    lea rcx, [rel g_queue_order]
    lea rdx, [rel g_batch_stage_snapshot_before]
    mov r8d, [rel g_batch_stage_snapshot_count]
    call batch_copy_slots
    mov eax, [rel g_batch_stage_snapshot_count]
    mov [rel g_queue_count], eax
    mov eax, [rsp+0x38]
    mov [rel g_queue_dirty], eax
    jmp .refresh
.finish:
    call batch_finish_outcomes
.refresh:
    cmp dword [rel g_view], VIEW_QUEUE
    jne .redraw
    call rebuild_view
    call layout_update
.redraw:
    call invalidate_window
    mov eax, [rel g_batch_result_success]
    add rsp, 0x98
    ret

batch_add_favorites:
    sub rsp, 0x88
    call batch_begin_stage
    ; 把带步长的曲目收藏字段投影为模型使用的紧凑字节数组。
    mov dword [rsp+0x20], TRACK_COUNT
.project:
    mov eax, [rsp+0x20]
    cmp eax, [rel g_track_count]
    jge .choose
    imul eax, eax, TRACK_SIZE
    lea r10, [rel g_tracks]
    mov dl, [r10+rax+60]
    mov eax, [rsp+0x20]
    lea r10, [rel g_batch_favorite_flags]
    mov [r10+rax], dl
    inc dword [rsp+0x20]
    jmp .project
.choose:
    lea rcx, [rel g_checked_tracks]
    lea rdx, [rel g_batch_favorite_flags]
    mov r8d, [rel g_track_count]
    call batch_model_choose_favorite_desired
    mov [rsp+0x24], eax
    mov dword [rsp+0x20], TRACK_COUNT
.loop:
    mov eax, [rsp+0x20]
    cmp eax, [rel g_track_count]
    jge .committed_in_memory
    lea r10, [rel g_checked_tracks]
    cmp byte [r10+rax], 0
    je .next
    imul eax, eax, TRACK_SIZE
    lea r10, [rel g_tracks]
    movzx ecx, byte [r10+rax+60]
    mov edx, [rsp+0x24]
    call batch_model_favorite_outcome
    cmp eax, BATCH_OUTCOME_SKIP
    jne .changed
    mov edx, BATCH_OUTCOME_SKIP
    jmp .store_outcome
.changed:
    mov ecx, [rsp+0x20]
    lea rdx, [rsp+0x30]
    call identity_runtime_get_track_id
    test eax, eax
    jnz .identity_failed
    ; 先写暂存事务记录，再改内存；保存失败时可按 ID 回退。
    mov eax, [rel g_batch_stage_changed_count]
    mov r9, [rsp+0x30]
    lea r11, [rel g_batch_stage_ids]
    mov [r11+rax*8], r9
    mov edx, [rsp+0x20]
    mov eax, edx
    imul eax, eax, TRACK_SIZE
    lea r10, [rel g_tracks]
    mov cl, [r10+rax+60]
    mov eax, [rel g_batch_stage_changed_count]
    lea r11, [rel g_batch_stage_old_flags]
    mov [r11+rax], cl
    inc dword [rel g_batch_stage_changed_count]
    mov edx, [rsp+0x20]
    mov eax, edx
    imul eax, eax, TRACK_SIZE
    lea r10, [rel g_tracks]
    mov dl, [rsp+0x24]
    mov [r10+rax+60], dl
    mov edx, BATCH_OUTCOME_SUCCESS
    jmp .store_outcome
.identity_failed:
    mov edx, BATCH_OUTCOME_FAIL
.store_outcome:
    mov eax, [rel g_batch_outcome_count]
    lea r10, [rel g_batch_outcomes]
    mov [r10+rax*4], edx
    inc dword [rel g_batch_outcome_count]
.next:
    inc dword [rsp+0x20]
    jmp .loop
.committed_in_memory:
    cmp dword [rel g_batch_stage_changed_count], 0
    je .finish
    call batch_favorites_save
    test eax, eax
    jz .save_failed
    mov ecx, BATCH_UNDO_FAVORITE
    cmp dword [rsp+0x24], 0
    jne .publish
    mov ecx, BATCH_UNDO_UNFAVORITE
.publish:
    xor edx, edx
    call batch_publish_undo_stage
    jmp .finish
.save_failed:
    lea rcx, [rel g_batch_stage_ids]
    lea rdx, [rel g_batch_stage_old_flags]
    mov r8d, [rel g_batch_stage_changed_count]
    call batch_restore_favorite_flags
    call batch_reject_staged_successes
    jmp .refresh
.finish:
    call batch_finish_outcomes
.refresh:
    cmp dword [rel g_view], VIEW_FAV
    jne .redraw
    call rebuild_view
    call layout_update
.redraw:
    call invalidate_window
    mov eax, [rel g_batch_result_success]
    add rsp, 0x88
    ret

; 在当前用户歌单视图中批量移除已勾选曲目
batch_remove_from_playlist:
    sub rsp, 0x78
    mov eax, [rel g_view]
    sub eax, VIEW_USER_BASE
    js .bad_view
    cmp eax, [rel g_user_playlist_count]
    jae .bad_view
    mov [rsp+0x20], eax
    call batch_begin_stage
    mov eax, [rsp+0x20]
    shl eax, 8
    lea rdx, [rel g_user_playlist_tracks]
    add rdx, rax
    lea rcx, [rel g_batch_stage_snapshot_before]
    mov eax, [rsp+0x20]
    lea r10, [rel g_user_playlist_counts]
    mov r8d, [r10+rax*4]
    call batch_copy_slots
    mov eax, [rsp+0x20]
    lea r10, [rel g_user_playlist_counts]
    mov eax, [r10+rax*4]
    mov [rel g_batch_stage_snapshot_count], eax
    mov dword [rsp+0x24], TRACK_COUNT
.loop:
    mov eax, [rsp+0x24]
    cmp eax, [rel g_track_count]
    jge .committed_in_memory
    lea r8, [rel g_checked_tracks]
    cmp byte [r8+rax], 0
    je .next
    mov ecx, [rsp+0x24]
    lea rdx, [rsp+0x30]
    call identity_runtime_get_track_id
    test eax, eax
    jnz .mark_fail
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    call playlist_remove_track_raw
    cmp eax, 1
    je .removed
    mov edx, BATCH_OUTCOME_SKIP
    jmp .store_outcome
.removed:
    mov eax, [rel g_batch_stage_changed_count]
    mov r9, [rsp+0x30]
    lea r11, [rel g_batch_stage_ids]
    mov [r11+rax*8], r9
    inc dword [rel g_batch_stage_changed_count]
    mov edx, BATCH_OUTCOME_SUCCESS
    jmp .store_outcome
.mark_fail:
    mov edx, BATCH_OUTCOME_FAIL
.store_outcome:
    mov eax, [rel g_batch_outcome_count]
    lea r10, [rel g_batch_outcomes]
    mov [r10+rax*4], edx
    inc dword [rel g_batch_outcome_count]
.next:
    inc dword [rsp+0x24]
    jmp .loop
.committed_in_memory:
    cmp dword [rel g_batch_stage_changed_count], 0
    je .finish
    call batch_save_playlists_transaction
    test eax, eax
    jz .save_failed
    mov eax, [rsp+0x20]
    shl eax, 8
    lea rdx, [rel g_user_playlist_tracks]
    add rdx, rax
    lea rcx, [rel g_batch_stage_snapshot_after]
    mov eax, [rsp+0x20]
    lea r10, [rel g_user_playlist_counts]
    mov r8d, [r10+rax*4]
    call batch_copy_slots
    mov eax, [rsp+0x20]
    lea r10, [rel g_user_playlist_counts]
    mov eax, [r10+rax*4]
    mov [rel g_batch_stage_snapshot_after_count], eax
    mov ecx, BATCH_UNDO_REMOVE_PLAYLIST
    mov edx, [rsp+0x20]
    call batch_publish_undo_stage
    jmp .finish
.save_failed:
    call batch_reject_staged_successes
    mov eax, [rsp+0x20]
    shl eax, 8
    lea rcx, [rel g_user_playlist_tracks]
    add rcx, rax
    lea rdx, [rel g_batch_stage_snapshot_before]
    mov r8d, [rel g_batch_stage_snapshot_count]
    call batch_copy_slots
    mov eax, [rsp+0x20]
    lea r10, [rel g_user_playlist_counts]
    mov edx, [rel g_batch_stage_snapshot_count]
    mov [r10+rax*4], edx
    jmp .refresh
.finish:
    call batch_finish_outcomes
    call batch_clear_checks
.refresh:
    call rebuild_view
    call layout_update
    call invalidate_window
    mov eax, [rel g_batch_result_success]
    add rsp, 0x78
    ret
.bad_view:
    call batch_begin_stage
    call batch_finish_outcomes
    xor eax, eax
    add rsp, 0x78
    ret

; 在当前播放队列视图中批量移除已勾选曲目
batch_remove_from_queue:
    sub rsp, 0x78
    cmp dword [rel g_view], VIEW_QUEUE
    jne .bad_view
    call batch_begin_stage
    mov eax, [rel g_queue_dirty]
    mov [rsp+0x38], eax
    lea rdx, [rel g_queue_order]
    lea rcx, [rel g_batch_stage_snapshot_before]
    mov r8d, [rel g_queue_count]
    call batch_copy_slots
    mov eax, [rel g_queue_count]
    mov [rel g_batch_stage_snapshot_count], eax
    mov dword [rsp+0x20], TRACK_COUNT
.loop:
    mov eax, [rsp+0x20]
    cmp eax, [rel g_track_count]
    jge .committed_in_memory
    lea r8, [rel g_checked_tracks]
    cmp byte [r8+rax], 0
    je .next
    mov ecx, [rsp+0x20]
    lea rdx, [rsp+0x30]
    call identity_runtime_get_track_id
    test eax, eax
    jnz .mark_fail
    mov ecx, [rsp+0x20]
    call queue_remove_track_raw
    cmp eax, 1
    je .removed
    mov edx, BATCH_OUTCOME_SKIP
    jmp .store_outcome
.removed:
    mov eax, [rel g_batch_stage_changed_count]
    mov r9, [rsp+0x30]
    lea r11, [rel g_batch_stage_ids]
    mov [r11+rax*8], r9
    inc dword [rel g_batch_stage_changed_count]
    mov edx, BATCH_OUTCOME_SUCCESS
    jmp .store_outcome
.mark_fail:
    mov edx, BATCH_OUTCOME_FAIL
.store_outcome:
    mov eax, [rel g_batch_outcome_count]
    lea r10, [rel g_batch_outcomes]
    mov [r10+rax*4], edx
    inc dword [rel g_batch_outcome_count]
.next:
    inc dword [rsp+0x20]
    jmp .loop
.committed_in_memory:
    cmp dword [rel g_batch_stage_changed_count], 0
    jne .have_changes
    mov eax, [rsp+0x38]
    mov [rel g_queue_dirty], eax
    jmp .finish
.have_changes:
    mov dword [rel g_queue_dirty], 1
    call queue_save_file_no_notify
    test eax, eax
    jz .save_failed
    lea rcx, [rel g_batch_stage_snapshot_after]
    lea rdx, [rel g_queue_order]
    mov r8d, [rel g_queue_count]
    call batch_copy_slots
    mov eax, [rel g_queue_count]
    mov [rel g_batch_stage_snapshot_after_count], eax
    mov ecx, BATCH_UNDO_REMOVE_QUEUE
    xor edx, edx
    call batch_publish_undo_stage
    jmp .finish
.save_failed:
    call batch_reject_staged_successes
    lea rcx, [rel g_queue_order]
    lea rdx, [rel g_batch_stage_snapshot_before]
    mov r8d, [rel g_batch_stage_snapshot_count]
    call batch_copy_slots
    mov eax, [rel g_batch_stage_snapshot_count]
    mov [rel g_queue_count], eax
    mov eax, [rsp+0x38]
    mov [rel g_queue_dirty], eax
    jmp .refresh
.finish:
    call batch_finish_outcomes
    call batch_clear_checks
.refresh:
    call rebuild_view
    call layout_update
    call invalidate_window
    mov eax, [rel g_batch_result_success]
    add rsp, 0x78
    ret
.bad_view:
    call batch_begin_stage
    call batch_finish_outcomes
    xor eax, eax
    add rsp, 0x78
    ret

; 最近记录只有在目标仍精确处于事务后状态时才可逆，避免覆盖之后的普通编辑。
batch_undo_record_matches_current:
    sub rsp, 0x58
    mov eax, [rel g_batch_undo_kind]
    cmp eax, BATCH_UNDO_ADD_PLAYLIST
    je .playlist
    cmp eax, BATCH_UNDO_REMOVE_PLAYLIST
    je .playlist
    cmp eax, BATCH_UNDO_ADD_QUEUE
    je .queue
    cmp eax, BATCH_UNDO_REMOVE_QUEUE
    je .queue
    cmp eax, BATCH_UNDO_FAVORITE
    je .favorites
    cmp eax, BATCH_UNDO_UNFAVORITE
    je .favorites
    xor eax, eax
    jmp .done
.playlist:
    mov ecx, [rel g_batch_undo_target]
    cmp ecx, [rel g_user_playlist_count]
    jae .no
    lea r10, [rel g_user_playlist_counts]
    mov edx, [r10+rcx*4]
    cmp edx, [rel g_batch_undo_snapshot_after_count]
    jne .no
    mov eax, ecx
    shl eax, 8
    lea rcx, [rel g_user_playlist_tracks]
    add rcx, rax
    lea rdx, [rel g_batch_undo_snapshot_after]
    mov r8d, [rel g_batch_undo_snapshot_after_count]
    call batch_model_snapshot_matches
    jmp .done
.queue:
    mov r8d, [rel g_batch_undo_snapshot_after_count]
    cmp r8d, [rel g_queue_count]
    jne .no
    lea rcx, [rel g_queue_order]
    lea rdx, [rel g_batch_undo_snapshot_after]
    call batch_model_snapshot_matches
    jmp .done
.favorites:
    mov dword [rsp+0x20], 0
    mov dword [rsp+0x24], 1
    cmp dword [rel g_batch_undo_kind], BATCH_UNDO_FAVORITE
    je .favorite_loop
    mov dword [rsp+0x24], 0
.favorite_loop:
    mov eax, [rsp+0x20]
    cmp eax, [rel g_batch_undo_changed_count]
    jge .yes
    lea r10, [rel g_batch_undo_ids]
    mov rcx, [r10+rax*8]
    lea rdx, [rsp+0x28]
    call identity_runtime_resolve_id
    test eax, eax
    jnz .no
    mov eax, [rsp+0x28]
    cmp eax, TRACK_COUNT
    jb .no
    cmp eax, [rel g_track_count]
    jae .no
    imul eax, eax, TRACK_SIZE
    lea r10, [rel g_tracks]
    movzx ecx, byte [r10+rax+60]
    cmp ecx, [rsp+0x24]
    jne .no
    inc dword [rsp+0x20]
    jmp .favorite_loop
.yes:
    mov eax, 1
    jmp .done
.no:
    xor eax, eax
.done:
    add rsp, 0x58
    ret

; 撤销最近一次成功批量事务。无记录返回 0；失败保留记录和事务后内存状态。
batch_undo_last:
    sub rsp, 0x78
    cmp dword [rel g_batch_undo_available], 0
    je .absent
    call batch_undo_record_matches_current
    test eax, eax
    jz .validation_failed
    mov eax, [rel g_queue_dirty]
    mov [rsp+0x30], eax
    mov eax, [rel g_batch_undo_kind]
    cmp eax, BATCH_UNDO_FAVORITE
    je .restore_favorites
    cmp eax, BATCH_UNDO_UNFAVORITE
    je .restore_favorites
    cmp eax, BATCH_UNDO_ADD_QUEUE
    je .restore_queue
    cmp eax, BATCH_UNDO_REMOVE_QUEUE
    je .restore_queue
.restore_playlist:
    mov ecx, [rel g_batch_undo_target]
    mov eax, ecx
    shl eax, 8
    lea rcx, [rel g_user_playlist_tracks]
    add rcx, rax
    lea rdx, [rel g_batch_undo_snapshot_before]
    mov r8d, [rel g_batch_undo_snapshot_count]
    call batch_copy_slots
    mov ecx, [rel g_batch_undo_target]
    lea r10, [rel g_user_playlist_counts]
    mov eax, [rel g_batch_undo_snapshot_count]
    mov [r10+rcx*4], eax
    call batch_save_playlists_transaction
    test eax, eax
    jz .playlist_failed
    jmp .undo_committed
.playlist_failed:
    mov ecx, [rel g_batch_undo_target]
    mov eax, ecx
    shl eax, 8
    lea rcx, [rel g_user_playlist_tracks]
    add rcx, rax
    lea rdx, [rel g_batch_undo_snapshot_after]
    mov r8d, [rel g_batch_undo_snapshot_after_count]
    call batch_copy_slots
    mov ecx, [rel g_batch_undo_target]
    lea r10, [rel g_user_playlist_counts]
    mov eax, [rel g_batch_undo_snapshot_after_count]
    mov [r10+rcx*4], eax
    jmp .save_failed
.restore_queue:
    lea rcx, [rel g_queue_order]
    lea rdx, [rel g_batch_undo_snapshot_before]
    mov r8d, [rel g_batch_undo_snapshot_count]
    call batch_copy_slots
    mov eax, [rel g_batch_undo_snapshot_count]
    mov [rel g_queue_count], eax
    mov dword [rel g_queue_dirty], 1
    call queue_save_file_no_notify
    test eax, eax
    jz .queue_failed
    jmp .undo_committed
.queue_failed:
    lea rcx, [rel g_queue_order]
    lea rdx, [rel g_batch_undo_snapshot_after]
    mov r8d, [rel g_batch_undo_snapshot_after_count]
    call batch_copy_slots
    mov eax, [rel g_batch_undo_snapshot_after_count]
    mov [rel g_queue_count], eax
    mov eax, [rsp+0x30]
    mov [rel g_queue_dirty], eax
    jmp .save_failed
.restore_favorites:
    lea rcx, [rel g_batch_undo_ids]
    lea rdx, [rel g_batch_undo_old_flags]
    mov r8d, [rel g_batch_undo_changed_count]
    call batch_restore_favorite_flags
    call batch_favorites_save
    test eax, eax
    jz .favorite_failed
    jmp .undo_committed
.favorite_failed:
    mov edx, 1
    cmp dword [rel g_batch_undo_kind], BATCH_UNDO_FAVORITE
    je .restore_favorite_post
    xor edx, edx
.restore_favorite_post:
    lea rcx, [rel g_batch_undo_ids]
    mov r8d, [rel g_batch_undo_changed_count]
    call batch_set_favorite_flags
    jmp .save_failed
.undo_committed:
    call batch_model_consume_undo
    mov dword [rel g_batch_feedback_mode], BATCH_FEEDBACK_UNDO_OK
    mov dword [rsp+0x34], 1
    jmp .refresh
.validation_failed:
    call batch_model_mark_undo_failed
    mov dword [rsp+0x34], 0
    jmp .redraw
.save_failed:
    call batch_model_mark_undo_failed
    mov dword [rsp+0x34], 0
.refresh:
    call rebuild_view
    call layout_update
.redraw:
    call invalidate_window
    mov eax, [rsp+0x34]
    add rsp, 0x78
    ret
.absent:
    xor eax, eax
    add rsp, 0x78
    ret
.bad_view:
    call batch_begin_stage
    call batch_finish_outcomes
    xor eax, eax
    add rsp, 0x78
    ret

show_batch_playlist_menu:
    sub rsp, 0x58
    call [__imp_CreatePopupMenu]
    test rax, rax
    jz .done
    mov [rsp+0x30], rax
    mov dword [rsp+0x48], 0
.loop:
    mov eax, [rsp+0x48]
    cmp eax, [rel g_user_playlist_count]
    jge .new_item
    mov edx, eax
    shl edx, 7
    lea r9, [rel g_user_playlist_names]
    add r9, rdx
    mov r8d, CMD_BATCH_PLAYLIST_BASE
    add r8d, eax
    mov rcx, [rsp+0x30]
    xor edx, edx
    call [__imp_AppendMenuW]
    inc dword [rsp+0x48]
    jmp .loop
.new_item:
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_BATCH_PLAYLIST_NEW
    lea r9, [rel s_new_playlist]
    call [__imp_AppendMenuW]
    lea rcx, [rsp+0x38]
    call [__imp_GetCursorPos]
    mov rcx, [rel g_hwnd]
    call [__imp_SetForegroundWindow]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, [rsp+0x38]
    mov r9d, [rsp+0x3C]
    mov rax, [rel g_hwnd]
    mov [rsp+0x20], rax
    mov qword [rsp+0x28], 0
    call [__imp_TrackPopupMenuEx]
    mov rcx, [rel g_hwnd]
    xor edx, edx
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_PostMessageW]
    mov rcx, [rsp+0x30]
    call [__imp_DestroyMenu]
.done:
    add rsp, 0x58
    ret

; 多项选择模式下绘制工具栏按钮与已选数量
draw_batch_toolbar:
    sub rsp, 0x38
    cmp dword [rel g_batch_feedback_mode], BATCH_FEEDBACK_ACTION
    je .feedback_action
    cmp dword [rel g_batch_feedback_mode], BATCH_FEEDBACK_UNDO_OK
    je .feedback_undo_ok
    cmp dword [rel g_batch_feedback_mode], BATCH_FEEDBACK_UNDO_FAILED
    je .feedback_undo_failed
    call batch_count_selected
    mov [rsp+0x20], eax
    lea rcx, [rel g_sel_count_buf]
    lea rdx, [rel s_ui_selected_fmt]
    mov r8d, eax
    xor eax, eax
    call [__imp_wsprintfW]
    lea r10, [rel g_sel_count_buf]
    jmp .feedback_ready
.feedback_action:
    lea rcx, [rel g_batch_feedback_buf]
    lea rdx, [rel s_batch_result_fmt]
    mov r8d, [rel g_batch_result_success]
    mov r9d, [rel g_batch_result_fail]
    mov eax, [rel g_batch_result_skip]
    mov [rsp+0x20], eax
    xor eax, eax
    call [__imp_wsprintfW]
    lea r10, [rel g_batch_feedback_buf]
    jmp .feedback_ready
.feedback_undo_ok:
    lea r10, [rel s_batch_undo_ok]
    jmp .feedback_ready
.feedback_undo_failed:
    lea r10, [rel s_batch_undo_failed]
.feedback_ready:
    SET_TEXT g_font_12, g_clr_text3, FLAG_LEFT, 26
    mov rcx, r10
    mov edx, [rel g_batch_all_x]
    sub edx, 278
    mov r8d, [rel g_toolbarY]
    add r8d, 11
    mov r9d, 274
    call text_line
    call batch_all_visible_selected
    lea rcx, [rel s_ui_select_all]
    test eax, eax
    jz .all_text_ok
    lea rcx, [rel s_ui_select_none]
.all_text_ok:
    SET_TEXT g_font_12, g_clr_text2, FLAG_CENTER, 26
    mov edx, [rel g_batch_all_x]
    mov r8d, [rel g_toolbarY]
    add r8d, 11
    mov r9d, 78
    call text_line
    lea rcx, [rel s_ui_add_playlist]
    mov eax, [rel g_view]
    sub eax, VIEW_USER_BASE
    js .pl_label_ok
    cmp eax, [rel g_user_playlist_count]
    jae .pl_label_ok
    lea rcx, [rel s_ui_batch_remove_playlist]
.pl_label_ok:
    SET_TEXT g_font_12, g_clr_text2, FLAG_CENTER, 26
    mov edx, [rel g_batch_playlist_x]
    mov r8d, [rel g_toolbarY]
    add r8d, 11
    mov r9d, 78
    call text_line
    lea rcx, [rel s_ui_add_queue]
    cmp dword [rel g_view], VIEW_QUEUE
    jne .queue_label_ok
    lea rcx, [rel s_ui_batch_remove_queue]
.queue_label_ok:
    SET_TEXT g_font_12, g_clr_text2, FLAG_CENTER, 26
    mov edx, [rel g_batch_queue_x]
    mov r8d, [rel g_toolbarY]
    add r8d, 11
    mov r9d, 64
    call text_line
    call batch_all_selected_favorited
    lea rcx, [rel s_ui_favorite]
    test eax, eax
    jz .fav_label_ok
    lea rcx, [rel s_ui_unfavorite]
.fav_label_ok:
    SET_TEXT g_font_12, g_clr_text2, FLAG_CENTER, 26
    mov edx, [rel g_batch_fav_x]
    mov r8d, [rel g_toolbarY]
    add r8d, 11
    mov r9d, 54
    call text_line
    SET_TEXT g_font_12, g_clr_accent, FLAG_CENTER, 26
    lea rcx, [rel s_ui_done]
    mov edx, [rel g_batch_done_x]
    mov r8d, [rel g_toolbarY]
    add r8d, 11
    mov r9d, 58
    call text_line
    add rsp, 0x38
    ret
