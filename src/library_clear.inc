; ============================================================
; ：整库清空的可回滚事务
;
; 提交顺序与   相同：身份册先墓碑化，七域侧存逐个使用静默保存，
; 最后写旧 library.dat，全部成功后关闭身份册事务。没有跨文件 WAL；进程在
; 提交中退出时仍由身份册摘要门禁拒绝错代号片，这是已接受的残差。
; ============================================================

LIBRARY_CLEAR_OK              equ 0
LIBRARY_CLEAR_IDENTITY_FAILED equ 1
LIBRARY_CLEAR_QUEUE_FAILED    equ 2
LIBRARY_CLEAR_CUSTOM_FAILED   equ 3
LIBRARY_CLEAR_HISTORY_FAILED  equ 4
LIBRARY_CLEAR_PLAYLIST_FAILED equ 5
LIBRARY_CLEAR_METADATA_FAILED equ 6
LIBRARY_CLEAR_LYRICS_FAILED   equ 7
LIBRARY_CLEAR_COVER_FAILED    equ 8
LIBRARY_CLEAR_SETTINGS_FAILED equ 9
LIBRARY_CLEAR_LIBRARY_FAILED  equ 10
LIBRARY_CLEAR_ROLLBACK_FAILED equ 11

global library_clear_transaction, library_clear_recover
global g_library_clear_test_fail_stage
global g_library_clear_test_fail_restore_stage
global g_library_clear_rollback_pending
global g_library_clear_retry_bits
global g_library_clear_last_status

section .bss
alignb 8
g_library_clear_test_fail_stage         resd 1
g_library_clear_test_fail_restore_stage resd 1
g_library_clear_rollback_pending        resd 1
g_library_clear_retry_bits              resd 1
g_library_clear_last_status             resd 1
g_library_clear_identity_prepared       resd 1

section .data
s_clear_rollback_failed:
    dw 0x6E05,0x7A7A,0x672A,0x5B8C,0x6210,0xFF0C,0x56DE,0x6EDA
    dw 0x4E5F,0x672A,0x80FD,0x5199,0x56DE,0x65E7,0x6570,0x636E
    dw 0x3002,0x8BF7,0x91CD,0x8BD5,0xFF1B,0x5175,0x5DF2,0x4FDD
    dw 0x7559,0x6062,0x590D,0x9700,0x8981,0x7684,0x524D,0x50CF
    dw 0x3002,0

section .text

; ecx=阶段号。与  一样，命中后只触发一次，避免干扰后续真实恢复。
library_clear_test_fail:
    cmp ecx, [rel g_library_clear_test_fail_stage]
    jne .pass
    mov dword [rel g_library_clear_test_fail_stage], 0
    xor eax, eax
    ret
.pass:
    mov eax, 1
    ret

library_clear_test_restore_fail:
    cmp ecx, [rel g_library_clear_test_fail_restore_stage]
    jne .pass
    mov dword [rel g_library_clear_test_fail_restore_stage], 0
    xor eax, eax
    ret
.pass:
    mov eax, 1
    ret

