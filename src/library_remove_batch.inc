; ============================================================
;  ：按稳定 ID 批量移除曲库记录。
;
; 本入口只操作程序数据，不删除或改写媒体文件。一个调用只提交一次身份册、
; 各顺序/载荷域和 library.dat；跨文件仍不是 WAL。当前曲退出播放时才结束
; 统计会话并释放流，停止发生在事务提交前，回滚不会偷偷恢复声音。
; ============================================================

LIBRARY_REMOVE_IDS_PLAN_SIZE equ 80

; 计划头（dword）：status,count,active,flags,queue,custom,history,playlist,
; favorite,metadata,lyrics,cover,current,selected,settings,playback,
; survivors,old_count,reserved(2)。
LIBRARY_REMOVE_IDS_STATUS_OFFSET equ 0
LIBRARY_REMOVE_IDS_STATUS        equ 1
LIBRARY_REMOVE_IDS_EMPTY         equ 2
LIBRARY_REMOVE_IDS_NULL          equ 3
LIBRARY_REMOVE_IDS_INVALID       equ 4
LIBRARY_REMOVE_IDS_DUPLICATE     equ 5
LIBRARY_REMOVE_IDS_INACTIVE      equ 6
LIBRARY_REMOVE_IDS_TOMBSTONE     equ 7
LIBRARY_REMOVE_IDS_UNKNOWN       equ 8
LIBRARY_REMOVE_IDS_SLOT          equ 9
LIBRARY_REMOVE_IDS_DIRTY         equ 10
LIBRARY_REMOVE_IDS_REF           equ 11

LIBRARY_REMOVE_IDS_FLAG_QUEUE      equ 0x0001
LIBRARY_REMOVE_IDS_FLAG_CUSTOM     equ 0x0002
LIBRARY_REMOVE_IDS_FLAG_HISTORY    equ 0x0004
LIBRARY_REMOVE_IDS_FLAG_PLAYLIST   equ 0x0008
LIBRARY_REMOVE_IDS_FLAG_FAVORITE   equ 0x0010
LIBRARY_REMOVE_IDS_FLAG_METADATA   equ 0x0020
LIBRARY_REMOVE_IDS_FLAG_LYRICS     equ 0x0040
LIBRARY_REMOVE_IDS_FLAG_COVER      equ 0x0080
LIBRARY_REMOVE_IDS_FLAG_CURRENT    equ 0x0100
LIBRARY_REMOVE_IDS_FLAG_SELECTED   equ 0x0200
LIBRARY_REMOVE_IDS_FLAG_SETTINGS   equ 0x0400
LIBRARY_REMOVE_IDS_FLAG_PLAYBACK   equ 0x0800

LIBRARY_REMOVE_IDS_OK            equ 0
LIBRARY_REMOVE_IDS_PLAN_REJECTED equ 1
LIBRARY_REMOVE_IDS_IDENTITY_FAILED equ 2
LIBRARY_REMOVE_IDS_QUEUE_FAILED    equ 3
LIBRARY_REMOVE_IDS_CUSTOM_FAILED   equ 4
LIBRARY_REMOVE_IDS_HISTORY_FAILED  equ 5
LIBRARY_REMOVE_IDS_PLAYLIST_FAILED equ 6
LIBRARY_REMOVE_IDS_METADATA_FAILED equ 7
LIBRARY_REMOVE_IDS_LYRICS_FAILED   equ 8
LIBRARY_REMOVE_IDS_SETTINGS_FAILED equ 9
LIBRARY_REMOVE_IDS_FAVORITE_FAILED equ 10
LIBRARY_REMOVE_IDS_LIBRARY_FAILED  equ 11
LIBRARY_REMOVE_IDS_ROLLBACK_FAILED equ 12
LIBRARY_REMOVE_IDS_INTERNAL_FAILED equ 13

;  一期值故障阶段：1..10 依次在身份册至 library.dat 成功后注入失败。
;  二期值 1..10 在对应回滚重存成功后报告失败，用于验证继续恢复和重试位。
global library_remove_ids_plan, library_remove_ids
global g_library_remove_batch_test_fail_stage
global g_library_remove_batch_test_fail_restore_stage
global g_library_remove_batch_rollback_pending

section .bss
alignb 8
g_library_remove_batch_plan          resd 20
g_library_remove_batch_ids           resq MAX_TRACKS
g_library_remove_batch_map           resd MAX_TRACKS
g_library_remove_batch_target_slots  resd MAX_TRACKS
g_library_remove_batch_old_view      resd MAX_TRACKS
g_library_remove_batch_cover_target   resd 1
g_library_remove_batch_old_count      resd 1
g_library_remove_batch_survivors      resd 1
g_library_remove_batch_old_queue      resd 1
g_library_remove_batch_old_queue_dirty resd 1
g_library_remove_batch_old_custom     resd 1
g_library_remove_batch_old_custom_dirty resd 1
g_library_remove_batch_old_history    resd 1
g_library_remove_batch_old_history_dirty resd 1
g_library_remove_batch_old_playlists  resd 1
g_library_remove_batch_old_playlist_counts resd MAX_USER_PLAYLISTS
g_library_remove_batch_old_playlist_dirty resd 1
g_library_remove_batch_old_remember   resd 1
g_library_remove_batch_old_current    resd 1
g_library_remove_batch_old_selected   resd 1
g_library_remove_batch_old_cover      resd 1
g_library_remove_batch_old_cover_bmp  resd 1
g_library_remove_batch_old_bass       resd 1
g_library_remove_batch_old_intent     resd 1
g_library_remove_batch_old_active     resd 1
g_library_remove_batch_old_pos        resd 1
g_library_remove_batch_old_view_count resd 1
g_library_remove_batch_old_ctx        resd 1
g_library_remove_batch_old_ab         resd 1
g_library_remove_batch_old_timer_track resd 1
g_library_remove_batch_old_lrc_count  resd 1
g_library_remove_batch_old_lrc_custom resd 1
g_library_remove_batch_old_qsave      resd 1
g_library_remove_batch_old_csave      resd 1
g_library_remove_batch_old_hsave      resd 1
g_library_remove_batch_old_psave      resd 1
g_library_remove_batch_old_msave      resd 1
g_library_remove_batch_old_lsave      resd 1
g_library_remove_batch_old_ssave      resd 1
g_library_remove_batch_file_state     resd MAX_TRACKS
g_library_remove_batch_test_fail_stage resd 1
g_library_remove_batch_test_fail_restore_stage resd 1
g_library_remove_batch_rollback_pending resd 1
g_library_remove_batch_retry_bits      resd 1

section .text

; 本文件的私有一致性检查使用固定宽度 dword 计划头。
library_remove_batch_clear_plan:
    push rdi
    mov rdi, rcx
    xor eax, eax
    mov ecx, LIBRARY_REMOVE_IDS_PLAN_SIZE/8
    cld
    rep stosq
    pop rdi
    ret

; ecx=旧槽。命中本次目标返回 1；调用前目标槽数组已核验。
library_remove_batch_is_target:
    xor eax, eax
    xor edx, edx
.loop:
    cmp edx, [rel g_library_remove_batch_plan+4]
    jae .done
    lea r8, [rel g_library_remove_batch_target_slots]
    cmp ecx, [r8+rdx*4]
    je .yes
    inc edx
    jmp .loop
.yes:
    mov eax, 1
.done:
    ret

; rcx=槽数组，edx=项数，r8d=旧活动槽数。只验证范围，目标引用允许出现。
library_remove_batch_refs_valid:
    xor eax, eax
.loop:
    cmp eax, edx
    jae .valid
    cmp dword [rcx+rax*4], r8d
    jae .invalid
    inc eax
    jmp .loop
.valid:
    mov eax, 1
    ret
