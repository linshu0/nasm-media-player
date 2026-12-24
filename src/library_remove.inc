; ============================================================
;  / 受限切片
;
;  只为调用者填写影响计划。它只读活动槽、身份册及当前内存中的七域
; 状态，不刷新视图、不删除缓存、不写盘。 只接受最后活动槽，并且
; 该槽在所有已覆盖域中都没有载荷或引用。这个保守策略是  的数据
; 移除底座，不提供任意单曲移除或 UI 入口。
; ============================================================

LIBRARY_REMOVE_PLAN_SIZE equ 64

; rcx=稳定 Track ID，edx=调用者持有的当前槽位，r8=64 字节调用者缓冲区。
; 成功返回 LIBRARY_REMOVE_PLAN_OK；计划字段只写 r8，不修改程序状态。
global library_remove_plan
; rcx=稳定 Track ID，edx=槽位，r8=同一个计划缓冲区。成功返回 0。
; 非零时返回 P1_* 错误；只有计划允许的无载荷最后槽会进入写盘事务。
global library_remove_p1_last
global library_remove_p2_compact
global g_library_remove_p2_test_fail_stage

; 计划偏移。计数从 +24 开始，依次与下面的影响位对应。
LIBRARY_REMOVE_PLAN_TARGET_ID       equ 0
LIBRARY_REMOVE_PLAN_SLOT            equ 8
LIBRARY_REMOVE_PLAN_STATUS          equ 12
LIBRARY_REMOVE_PLAN_FLAGS           equ 16
LIBRARY_REMOVE_PLAN_LAST_SLOT       equ 20
LIBRARY_REMOVE_PLAN_P1_ALLOWED      equ 21
LIBRARY_REMOVE_PLAN_COUNTS          equ 24

LIBRARY_REMOVE_FLAG_QUEUE           equ 0x0001
LIBRARY_REMOVE_FLAG_CUSTOM          equ 0x0002
LIBRARY_REMOVE_FLAG_HISTORY         equ 0x0004
LIBRARY_REMOVE_FLAG_PLAYLIST        equ 0x0008
LIBRARY_REMOVE_FLAG_FAVORITE        equ 0x0010
LIBRARY_REMOVE_FLAG_METADATA        equ 0x0020
LIBRARY_REMOVE_FLAG_LYRICS          equ 0x0040
LIBRARY_REMOVE_FLAG_COVER           equ 0x0080
LIBRARY_REMOVE_FLAG_CURRENT         equ 0x0100
LIBRARY_REMOVE_FLAG_SETTINGS_LAST   equ 0x0200
LIBRARY_REMOVE_FLAG_INVALID_STATE   equ 0x0400

LIBRARY_REMOVE_PLAN_OK              equ 1
LIBRARY_REMOVE_PLAN_EMPTY           equ 2
LIBRARY_REMOVE_PLAN_INVALID         equ 3
LIBRARY_REMOVE_PLAN_DUPLICATE       equ 4
LIBRARY_REMOVE_PLAN_TOMBSTONE       equ 5
LIBRARY_REMOVE_PLAN_UNKNOWN         equ 6

LIBRARY_REMOVE_P1_OK                equ 0
LIBRARY_REMOVE_P1_PLAN_REJECTED     equ 1
LIBRARY_REMOVE_P1_NOT_ALLOWED       equ 2
LIBRARY_REMOVE_P1_IDENTITY_FAILED   equ 3
LIBRARY_REMOVE_P1_LIBRARY_FAILED    equ 4
LIBRARY_REMOVE_P1_ROLLBACK_FAILED   equ 5
LIBRARY_REMOVE_P1_INTERNAL_FAILED   equ 6

;  内部入口。成功只表示曲库压缩、七域配对写入和身份册墓碑都完成；
; 派生 UI 状态由入口自行纠正，调用者仍须在窗口线程刷新绘制。
LIBRARY_REMOVE_P2_OK                equ 0
LIBRARY_REMOVE_P2_PLAN_REJECTED     equ 1
LIBRARY_REMOVE_P2_NOT_ALLOWED       equ 2
LIBRARY_REMOVE_P2_INVALID_STATE     equ 3
LIBRARY_REMOVE_P2_IDENTITY_FAILED   equ 4
LIBRARY_REMOVE_P2_QUEUE_FAILED      equ 5
LIBRARY_REMOVE_P2_CUSTOM_FAILED     equ 6
LIBRARY_REMOVE_P2_HISTORY_FAILED    equ 7
LIBRARY_REMOVE_P2_PLAYLIST_FAILED   equ 8
LIBRARY_REMOVE_P2_METADATA_FAILED   equ 9
LIBRARY_REMOVE_P2_LYRICS_FAILED     equ 10
LIBRARY_REMOVE_P2_SETTINGS_FAILED   equ 11
LIBRARY_REMOVE_P2_LIBRARY_FAILED    equ 12
LIBRARY_REMOVE_P2_ROLLBACK_FAILED   equ 13
LIBRARY_REMOVE_P2_INTERNAL_FAILED   equ 14
LIBRARY_REMOVE_P2_FAVORITE_FAILED   equ 15

section .bss
g_library_remove_track_snapshot resb TRACK_SIZE
alignb 8
g_library_remove_p2_tracks        resb MAX_TRACKS*TRACK_SIZE
g_library_remove_p2_slots         resb MAX_TRACKS*8
g_library_remove_p2_meta          resb META_TOTAL_BYTES
g_library_remove_p2_lyrics        resb LYRIC_TOTAL_BYTES
g_library_remove_p2_orig_title    resb MAX_TRACKS*8
g_library_remove_p2_orig_artist   resb MAX_TRACKS*8
g_library_remove_p2_orig_album    resb MAX_TRACKS*8
g_library_remove_p2_queue         resd MAX_TRACKS
g_library_remove_p2_custom        resd MAX_TRACKS
g_library_remove_p2_history       resd 64
g_library_remove_p2_playlists     resd MAX_USER_PLAYLISTS*64
g_library_remove_p2_map           resd MAX_TRACKS
g_library_remove_p2_old_count     resd 1
g_library_remove_p2_old_last      resd 1
g_library_remove_p2_old_lrc       resd 1
g_library_remove_p2_old_lrc_dirty resd 1
g_library_remove_p2_test_fail_stage resd 1

section .text

; rcx=槽数组，edx=数量，r8d=目标槽。只读返回出现次数。
library_remove_count_slots:
    xor eax, eax
    xor r9d, r9d
.loop:
    cmp r9d, edx
    jae .done
    cmp [rcx+r9*4], r8d
    jne .next
    inc eax
.next:
    inc r9d
    jmp .loop
.done:
    ret

; 调用者给出的输出是唯一写入对象。空/无效/重复/墓碑/未知分别返回，
; 任一错误都在 STATUS 中保留原因，P1_ALLOWED 始终为零。
library_remove_plan:
    test r8, r8
    jz .no_plan
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x40
    mov rbx, r8
    mov r12, rcx
    mov r13d, edx
    mov qword [rsp+0x20], 0
    mov qword [rsp+0x28], 0
    xor eax, eax
    mov [rbx], rax
    mov [rbx+8], rax
    mov [rbx+16], rax
    mov [rbx+24], rax
    mov [rbx+32], rax
    mov [rbx+40], rax
    mov [rbx+48], rax
    mov [rbx+56], rax
    test r12, r12
    jz .empty
    mov [rbx+LIBRARY_REMOVE_PLAN_TARGET_ID], r12
    mov [rbx+LIBRARY_REMOVE_PLAN_SLOT], r13d
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .invalid
    cmp r13d, MAX_TRACKS
    jae .invalid
    cmp r13d, [rel g_track_count]
    jae .invalid
    mov eax, [rel g_track_count]
    cmp eax, MAX_TRACKS
    ja .invalid

    ; 目标定位只走统一解析器。INVALID 覆盖重复/歧义槽，NO_MATCH 仍交给
    ; 身份册区分墓碑和未知 ID。
    mov rcx, r12
    lea rdx, [rsp+0x20]
    call identity_runtime_resolve_id
    cmp eax, TRACK_IDENTITY_OK
    je .slot_resolved
    cmp eax, TRACK_IDENTITY_NO_MATCH
    jne .duplicate
    mov r14d, -1
    jmp .slot_known