; 只清零事务拥有的内存。所有槽号/计数由旧槽前像恢复，故失败时不会留下空壳。
library_clear_mutate:
    push rdi
    call identity_runtime_clear_slots
    mov dword [rel g_track_count], 0

    lea rdi, [rel g_meta_buf+META_HEADER_BYTES]
    xor eax, eax
    mov ecx, MAX_TRACKS*META_RECORD_BYTES/8
    cld
    rep stosq
    lea rdi, [rel g_meta_orig_title]
    mov ecx, MAX_TRACKS*8/8
    rep stosq
    lea rdi, [rel g_meta_orig_artist]
    mov ecx, MAX_TRACKS*8/8
    rep stosq
    lea rdi, [rel g_meta_orig_album]
    mov ecx, MAX_TRACKS*8/8
    rep stosq

    lea rdi, [rel g_lyrics_buf+16]
    mov ecx, MAX_TRACKS*LYRIC_RAW_BYTES/8
    rep stosq
    mov dword [rel g_lrc_loaded], -1
    mov dword [rel g_lrc_count], 0
    mov dword [rel g_lrc_custom], 0
    mov dword [rel g_lrc_dirty], 1

    lea rdi, [rel g_queue_order]
    mov ecx, MAX_TRACKS*4/8
    rep stosq
    mov dword [rel g_queue_count], 0
    mov dword [rel g_queue_dirty], 1
    lea rdi, [rel g_custom_order]
    mov ecx, MAX_TRACKS*4/8
    rep stosq
    mov dword [rel g_custom_count], 0
    mov dword [rel g_custom_dirty], 1
    lea rdi, [rel g_history_order]
    mov ecx, 64*4/8
    rep stosq
    mov dword [rel g_history_count], 0
    mov dword [rel g_history_dirty], 1

    ; 清理每个歌单的曲目成员，保留歌单名和封面等原语义。
    lea rdi, [rel g_user_playlist_counts]
    mov ecx, MAX_USER_PLAYLISTS*4/8
    rep stosq
    lea rdi, [rel g_user_playlist_tracks]
    mov ecx, MAX_USER_PLAYLISTS*64*4/8
    rep stosq
    mov dword [rel g_playlist_identity_dirty], 1

    lea rdi, [rel g_track_file_state]
    mov ecx, MAX_TRACKS*4/8
    rep stosq
    mov dword [rel g_settings_last_track], -1
    pop rdi
    ret

; 下列 raw 入口不弹窗且不检查故障阶段，供正常提交和故障恢复共用。
library_clear_save_queue_raw:
    sub rsp, 0x28
    call queue_save_file_no_notify
    add rsp, 0x28
    ret

library_clear_save_custom_raw:
    sub rsp, 0x28
    call custom_save_file_no_notify
    add rsp, 0x28
    ret

library_clear_save_history_raw:
    sub rsp, 0x28
    call history_save_file_no_notify
    add rsp, 0x28
    ret

library_clear_save_playlists_raw:
    sub rsp, 0x28
    call playlists_save_no_notify
    add rsp, 0x28
    ret

library_clear_save_metadata_raw:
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
.failed:
    xor eax, eax
    jmp .done
.saved:
    mov eax, 1
.done:
    add rsp, 0x28
    ret

library_clear_save_lyrics_raw:
    sub rsp, 0x28
    call lyrics_save_no_notify
    test eax, eax
    jz .failed
    cmp dword [rel g_lyrics_identity_save_status], LYRICS_IDS_SAVE_ACTIVE
    je .saved
    cmp dword [rel g_track_count], 0
    jne .failed
    cmp dword [rel g_lyrics_identity_save_status], LYRICS_IDS_SAVE_BARRIER
    je .saved
.failed:
    xor eax, eax
    jmp .done
.saved:
    mov eax, 1
.done:
    add rsp, 0x28
    ret

library_clear_save_settings_raw:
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
    je .saved
.failed:
    xor eax, eax
    jmp .done
.saved:
    mov eax, 1
.done:
    add rsp, 0x28
    ret

library_clear_save_library_raw:
    sub rsp, 0x28
    call save_library_no_notify
    add rsp, 0x28
    ret

; 每个正常保存入口只在真实保存成功后触发一个可配置断点。
%macro LIBRARY_CLEAR_SAVE_STAGE 3
%1:
    sub rsp, 0x28
    call %2
    test eax, eax
    jz .failed
    mov ecx, %3
    call library_clear_test_fail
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

LIBRARY_CLEAR_SAVE_STAGE library_clear_save_queue, library_clear_save_queue_raw, 2
LIBRARY_CLEAR_SAVE_STAGE library_clear_save_custom, library_clear_save_custom_raw, 3
LIBRARY_CLEAR_SAVE_STAGE library_clear_save_history, library_clear_save_history_raw, 4
LIBRARY_CLEAR_SAVE_STAGE library_clear_save_playlists, library_clear_save_playlists_raw, 5
LIBRARY_CLEAR_SAVE_STAGE library_clear_save_metadata, library_clear_save_metadata_raw, 6
LIBRARY_CLEAR_SAVE_STAGE library_clear_save_lyrics, library_clear_save_lyrics_raw, 7
LIBRARY_CLEAR_SAVE_STAGE library_clear_save_settings, library_clear_save_settings_raw, 9
LIBRARY_CLEAR_SAVE_STAGE library_clear_save_library, library_clear_save_library_raw, 10