.invalid:
    xor eax, eax
    ret

; rcx=ID 数组，edx=数量，r8=80 字节计划。只写调用者输出与本文件暂存槽；
; 不改曲库、身份册、七域、设置、播放或任何磁盘文件。
library_remove_ids_plan:
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x40
    mov rbx, r8
    mov r12, rcx
    mov r13d, edx
    test rbx, rbx
    jz .null_output
    mov rcx, rbx
    call library_remove_batch_clear_plan
    test r12, r12
    jz .null
    test r13d, r13d
    jz .empty
    cmp r13d, MAX_TRACKS
    ja .invalid
    mov [rbx+4], r13d
    xor ecx, ecx
    lea r11, [rel g_library_remove_batch_ids]
.copy_ids:
    cmp ecx, r13d
    jae .ids_copied
    mov rax, [r12+rcx*8]
    mov [r11+rcx*8], rax
    inc ecx
    jmp .copy_ids
.ids_copied:
    ; 重复 ID 必须先于任何状态错误报告，调用者才能真正纠正输入。
    xor ecx, ecx
    lea r11, [rel g_library_remove_batch_ids]
.dup_outer:
    cmp ecx, r13d
    jae .dups_ok
    mov r8, [r11+rcx*8]
    lea edx, [ecx+1]
.dup_inner:
    cmp edx, r13d
    jae .dup_next
    cmp r8, [r11+rdx*8]
    je .duplicate
    inc edx
    jmp .dup_inner
.dup_next:
    inc ecx
    jmp .dup_outer
.dups_ok:
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .dirty
    cmp dword [rel g_identity_runtime_pending_save], 0
    jne .dirty
    cmp dword [rel g_identity_runtime_relink_active], 0
    jne .dirty
    cmp dword [rel g_identity_runtime_remove_active], 0
    jne .dirty
    cmp dword [rel g_identity_runtime_save_blocked], 0
    jne .dirty
    cmp dword [rel g_library_remove_batch_retry_bits], 0
    jne .dirty
    mov r14d, [rel g_track_count]
    test r14d, r14d
    jz .invalid
    cmp r14d, MAX_TRACKS
    ja .invalid
    call library_remove_p2_ids_valid
    test eax, eax
    jz .slot

    ; 逐 ID 要求恰有一个当前槽和一条 ACTIVE 身份记录。
    xor r15d, r15d
.targets:
    cmp r15d, r13d
    jae .targets_done
    lea r11, [rel g_library_remove_batch_ids]
    mov rax, [r11+r15*8]
    mov [rsp+0x30], rax
    mov rcx, rax
    lea rdx, [rsp+0x20]
    call identity_runtime_resolve_id
    cmp eax, TRACK_IDENTITY_OK
    je .slot_resolved
    cmp eax, TRACK_IDENTITY_NO_MATCH
    jne .slot
    lea r9, [rel g_library_remove_batch_target_slots]
    mov dword [r9+r15*4], -1
    jmp .record_scan_start
.slot_resolved:
    mov eax, [rsp+0x20]
    cmp eax, r14d
    jae .slot
    lea r9, [rel g_library_remove_batch_target_slots]
    mov [r9+r15*4], eax
.record_scan_start:
    mov r10, [rsp+0x30]
    lea r11, [rel g_identity_runtime_book]
    mov ecx, [r11+TRACK_IDENTITY_HDR_COUNT]
    cmp ecx, TRACK_IDENTITY_CAPACITY
    ja .slot
    xor edx, edx
    xor r8d, r8d
.records:
    cmp ecx, edx
    jbe .records_done
    mov eax, edx
    imul eax, eax, TRACK_IDENTITY_RECORD_SIZE
    lea r9, [r11+rax+TRACK_IDENTITY_HEADER_SIZE]
    cmp [r9+TRACK_IDENTITY_REC_ID], r10
    jne .record_next
    inc r8d
    mov [rsp+0x24], ecx
    mov ecx, [r9+TRACK_IDENTITY_REC_FLAGS]
    mov [rsp+0x28], ecx
    mov ecx, [rsp+0x24]
.record_next:
    inc edx
    jmp .records
.records_done:
    cmp r8d, 0
    je .unknown
    cmp r8d, 1
    jne .slot
    mov eax, [rsp+0x28]
    cmp eax, TRACK_IDENTITY_FLAG_ACTIVE
    je .active_record
    cmp eax, TRACK_IDENTITY_FLAG_TOMBSTONE
    je .tombstone
    jmp .inactive
.active_record:
    lea r9, [rel g_library_remove_batch_target_slots]
    cmp dword [r9+r15*4], -1
    je .inactive
    inc r15d
    jmp .targets
.targets_done:
    mov [rbx+8], r13d
    mov eax, r14d
    sub eax, r13d
    mov [rbx+64], eax
    mov [rbx+68], r14d
    jmp .validate_state

.validate_state:
    cmp dword [rel g_queue_dirty], 0
    jne .dirty
    cmp dword [rel g_custom_dirty], 0
    jne .dirty
    cmp dword [rel g_history_dirty], 0
    jne .dirty
    cmp dword [rel g_playlist_identity_dirty], 0
    jne .dirty
    cmp dword [rel g_queue_identity_save_blocked], 0
    jne .dirty
    cmp dword [rel g_custom_identity_save_blocked], 0
    jne .dirty
    cmp dword [rel g_history_identity_save_blocked], 0
    jne .dirty
    cmp dword [rel g_playlist_identity_save_blocked], 0
    jne .dirty
    cmp dword [rel g_meta_identity_save_blocked], 0
    jne .dirty
    cmp dword [rel g_lyrics_identity_save_blocked], 0
    jne .dirty
    cmp dword [rel g_lyrics_identity_binding_untrusted], 0
    jne .dirty
    cmp dword [rel g_settings_identity_save_blocked], 0
    jne .dirty
    mov ecx, [rel g_queue_identity_load_status]
    mov edx, 0x007
    call library_remove_p2_status_clean
    test eax, eax
    jz .dirty
    mov ecx, [rel g_custom_identity_load_status]
    mov edx, 0x007
    call library_remove_p2_status_clean
    test eax, eax
    jz .dirty
    mov ecx, [rel g_history_identity_load_status]
    mov edx, 0x007
    call library_remove_p2_status_clean
    test eax, eax
    jz .dirty
    mov ecx, [rel g_playlist_identity_load_status]
    mov edx, 0x407
    call library_remove_p2_status_clean
    test eax, eax
    jz .dirty
    mov ecx, [rel g_meta_identity_load_status]
    mov edx, 0x007
    call library_remove_p2_status_clean
    test eax, eax
    jz .dirty
    mov ecx, [rel g_lyrics_identity_load_status]
    mov edx, 0x007
    call library_remove_p2_status_clean
    test eax, eax
    jz .dirty
    mov ecx, [rel g_settings_identity_load_status]
    mov edx, 0x107
    call library_remove_p2_status_clean
    test eax, eax
    jz .dirty

    mov edx, [rel g_queue_count]
    cmp edx, MAX_TRACKS
    ja .ref
    lea rcx, [rel g_queue_order]
    mov r8d, r14d
    call library_remove_batch_refs_valid
    test eax, eax
    jz .ref
    mov edx, [rel g_custom_count]
    cmp edx, MAX_TRACKS
    ja .ref
    lea rcx, [rel g_custom_order]
    mov r8d, r14d
    call library_remove_batch_refs_valid
    test eax, eax
    jz .ref
    mov edx, [rel g_history_count]
    cmp edx, 64
    ja .ref
    lea rcx, [rel g_history_order]
    mov r8d, r14d
    call library_remove_batch_refs_valid
    test eax, eax
    jz .ref
    cmp dword [rel g_user_playlist_count], MAX_USER_PLAYLISTS
    ja .ref
    xor ecx, ecx