.slot_resolved:
    mov r14d, [rsp+0x20]
.slot_known:

    ; 在册内分别识别活动、墓碑和未知，不把 id=0 当成未知。
    lea r10, [rel g_identity_runtime_book]
    mov edx, [r10+TRACK_IDENTITY_HDR_COUNT]
    cmp edx, TRACK_IDENTITY_CAPACITY
    ja .invalid
    xor eax, eax
    xor r8d, r8d
.rec_scan:
    cmp eax, edx
    jae .recs_scanned
    imul r8d, eax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [r10+r8+TRACK_IDENTITY_HEADER_SIZE]
    cmp [r8+TRACK_IDENTITY_REC_ID], r12
    jne .rec_next
    inc dword [rsp+0x28]
    mov r8d, [r8+TRACK_IDENTITY_REC_FLAGS]
    mov [rsp+0x2c], r8d
.rec_next:
    inc eax
    jmp .rec_scan
.recs_scanned:
    mov eax, [rsp+0x28]
    cmp eax, 1
    ja .duplicate
    test eax, eax
    jz .unknown
    mov eax, [rsp+0x2c]
    cmp eax, TRACK_IDENTITY_FLAG_TOMBSTONE
    je .tombstone
    cmp eax, TRACK_IDENTITY_FLAG_ACTIVE
    jne .invalid
    test edx, edx
    jz .invalid
    mov edx, [rbx+LIBRARY_REMOVE_PLAN_SLOT]
    cmp r14d, edx
    jne .invalid

    mov eax, edx
    imul eax, eax, TRACK_SIZE
    lea r10, [rel g_tracks]
    mov r10, [r10+rax+64]
    test r10, r10
    jz .invalid
    cmp word [r10], 0
    je .invalid
    mov dword [rbx+LIBRARY_REMOVE_PLAN_STATUS], LIBRARY_REMOVE_PLAN_OK

    ; 返回现场恢复为 16 字节对齐前的原样；以下全是只读扫描。
    mov edx, [rbx+LIBRARY_REMOVE_PLAN_SLOT]
    mov r11d, [rel g_track_count]
    dec r11d
    cmp edx, r11d
    sete byte [rbx+LIBRARY_REMOVE_PLAN_LAST_SLOT]

    mov edx, [rel g_queue_count]
    cmp edx, MAX_TRACKS
    ja .invalid_count_queue
    lea rcx, [rel g_queue_order]
    mov r8d, [rbx+LIBRARY_REMOVE_PLAN_SLOT]
    call library_remove_count_slots
    mov [rbx+LIBRARY_REMOVE_PLAN_COUNTS], eax
    test eax, eax
    jz .queue_done
    or dword [rbx+LIBRARY_REMOVE_PLAN_FLAGS], LIBRARY_REMOVE_FLAG_QUEUE
.queue_done:

    mov edx, [rel g_custom_count]
    cmp edx, MAX_TRACKS
    ja .invalid_count_custom
    lea rcx, [rel g_custom_order]
    mov r8d, [rbx+LIBRARY_REMOVE_PLAN_SLOT]
    call library_remove_count_slots
    mov [rbx+LIBRARY_REMOVE_PLAN_COUNTS+4], eax
    test eax, eax
    jz .custom_done
    or dword [rbx+LIBRARY_REMOVE_PLAN_FLAGS], LIBRARY_REMOVE_FLAG_CUSTOM
.custom_done:

    mov edx, [rel g_history_count]
    cmp edx, 64
    ja .invalid_count_history
    lea rcx, [rel g_history_order]
    mov r8d, [rbx+LIBRARY_REMOVE_PLAN_SLOT]
    call library_remove_count_slots
    mov [rbx+LIBRARY_REMOVE_PLAN_COUNTS+8], eax
    test eax, eax
    jz .history_done
    or dword [rbx+LIBRARY_REMOVE_PLAN_FLAGS], LIBRARY_REMOVE_FLAG_HISTORY
.history_done:

    ; 用户歌单每条最多 64 项；命中数汇总到计数字段，并拒绝畸形计数。
    cmp dword [rel g_user_playlist_count], MAX_USER_PLAYLISTS
    ja .invalid_count_playlist
    xor r11d, r11d
    xor eax, eax
.playlist_loop:
    cmp r11d, [rel g_user_playlist_count]
    jae .playlist_done
    lea r10, [rel g_user_playlist_counts]
    mov ecx, [r10+r11*4]
    cmp ecx, 64
    ja .invalid_count_playlist
    mov r10d, r11d
    shl r10d, 8
    lea r8, [rel g_user_playlist_tracks]
    add r10, r8
    mov r8d, [rbx+LIBRARY_REMOVE_PLAN_SLOT]
    mov rdx, rcx
    mov rcx, r10
    mov r10d, edx
    call library_remove_count_slots
    add [rbx+LIBRARY_REMOVE_PLAN_COUNTS+12], eax
    inc r11d
    jmp .playlist_loop
.playlist_done:
    cmp dword [rbx+LIBRARY_REMOVE_PLAN_COUNTS+12], 0
    je .playlist_flag_done
    or dword [rbx+LIBRARY_REMOVE_PLAN_FLAGS], LIBRARY_REMOVE_FLAG_PLAYLIST
.playlist_flag_done:

    mov eax, [rbx+LIBRARY_REMOVE_PLAN_SLOT]
    imul eax, eax, TRACK_SIZE
    lea r10, [rel g_tracks]
    cmp byte [r10+rax+60], 0
    je .favorite_done
    inc dword [rbx+LIBRARY_REMOVE_PLAN_COUNTS+16]
    or dword [rbx+LIBRARY_REMOVE_PLAN_FLAGS], LIBRARY_REMOVE_FLAG_FAVORITE
.favorite_done:

    mov eax, [rbx+LIBRARY_REMOVE_PLAN_SLOT]
    imul eax, eax, META_RECORD_BYTES
    lea r10, [rel g_meta_buf+META_HEADER_BYTES]
    add r10, rax
    xor r11d, r11d
.metadata_scan:
    cmp r11d, META_RECORD_BYTES/8
    jae .metadata_done
    cmp qword [r10+r11*8], 0
    jne .metadata_hit
    inc r11d
    jmp .metadata_scan
.metadata_hit:
    mov dword [rbx+LIBRARY_REMOVE_PLAN_COUNTS+20], 1
    or dword [rbx+LIBRARY_REMOVE_PLAN_FLAGS], LIBRARY_REMOVE_FLAG_METADATA
.metadata_done:

    mov eax, [rbx+LIBRARY_REMOVE_PLAN_SLOT]
    imul eax, eax, LYRIC_RAW_BYTES
    lea r10, [rel g_lyrics_buf+16]
    add r10, rax
    xor r11d, r11d
.lyrics_scan:
    cmp r11d, LYRIC_RAW_BYTES/8
    jae .lyrics_done
    cmp qword [r10+r11*8], 0
    jne .lyrics_hit
    inc r11d
    jmp .lyrics_scan