; 回滚重存不再消费正常提交断点；恢复断点在实际写旧文件前触发，能留下可重试态。
%macro LIBRARY_CLEAR_RESTORE 3
%1:
    sub rsp, 0x28
    mov ecx, %3
    call library_clear_test_restore_fail
    test eax, eax
    jz .failed
    call %2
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

LIBRARY_CLEAR_RESTORE library_clear_restore_queue, library_clear_save_queue_raw, 2
LIBRARY_CLEAR_RESTORE library_clear_restore_custom, library_clear_save_custom_raw, 3
LIBRARY_CLEAR_RESTORE library_clear_restore_history, library_clear_save_history_raw, 4
LIBRARY_CLEAR_RESTORE library_clear_restore_playlists, library_clear_save_playlists_raw, 5
LIBRARY_CLEAR_RESTORE library_clear_restore_metadata, library_clear_save_metadata_raw, 6
LIBRARY_CLEAR_RESTORE library_clear_restore_lyrics, library_clear_save_lyrics_raw, 7
LIBRARY_CLEAR_RESTORE library_clear_restore_settings, library_clear_save_settings_raw, 9
LIBRARY_CLEAR_RESTORE library_clear_restore_library, library_clear_save_library_raw, 10

; eax=失败位。保留逐域意图供 library_clear_recover 重试，并同步现有 dirty 标记。
library_clear_mark_retry:
    or [rel g_library_clear_retry_bits], eax
    mov dword [rel g_library_clear_rollback_pending], 1
    test eax, 0x0004
    jz .custom
    mov dword [rel g_queue_dirty], 1
.custom:
    test eax, 0x0008
    jz .history
    mov dword [rel g_custom_dirty], 1
.history:
    test eax, 0x0010
    jz .playlists
    mov dword [rel g_history_dirty], 1
.playlists:
    test eax, 0x0020
    jz .lyrics
    mov dword [rel g_playlist_identity_dirty], 1
.lyrics:
    test eax, 0x0080
    jz .done
    mov dword [rel g_lrc_dirty], 1
.done:
    ret

; 已经恢复内存后，从身份册开始依次重存；单个域失败不截断其余补偿。
library_clear_restore_disk:
    sub rsp, 0x38
    mov dword [rsp+0x20], 1
    cmp dword [rel g_library_clear_identity_prepared], 0
    je .queue
    call identity_runtime_clear_restore
    test eax, eax
    jnz .identity_failed
    mov dword [rel g_library_clear_identity_prepared], 0
    jmp .queue
.identity_failed:
    mov dword [rsp+0x20], 0
    mov eax, 0x0001
    call library_clear_mark_retry
.queue:
    call library_clear_restore_queue
    test eax, eax
    jnz .custom
    mov dword [rsp+0x20], 0
    mov eax, 0x0004
    call library_clear_mark_retry
.custom:
    call library_clear_restore_custom
    test eax, eax
    jnz .history
    mov dword [rsp+0x20], 0
    mov eax, 0x0008
    call library_clear_mark_retry
.history:
    call library_clear_restore_history
    test eax, eax
    jnz .playlists
    mov dword [rsp+0x20], 0
    mov eax, 0x0010
    call library_clear_mark_retry
.playlists:
    call library_clear_restore_playlists
    test eax, eax
    jnz .metadata
    mov dword [rsp+0x20], 0
    mov eax, 0x0020
    call library_clear_mark_retry
.metadata:
    call library_clear_restore_metadata
    test eax, eax
    jnz .lyrics
    mov dword [rsp+0x20], 0
    mov eax, 0x0040
    call library_clear_mark_retry
.lyrics:
    call library_clear_restore_lyrics
    test eax, eax
    jnz .settings
    mov dword [rsp+0x20], 0
    mov eax, 0x0080
    call library_clear_mark_retry
.settings:
    call library_clear_restore_settings
    test eax, eax
    jnz .library
    mov dword [rsp+0x20], 0
    mov eax, 0x0100
    call library_clear_mark_retry