.plan_playlists:
    cmp ecx, [rel g_user_playlist_count]
    jae .plan_playlists_done
    lea r9, [rel g_user_playlist_counts]
    mov edx, [r9+rcx*4]
    cmp edx, 64
    ja .ref
    mov eax, ecx
    shl eax, 8
    lea r8, [rel g_user_playlist_tracks]
    lea r8, [r8+rax]
    mov eax, ecx
    mov [rsp+0x20], eax
    mov rcx, r8
    mov r8d, r14d
    call library_remove_batch_refs_valid
    test eax, eax
    jz .ref
    mov ecx, [rsp+0x20]
    inc ecx
    jmp .plan_playlists
.plan_playlists_done:
    mov eax, [rel g_settings_last_track]
    test eax, eax
    js .last_ok
    cmp eax, r14d
    jae .ref
.last_ok:
    mov eax, [rel g_current]
    cmp eax, r14d
    jae .ref
    mov eax, [rel g_selected]
    cmp eax, r14d
    jae .ref
    mov eax, [rel g_lrc_loaded]
    test eax, eax
    js .lrc_ok
    cmp eax, r14d
    jae .ref
.lrc_ok:
    mov edx, [rel g_view_count]
    cmp edx, MAX_TRACKS
    ja .ref
    lea rcx, [rel g_view_order]
    mov r8d, r14d
    call library_remove_batch_refs_valid
    test eax, eax
    jz .ref

    ; 只读影响计数。计划中的元数据/歌词/封面是目标实际存在的载荷。
    xor r15d, r15d
.scan_targets:
    cmp r15d, r13d
    jae .plan_ready
    lea r11, [rel g_library_remove_batch_target_slots]
    mov r10d, [r11+r15*4]
    mov edx, [rel g_queue_count]
    lea rcx, [rel g_queue_order]
    mov r8d, r10d
    call library_remove_count_slots
    add [rbx+16], eax
    mov edx, [rel g_custom_count]
    lea rcx, [rel g_custom_order]
    mov r8d, r10d
    call library_remove_count_slots
    add [rbx+20], eax
    mov edx, [rel g_history_count]
    lea rcx, [rel g_history_order]
    mov r8d, r10d
    call library_remove_count_slots
    add [rbx+24], eax
    xor ecx, ecx
.scan_pl:
    cmp ecx, [rel g_user_playlist_count]
    jae .scan_pl_done
    lea r11, [rel g_user_playlist_counts]
    mov edx, [r11+rcx*4]
    mov eax, ecx
    shl eax, 8
    lea r8, [rel g_user_playlist_tracks]
    lea r8, [r8+rax]
    mov eax, ecx
    mov [rsp+0x20], eax
    mov rcx, r8
    mov r8d, r10d
    call library_remove_count_slots
    add [rbx+28], eax
    mov ecx, [rsp+0x20]
    inc ecx
    jmp .scan_pl
.scan_pl_done:
    mov eax, [rel g_tracks+TRACK_SIZE*0+60]
    ; 收藏标记位于每条记录的固定偏移，下面按实际槽读取。
    mov eax, r10d
    imul eax, eax, TRACK_SIZE
    lea r11, [rel g_tracks]
    cmp byte [r11+rax+60], 0
    je .no_fav
    inc dword [rbx+32]
.no_fav:
    mov eax, r10d
    imul eax, eax, META_RECORD_BYTES
    lea r11, [rel g_meta_buf+META_HEADER_BYTES]
    add r11, rax
    xor ecx, ecx
.meta_scan:
    cmp ecx, META_RECORD_BYTES/8
    jae .meta_done
    cmp qword [r11+rcx*8], 0
    jne .meta_hit
    inc ecx
    jmp .meta_scan
.meta_hit:
    inc dword [rbx+36]
.meta_done:
    mov eax, r10d
    imul eax, eax, LYRIC_RAW_BYTES
    lea r11, [rel g_lyrics_buf+16]
    add r11, rax
    xor ecx, ecx
.lrc_scan:
    cmp ecx, LYRIC_RAW_BYTES/8
    jae .lrc_done
    cmp qword [r11+rcx*8], 0
    jne .lrc_hit
    inc ecx
    jmp .lrc_scan
.lrc_hit:
    inc dword [rbx+40]
.lrc_done:
    cmp qword [rel g_cover_img], 0
    je .cover_bmp
    cmp [rel g_cover_track], r10d
    je .cover_hit
.cover_bmp:
    cmp qword [rel g_cover_bmp], 0
    je .cover_done
    cmp [rel g_cover_bmp_track], r10d
    jne .cover_done
.cover_hit:
    inc dword [rbx+44]
.cover_done:
    cmp [rel g_current], r10d
    jne .cur_done
    inc dword [rbx+48]
    call playback_state_read
    test eax, eax
    jne .play_hit
    cmp dword [rel g_bass_stream], 0
    je .cur_done
.play_hit:
    inc dword [rbx+60]
.cur_done:
    cmp [rel g_selected], r10d
    jne .sel_done
    inc dword [rbx+52]
.sel_done:
    mov eax, [rel g_settings_last_track]
    cmp eax, r10d
    jne .set_done
    inc dword [rbx+56]
.set_done:
    inc r15d
    jmp .scan_targets
.plan_ready:
    mov edx, [rbx+16]
    test edx, edx
    jz .f1
    or dword [rbx+12], LIBRARY_REMOVE_IDS_FLAG_QUEUE
.f1:
    mov edx, [rbx+20]
    test edx, edx
    jz .f2
    or dword [rbx+12], LIBRARY_REMOVE_IDS_FLAG_CUSTOM
.f2:
    mov edx, [rbx+24]
    test edx, edx
    jz .f3
    or dword [rbx+12], LIBRARY_REMOVE_IDS_FLAG_HISTORY
.f3:
    mov edx, [rbx+28]
    test edx, edx
    jz .f4
    or dword [rbx+12], LIBRARY_REMOVE_IDS_FLAG_PLAYLIST
.f4:
    mov edx, [rbx+32]
    test edx, edx
    jz .f5
    or dword [rbx+12], LIBRARY_REMOVE_IDS_FLAG_FAVORITE
.f5:
    mov edx, [rbx+36]
    test edx, edx
    jz .f6
    or dword [rbx+12], LIBRARY_REMOVE_IDS_FLAG_METADATA
.f6:
    mov edx, [rbx+40]
    test edx, edx
    jz .f7
    or dword [rbx+12], LIBRARY_REMOVE_IDS_FLAG_LYRICS
.f7:
    mov edx, [rbx+44]
    test edx, edx
    jz .f8
    or dword [rbx+12], LIBRARY_REMOVE_IDS_FLAG_COVER
.f8:
    mov edx, [rbx+48]
    test edx, edx
    jz .f9
    or dword [rbx+12], LIBRARY_REMOVE_IDS_FLAG_CURRENT
.f9:
    mov edx, [rbx+52]
    test edx, edx
    jz .f10
    or dword [rbx+12], LIBRARY_REMOVE_IDS_FLAG_SELECTED
.f10:
    mov edx, [rbx+56]
    test edx, edx
    jz .f11
    or dword [rbx+12], LIBRARY_REMOVE_IDS_FLAG_SETTINGS
.f11:
    cmp dword [rbx+60], 0
    je .play_flag_done
    or dword [rbx+12], LIBRARY_REMOVE_IDS_FLAG_PLAYBACK
.play_flag_done:
    mov dword [rbx], LIBRARY_REMOVE_IDS_STATUS
    jmp .return

.null_output:
    mov eax, LIBRARY_REMOVE_IDS_NULL
    ret
.null:
    mov eax, LIBRARY_REMOVE_IDS_NULL
    jmp .status