.lyrics_hit:
    mov dword [rbx+LIBRARY_REMOVE_PLAN_COUNTS+24], 1
    or dword [rbx+LIBRARY_REMOVE_PLAN_FLAGS], LIBRARY_REMOVE_FLAG_LYRICS
.lyrics_done:

    ; 封面只查询真实缓存。播放列表封面不是曲目封面，不能算作此槽引用。
    mov eax, [rbx+LIBRARY_REMOVE_PLAN_SLOT]
    cmp qword [rel g_cover_img], 0
    je .cover_bmp
    cmp [rel g_cover_track], eax
    jne .cover_bmp
    jmp .cover_hit
.cover_bmp:
    cmp qword [rel g_cover_bmp], 0
    je .cover_done
    cmp [rel g_cover_bmp_track], eax
    jne .cover_done
.cover_hit:
    mov dword [rbx+LIBRARY_REMOVE_PLAN_COUNTS+28], 1
    or dword [rbx+LIBRARY_REMOVE_PLAN_FLAGS], LIBRARY_REMOVE_FLAG_COVER
.cover_done:

    ; g_current 的默认值 0 不等于正在播放；有活动流或播放意图才构成引用。
    mov eax, [rbx+LIBRARY_REMOVE_PLAN_SLOT]
    cmp [rel g_current], eax
    jne .current_done
    cmp dword [rel g_bass_stream], 0
    jne .current_hit
    call playback_state_read
    test eax, eax
    je .current_done
.current_hit:
    mov dword [rbx+LIBRARY_REMOVE_PLAN_COUNTS+32], 1
    or dword [rbx+LIBRARY_REMOVE_PLAN_FLAGS], LIBRARY_REMOVE_FLAG_CURRENT
.current_done:

    mov eax, [rbx+LIBRARY_REMOVE_PLAN_SLOT]
    cmp [rel g_settings_last_track], eax
    jne .settings_done
    mov dword [rbx+LIBRARY_REMOVE_PLAN_COUNTS+36], 1
    or dword [rbx+LIBRARY_REMOVE_PLAN_FLAGS], LIBRARY_REMOVE_FLAG_SETTINGS_LAST
.settings_done:

    cmp dword [rbx+LIBRARY_REMOVE_PLAN_FLAGS], 0
    jne .not_allowed
    cmp byte [rbx+LIBRARY_REMOVE_PLAN_LAST_SLOT], 0
    je .not_allowed
    cmp dword [rel g_identity_runtime_pending_save], 0
    jne .not_allowed
    cmp dword [rel g_identity_runtime_relink_active], 0
    jne .not_allowed
    cmp dword [rel g_identity_runtime_remove_active], 0
    jne .not_allowed
    cmp dword [rel g_identity_runtime_save_blocked], 0
    jne .not_allowed
    mov byte [rbx+LIBRARY_REMOVE_PLAN_P1_ALLOWED], 1
.not_allowed:
    mov eax, LIBRARY_REMOVE_PLAN_OK
    jmp .return

.invalid_count_queue:
    or dword [rbx+LIBRARY_REMOVE_PLAN_FLAGS], LIBRARY_REMOVE_FLAG_INVALID_STATE
    jmp .not_allowed
.invalid_count_custom:
    or dword [rbx+LIBRARY_REMOVE_PLAN_FLAGS], LIBRARY_REMOVE_FLAG_INVALID_STATE
    jmp .not_allowed
.invalid_count_history:
    or dword [rbx+LIBRARY_REMOVE_PLAN_FLAGS], LIBRARY_REMOVE_FLAG_INVALID_STATE
    jmp .not_allowed
.invalid_count_playlist:
    or dword [rbx+LIBRARY_REMOVE_PLAN_FLAGS], LIBRARY_REMOVE_FLAG_INVALID_STATE
    jmp .not_allowed

.empty:
    mov eax, LIBRARY_REMOVE_PLAN_EMPTY
    jmp .status
.invalid:
    mov eax, LIBRARY_REMOVE_PLAN_INVALID
    jmp .status
.duplicate:
    mov eax, LIBRARY_REMOVE_PLAN_DUPLICATE
    jmp .status
.tombstone:
    mov eax, LIBRARY_REMOVE_PLAN_TOMBSTONE
    jmp .status
.unknown:
    mov eax, LIBRARY_REMOVE_PLAN_UNKNOWN
.status:
    mov [rbx+LIBRARY_REMOVE_PLAN_STATUS], eax
 .return:
    add rsp, 0x40
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret
.no_plan:
    mov eax, LIBRARY_REMOVE_PLAN_INVALID
    ret

;  只改身份册和 windowless 曲库写入；所有额外域由计划拒绝，所以本切片
; 不调用任何域保存函数，也不会重排其它槽。曲库失败先恢复内存前像，
; 再让运行时恢复并原子保存身份册前像。
library_remove_p1_last:
    sub rsp, 0x88
    mov [rsp+0x20], rcx
    mov [rsp+0x28], edx
    mov [rsp+0x30], r8
    mov eax, LIBRARY_REMOVE_P1_PLAN_REJECTED
    test r8, r8
    jz .done
    call library_remove_plan
    cmp eax, LIBRARY_REMOVE_PLAN_OK
    jne .done
    mov r10, [rsp+0x30]
    cmp byte [r10+LIBRARY_REMOVE_PLAN_P1_ALLOWED], 0
    je .not_allowed

    ; 先把身份册墓碑与曲库写入都需要的运行时和前像准备好。
    mov rcx, [rsp+0x20]
    call identity_runtime_prepare_remove_id
    test eax, eax
    jz .identity_ready
    mov eax, LIBRARY_REMOVE_P1_IDENTITY_FAILED
    jmp .done
.identity_ready:
    mov eax, [rel g_track_count]
    mov [rsp+0x38], eax
    mov r10d, [rsp+0x28]
    mov eax, r10d
    imul eax, eax, TRACK_SIZE
    lea r11, [rel g_tracks]
    add r11, rax
    lea rdx, [rel g_library_remove_track_snapshot]
    xor ecx, ecx
.snapshot_track:
    cmp ecx, TRACK_SIZE/8
    jae .track_snapshotted
    mov rax, [r11+rcx*8]
    mov [rdx+rcx*8], rax
    inc ecx
    jmp .snapshot_track
.track_snapshotted:
    lea rdx, [rel g_meta_orig_title]
    mov rax, [rdx+r10*8]
    mov [rsp+0x40], rax
    lea rdx, [rel g_meta_orig_artist]
    mov rax, [rdx+r10*8]
    mov [rsp+0x48], rax
    lea rdx, [rel g_meta_orig_album]
    mov rax, [rdx+r10*8]
    mov [rsp+0x50], rax
    mov eax, [rel g_lrc_loaded]
    mov [rsp+0x58], eax
    mov eax, [rel g_lrc_dirty]
    mov [rsp+0x5c], eax

    ; 计划已保证这些域没有持久载荷。只清除随槽派生缓存和轨道记录本身。
    xor eax, eax
    xor ecx, ecx
.clear_track:
    cmp ecx, TRACK_SIZE/8
    jae .track_cleared
    mov [r11+rcx*8], rax
    inc ecx
    jmp .clear_track
.track_cleared:
    dec dword [rel g_track_count]
    lea rdx, [rel g_meta_orig_title]
    mov qword [rdx+r10*8], 0
    lea rdx, [rel g_meta_orig_artist]
    mov qword [rdx+r10*8], 0
    lea rdx, [rel g_meta_orig_album]
    mov qword [rdx+r10*8], 0
    cmp [rel g_lrc_loaded], r10d
    jne .caches_ready
    mov dword [rel g_lrc_loaded], -1
    mov dword [rel g_lrc_dirty], 1