.library:
    call library_clear_restore_library
    test eax, eax
    jnz .done
    mov dword [rsp+0x20], 0
    mov eax, 0x0200
    call library_clear_mark_retry
.done:
    mov eax, [rsp+0x20]
    add rsp, 0x38
    ret

; 重试此前未完成的回滚。只有全部未完成位清零才解除 pending。
library_clear_recover:
    push rbx
    sub rsp, 0x20
    cmp dword [rel g_library_clear_rollback_pending], 0
    je .ok
    test dword [rel g_library_clear_retry_bits], 0x0001
    jz .queue
    call identity_runtime_clear_restore
    test eax, eax
    jnz .queue
    and dword [rel g_library_clear_retry_bits], ~0x0001
    mov dword [rel g_library_clear_identity_prepared], 0
.queue:
    test dword [rel g_library_clear_retry_bits], 0x0004
    jz .custom
    call library_clear_restore_queue
    test eax, eax
    jz .custom
    and dword [rel g_library_clear_retry_bits], ~0x0004
.custom:
    test dword [rel g_library_clear_retry_bits], 0x0008
    jz .history
    call library_clear_restore_custom
    test eax, eax
    jz .history
    and dword [rel g_library_clear_retry_bits], ~0x0008
.history:
    test dword [rel g_library_clear_retry_bits], 0x0010
    jz .playlists
    call library_clear_restore_history
    test eax, eax
    jz .playlists
    and dword [rel g_library_clear_retry_bits], ~0x0010
.playlists:
    test dword [rel g_library_clear_retry_bits], 0x0020
    jz .metadata
    call library_clear_restore_playlists
    test eax, eax
    jz .metadata
    and dword [rel g_library_clear_retry_bits], ~0x0020
.metadata:
    test dword [rel g_library_clear_retry_bits], 0x0040
    jz .lyrics
    call library_clear_restore_metadata
    test eax, eax
    jz .lyrics
    and dword [rel g_library_clear_retry_bits], ~0x0040
.lyrics:
    test dword [rel g_library_clear_retry_bits], 0x0080
    jz .settings
    call library_clear_restore_lyrics
    test eax, eax
    jz .settings
    and dword [rel g_library_clear_retry_bits], ~0x0080
.settings:
    test dword [rel g_library_clear_retry_bits], 0x0100
    jz .library
    call library_clear_restore_settings
    test eax, eax
    jz .library
    and dword [rel g_library_clear_retry_bits], ~0x0100
.library:
    test dword [rel g_library_clear_retry_bits], 0x0200
    jz .check
    call library_clear_restore_library
    test eax, eax
    jz .check
    and dword [rel g_library_clear_retry_bits], ~0x0200
.check:
    cmp dword [rel g_library_clear_retry_bits], 0
    jne .failed
    mov dword [rel g_library_clear_rollback_pending], 0
.ok:
    mov dword [rel g_library_clear_last_status], LIBRARY_CLEAR_OK
    xor eax, eax
    jmp .done
.failed:
    mov dword [rel g_library_clear_last_status], LIBRARY_CLEAR_ROLLBACK_FAILED
    mov eax, LIBRARY_CLEAR_ROLLBACK_FAILED
.done:
    add rsp, 0x20
    pop rbx
    ret

; 无窗口、无通知的整库清空入口。成功清零内存/身份册/七域/旧 DAT；只删程序数据。
library_clear_transaction:
    push rbx
    sub rsp, 0x20
    cmp dword [rel g_library_clear_rollback_pending], 0
    je .fresh
    call library_clear_recover
    test eax, eax
    jnz .return