.empty:
    mov eax, LIBRARY_REMOVE_IDS_EMPTY
    jmp .status
.invalid:
    mov eax, LIBRARY_REMOVE_IDS_INVALID
    jmp .status
.duplicate:
    mov eax, LIBRARY_REMOVE_IDS_DUPLICATE
    jmp .status
.inactive:
    mov eax, LIBRARY_REMOVE_IDS_INACTIVE
    jmp .status
.tombstone:
    mov eax, LIBRARY_REMOVE_IDS_TOMBSTONE
    jmp .status
.unknown:
    mov eax, LIBRARY_REMOVE_IDS_UNKNOWN
    jmp .status
.slot:
    mov eax, LIBRARY_REMOVE_IDS_SLOT
    jmp .status
.dirty:
    mov eax, LIBRARY_REMOVE_IDS_DIRTY
    jmp .status
.ref:
    mov eax, LIBRARY_REMOVE_IDS_REF
.status:
    mov [rbx], eax
.return:
    add rsp, 0x40
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; 固定内存前像。 的定长前像覆盖曲目、槽、元数据/歌词/原字段和四个
; 列表； 再覆盖计数、dirty、播放/选择、视图、文件状态以及派生缓存。
library_remove_batch_snapshot:
    sub rsp, 0x28
    call library_remove_p2_snapshot
    mov eax, [rel g_track_count]
    mov [rel g_library_remove_batch_old_count], eax
    mov eax, [rel g_queue_count]
    mov [rel g_library_remove_batch_old_queue], eax
    mov eax, [rel g_queue_dirty]
    mov [rel g_library_remove_batch_old_queue_dirty], eax
    mov eax, [rel g_custom_count]
    mov [rel g_library_remove_batch_old_custom], eax
    mov eax, [rel g_custom_dirty]
    mov [rel g_library_remove_batch_old_custom_dirty], eax
    mov eax, [rel g_history_count]
    mov [rel g_library_remove_batch_old_history], eax
    mov eax, [rel g_history_dirty]
    mov [rel g_library_remove_batch_old_history_dirty], eax
    mov eax, [rel g_user_playlist_count]
    mov [rel g_library_remove_batch_old_playlists], eax
    mov eax, [rel g_playlist_identity_dirty]
    mov [rel g_library_remove_batch_old_playlist_dirty], eax
    lea rcx, [rel g_library_remove_batch_old_playlist_counts]
    lea rdx, [rel g_user_playlist_counts]
    mov r8d, MAX_USER_PLAYLISTS*4
    call library_remove_p2_copy
    mov eax, [rel g_settings_remember]
    mov [rel g_library_remove_batch_old_remember], eax
    mov eax, [rel g_current]
    mov [rel g_library_remove_batch_old_current], eax
    mov eax, [rel g_selected]
    mov [rel g_library_remove_batch_old_selected], eax
    mov eax, [rel g_cover_track]
    mov [rel g_library_remove_batch_old_cover], eax
    mov eax, [rel g_cover_bmp_track]
    mov [rel g_library_remove_batch_old_cover_bmp], eax
    mov eax, [rel g_bass_stream]
    mov [rel g_library_remove_batch_old_bass], eax
    mov eax, [rel g_play_intent]
    mov [rel g_library_remove_batch_old_intent], eax
    mov eax, [rel g_bass_active_state]
    mov [rel g_library_remove_batch_old_active], eax
    mov eax, [rel g_pos_tenths]
    mov [rel g_library_remove_batch_old_pos], eax
    mov eax, [rel g_view_count]
    mov [rel g_library_remove_batch_old_view_count], eax
    lea rcx, [rel g_library_remove_batch_old_view]
    lea rdx, [rel g_view_order]
    mov r8d, MAX_TRACKS*4
    call library_remove_p2_copy
    mov eax, [rel g_ctx_track]
    mov [rel g_library_remove_batch_old_ctx], eax
    mov eax, [rel g_ab_track]
    mov [rel g_library_remove_batch_old_ab], eax
    mov eax, [rel g_timer_desktop_track]
    mov [rel g_library_remove_batch_old_timer_track], eax
    mov eax, [rel g_lrc_count]
    mov [rel g_library_remove_batch_old_lrc_count], eax
    mov eax, [rel g_lrc_custom]
    mov [rel g_library_remove_batch_old_lrc_custom], eax
    mov eax, [rel g_queue_identity_save_status]
    mov [rel g_library_remove_batch_old_qsave], eax
    mov eax, [rel g_custom_identity_save_status]
    mov [rel g_library_remove_batch_old_csave], eax
    mov eax, [rel g_history_identity_save_status]
    mov [rel g_library_remove_batch_old_hsave], eax
    mov eax, [rel g_playlist_identity_save_status]
    mov [rel g_library_remove_batch_old_psave], eax
    mov eax, [rel g_meta_identity_save_status]
    mov [rel g_library_remove_batch_old_msave], eax
    mov eax, [rel g_lyrics_identity_save_status]
    mov [rel g_library_remove_batch_old_lsave], eax
    mov eax, [rel g_settings_identity_save_status]
    mov [rel g_library_remove_batch_old_ssave], eax
    lea rcx, [rel g_library_remove_batch_file_state]
    lea rdx, [rel g_track_file_state]
    mov r8d, MAX_TRACKS*4
    call library_remove_p2_copy
    add rsp, 0x28
    ret

library_remove_batch_restore_memory:
    sub rsp, 0x28
    call library_remove_p2_restore_memory
    lea rcx, [rel g_queue_order]
    lea rdx, [rel g_library_remove_p2_queue]
    mov r8d, MAX_TRACKS*4
    call library_remove_p2_copy
    lea rcx, [rel g_user_playlist_tracks]
    lea rdx, [rel g_library_remove_p2_playlists]
    mov r8d, MAX_USER_PLAYLISTS*64*4
    call library_remove_p2_copy
    mov eax, [rel g_library_remove_batch_old_count]
    mov [rel g_track_count], eax
    mov eax, [rel g_library_remove_batch_old_queue]
    mov [rel g_queue_count], eax
    mov eax, [rel g_library_remove_batch_old_queue_dirty]
    mov [rel g_queue_dirty], eax
    mov eax, [rel g_library_remove_batch_old_custom]
    mov [rel g_custom_count], eax
    mov eax, [rel g_library_remove_batch_old_custom_dirty]
    mov [rel g_custom_dirty], eax
    mov eax, [rel g_library_remove_batch_old_history]
    mov [rel g_history_count], eax
    mov eax, [rel g_library_remove_batch_old_history_dirty]
    mov [rel g_history_dirty], eax
    mov eax, [rel g_library_remove_batch_old_playlists]
    mov [rel g_user_playlist_count], eax
    lea rcx, [rel g_user_playlist_counts]
    lea rdx, [rel g_library_remove_batch_old_playlist_counts]
    mov r8d, MAX_USER_PLAYLISTS*4
    call library_remove_p2_copy
    mov eax, [rel g_library_remove_batch_old_playlist_dirty]
    mov [rel g_playlist_identity_dirty], eax
    mov eax, [rel g_library_remove_batch_old_remember]
    mov [rel g_settings_remember], eax
    mov eax, [rel g_library_remove_batch_old_current]
    mov [rel g_current], eax
    mov eax, [rel g_library_remove_batch_old_selected]
    mov [rel g_selected], eax
    mov eax, [rel g_library_remove_batch_old_cover]
    mov [rel g_cover_track], eax
    mov eax, [rel g_library_remove_batch_old_cover_bmp]
    mov [rel g_cover_bmp_track], eax
    mov ecx, [rel g_library_remove_batch_old_intent]
    mov edx, [rel g_library_remove_batch_old_active]
    mov r8d, [rel g_library_remove_batch_old_bass]
    call playback_state_restore
    mov eax, [rel g_library_remove_batch_old_pos]
    mov [rel g_pos_tenths], eax
    mov eax, [rel g_library_remove_batch_old_view_count]
    mov [rel g_view_count], eax
    lea rcx, [rel g_view_order]
    lea rdx, [rel g_library_remove_batch_old_view]
    mov r8d, MAX_TRACKS*4
    call library_remove_p2_copy
    mov eax, [rel g_library_remove_batch_old_ctx]
    mov [rel g_ctx_track], eax
    mov eax, [rel g_library_remove_batch_old_ab]
    mov [rel g_ab_track], eax
    mov eax, [rel g_library_remove_batch_old_timer_track]
    mov [rel g_timer_desktop_track], eax
    mov eax, [rel g_library_remove_batch_old_lrc_count]
    mov [rel g_lrc_count], eax
    mov eax, [rel g_library_remove_batch_old_lrc_custom]
    mov [rel g_lrc_custom], eax
    mov eax, [rel g_library_remove_batch_old_qsave]
    mov [rel g_queue_identity_save_status], eax
    mov eax, [rel g_library_remove_batch_old_csave]
    mov [rel g_custom_identity_save_status], eax
    mov eax, [rel g_library_remove_batch_old_hsave]
    mov [rel g_history_identity_save_status], eax
    mov eax, [rel g_library_remove_batch_old_psave]
    mov [rel g_playlist_identity_save_status], eax
    mov eax, [rel g_library_remove_batch_old_msave]
    mov [rel g_meta_identity_save_status], eax
    mov eax, [rel g_library_remove_batch_old_lsave]
    mov [rel g_lyrics_identity_save_status], eax
    mov eax, [rel g_library_remove_batch_old_ssave]
    mov [rel g_settings_identity_save_status], eax
    lea rcx, [rel g_track_file_state]
    lea rdx, [rel g_library_remove_batch_file_state]
    mov r8d, MAX_TRACKS*4
    call library_remove_p2_copy
    add rsp, 0x28
    ret