.caches_ready:
    call save_library_no_notify
    test eax, eax
    jz .library_failed

    mov ecx, [rsp+0x28]
    call identity_runtime_remove_commit
    test eax, eax
    jnz .internal_failed

    ; 视图顺序是派生内存状态。只压缩这一个已删除槽，不调用绘制或搜索，
    ; 因而这条数据接口不需要窗口初始化，也不会把 UI 副作用带进事务。
    mov r8d, [rel g_view_count]
    cmp r8d, MAX_TRACKS
    ja .view_ready
    xor eax, eax
    mov r10d, [rsp+0x28]
    lea r11, [rel g_view_order]
.view_scan:
    cmp eax, r8d
    jae .view_store
    cmp [r11+rax*4], r10d
    jne .view_next
    mov edx, eax
.view_shift:
    inc edx
    cmp edx, r8d
    jae .view_dec
    mov ecx, [r11+rdx*4]
    mov [r11+rdx*4-4], ecx
    jmp .view_shift
.view_dec:
    dec r8d
    jmp .view_scan
.view_next:
    inc eax
    jmp .view_scan
.view_store:
    mov [rel g_view_count], r8d
.view_ready:
    mov ecx, [rsp+0x28]
    cmp [rel g_selected], ecx
    jne .selected_ready
    mov eax, [rel g_track_count]
    dec eax
    cmp eax, 0
    jge .selected_store
    xor eax, eax
.selected_store:
    mov [rel g_selected], eax
.selected_ready:
    xor eax, eax
    jmp .done

.library_failed:
    ; 曲库 writer 没有清空任何内存状态。恢复精确前像后再恢复身份册磁盘。
    mov eax, [rsp+0x38]
    mov [rel g_track_count], eax
    mov r10d, [rsp+0x28]
    mov eax, r10d
    imul eax, eax, TRACK_SIZE
    lea r11, [rel g_tracks]
    add r11, rax
    lea rdx, [rel g_library_remove_track_snapshot]
    xor ecx, ecx
.restore_track:
    cmp ecx, TRACK_SIZE/8
    jae .track_restored
    mov rax, [rdx+rcx*8]
    mov [r11+rcx*8], rax
    inc ecx
    jmp .restore_track
.track_restored:
    lea rdx, [rel g_meta_orig_title]
    mov rax, [rsp+0x40]
    mov [rdx+r10*8], rax
    lea rdx, [rel g_meta_orig_artist]
    mov rax, [rsp+0x48]
    mov [rdx+r10*8], rax
    lea rdx, [rel g_meta_orig_album]
    mov rax, [rsp+0x50]
    mov [rdx+r10*8], rax
    mov eax, [rsp+0x58]
    mov [rel g_lrc_loaded], eax
    mov eax, [rsp+0x5c]
    mov [rel g_lrc_dirty], eax
    call identity_runtime_remove_restore
    test eax, eax
    jz .library_rolled_back
    mov eax, LIBRARY_REMOVE_P1_ROLLBACK_FAILED
    jmp .done
.library_rolled_back:
    mov eax, LIBRARY_REMOVE_P1_LIBRARY_FAILED
    jmp .done
.not_allowed:
    mov eax, LIBRARY_REMOVE_P1_NOT_ALLOWED
    jmp .done
.internal_failed:
    mov eax, LIBRARY_REMOVE_P1_INTERNAL_FAILED
.done:
    add rsp, 0x88
    ret

; ============================================================
;  ：中间槽压缩的保守内部底座
;
; 目标曲目仍须无载荷/无引用，当前播放活动流和封面显示也拒绝；因此目标
; 曲目的产品销毁策略仍留给 。目标之后曲目的元数据、歌词、收藏、队列、
; 自定义顺序、历史、歌单、last_track 和封面槽则全部通过稳定槽映射搬移。
; 身份册先写墓碑；后段失败时恢复身份册前像、完整内存前像和旧域文件。
; 这不是跨文件崩溃原子事务，回滚重存失败会明确返回 ROLLBACK_FAILED。
; ============================================================

; rcx=目标地址，rdx=源地址，r8=字节数。只服务本切片的定长内存快照。
library_remove_p2_copy:
    push rdi
    push rsi
    mov rdi, rcx
    mov rsi, rdx
    mov rcx, r8
    cld
    rep movsb
    pop rsi
    pop rdi
    ret

; 活动槽和身份册必须一一对应。内容/路径完全不参与身份判断；返回 1
; 只在每个非零 slot ID 唯一且恰有一条 ACTIVE 身份记录时为真。
library_remove_p2_ids_valid:
    push rbx
    push r12
    sub rsp, 0x38
    mov r8d, [rel g_track_count]
    test r8d, r8d
    jz .invalid
    cmp r8d, MAX_TRACKS
    ja .invalid
    mov r12d, r8d
    xor ebx, ebx
.slot_loop:
    cmp ebx, r12d
    jae .valid
    ; 槽->ID 与 ID->槽都只由身份运行时回答。resolve 的歧义检查同时
    ; 保证一份稳定 ID 不会挂在多个当前槽上。
    mov ecx, ebx
    lea rdx, [rsp+0x20]
    call identity_runtime_get_track_id
    test eax, eax
    jnz .invalid
    mov rcx, [rsp+0x20]
    lea rdx, [rsp+0x28]
    call identity_runtime_resolve_id
    test eax, eax
    jnz .invalid
    cmp [rsp+0x28], ebx
    jne .invalid

    ; 活动槽还必须恰有一条同 ID 的 ACTIVE 身份记录。
    mov r9, [rsp+0x20]
    xor r8d, r8d
    lea r10, [rel g_identity_runtime_book]
    mov edx, [r10+TRACK_IDENTITY_HDR_COUNT]
    cmp edx, TRACK_IDENTITY_CAPACITY
    ja .invalid
    xor ecx, ecx                    ; identity record count