.fresh:
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .identity_before_snapshot
    cmp dword [rel g_library_remove_batch_rollback_pending], 0
    jne .identity_before_snapshot
    call library_remove_batch_snapshot
    call identity_runtime_clear_prepare
    test eax, eax
    jnz .identity_prepare_failed
    mov dword [rel g_library_clear_identity_prepared], 1
    mov ecx, 1
    call library_clear_test_fail
    test eax, eax
    jz .identity_failed
    call library_clear_mutate

    call library_clear_save_queue
    test eax, eax
    jz .queue_failed
    call library_clear_save_custom
    test eax, eax
    jz .custom_failed
    call library_clear_save_history
    test eax, eax
    jz .history_failed
    call library_clear_save_playlists
    test eax, eax
    jz .playlists_failed
    call library_clear_save_metadata
    test eax, eax
    jz .metadata_failed
    call library_clear_save_lyrics
    test eax, eax
    jz .lyrics_failed

    ; cover 是进程内 GDI 缓存，没有持久化前像。此逻辑断点模拟提交末段失败；
    ; 真正释放推迟到所有写盘与身份提交成功之后。
    mov ecx, 8
    call library_clear_test_fail
    test eax, eax
    jz .cover_failed
    call library_clear_save_settings
    test eax, eax
    jz .settings_failed
    call library_clear_save_library
    test eax, eax
    jz .library_failed
    call identity_runtime_clear_commit
    test eax, eax
    jnz .internal_failed

    ; 没有任何持久化工作留在 commit 之后。播放设备与 GDI 句柄此时才释放。
    xor ecx, ecx
    call playback_state_set_intent
    call bass_release_stream
    call cover_dispose
    mov dword [rel g_current], 0
    mov dword [rel g_selected], 0
    mov dword [rel g_pos_tenths], 0
    mov dword [rel g_cover_track], -1
    mov dword [rel g_cover_bmp_track], -1
    call search_clear_state
    mov dword [rel g_view], 0
    mov dword [rel g_view_count], 0
    mov dword [rel g_scroll_top], 0
    mov dword [rel g_library_clear_identity_prepared], 0
    mov dword [rel g_library_clear_retry_bits], 0
    mov dword [rel g_library_clear_rollback_pending], 0
    mov dword [rel g_library_clear_last_status], LIBRARY_CLEAR_OK
    xor eax, eax
    jmp .return

.queue_failed:
    mov ebx, LIBRARY_CLEAR_QUEUE_FAILED
    jmp .rollback
.custom_failed:
    mov ebx, LIBRARY_CLEAR_CUSTOM_FAILED
    jmp .rollback
.history_failed:
    mov ebx, LIBRARY_CLEAR_HISTORY_FAILED
    jmp .rollback
.playlists_failed:
    mov ebx, LIBRARY_CLEAR_PLAYLIST_FAILED
    jmp .rollback
.metadata_failed:
    mov ebx, LIBRARY_CLEAR_METADATA_FAILED
    jmp .rollback
.lyrics_failed:
    mov ebx, LIBRARY_CLEAR_LYRICS_FAILED
    jmp .rollback
.cover_failed:
    mov ebx, LIBRARY_CLEAR_COVER_FAILED
    jmp .rollback
.settings_failed:
    mov ebx, LIBRARY_CLEAR_SETTINGS_FAILED
    jmp .rollback
.library_failed:
    mov ebx, LIBRARY_CLEAR_LIBRARY_FAILED
    jmp .rollback
.identity_failed:
    mov ebx, LIBRARY_CLEAR_IDENTITY_FAILED
    jmp .rollback
.internal_failed:
    mov ebx, LIBRARY_CLEAR_ROLLBACK_FAILED
.rollback:
    call library_remove_batch_restore_memory
    call library_clear_restore_disk
    test eax, eax
    jz .rollback_failed
    mov eax, ebx
    mov [rel g_library_clear_last_status], eax
    jmp .return
.rollback_failed:
    mov eax, LIBRARY_CLEAR_ROLLBACK_FAILED
    mov [rel g_library_clear_last_status], eax
    jmp .return
.identity_prepare_failed:
    ; 身份册原子写失败时尚未动任何旧文件；只恢复已经捕获的内存前像。
    call library_remove_batch_restore_memory
    mov eax, LIBRARY_CLEAR_IDENTITY_FAILED
    mov [rel g_library_clear_last_status], eax
    jmp .return
.identity_before_snapshot:
    mov eax, LIBRARY_CLEAR_IDENTITY_FAILED
    mov [rel g_library_clear_last_status], eax
.return:
    add rsp, 0x20
    pop rbx
    ret