; ecx=旧槽并返回新槽（目标为 -1）。索引寻址不能写成 [rel base+reg]，
; x64 会失去 RIP 相对语义；所有槽映射读取统一经此叶函数。
library_remove_batch_map_get:
    lea r10, [rel g_library_remove_batch_map]
    mov eax, [r10+rcx*4]
    ret

; 由目标槽建立唯一 old→new 映射；目标项为 -1。
library_remove_batch_build_map:
    sub rsp, 0x28
    xor eax, eax
    xor r8d, r8d
.loop:
    cmp eax, [rel g_library_remove_batch_old_count]
    jae .done
    mov ecx, eax
    push rax
    push r8
    call library_remove_batch_is_target
    pop r8
    pop rdx
    test eax, eax
    jnz .removed
    lea r9, [rel g_library_remove_batch_map]
    mov [r9+rdx*4], r8d
    inc r8d
    mov eax, edx
    inc eax
    jmp .loop
.removed:
    lea r9, [rel g_library_remove_batch_map]
    mov dword [r9+rdx*4], -1
    mov eax, edx
    inc eax
    jmp .loop
.done:
    mov [rel g_library_remove_batch_survivors], r8d
    add rsp, 0x28
    ret

; 固定记录数组按映射前移；幸存项紧跟，未占用区全部清零。
; rcx=base，edx=记录长度，r8d=旧数量。
library_remove_batch_compact_records:
    push rbx
    push r12
    push r13
    push r14
    sub rsp, 0x28
    mov r12, rcx
    mov r13d, edx
    mov r14d, r8d
    xor ebx, ebx
.copy:
    cmp ebx, r14d
    jae .clear
    lea r11, [rel g_library_remove_batch_map]
    mov eax, [r11+rbx*4]
    test eax, eax
    js .next
    mov rcx, rax
    imul rcx, r13
    add rcx, r12
    mov rdx, rbx
    imul rdx, r13
    add rdx, r12
    mov r8d, r13d
    call library_remove_p2_copy
.next:
    inc ebx
    jmp .copy
.clear:
    mov eax, [rel g_library_remove_batch_survivors]
    imul rcx, rax, 1
    imul rcx, r13
    add rcx, r12
    mov eax, MAX_TRACKS
    sub eax, [rel g_library_remove_batch_survivors]
    imul eax, r13d
    mov edx, eax
    call library_remove_p2_zero
    add rsp, 0x28
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; 顺序数组删目标全部出现项，幸存旧槽经映射变为新槽。
; rcx=数组，rdx=count dword。
library_remove_batch_compact_refs:
    mov r8d, [rdx]
    xor r9d, r9d
    xor r10d, r10d
.loop:
    cmp r9d, r8d
    jae .done
    mov eax, [rcx+r9*4]
    lea r11, [rel g_library_remove_batch_map]
    mov eax, [r11+rax*4]
    test eax, eax
    js .next
    mov [rcx+r10*4], eax
    inc r10d
.next:
    inc r9d
    jmp .loop
.done:
    mov [rdx], r10d
    ret

; ecx=被移除的旧槽。先沿旧视图找后续幸存项，再找视图中前项；当前项
; 不在视图时退化到曲库的后续/前项。返回新槽，无幸存项返回 0。
library_remove_batch_next_slot:
    sub rsp, 0x28
    mov r11d, ecx
    xor r8d, r8d
    xor r9d, r9d
.find_position:
    cmp r8d, [rel g_library_remove_batch_old_view_count]
    jae .not_in_view
    lea rcx, [rel g_library_remove_batch_old_view]
    cmp [rcx+r8*4], r11d
    je .after_position
    inc r8d
    jmp .find_position
.after_position:
    mov r9d, r8d
    inc r9d
.view_forward:
    cmp r9d, [rel g_library_remove_batch_old_view_count]
    jae .view_backward_start
    lea r10, [rel g_library_remove_batch_old_view]
    mov eax, [r10+r9*4]
    mov ecx, eax
    call library_remove_batch_map_get
    test eax, eax
    jns .return
    inc r9d
    jmp .view_forward
.view_backward_start:
    mov r9d, r8d
.view_backward:
    test r9d, r9d
    jz .not_in_view
    dec r9d
    lea r10, [rel g_library_remove_batch_old_view]
    mov eax, [r10+r9*4]
    mov ecx, eax
    call library_remove_batch_map_get
    test eax, eax
    jns .return
    jmp .view_backward
.not_in_view:
    mov r9d, r11d
    inc r9d
.main_forward:
    cmp r9d, [rel g_library_remove_batch_old_count]
    jae .main_backward_start
    mov ecx, r9d
    call library_remove_batch_map_get
    test eax, eax
    jns .return
    inc r9d
    jmp .main_forward
.main_backward_start:
    mov r9d, r11d
.main_backward:
    test r9d, r9d
    jz .none
    dec r9d
    mov ecx, r9d
    call library_remove_batch_map_get
    test eax, eax
    jns .return
    jmp .main_backward
.none:
    xor eax, eax
.return:
    add rsp, 0x28
    ret

; 所有持久数组、设置和派生槽缓存使用同一映射更新。进入时身份册仍是
; 活动前像；下一位调用者必须先把整批墓碑一次性保存。
library_remove_batch_mutate:
    sub rsp, 0x38
    call library_remove_batch_build_map
    mov dword [rel g_library_remove_batch_cover_target], 0

    ; 先保留旧视图中的当前/选中后继选择，再压缩视图与曲库槽。
    mov eax, [rel g_library_remove_batch_old_current]
    mov ecx, eax
    call library_remove_batch_map_get
    mov edx, eax
    test edx, edx
    js .current_choose
    mov [rel g_current], edx
    jmp .current_done