.record_loop:
    cmp ecx, edx
    jae .records_checked
    mov eax, ecx
    imul eax, eax, TRACK_IDENTITY_RECORD_SIZE
    lea r11, [r10+rax+TRACK_IDENTITY_HEADER_SIZE]
    cmp [r11+TRACK_IDENTITY_REC_ID], r9
    jne .record_next
    inc r8d
    cmp dword [r11+TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_ACTIVE
    jne .invalid
.record_next:
    inc ecx
    jmp .record_loop
.records_checked:
    cmp r8d, 1
    jne .invalid
    inc ebx
    jmp .slot_loop
.valid:
    mov eax, 1
    jmp .done
.invalid:
    xor eax, eax
.done:
    add rsp, 0x38
    pop r12
    pop rbx
    ret

; rcx=槽数数组，edx=项数，r8d=旧曲目数，r9d=待删除槽。目标引用在
;  一律拒绝；其它越界引用也拒绝，绝不把它们静默裁掉。
library_remove_p2_refs_valid:
    xor eax, eax
.loop:
    cmp eax, edx
    jae .valid
    mov r10d, [rcx+rax*4]
    cmp r10d, r8d
    jae .invalid
    cmp r10d, r9d
    je .invalid
    inc eax
    jmp .loop
.valid:
    mov eax, 1
    ret
.invalid:
    xor eax, eax
    ret

; ecx=侧存 load_status，edx=允许位的掩码。未加载、确定缺席或整册已验证采用
; 可以重建；摘要失配、未知 ID、重复、IO 等任何回退状态都禁止覆盖。
library_remove_p2_status_clean:
    bt edx, ecx
    setc al
    movzx eax, al
    ret

library_remove_p2_snapshot:
    sub rsp, 0x28
    lea rcx, [rel g_library_remove_p2_tracks]
    lea rdx, [rel g_tracks]
    mov r8d, MAX_TRACKS*TRACK_SIZE
    call library_remove_p2_copy
    lea rcx, [rel g_library_remove_p2_slots]
    lea rdx, [rel g_identity_runtime_slot_ids]
    mov r8d, MAX_TRACKS*8
    call library_remove_p2_copy
    lea rcx, [rel g_library_remove_p2_meta]
    lea rdx, [rel g_meta_buf]
    mov r8d, META_TOTAL_BYTES
    call library_remove_p2_copy
    lea rcx, [rel g_library_remove_p2_lyrics]
    lea rdx, [rel g_lyrics_buf]
    mov r8d, LYRIC_TOTAL_BYTES
    call library_remove_p2_copy
    lea rcx, [rel g_library_remove_p2_orig_title]
    lea rdx, [rel g_meta_orig_title]
    mov r8d, MAX_TRACKS*8
    call library_remove_p2_copy
    lea rcx, [rel g_library_remove_p2_orig_artist]
    lea rdx, [rel g_meta_orig_artist]
    mov r8d, MAX_TRACKS*8
    call library_remove_p2_copy
    lea rcx, [rel g_library_remove_p2_orig_album]
    lea rdx, [rel g_meta_orig_album]
    mov r8d, MAX_TRACKS*8
    call library_remove_p2_copy
    lea rcx, [rel g_library_remove_p2_queue]
    lea rdx, [rel g_queue_order]
    mov r8d, MAX_TRACKS*4
    call library_remove_p2_copy
    lea rcx, [rel g_library_remove_p2_custom]
    lea rdx, [rel g_custom_order]
    mov r8d, MAX_TRACKS*4
    call library_remove_p2_copy
    lea rcx, [rel g_library_remove_p2_history]
    lea rdx, [rel g_history_order]
    mov r8d, 64*4
    call library_remove_p2_copy
    lea rcx, [rel g_library_remove_p2_playlists]
    lea rdx, [rel g_user_playlist_tracks]
    mov r8d, MAX_USER_PLAYLISTS*64*4
    call library_remove_p2_copy
    mov eax, [rel g_track_count]
    mov [rel g_library_remove_p2_old_count], eax
    mov eax, [rel g_settings_last_track]
    mov [rel g_library_remove_p2_old_last], eax
    mov eax, [rel g_lrc_loaded]
    mov [rel g_library_remove_p2_old_lrc], eax
    mov eax, [rel g_lrc_dirty]
    mov [rel g_library_remove_p2_old_lrc_dirty], eax
    add rsp, 0x28
    ret

library_remove_p2_restore_memory:
    sub rsp, 0x28
    lea rcx, [rel g_tracks]
    lea rdx, [rel g_library_remove_p2_tracks]
    mov r8d, MAX_TRACKS*TRACK_SIZE
    call library_remove_p2_copy
    lea rcx, [rel g_identity_runtime_slot_ids]
    lea rdx, [rel g_library_remove_p2_slots]
    mov r8d, MAX_TRACKS*8
    call library_remove_p2_copy
    lea rcx, [rel g_meta_buf]
    lea rdx, [rel g_library_remove_p2_meta]
    mov r8d, META_TOTAL_BYTES
    call library_remove_p2_copy
    lea rcx, [rel g_lyrics_buf]
    lea rdx, [rel g_library_remove_p2_lyrics]
    mov r8d, LYRIC_TOTAL_BYTES
    call library_remove_p2_copy
    lea rcx, [rel g_meta_orig_title]
    lea rdx, [rel g_library_remove_p2_orig_title]
    mov r8d, MAX_TRACKS*8
    call library_remove_p2_copy
    lea rcx, [rel g_meta_orig_artist]
    lea rdx, [rel g_library_remove_p2_orig_artist]
    mov r8d, MAX_TRACKS*8
    call library_remove_p2_copy
    lea rcx, [rel g_meta_orig_album]
    lea rdx, [rel g_library_remove_p2_orig_album]
    mov r8d, MAX_TRACKS*8
    call library_remove_p2_copy
    lea rcx, [rel g_queue_order]
    lea rdx, [rel g_library_remove_p2_queue]
    mov r8d, MAX_TRACKS*4
    call library_remove_p2_copy
    lea rcx, [rel g_custom_order]
    lea rdx, [rel g_library_remove_p2_custom]
    mov r8d, MAX_TRACKS*4
    call library_remove_p2_copy
    lea rcx, [rel g_history_order]
    lea rdx, [rel g_library_remove_p2_history]
    mov r8d, 64*4
    call library_remove_p2_copy
    lea rcx, [rel g_user_playlist_tracks]
    lea rdx, [rel g_library_remove_p2_playlists]
    mov r8d, MAX_USER_PLAYLISTS*64*4
    call library_remove_p2_copy
    mov eax, [rel g_library_remove_p2_old_count]
    mov [rel g_track_count], eax
    mov eax, [rel g_library_remove_p2_old_last]
    mov [rel g_settings_last_track], eax
    mov eax, [rel g_library_remove_p2_old_lrc]
    mov [rel g_lrc_loaded], eax
    mov eax, [rel g_library_remove_p2_old_lrc_dirty]
    mov [rel g_lrc_dirty], eax
    add rsp, 0x28
    ret

; rcx=目标地址，rdx=字节数。
library_remove_p2_zero:
    push rdi
    mov rdi, rcx
    mov rcx, rdx
    xor eax, eax
    cld
    rep stosb
    pop rdi
    ret

; ecx=一次性的保存阶段号。只在隔离探针中赋值；真实保存已完成后让调用
; 者走失败回滚，用来验证每个提交点之后不会留下部分新槽。默认值 0 不生效。
library_remove_p2_test_fail:
    cmp ecx, [rel g_library_remove_p2_test_fail_stage]
    jne .pass
    mov dword [rel g_library_remove_p2_test_fail_stage], 0
    xor eax, eax
    ret
.pass:
    mov eax, 1
    ret


library_remove_p2_save_queue:
    sub rsp, 0x28
    call queue_save_file_no_notify
    test eax, eax
    jz .failed
    mov ecx, 1
    call library_remove_p2_test_fail
    test eax, eax
    jz .failed
    mov eax, 1
    jmp .done
.failed:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

library_remove_p2_save_custom:
    sub rsp, 0x28
    call custom_save_file_no_notify
    test eax, eax
    jz .failed
    mov ecx, 2
    call library_remove_p2_test_fail
    test eax, eax
    jz .failed
    mov eax, 1
    jmp .done
.failed:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

library_remove_p2_save_history:
    sub rsp, 0x28
    call history_save_file_no_notify
    test eax, eax
    jz .failed
    mov ecx, 3
    call library_remove_p2_test_fail
    test eax, eax
    jz .failed
    mov eax, 1
    jmp .done
.failed:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

library_remove_p2_save_playlists:
    sub rsp, 0x28
    call playlists_save_no_notify
    test eax, eax
    jz .failed
    mov ecx, 4
    call library_remove_p2_test_fail
    test eax, eax
    jz .failed
    mov eax, 1
    jmp .done
.failed:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

; 普通 metadata 保存会保留侧存失败， 必须把“活动绑定确实写成”作为
; 提交条件，否则后续槽号已压缩而侧存会拒绝整份映射。
library_remove_p2_save_metadata:
    sub rsp, 0x28
    call metadata_save_no_notify
    test eax, eax
    jz .failed
    mov ecx, 5
    call library_remove_p2_test_fail
    test eax, eax
    jz .failed
    cmp dword [rel g_meta_identity_save_status], META_IDS_SAVE_ACTIVE
    jne .failed
    mov eax, 1
    jmp .done
.failed:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

library_remove_p2_save_lyrics:
    sub rsp, 0x28
    call lyrics_save_no_notify
    test eax, eax
    jz .failed
    mov ecx, 6
    call library_remove_p2_test_fail
    test eax, eax
    jz .failed
    cmp dword [rel g_lyrics_identity_save_status], LYRICS_IDS_SAVE_ACTIVE
    jne .failed
    mov eax, 1
    jmp .done
.failed:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

; remember=0 时 last_track 没有产品语义，允许保存同摘要 INACTIVE 屏障；
; 所有其它非 ACTIVE/INACTIVE 状态都会触发整次回滚。
library_remove_p2_save_settings:
    sub rsp, 0x28
    call settings_save_no_notify
    test eax, eax
    jz .failed
    mov ecx, 7
    call library_remove_p2_test_fail
    test eax, eax
    jz .failed
    cmp dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_ACTIVE
    je .ok
    cmp dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_INACTIVE
    jne .failed
.ok:
    mov eax, 1
    jmp .done
.failed:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

; 收藏文件本来就只存稳定 ID；压缩后重存可同时证明它仍由新槽解析到同一 ID。
library_remove_p2_save_favorites:
    sub rsp, 0x28
    call batch_favorites_save
    test eax, eax
    jz .failed
    mov ecx, 9
    call library_remove_p2_test_fail
    test eax, eax
    jz .failed
    mov eax, 1
    jmp .done
.failed:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

; 回滚不能在第一域失败处停下，否则只剩更小的部分集合。每个写入口内部
; 仍只有自己的单文件原子替换；返回值只表示所有旧像均已重存成功。
library_remove_p2_restore_disk:
    sub rsp, 0x38
    mov dword [rsp+0x20], 0
    call library_remove_p2_save_queue
    test eax, eax
    jnz .q_ok
    or dword [rsp+0x20], 1
.q_ok:
    call library_remove_p2_save_custom
    test eax, eax
    jnz .c_ok
    or dword [rsp+0x20], 2
.c_ok:
    call library_remove_p2_save_history
    test eax, eax
    jnz .h_ok
    or dword [rsp+0x20], 4
.h_ok:
    call library_remove_p2_save_playlists
    test eax, eax
    jnz .p_ok
    or dword [rsp+0x20], 8
.p_ok:
    call library_remove_p2_save_metadata
    test eax, eax
    jnz .m_ok
    or dword [rsp+0x20], 16
.m_ok:
    call library_remove_p2_save_lyrics
    test eax, eax
    jnz .l_ok
    or dword [rsp+0x20], 32
.l_ok:
    call library_remove_p2_save_settings
    test eax, eax
    jnz .s_ok
    or dword [rsp+0x20], 64
.s_ok:
    call library_remove_p2_save_favorites
    test eax, eax
    jnz .f_ok
    or dword [rsp+0x20], 256
.f_ok:
    call save_library_no_notify
    test eax, eax
    jnz .lib_ok
    or dword [rsp+0x20], 128
.lib_ok:
    xor eax, eax
    cmp dword [rsp+0x20], 0
    sete al
    add rsp, 0x38
    ret

; rcx=稳定 ID，edx=旧槽，r8=64 字节计划区。成功返回 P2_OK。此入口没有
; UI/音频调用；它只允许目标曲目无载荷、无引用且其后至少还有一首时压缩。
library_remove_p2_compact:
    push rbx
    push r12
    push r13
    push r14
    push r15
    push rdi
    push rsi
    sub rsp, 0xa0
    mov r12, rcx
    mov r13d, edx
    mov rbx, r8
    mov dword [rsp+0x80], 0
    mov dword [rsp+0x88], 0
    mov dword [rsp+0x90], 0

    test rbx, rbx
    jz .plan_rejected
    call library_remove_plan
    cmp eax, LIBRARY_REMOVE_PLAN_OK
    jne .plan_rejected
    cmp dword [rbx+LIBRARY_REMOVE_PLAN_FLAGS], 0
    jne .not_allowed
    mov r14d, [rel g_track_count]
    cmp r14d, 2
    jb .not_allowed
    cmp r14d, MAX_TRACKS
    ja .invalid_state
    lea eax, [r13d+1]
    cmp eax, r14d
    jae .not_allowed

    ; 目标之外的播放也必须拒绝：活动流和音频意图不能靠改一个整数就换曲。
    cmp dword [rel g_bass_stream], 0
    jne .not_allowed
    call playback_state_read
    test eax, eax
    jne .not_allowed

    ; 侧存处于损坏/未来版保护或尚有未提交修改时，整份重排不能建立可信映射。
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .not_allowed
    cmp dword [rel g_identity_runtime_pending_save], 0
    jne .not_allowed
    cmp dword [rel g_identity_runtime_relink_active], 0
    jne .not_allowed
    cmp dword [rel g_identity_runtime_remove_active], 0
    jne .not_allowed
    cmp dword [rel g_identity_runtime_save_blocked], 0
    jne .not_allowed
    cmp dword [rel g_queue_dirty], 0
    jne .not_allowed
    cmp dword [rel g_custom_dirty], 0
    jne .not_allowed
    cmp dword [rel g_history_dirty], 0
    jne .not_allowed
    cmp dword [rel g_playlist_identity_dirty], 0
    jne .not_allowed
    cmp dword [rel g_queue_identity_save_blocked], 0
    jne .not_allowed
    cmp dword [rel g_custom_identity_save_blocked], 0
    jne .not_allowed
    cmp dword [rel g_history_identity_save_blocked], 0
    jne .not_allowed
    cmp dword [rel g_playlist_identity_save_blocked], 0
    jne .not_allowed
    cmp dword [rel g_meta_identity_save_blocked], 0
    jne .not_allowed
    cmp dword [rel g_lyrics_identity_save_blocked], 0
    jne .not_allowed
    cmp dword [rel g_lyrics_identity_binding_untrusted], 0
    jne .not_allowed
    cmp dword [rel g_settings_identity_save_blocked], 0
    jne .not_allowed

    mov ecx, [rel g_queue_identity_load_status]
    mov edx, 0x007
    call library_remove_p2_status_clean
    test eax, eax
    jz .not_allowed
    mov ecx, [rel g_custom_identity_load_status]
    mov edx, 0x007
    call library_remove_p2_status_clean
    test eax, eax
    jz .not_allowed
    mov ecx, [rel g_history_identity_load_status]
    mov edx, 0x007
    call library_remove_p2_status_clean
    test eax, eax
    jz .not_allowed
    mov ecx, [rel g_playlist_identity_load_status]
    mov edx, 0x407
    call library_remove_p2_status_clean
    test eax, eax
    jz .not_allowed
    mov ecx, [rel g_meta_identity_load_status]
    mov edx, 0x007
    call library_remove_p2_status_clean
    test eax, eax
    jz .not_allowed
    mov ecx, [rel g_lyrics_identity_load_status]
    mov edx, 0x007
    call library_remove_p2_status_clean
    test eax, eax
    jz .not_allowed
    mov ecx, [rel g_settings_identity_load_status]
    mov edx, 0x107
    call library_remove_p2_status_clean
    test eax, eax
    jz .not_allowed

    mov edx, [rel g_queue_count]
    cmp edx, MAX_TRACKS
    ja .invalid_state
    lea rcx, [rel g_queue_order]
    mov r8d, r14d
    mov r9d, r13d
    call library_remove_p2_refs_valid
    test eax, eax
    jz .invalid_state

    mov edx, [rel g_custom_count]
    cmp edx, MAX_TRACKS
    ja .invalid_state
    lea rcx, [rel g_custom_order]
    mov r8d, r14d
    mov r9d, r13d
    call library_remove_p2_refs_valid
    test eax, eax
    jz .invalid_state

    mov edx, [rel g_history_count]
    cmp edx, 64
    ja .invalid_state
    lea rcx, [rel g_history_order]
    mov r8d, r14d
    mov r9d, r13d
    call library_remove_p2_refs_valid
    test eax, eax
    jz .invalid_state

    cmp dword [rel g_user_playlist_count], MAX_USER_PLAYLISTS
    ja .invalid_state
    xor r15d, r15d
.validate_playlists:
    cmp r15d, [rel g_user_playlist_count]
    jae .playlists_valid
    lea rax, [rel g_user_playlist_counts]
    mov edx, [rax+r15*4]
    cmp edx, 64
    ja .invalid_state
    mov eax, r15d
    shl eax, 8
    lea rcx, [rel g_user_playlist_tracks]
    add rcx, rax
    mov r8d, r14d
    mov r9d, r13d
    call library_remove_p2_refs_valid
    test eax, eax
    jz .invalid_state
    inc r15d
    jmp .validate_playlists
.playlists_valid:
    mov eax, [rel g_settings_last_track]
    cmp eax, r14d
    jae .invalid_state
    cmp eax, r13d
    je .not_allowed

    call library_remove_p2_ids_valid
    test eax, eax
    jz .invalid_state

    ; 映射先由已逐槽核验的稳定 ID 建立：每一条保留 ID 只有这个新槽。
    xor ecx, ecx
    lea r10, [rel g_library_remove_p2_map]
.map_loop:
    cmp ecx, r14d
    jae .map_ready
    cmp ecx, r13d
    je .map_removed
    mov eax, ecx
    cmp ecx, r13d
    jb .map_store
    dec eax
.map_store:
    mov [r10+rcx*4], eax
    jmp .map_next
.map_removed:
    mov dword [r10+rcx*4], -1
.map_next:
    inc ecx
    jmp .map_loop
.map_ready:
    call library_remove_p2_snapshot

    ; 元数据/歌词及原字段缓存按同一槽映射搬移。目标载荷已由计划拒绝。
    mov eax, r14d
    sub eax, r13d
    dec eax
    mov [rsp+0x98], eax
    imul eax, eax, META_RECORD_BYTES
    mov r8d, eax
    lea rcx, [rel g_meta_buf+META_HEADER_BYTES]
    mov eax, r13d
    imul eax, eax, META_RECORD_BYTES
    add rcx, rax
    lea rdx, [rcx+META_RECORD_BYTES]
    call library_remove_p2_copy
    lea rcx, [rel g_meta_buf+META_HEADER_BYTES]
    mov eax, r14d
    dec eax
    imul eax, eax, META_RECORD_BYTES
    add rcx, rax
    mov edx, META_RECORD_BYTES
    call library_remove_p2_zero

    mov eax, [rsp+0x98]
    imul eax, eax, LYRIC_RAW_BYTES
    mov r8d, eax
    lea rcx, [rel g_lyrics_buf+16]
    mov eax, r13d
    imul eax, eax, LYRIC_RAW_BYTES
    add rcx, rax
    lea rdx, [rcx+LYRIC_RAW_BYTES]
    call library_remove_p2_copy
    lea rcx, [rel g_lyrics_buf+16]
    mov eax, r14d
    dec eax
    imul eax, eax, LYRIC_RAW_BYTES
    add rcx, rax
    mov edx, LYRIC_RAW_BYTES
    call library_remove_p2_zero

    mov eax, [rsp+0x98]
    shl eax, 3
    mov r8d, eax
    lea rcx, [rel g_meta_orig_title]
    mov eax, r13d
    shl eax, 3
    add rcx, rax
    lea rdx, [rcx+8]
    call library_remove_p2_copy
    lea rcx, [rel g_meta_orig_artist]
    mov eax, r13d
    shl eax, 3
    add rcx, rax
    lea rdx, [rcx+8]
    mov r8d, [rsp+0x98]
    shl r8d, 3
    call library_remove_p2_copy
    lea rcx, [rel g_meta_orig_album]
    mov eax, r13d
    shl eax, 3
    add rcx, rax
    lea rdx, [rcx+8]
    mov r8d, [rsp+0x98]
    shl r8d, 3
    call library_remove_p2_copy
    lea rcx, [rel g_meta_orig_title]
    mov eax, r14d
    dec eax
    shl eax, 3
    add rcx, rax
    mov edx, 8
    call library_remove_p2_zero
    lea rcx, [rel g_meta_orig_artist]
    mov eax, r14d
    dec eax
    shl eax, 3
    add rcx, rax
    mov edx, 8
    call library_remove_p2_zero
    lea rcx, [rel g_meta_orig_album]
    mov eax, r14d
    dec eax
    shl eax, 3
    add rcx, rax
    mov edx, 8
    call library_remove_p2_zero

    ; g_tracks 自带收藏标记；整条记录搬移也使收藏随稳定 ID 保持。
    mov eax, [rsp+0x98]
    imul eax, eax, TRACK_SIZE
    mov r8d, eax
    lea rcx, [rel g_tracks]
    mov eax, r13d
    imul eax, eax, TRACK_SIZE
    add rcx, rax
    lea rdx, [rcx+TRACK_SIZE]
    call library_remove_p2_copy
    lea rcx, [rel g_tracks]
    mov eax, r14d
    dec eax
    imul eax, eax, TRACK_SIZE
    add rcx, rax
    mov edx, TRACK_SIZE
    call library_remove_p2_zero

    mov eax, [rsp+0x98]
    shl eax, 3
    mov r8d, eax
    lea rcx, [rel g_identity_runtime_slot_ids]
    mov eax, r13d
    shl eax, 3
    add rcx, rax
    lea rdx, [rcx+8]
    call library_remove_p2_copy
    lea rcx, [rel g_identity_runtime_slot_ids]
    mov eax, r14d
    dec eax
    shl eax, 3
    add rcx, rax
    mov edx, 8
    call library_remove_p2_zero
    dec dword [rel g_track_count]
    jmp .arrays_compact
.arrays_compact:
    lea rcx, [rel g_queue_order]
    mov edx, [rel g_queue_count]
    call library_remove_p2_remap_array
    lea rcx, [rel g_custom_order]
    mov edx, [rel g_custom_count]
    call library_remove_p2_remap_array
    lea rcx, [rel g_history_order]
    mov edx, [rel g_history_count]
    call library_remove_p2_remap_array
    xor r15d, r15d
.remap_playlists:
    cmp r15d, [rel g_user_playlist_count]
    jae .playlists_remapped
    lea rax, [rel g_user_playlist_counts]
    mov edx, [rax+r15*4]
    mov eax, r15d
    shl eax, 8
    lea rcx, [rel g_user_playlist_tracks]
    add rcx, rax
    call library_remove_p2_remap_array
    inc r15d
    jmp .remap_playlists
.playlists_remapped:
    mov eax, [rel g_settings_last_track]
    lea r10, [rel g_library_remove_p2_map]
    mov eax, [r10+rax*4]
    mov [rel g_settings_last_track], eax

    ; 所有内存映射先就位，身份册墓碑随后成为第一个持久提交点。
    mov rcx, r12
    call identity_runtime_prepare_remove_id
    test eax, eax
    jnz .identity_failed

    call library_remove_p2_save_queue
    test eax, eax
    jz .queue_failed
    call library_remove_p2_save_custom
    test eax, eax
    jz .custom_failed
    call library_remove_p2_save_history
    test eax, eax
    jz .history_failed
    call library_remove_p2_save_playlists
    test eax, eax
    jz .playlist_failed
    call library_remove_p2_save_metadata
    test eax, eax
    jz .metadata_failed
    call library_remove_p2_save_lyrics
    test eax, eax
    jz .lyrics_failed
    call library_remove_p2_save_settings
    test eax, eax
    jz .settings_failed
    call library_remove_p2_save_favorites
    test eax, eax
    jz .favorite_failed
    call save_library_no_notify
    test eax, eax
    jz .library_failed
    mov ecx, 10
    call library_remove_p2_test_fail
    test eax, eax
    jz .library_failed

    ; slot_ids 已经整体平移，不能再按旧槽号调用  commit；专用 finish 只
    ; 结束墓碑事务，不触碰现在属于另一首 ID 的目标槽。
    call identity_runtime_remove_finish
    test eax, eax
    jnz .internal_failed
    mov edx, r13d
    call library_remove_p2_finish_derived
    xor eax, eax
    jmp .done

.identity_failed:
    call library_remove_p2_restore_memory
    mov eax, LIBRARY_REMOVE_P2_IDENTITY_FAILED
    jmp .done
.queue_failed:
    mov dword [rsp+0x80], LIBRARY_REMOVE_P2_QUEUE_FAILED
    jmp .rollback
.custom_failed:
    mov dword [rsp+0x80], LIBRARY_REMOVE_P2_CUSTOM_FAILED
    jmp .rollback
.history_failed:
    mov dword [rsp+0x80], LIBRARY_REMOVE_P2_HISTORY_FAILED
    jmp .rollback
.playlist_failed:
    mov dword [rsp+0x80], LIBRARY_REMOVE_P2_PLAYLIST_FAILED
    jmp .rollback
.metadata_failed:
    mov dword [rsp+0x80], LIBRARY_REMOVE_P2_METADATA_FAILED
    jmp .rollback
.lyrics_failed:
    mov dword [rsp+0x80], LIBRARY_REMOVE_P2_LYRICS_FAILED
    jmp .rollback
.settings_failed:
    mov dword [rsp+0x80], LIBRARY_REMOVE_P2_SETTINGS_FAILED
    jmp .rollback
.favorite_failed:
    mov dword [rsp+0x80], LIBRARY_REMOVE_P2_FAVORITE_FAILED
    jmp .rollback
.library_failed:
    mov dword [rsp+0x80], LIBRARY_REMOVE_P2_LIBRARY_FAILED
    jmp .rollback
.internal_failed:
    mov dword [rsp+0x80], LIBRARY_REMOVE_P2_INTERNAL_FAILED

.rollback:
    ; 身份册先恢复为活动像，侧存重建器才不会继续看到目标 ID 的墓碑。
    call identity_runtime_remove_restore
    mov [rsp+0x90], eax
    call library_remove_p2_restore_memory
    call library_remove_p2_restore_disk
    test eax, eax
    jz .rollback_complete
    mov eax, LIBRARY_REMOVE_P2_ROLLBACK_FAILED
    jmp .done
.rollback_complete:
    cmp dword [rsp+0x90], 0
    je .rollback_identity_ok
    mov eax, LIBRARY_REMOVE_P2_ROLLBACK_FAILED
    jmp .done
.rollback_identity_ok:
    mov eax, [rsp+0x80]
    jmp .done
.plan_rejected:
    mov eax, LIBRARY_REMOVE_P2_PLAN_REJECTED
    jmp .done
.not_allowed:
    mov eax, LIBRARY_REMOVE_P2_NOT_ALLOWED
    jmp .done
.invalid_state:
    mov eax, LIBRARY_REMOVE_P2_INVALID_STATE
.done:
    add rsp, 0xa0
    pop rsi
    pop rdi
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; rcx=旧槽数组，edx=有效项数。调用前已经验证全部值可由稳定 ID 映射。
library_remove_p2_remap_array:
    test edx, edx
    jz .done
    lea r8, [rel g_library_remove_p2_map]
    xor r9d, r9d
.loop:
    cmp r9d, edx
    jae .done
    mov eax, [rcx+r9*4]
    mov eax, [r8+rax*4]
    mov [rcx+r9*4], eax
    inc r9d
    jmp .loop
.done:
    ret

; edx=刚删除的旧槽。只处理不落盘、且可以在提交后用旧槽映射纠正的视图、
; 解析缓存和文件状态；持久引用已在事务前更新并随回滚快照恢复。
library_remove_p2_finish_derived:
    mov r8d, [rel g_track_count]
    mov eax, [rel g_current]
    cmp eax, edx
    je .current_removed
    ja .current_shift
    cmp eax, r8d
    jb .current_done
.current_removed:
    xor eax, eax
    jmp .current_done
.current_shift:
    dec eax
.current_done:
    mov [rel g_current], eax

    mov eax, [rel g_selected]
    cmp eax, edx
    je .selected_removed
    ja .selected_shift
    cmp eax, r8d
    jb .selected_done
.selected_removed:
    xor eax, eax
    jmp .selected_done
.selected_shift:
    dec eax
.selected_done:
    mov [rel g_selected], eax

    mov eax, [rel g_cover_track]
    cmp eax, edx
    je .cover_removed
    jb .cover_done
    dec eax
    mov [rel g_cover_track], eax
    jmp .cover_done
.cover_removed:
    mov dword [rel g_cover_track], -1
.cover_done:
    mov eax, [rel g_cover_bmp_track]
    cmp eax, edx
    je .bmp_removed
    ja .bmp_shift
    jmp .bmp_done
.bmp_removed:
    mov dword [rel g_cover_bmp_track], -1
    jmp .bmp_done
.bmp_shift:
    dec eax
    mov [rel g_cover_bmp_track], eax
.bmp_done:

    mov eax, [rel g_lrc_loaded]
    test eax, eax
    js .lrc_done
    cmp eax, edx
    je .lrc_removed
    jbe .lrc_done
    dec eax
    mov [rel g_lrc_loaded], eax
    jmp .lrc_done
.lrc_removed:
    mov dword [rel g_lrc_loaded], -1
    mov dword [rel g_lrc_dirty], 1
.lrc_done:

    ; 文件状态与曲目槽并行；目标槽后的状态同步前移，末项回到 UNKNOWN。
    xor ecx, ecx
    lea r9, [rel g_track_file_state]
.file_state_loop:
    cmp ecx, r8d
    jae .file_state_clear
    mov eax, ecx
    cmp ecx, edx
    jb .file_state_copy
    inc eax
.file_state_copy:
    mov eax, [r9+rax*4]
    mov [r9+rcx*4], eax
    inc ecx
    jmp .file_state_loop
.file_state_clear:
    mov dword [r9+rcx*4], 0

    ; 视图是槽号缓存。按同一旧槽映射过滤目标并压缩，稳定曲目顺序不变。
    mov r8d, [rel g_view_count]
    cmp r8d, MAX_TRACKS
    ja .view_done
    xor r9d, r9d
    xor r10d, r10d
    lea r11, [rel g_view_order]
    lea rcx, [rel g_library_remove_p2_map]
.view_loop:
    cmp r10d, r8d
    jae .view_store
    mov eax, [r11+r10*4]
    cmp eax, MAX_TRACKS
    jae .view_next
    mov eax, [rcx+rax*4]
    test eax, eax
    js .view_next
    mov [r11+r9*4], eax
    inc r9d
.view_next:
    inc r10d
    jmp .view_loop
.view_store:
    mov [rel g_view_count], r9d
.view_done:
    ret

%include "library_remove_batch.inc"
%include "library_clear.inc"