.current_choose:
    mov ecx, [rel g_library_remove_batch_old_current]
    call library_remove_batch_next_slot
    mov [rel g_current], eax
.current_done:
    mov eax, [rel g_library_remove_batch_old_selected]
    mov ecx, eax
    call library_remove_batch_map_get
    mov edx, eax
    test edx, edx
    js .selected_choose
    mov [rel g_selected], edx
    jmp .selected_done
.selected_choose:
    mov ecx, [rel g_library_remove_batch_old_selected]
    call library_remove_batch_next_slot
    mov [rel g_selected], eax
.selected_done:

    ; 元数据/歌词记录含封面路径，按目标槽删除并前移；末尾到容量都清零，
    ; 因而不会把已删目标载荷留给下一首。
    lea rcx, [rel g_meta_buf+META_HEADER_BYTES]
    mov edx, META_RECORD_BYTES
    mov r8d, [rel g_library_remove_batch_old_count]
    call library_remove_batch_compact_records
    lea rcx, [rel g_lyrics_buf+16]
    mov edx, LYRIC_RAW_BYTES
    mov r8d, [rel g_library_remove_batch_old_count]
    call library_remove_batch_compact_records
    lea rcx, [rel g_meta_orig_title]
    mov edx, 8
    mov r8d, [rel g_library_remove_batch_old_count]
    call library_remove_batch_compact_records
    lea rcx, [rel g_meta_orig_artist]
    mov edx, 8
    mov r8d, [rel g_library_remove_batch_old_count]
    call library_remove_batch_compact_records
    lea rcx, [rel g_meta_orig_album]
    mov edx, 8
    mov r8d, [rel g_library_remove_batch_old_count]
    call library_remove_batch_compact_records
    lea rcx, [rel g_tracks]
    mov edx, TRACK_SIZE
    mov r8d, [rel g_library_remove_batch_old_count]
    call library_remove_batch_compact_records
    lea rcx, [rel g_identity_runtime_slot_ids]
    mov edx, 8
    mov r8d, [rel g_library_remove_batch_old_count]
    call library_remove_batch_compact_records
    mov eax, [rel g_library_remove_batch_survivors]
    mov [rel g_track_count], eax

    lea rcx, [rel g_queue_order]
    lea rdx, [rel g_queue_count]
    call library_remove_batch_compact_refs
    lea rcx, [rel g_custom_order]
    lea rdx, [rel g_custom_count]
    call library_remove_batch_compact_refs
    lea rcx, [rel g_history_order]
    lea rdx, [rel g_history_count]
    call library_remove_batch_compact_refs
    mov dword [rsp+0x20], 0
.playlists:
    mov eax, [rsp+0x20]
    cmp eax, [rel g_user_playlist_count]
    jae .playlists_done
    mov eax, [rsp+0x20]
    shl eax, 8
    lea rcx, [rel g_user_playlist_tracks]
    add rcx, rax
    mov eax, [rsp+0x20]
    shl eax, 2
    lea rdx, [rel g_user_playlist_counts]
    add rdx, rax
    call library_remove_batch_compact_refs
    inc dword [rsp+0x20]
    jmp .playlists
.playlists_done:
    mov eax, [rel g_settings_last_track]
    test eax, eax
    js .last_done
    mov ecx, eax
    call library_remove_batch_map_get
    mov [rel g_settings_last_track], eax
.last_done:

    ; 视图也是旧槽顺序；目标项删除，幸存项仍保持原有相对顺序。
    lea rcx, [rel g_view_order]
    lea rdx, [rel g_view_count]
    call library_remove_batch_compact_refs
    lea r10, [rel g_library_remove_batch_file_state]
    lea r11, [rel g_track_file_state]
    lea r9, [rel g_library_remove_batch_map]
    xor ecx, ecx
    xor edx, edx
.file_state:
    cmp ecx, [rel g_library_remove_batch_old_count]
    jae .file_done
    cmp dword [r9+rcx*4], -1
    je .file_next
    mov eax, [r10+rcx*4]
    mov [r11+rdx*4], eax
    inc edx
.file_next:
    inc ecx
    jmp .file_state
.file_done:
    mov [rel g_library_remove_batch_survivors], edx
.file_clear:
    cmp edx, MAX_TRACKS
    jae .file_cleared
    mov dword [r11+rdx*4], 0
    inc edx
    jmp .file_clear
.file_cleared:

    ; 当前曲目标被移除时播放状态已先停止；位置清零语义只属于这个分支。
    mov eax, [rel g_library_remove_batch_old_current]
    mov ecx, eax
    call library_remove_batch_map_get
    cmp eax, -1
    jne .pos_done
    mov dword [rel g_pos_tenths], 0
    mov dword [rel g_timer_desktop_pos], 0
.pos_done:
    mov eax, [rel g_library_remove_batch_old_cover]
    test eax, eax
    js .cover_done
    mov ecx, eax
    call library_remove_batch_map_get
    cmp eax, -1
    jne .cover_map
    mov dword [rel g_cover_track], -1
    cmp qword [rel g_cover_img], 0
    je .cover_done
    mov dword [rel g_library_remove_batch_cover_target], 1
    jmp .cover_done
.cover_map:
    mov [rel g_cover_track], eax
.cover_done:
    mov eax, [rel g_library_remove_batch_old_cover_bmp]
    test eax, eax
    js .bmp_done
    mov ecx, eax
    call library_remove_batch_map_get
    cmp eax, -1
    jne .bmp_map
    mov dword [rel g_cover_bmp_track], -1
    cmp qword [rel g_cover_bmp], 0
    je .bmp_done
    mov dword [rel g_library_remove_batch_cover_target], 1
    jmp .bmp_done
.bmp_map:
    mov [rel g_cover_bmp_track], eax
.bmp_done:

    mov eax, [rel g_library_remove_p2_old_lrc]
    test eax, eax
    js .lrc_done
    mov ecx, eax
    call library_remove_batch_map_get
    cmp eax, -1
    jne .lrc_map
    mov dword [rel g_lrc_loaded], -1
    mov dword [rel g_lrc_count], 0
    mov dword [rel g_lrc_custom], 0
    jmp .lrc_done
.lrc_map:
    mov [rel g_lrc_loaded], eax
.lrc_done:

    ; 非持久菜单/桌面歌词/AB 缓存仅保存槽号，不把失效目标重新绑定。
    mov eax, [rel g_library_remove_batch_old_ctx]
    test eax, eax
    js .ctx_done
    mov ecx, eax
    call library_remove_batch_map_get
    mov [rel g_ctx_track], eax
.ctx_done:
    mov eax, [rel g_library_remove_batch_old_ab]
    test eax, eax
    js .ab_done
    mov ecx, eax
    call library_remove_batch_map_get
    test eax, eax
    jns .ab_store
    mov eax, -1
.ab_store:
    mov [rel g_ab_track], eax
.ab_done:
    mov eax, [rel g_library_remove_batch_old_timer_track]
    test eax, eax
    js .timer_done
    mov ecx, eax
    call library_remove_batch_map_get
    mov [rel g_timer_desktop_track], eax
.timer_done:
    mov dword [rel g_playlist_identity_dirty], 1
    add rsp, 0x38
    ret

; 保存阶段只用于隔离探针。匹配一次后清掉，后续真正回滚不会被它再次打断。
library_remove_batch_test_fail:
    cmp ecx, [rel g_library_remove_batch_test_fail_stage]
    jne .pass
    mov dword [rel g_library_remove_batch_test_fail_stage], 0
    xor eax, eax
    ret
.pass:
    mov eax, 1
    ret

library_remove_batch_restore_trigger:
    cmp ecx, [rel g_library_remove_batch_test_fail_restore_stage]
    jne .pass
    mov dword [rel g_library_remove_batch_test_fail_restore_stage], 0
    xor eax, eax
    ret
.pass:
    mov eax, 1
    ret

library_remove_batch_mark_retry:
    or [rel g_library_remove_batch_retry_bits], eax
    mov dword [rel g_library_remove_batch_rollback_pending], 1
    ret

library_remove_batch_identity_prepare:
    sub rsp, 0x28
    lea rcx, [rel g_library_remove_batch_ids]
    mov edx, [rel g_library_remove_batch_plan+4]
    call identity_runtime_prepare_remove_ids
    test eax, eax
    jnz .failed
    mov ecx, 1
    call library_remove_batch_test_fail
    test eax, eax
    jz .failed
    mov eax, 1
    jmp .done
.failed:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

%macro LIBRARY_REMOVE_BATCH_SAVE 3
%1:
    sub rsp, 0x28
    call %2
    test eax, eax
    jz .failed
    mov ecx, %3
    call library_remove_batch_test_fail
    test eax, eax
    jz .failed
    mov eax, 1
    jmp .done
.failed:
    xor eax, eax
.done:
    add rsp, 0x28
    ret
%endmacro

LIBRARY_REMOVE_BATCH_SAVE library_remove_batch_save_queue, library_remove_p2_save_queue, 2
LIBRARY_REMOVE_BATCH_SAVE library_remove_batch_save_custom, library_remove_p2_save_custom, 3
LIBRARY_REMOVE_BATCH_SAVE library_remove_batch_save_history, library_remove_p2_save_history, 4
LIBRARY_REMOVE_BATCH_SAVE library_remove_batch_save_playlists, library_remove_p2_save_playlists, 5
LIBRARY_REMOVE_BATCH_SAVE library_remove_batch_save_favorites, library_remove_p2_save_favorites, 9

; 全空曲库的合法结果没有活动槽 ID：元数据/歌词写同摘要屏障，设置把
; last_track 写成无目标。普通  入口不接受这些结果， 事务明确接受。
library_remove_batch_save_metadata:
    sub rsp, 0x28
    call metadata_save_no_notify
    test eax, eax
    jz .failed
    cmp dword [rel g_meta_identity_save_status], META_IDS_SAVE_ACTIVE
    je .saved
    cmp dword [rel g_track_count], 0
    jne .failed
    cmp dword [rel g_meta_identity_save_status], META_IDS_SAVE_NO_ID
    je .saved
.saved:
    mov ecx, 6
    call library_remove_batch_test_fail
    test eax, eax
    jz .failed
    mov eax, 1
    jmp .done
.failed:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

library_remove_batch_save_lyrics:
    sub rsp, 0x28
    call lyrics_save_no_notify
    test eax, eax
    jz .failed
    cmp dword [rel g_lyrics_identity_save_status], LYRICS_IDS_SAVE_ACTIVE
    je .saved
    cmp dword [rel g_track_count], 0
    jne .failed
    cmp dword [rel g_lyrics_identity_save_status], LYRICS_IDS_SAVE_BARRIER
    jne .failed
.saved:
    mov ecx, 7
    call library_remove_batch_test_fail
    test eax, eax
    jz .failed
    mov eax, 1
    jmp .done
.failed:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

library_remove_batch_save_settings:
    sub rsp, 0x28
    call settings_save_no_notify
    test eax, eax
    jz .failed
    cmp dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_ACTIVE
    je .saved
    cmp dword [rel g_settings_last_track], 0
    jns .failed
    cmp dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_INACTIVE
    je .saved
    cmp dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_NO_ID
    jne .failed
.saved:
    mov ecx, 8
    call library_remove_batch_test_fail
    test eax, eax
    jz .failed
    mov eax, 1
    jmp .done
.failed:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

library_remove_batch_save_library:
    sub rsp, 0x28
    call save_library_no_notify
    test eax, eax
    jz .failed
    mov ecx, 10
    call library_remove_batch_test_fail
    test eax, eax
    jz .failed
    mov eax, 1
    jmp .done
.failed:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

; 回滚调用真实重存，再把失败位带回调用者；顺序与提交相同。
%macro LIBRARY_REMOVE_BATCH_RESTORE 4
%1:
    sub rsp, 0x28
    call %2
    test eax, eax
    jz .failed
    mov ecx, %4
    call library_remove_batch_restore_trigger
    test eax, eax
    jz .failed
    mov eax, 1
    jmp .done
.failed:
    mov eax, %3
    call library_remove_batch_mark_retry
    xor eax, eax
.done:
    add rsp, 0x28
    ret
%endmacro

LIBRARY_REMOVE_BATCH_RESTORE library_remove_batch_restore_queue, library_remove_p2_save_queue, 2, 2
LIBRARY_REMOVE_BATCH_RESTORE library_remove_batch_restore_custom, library_remove_p2_save_custom, 4, 3
LIBRARY_REMOVE_BATCH_RESTORE library_remove_batch_restore_history, library_remove_p2_save_history, 8, 4
LIBRARY_REMOVE_BATCH_RESTORE library_remove_batch_restore_playlists, library_remove_p2_save_playlists, 16, 5
LIBRARY_REMOVE_BATCH_RESTORE library_remove_batch_restore_favorites, library_remove_p2_save_favorites, 256, 9

library_remove_batch_restore_metadata:
    sub rsp, 0x28
    call metadata_save_no_notify
    test eax, eax
    jz .failed
    cmp dword [rel g_meta_identity_save_status], META_IDS_SAVE_ACTIVE
    je .saved
    cmp dword [rel g_track_count], 0
    jne .failed
    cmp dword [rel g_meta_identity_save_status], META_IDS_SAVE_NO_ID
    je .saved
.saved:
    mov ecx, 6
    call library_remove_batch_restore_trigger
    test eax, eax
    jz .failed
    mov eax, 1
    jmp .done
.failed:
    mov eax, 32
    call library_remove_batch_mark_retry
    xor eax, eax
.done:
    add rsp, 0x28
    ret

library_remove_batch_restore_lyrics:
    sub rsp, 0x28
    call lyrics_save_no_notify
    test eax, eax
    jz .failed
    cmp dword [rel g_lyrics_identity_save_status], LYRICS_IDS_SAVE_ACTIVE
    je .saved
    cmp dword [rel g_track_count], 0
    jne .failed
    cmp dword [rel g_lyrics_identity_save_status], LYRICS_IDS_SAVE_BARRIER
    jne .failed
.saved:
    mov ecx, 7
    call library_remove_batch_restore_trigger
    test eax, eax
    jz .failed
    mov eax, 1
    jmp .done
.failed:
    mov eax, 64
    call library_remove_batch_mark_retry
    xor eax, eax
.done:
    add rsp, 0x28
    ret

library_remove_batch_restore_settings:
    sub rsp, 0x28
    call settings_save_no_notify
    test eax, eax
    jz .failed
    cmp dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_ACTIVE
    je .saved
    cmp dword [rel g_settings_last_track], 0
    jns .failed
    cmp dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_INACTIVE
    je .saved
    cmp dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_NO_ID
    jne .failed
.saved:
    mov ecx, 8
    call library_remove_batch_restore_trigger
    test eax, eax
    jz .failed
    mov eax, 1
    jmp .done
.failed:
    mov eax, 128
    call library_remove_batch_mark_retry
    xor eax, eax
.done:
    add rsp, 0x28
    ret

library_remove_batch_restore_library:
    sub rsp, 0x28
    call save_library_no_notify
    test eax, eax
    jz .failed
    mov ecx, 10
    call library_remove_batch_restore_trigger
    test eax, eax
    jz .failed
    mov eax, 1
    jmp .done
.failed:
    mov eax, 512
    call library_remove_batch_mark_retry
    xor eax, eax
.done:
    add rsp, 0x28
    ret

; 身份册保存恢复失败会由 identity runtime 保留 pending；这里只把它投影到
; 统一重试位，并继续恢复其它旧像。
library_remove_batch_restore_identity:
    sub rsp, 0x28
    call identity_runtime_remove_restore
    test eax, eax
    jnz .failed
    mov eax, 1
    jmp .done
.failed:
    mov eax, 1
    call library_remove_batch_mark_retry
    xor eax, eax
.done:
    add rsp, 0x28
    ret

library_remove_batch_restore_disk:
    sub rsp, 0x48
    mov dword [rsp+0x20], 1
    call library_remove_batch_restore_identity
    test eax, eax
    jnz .queue
    mov dword [rsp+0x20], 0
.queue:
    call library_remove_batch_restore_queue
    test eax, eax
    jnz .custom
    mov dword [rsp+0x20], 0
.custom:
    call library_remove_batch_restore_custom
    test eax, eax
    jnz .history
    mov dword [rsp+0x20], 0
.history:
    call library_remove_batch_restore_history
    test eax, eax
    jnz .playlists
    mov dword [rsp+0x20], 0
.playlists:
    call library_remove_batch_restore_playlists
    test eax, eax
    jnz .metadata
    mov dword [rsp+0x20], 0
.metadata:
    call library_remove_batch_restore_metadata
    test eax, eax
    jnz .lyrics
    mov dword [rsp+0x20], 0
.lyrics:
    call library_remove_batch_restore_lyrics
    test eax, eax
    jnz .settings
    mov dword [rsp+0x20], 0
.settings:
    call library_remove_batch_restore_settings
    test eax, eax
    jnz .favorites
    mov dword [rsp+0x20], 0
.favorites:
    call library_remove_batch_restore_favorites
    test eax, eax
    jnz .library
    mov dword [rsp+0x20], 0
.library:
    call library_remove_batch_restore_library
    test eax, eax
    jnz .done
    mov dword [rsp+0x20], 0
.done:
    ; 内存旧像已恢复；失败的重存域仍保留 dirty，供现有 flush 重试。
    test dword [rel g_library_remove_batch_retry_bits], 2
    jz .q_dirty
    mov dword [rel g_queue_dirty], 1
.q_dirty:
    test dword [rel g_library_remove_batch_retry_bits], 4
    jz .c_dirty
    mov dword [rel g_custom_dirty], 1
.c_dirty:
    test dword [rel g_library_remove_batch_retry_bits], 8
    jz .h_dirty
    mov dword [rel g_history_dirty], 1
.h_dirty:
    test dword [rel g_library_remove_batch_retry_bits], 16
    jz .answer
    mov dword [rel g_playlist_identity_dirty], 1
.answer:
    mov eax, [rsp+0x20]
    add rsp, 0x48
    ret

; rcx=稳定 ID 数组，edx=1..MAX_TRACKS。成功返回 0。输入/状态拒绝发生在
; 任何停止、内存压缩或写盘之前；提交后的派生 UI 由窗口线程重绘。
library_remove_ids:
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x40
    mov r12, rcx
    mov r13d, edx
    mov rcx, r12
    mov edx, r13d
    mov rcx, r12
    mov edx, r13d
    lea r8, [rel g_library_remove_batch_plan]
    call library_remove_ids_plan
    cmp dword [rel g_library_remove_batch_plan+LIBRARY_REMOVE_IDS_STATUS_OFFSET], LIBRARY_REMOVE_IDS_STATUS
    jne .plan_rejected

    ; 只读规划已经核验 current 是活动槽。当前曲退出前先按正常边界结束
    ; 统计会话；随后释放解码流且不回设未完成状态。失败时保留这次停止。
    mov ecx, [rel g_current]
    call library_remove_batch_is_target
    test eax, eax
    jz .snapshot
    call history_stats_store_finish
    xor ecx, ecx
    call playback_state_set_intent
    call bass_release_stream

.snapshot:
    call library_remove_batch_snapshot
    call library_remove_batch_mutate

    ; 身份册是第一个持久提交点且整批只保存一次。
    call library_remove_batch_identity_prepare
    test eax, eax
    jz .identity_failed
    call library_remove_batch_save_queue
    test eax, eax
    jz .queue_failed
    call library_remove_batch_save_custom
    test eax, eax
    jz .custom_failed
    call library_remove_batch_save_history
    test eax, eax
    jz .history_failed
    call library_remove_batch_save_playlists
    test eax, eax
    jz .playlist_failed
    call library_remove_batch_save_metadata
    test eax, eax
    jz .metadata_failed
    call library_remove_batch_save_lyrics
    test eax, eax
    jz .lyrics_failed
    call library_remove_batch_save_settings
    test eax, eax
    jz .settings_failed
    call library_remove_batch_save_favorites
    test eax, eax
    jz .favorite_failed
    call library_remove_batch_save_library
    test eax, eax
    jz .library_failed

    call identity_runtime_remove_finish
    test eax, eax
    jnz .internal_failed

    ; GDI 句柄没有磁盘前像，因此只在所有提交和身份事务结束后释放；任何
    ; 提交失败都能回滚到仍可显示的原封面/位图。
    cmp dword [rel g_library_remove_batch_cover_target], 0
    je .committed
    call cover_dispose
.committed:
    mov dword [rel g_library_remove_batch_rollback_pending], 0
    mov dword [rel g_library_remove_batch_retry_bits], 0
    xor eax, eax
    jmp .done

.identity_failed:
    mov dword [rsp+0x20], LIBRARY_REMOVE_IDS_IDENTITY_FAILED
    jmp .rollback
.queue_failed:
    mov dword [rsp+0x20], LIBRARY_REMOVE_IDS_QUEUE_FAILED
    jmp .rollback
.custom_failed:
    mov dword [rsp+0x20], LIBRARY_REMOVE_IDS_CUSTOM_FAILED
    jmp .rollback
.history_failed:
    mov dword [rsp+0x20], LIBRARY_REMOVE_IDS_HISTORY_FAILED
    jmp .rollback
.playlist_failed:
    mov dword [rsp+0x20], LIBRARY_REMOVE_IDS_PLAYLIST_FAILED
    jmp .rollback
.metadata_failed:
    mov dword [rsp+0x20], LIBRARY_REMOVE_IDS_METADATA_FAILED
    jmp .rollback
.lyrics_failed:
    mov dword [rsp+0x20], LIBRARY_REMOVE_IDS_LYRICS_FAILED
    jmp .rollback
.settings_failed:
    mov dword [rsp+0x20], LIBRARY_REMOVE_IDS_SETTINGS_FAILED
    jmp .rollback
.favorite_failed:
    mov dword [rsp+0x20], LIBRARY_REMOVE_IDS_FAVORITE_FAILED
    jmp .rollback
.library_failed:
    mov dword [rsp+0x20], LIBRARY_REMOVE_IDS_LIBRARY_FAILED
    jmp .rollback
.internal_failed:
    mov dword [rsp+0x20], LIBRARY_REMOVE_IDS_INTERNAL_FAILED

.rollback:
    ; 先恢复内存数组，再按身份册、七域、收藏、曲库顺序重存旧像。回调失败
    ; 不截断后续恢复；任何域失败都在统一重试位中留下明确意图。
    call library_remove_batch_restore_memory
    call library_remove_batch_restore_disk
    test eax, eax
    jz .rollback_failed
    mov eax, [rsp+0x20]
    jmp .done
.rollback_failed:
    mov eax, LIBRARY_REMOVE_IDS_ROLLBACK_FAILED
    jmp .done
.plan_rejected:
    mov eax, LIBRARY_REMOVE_IDS_PLAN_REJECTED
.done:
    add rsp, 0x40
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret
