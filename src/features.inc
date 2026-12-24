; ============================================================
; 导航视图、标题栏菜单、右侧标签页内容、侧栏绘制
; ============================================================
VIEW_ALL     equ 0
VIEW_RECENT  equ 1
VIEW_FAV     equ 2
VIEW_QUEUE   equ 3
VIEW_HISTORY equ 4

CMD_OPEN         equ 0x1201
CMD_EXIT         equ 0x1202
CMD_TOGGLE_PLAY  equ 0x1203
CMD_PREV         equ 0x1204
CMD_NEXT         equ 0x1205
CMD_RANDOM       equ 0x1206
CMD_TOGGLE_PANEL equ 0x1207
CMD_ABOUT        equ 0x1208
CMD_PLAY_ALL     equ 0x1209
CMD_TRACK_PLAY   equ 0x1210
CMD_TRACK_FAV    equ 0x1211
CMD_TRACK_INFO   equ 0x1212
CMD_TOGGLE_SIDEBAR equ 0x1213
CMD_TOGGLE_MUTE  equ 0x1214
CMD_CLEAR_LIBRARY equ 0x1215
CMD_SETTINGS     equ 0x121B
CMD_SHORTCUTS     equ 0x121C
%ifndef RELEASE_BUILD
CMD_TEST_DUMP    equ 0x1F00
%endif
CMD_SORT_DEFAULT equ 0x1216
CMD_SORT_TITLE   equ 0x1217
CMD_SORT_ARTIST  equ 0x1218
CMD_SORT_ALBUM   equ 0x1219
CMD_SORT_DURATION equ 0x121A
CMD_IMPORT_FOLDER equ 0x1241
CMD_PLAYLIST_NEW_ADD equ 0x1220
CMD_PLAYLIST_ADD_BASE equ 0x12B0
CMD_TRACK_LYRICS equ 0x1221
CMD_TRACK_LYRICS_IMPORT equ 0x1268
CMD_TRACK_LYRICS_EXPORT equ 0x1269
CMD_TRACK_META equ 0x1222
CMD_TRACK_COVER equ 0x1223
CMD_TRACK_RELOCATE equ 0x1265
CMD_TRACK_QUEUE_ADD equ 0x1224
CMD_TRACK_QUEUE_REMOVE equ 0x1225
CMD_TRACK_PLAYLIST_REMOVE equ 0x1226
CMD_TRACK_MOVE_UP equ 0x1227
CMD_TRACK_MOVE_DOWN equ 0x1228
CMD_PLAYLIST_RENAME equ 0x1229
CMD_PLAYLIST_DELETE equ 0x122A
CMD_PLAYLIST_NEW equ 0x122B
CMD_PLAYLIST_COVER equ 0x1239
CMD_PLAYLIST_COVER_CLEAR equ 0x123A
CMD_PLAYLIST_IMPORT_M3U equ 0x1266
CMD_PLAYLIST_EXPORT_M3U equ 0x1267
CMD_CLEAR_QUEUE equ 0x122C
CMD_SORT_FORMAT equ 0x122D
CMD_SORT_CUSTOM equ 0x122E
CMD_TRAY_SHOW equ 0x122F
CMD_SORT_DESC equ 0x1235
CMD_AB_SET_A equ 0x1236
CMD_AB_SET_B equ 0x1237
CMD_AB_CLEAR equ 0x1238
CMD_SPEED_50 equ 0x1242
CMD_SPEED_75 equ 0x1243
CMD_SPEED_100 equ 0x1244
CMD_SPEED_125 equ 0x1245
CMD_SPEED_150 equ 0x1246
CMD_SPEED_200 equ 0x1247
CMD_EQ_OFF equ 0x1248
CMD_EQ_BASS equ 0x1249
CMD_EQ_VOCAL equ 0x124A
CMD_EQ_TREBLE equ 0x124B
  CMD_EQ_POP equ 0x124C
  CMD_EQ_CUSTOM equ 0x124D
CMD_SLEEP_CANCEL equ 0x1270
CMD_SLEEP_15     equ 0x1271
CMD_SLEEP_30     equ 0x1272
CMD_SLEEP_60     equ 0x1273
CMD_SLEEP_TRACK_END equ 0x1274
CMD_FONT_90 equ 0x1250
CMD_FONT_100 equ 0x1251
CMD_FONT_110 equ 0x1252
CMD_FONT_120 equ 0x1253
CMD_DENSITY_NORMAL equ 0x1260
CMD_DENSITY_COMPACT equ 0x1261
CMD_DENSITY_LOOSE equ 0x1262
CMD_FADE_TOGGLE equ 0x1263
CMD_DESKTOP_LYRICS equ 0x1264
CMD_AUTO_LRC equ 0x126A
CMD_STATS_SHOW equ 0x1275
CMD_STATS_CLEAR equ 0x1276
CMD_CHECK_FILES equ 0x1277
CMD_BACKUP_HELP equ 0x1278
CMD_SEARCH_FOCUS equ 0x1279
CMD_PLAYLIST_IMPORT_M3U_SELECTED equ 0x127A
CMD_PLAYLIST_EXPORT_M3U_SELECTED equ 0x127B
CMD_TRACK_REMOVE_LIBRARY equ 0x127C
CMD_SEARCH_HISTORY_BASE equ 0x1300
CMD_SEARCH_HISTORY_CLEAR equ 0x130F
CMD_BATCH_PLAYLIST_BASE equ 0x12C0
CMD_BATCH_PLAYLIST_NEW equ 0x12C8
CMD_BATCH_QUEUE equ 0x12C9
CMD_BATCH_FAV equ 0x12CA
CMD_BATCH_ALL equ 0x12CB
CMD_BATCH_DONE equ 0x12CC
CMD_BATCH_REMOVE_PLAYLIST equ 0x12CD
CMD_BATCH_REMOVE_QUEUE equ 0x12CE
CMD_HIDE_TO_TRAY equ 0x123B
CMD_TOGGLE_CLOSE_TRAY equ 0x123C
CMD_FONT_HARMONY equ 0x123D
CMD_FONT_SYSTEM equ 0x123E
CMD_FONT_CUSTOM equ 0x123F

;  阶段3：隔离集成夹具需要配置进程内队列/路径夹具；不改变接口行为。
global queue_save_file, queue_save_file_no_notify
global queue_load_file, queue_build_path, write_file_atomic
global g_queue_count, g_queue_order, g_queue_buf, g_queue_path, g_queue_dirty
global g_track_count, g_path_buf
;  无窗口夹具通过真实 rebuild/filter 链检查计数、顺序与排序。
global rebuild_view, g_view_count, g_view_order, g_sort_mode, g_sort_desc
global custom_sync, custom_save_file, custom_save_file_no_notify, custom_build_path
global custom_flush_dirty, g_custom_order, g_custom_count, g_custom_buf, g_custom_path
global g_custom_dirty
global history_init, history_clear, history_clear_no_notify, history_record_current
global g_history_order, g_history_count, g_history_dirty

section .bss
g_view          resd 1
g_view_count    resd 1
g_view_title    resq 1
g_view_order    resd MAX_TRACKS
g_queue_count   resd 1
g_queue_order   resd MAX_TRACKS
g_queue_path    resb MEDIA_PATH_CAPACITY_CHARS*2
g_queue_buf     resb 16 + MAX_TRACKS*4
g_custom_order  resd MAX_TRACKS
g_custom_count  resd 1
g_custom_path   resb MEDIA_PATH_CAPACITY_CHARS*2
g_custom_buf    resb 16 + MAX_TRACKS*4
g_custom_dirty  resd 1
g_history_count resd 1
g_history_order resd 64
g_history_dirty resd 1
g_sort_mode     resd 1
g_sort_desc     resd 1
g_right_hidden  resd 1
g_sidebar_hidden resd 1
g_ctx_track     resd 1
g_ctx_playlist  resd 1
g_col_heart_x   resd 1
g_col_more_x    resd 1
g_col_artist_x  resd 1
g_col_album_x   resd 1
g_col_duration_x resd 1
g_col_format_x  resd 1
g_col_artist_w  resd 1
g_col_album_w   resd 1
g_col_duration_w resd 1
g_col_format_w  resd 1
g_col_drag      resd 1
g_col_drag_left resd 1
;  窗口交互状态；顺序模型位于 drag_reorder.inc。
g_drag_reorder_ui          resd 1
g_drag_reorder_start_x     resd 1
g_drag_reorder_start_y     resd 1
g_drag_reorder_source_track resd 1
g_drag_reorder_failed      resd 1
g_drag_reorder_failed_view resd 1
g_drag_reorder_backup      resd MAX_TRACKS
g_drag_reorder_old_current resd 1
g_drag_reorder_old_selected resd 1
g_drag_reorder_old_scroll  resd 1
g_drag_reorder_old_qdirty  resd 1

section .data
view_titles:
    dq s_nav_all, s_nav_recent, s_nav_fav, s_nav_queue
    dq s_nav_history
sort_labels:
    dq s_sort_default, s_sort_title, s_sort_artist, s_sort_album, s_sort_duration, s_sort_format, s_sort_custom
user_playlist_colors:
    dd 0x00F7590A, 0x00E84D6A, 0x009AA300, 0x00D1A626
    dd 0x006BB3FF, 0x00B46BFF, 0x0024B6A6, 0x00C08A2E
speed_values:
    dd 50, 75, 100, 125, 150, 200
font_scales:
    dd 90, 100, 110, 120
s_font_system_face:
    dw 0x004D, 0x0069, 0x0063, 0x0072, 0x006F, 0x0073, 0x006F, 0x0066, 0x0074, 0x0020, 0x0059, 0x0061, 0x0048, 0x0065, 0x0069, 0x0020, 0x0055, 0x0049, 0x0000
s_font_pick_title:
    dw 0x9009, 0x62E9, 0x5B57, 0x4F53, 0x6587, 0x4EF6, 0
s_font_load_fail:
    dw 0x65E0, 0x6CD5, 0x52A0, 0x8F7D, 0x8BE5, 0x5B57, 0x4F53, 0x6587, 0x4EF6, 0xFF0C, 0x8BF7, 0x786E, 0x8BA4, 0x6587, 0x4EF6, 0x662F, 0x6709, 0x6548, 0x7684, 0x0020, 0x0054, 0x0054, 0x0046, 0x002F, 0x004F, 0x0054, 0x0046, 0x002F, 0x0054, 0x0054, 0x0043, 0x0020, 0x5B57, 0x4F53, 0x3002, 0
s_font_filter:
    dw 0x5B57, 0x4F53, 0x6587, 0x4EF6, 0x0020, 0x0028, 0x002A, 0x002E, 0x0074, 0x0074, 0x0066, 0x003B, 0x002A, 0x002E, 0x006F, 0x0074, 0x0066, 0x003B, 0x002A, 0x002E, 0x0074, 0x0074, 0x0063, 0x0029, 0x0000, 0x002A, 0x002E, 0x0074, 0x0074, 0x0066, 0x003B, 0x002A, 0x002E, 0x006F, 0x0074, 0x0066, 0x003B, 0x002A, 0x002E, 0x0074, 0x0074, 0x0063, 0x0000, 0x6240, 0x6709, 0x6587, 0x4EF6, 0x0020, 0x0028, 0x002A, 0x002E, 0x002A, 0x0029, 0x0000, 0x002A, 0x002E, 0x002A, 0x0000, 0x0000
s_mi_font_face:
    dw 0x5B57, 0x4F53, 0
s_font_harmony_option:
    dw 0x9E3F, 0x8499, 0x5B57, 0x4F53, 0
s_font_system_option:
    dw 0x7CFB, 0x7EDF, 0x9ED8, 0x8BA4, 0x5B57, 0x4F53, 0
s_font_custom_option:
    dw 0x9009, 0x62E9, 0x5B57, 0x4F53, 0x6587, 0x4EF6, 0x2026, 0
s_drag_reorder_failed:
    dw 0x4FDD, 0x5B58, 0x5931, 0x8D25, 0xFF0C, 0x5DF2, 0x6062, 0x590D, 0x539F, 0x987A, 0x5E8F, 0
s_mi_hide_tray:
    dw 0x9690, 0x85CF, 0x5230, 0x6258, 0x76D8, 0
s_mi_close_tray:
    dw 0x5173, 0x95ED, 0x7A97, 0x53E3, 0x65F6, 0x9690, 0x85CF, 0x5230, 0x6258, 0x76D8, 0

section .text

rebuild_queue_order:
    mov dword [rel g_queue_count], 0
    ret

queue_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_queue_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_queue_path]
    lea rdx, [rel s_queue_file]
    call path_append
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

queue_save_file:
    sub rsp, 0x28
    call queue_save_file_no_notify
    test eax, eax
    jnz .done
    call notify_save_failure
    xor eax, eax
.done:
    add rsp, 0x28
    ret

; 与生产保存相同的事务核心，但不触发错误对话框，供隔离失败测试直接断言。
; 返回 eax=1 表示两侧均已原子写入并提交 dirty；0 时不清 dirty。
queue_save_file_no_notify:
    sub rsp, 0x68
    lea rax, [rel g_queue_buf]
    mov dword [rax], 0x55455551
    mov dword [rax+4], 3
    mov ecx, [rel g_queue_count]
    mov [rax+8], ecx
    mov edx, [rel g_track_count]
    mov [rax+12], edx
    xor edx, edx
    lea r8, [rel g_queue_buf]
    add r8, 16
    lea r9, [rel g_queue_order]
.copy:
    cmp edx, ecx
    jge .write
    mov eax, [r9+rdx*4]
    mov [r8+rdx*4], eax
    inc edx
    jmp .copy
.write:
    mov eax, ecx
    shl eax, 2
    add eax, 16
    mov [rsp+0x48], eax
    call queue_build_path
    test eax, eax
    jz .save_failed
    ; 身份册损坏/不可用或队列侧存受保护时，仍允许旧 queue.dat 按旧槽号
    ; 正常保存；仅跳过稳定 ID 侧存，绝不覆盖损坏/未知侧存。
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .legacy_write
    cmp dword [rel g_queue_identity_save_blocked], 0
    jne .legacy_write
    ; 先提交绑定新旧队列摘要的侧存，再提交旧队列。侧存失败时旧文件保持
    ; 原样；旧写失败时，新侧存摘要不与原旧文件配对，加载会回退。
    call queue_identity_build_path
    test eax, eax
    jz .save_failed
    lea rcx, [rel g_queue_identity_path]
    lea rdx, [rel g_queue_buf]
    mov r8d, [rsp+0x48]
    call queue_identity_save_to_file
    test eax, eax
    jz .save_failed
.legacy_write:
    lea rcx, [rel g_queue_path]
    lea rdx, [rel g_queue_buf]
    mov r8d, [rsp+0x48]
    call write_file_atomic
    test eax, eax
    jz .save_failed
    mov dword [rel g_queue_dirty], 0
    mov eax, 1
    jmp .done
.done:
    add rsp, 0x68
    ret
.save_failed:
    xor eax, eax
    jmp .done

queue_load_file:
    sub rsp, 0x78
    mov dword [rel g_queue_count], 0
    call queue_build_path
    test eax, eax
    jz .fail
    lea rcx, [rel g_queue_path]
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
    mov dword [rsp+0x48], 0
    mov rcx, rax
    lea rdx, [rel g_queue_buf]
    mov r8d, 16 + MAX_TRACKS*4
    lea r9, [rsp+0x48]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .read_fail
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    cmp dword [rsp+0x48], 16
    jb .fail
    lea rdx, [rel g_queue_buf]
    cmp dword [rdx], 0x55455551
    jne .fail
    mov eax, [rdx+4]
    cmp eax, 3
    je .ver_ok
    cmp eax, 2
    jne .fail
.ver_ok:
    mov [rsp+0x38], eax
    mov eax, [rsp+0x48]
    sub eax, 16
    shr eax, 2
    mov [rsp+0x20], eax
    mov eax, [rdx+8]
    cmp eax, MAX_TRACKS
    jle .count_ok
    mov eax, MAX_TRACKS
.count_ok:
    ; 修复 ：校验实际字节数覆盖 header + count×4，拒绝截断文件
    mov ecx, eax
    shl ecx, 2
    add ecx, 16
    cmp [rsp+0x48], ecx
    jb .fail
    mov [rsp+0x24], eax
    mov dword [rsp+0x28], 0
    mov dword [rsp+0x30], 0
.copy_saved:
    mov eax, [rsp+0x30]
    cmp eax, [rsp+0x24]
    jge .done_ok
    lea rdx, [rel g_queue_buf]
    mov ecx, [rdx+rax*4+16]
    ; v2 旧文件含 12 首演示曲目偏移：索引 >=12 的减 12，0..11 丢弃
    cmp dword [rsp+0x38], 2
    jne .mig_done
    cmp ecx, LEGACY_TRACKS
    jb .next_saved
    sub ecx, LEGACY_TRACKS
.mig_done:
    cmp ecx, [rel g_track_count]
    jae .next_saved
    xor r8d, r8d
    lea r9, [rel g_queue_order]
.dup_saved:
    cmp r8d, [rsp+0x28]
    jge .append_saved
    cmp [r9+r8*4], ecx
    je .next_saved
    inc r8d
    jmp .dup_saved
.append_saved:
    mov eax, [rsp+0x28]
    mov [r9+rax*4], ecx
    inc dword [rsp+0x28]
.next_saved:
    inc dword [rsp+0x30]
    jmp .copy_saved
.done_ok:
    mov eax, [rsp+0x28]
    mov [rel g_queue_count], eax
    ; 旧格式结果已经完整建立。只有有效、同代、配对且全部 ID 可解析的
    ; 侧存才整体替换；任何失败都原样保留上面的旧槽号结果。
    call queue_identity_build_path
    test eax, eax
    jz .side_path_failed
    lea rcx, [rel g_queue_identity_path]
    lea rdx, [rel g_queue_buf]
    mov r8d, [rsp+0x48]
    lea r9, [rel g_queue_identity_output]
    call queue_identity_load
    test eax, eax
    jz .side_done
    lea r10, [rel g_queue_identity_output]
    mov ecx, [r10+MAX_TRACKS*4]
    mov [rel g_queue_count], ecx
    lea r9, [rel g_queue_order]
    xor edx, edx
.side_copy:
    cmp edx, ecx
    jge .side_done
    mov eax, [r10+rdx*4]
    mov [r9+rdx*4], eax
    inc edx
    jmp .side_copy
.side_path_failed:
    mov dword [rel g_queue_identity_load_status], QUEUE_IDS_STATUS_PATH
.side_done:
    mov eax, 1
    add rsp, 0x78
    ret
.fail:
    mov dword [rel g_queue_count], 0
    xor eax, eax
    add rsp, 0x78
    ret
.read_fail:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    jmp .fail

queue_sync:
    sub rsp, 0x28
    call queue_load_file
    call queue_save_file
    call custom_sync
    add rsp, 0x28
    ret

custom_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_custom_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_custom_path]
    lea rdx, [rel s_custom_order_file]
    call path_append
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

custom_save_file:
    sub rsp, 0x28
    call custom_save_file_no_notify
    test eax, eax
    jnz .done
    call notify_save_failure
    xor eax, eax
.done:
    add rsp, 0x28
    ret

; 与生产保存相同的事务核心，但不弹窗。旧 custom 与侧存都成功才清 dirty；
; 任一步失败返回 0，保留当前内存顺序并把 dirty 留为 1。
custom_save_file_no_notify:
    sub rsp, 0x68
    mov dword [rel g_custom_identity_save_status], 0
    mov ecx, [rel g_custom_count]
    cmp ecx, MAX_TRACKS
    ja .save_failed
    lea rax, [rel g_custom_buf]
    mov dword [rax], 0x5244524F
    mov dword [rax+4], 2
    mov [rax+8], ecx
    mov dword [rax+12], 0
    xor edx, edx
    lea r8, [rel g_custom_buf]
    add r8, 16
    lea r9, [rel g_custom_order]
.copy:
    cmp edx, ecx
    jge .write
    mov eax, [r9+rdx*4]
    mov [r8+rdx*4], eax
    inc edx
    jmp .copy
.write:
    mov eax, ecx
    shl eax, 2
    add eax, 16
    mov [rsp+0x48], eax
    call custom_build_path
    test eax, eax
    jz .save_failed
    ; 无可用稳定身份时退化为旧 custom_order.dat（旧槽号）；损坏/未知侧存
    ; 不覆盖。旧 DAT 原子写成功即可清 dirty 并返回成功，避免阻断正常使用。
    cmp dword [rel g_identity_runtime_state], IDENTITY_RUNTIME_READY
    jne .legacy_write
    call custom_identity_build_path
    test eax, eax
    jz .save_failed
    cmp dword [rel g_custom_identity_save_blocked], 0
    jne .legacy_write

    ; 侧存先完整构建。只有全部槽位都有唯一稳定 ID 才进入落盘阶段。
    lea rcx, [rel g_custom_identity_descriptor]
    lea rdx, [rel g_custom_buf]
    mov r8d, [rsp+0x48]
    call ordered_identity_build_buffer
    test eax, eax
    jz .save_failed
    mov [rsp+0x4c], eax

    ; 按旧 custom 到侧存的顺序提交。旧文件失败时侧存保持原样；侧存失败时
    ; 新旧文件的摘要不会与新侧存相配，重载会回退旧槽号，dirty 留待重试。
    lea rcx, [rel g_custom_path]
    lea rdx, [rel g_custom_buf]
    mov r8d, [rsp+0x48]
    call write_file_atomic
    test eax, eax
    jz .save_failed
    lea rcx, [rel g_custom_identity_path]
    lea rdx, [rel g_custom_identity_buf]
    mov r8d, [rsp+0x4c]
    call write_file_atomic
    test eax, eax
    jz .save_failed
    mov dword [rel g_custom_identity_save_status], 1
    mov dword [rel g_custom_dirty], 0
    mov eax, 1
    jmp .done
.legacy_write:
    lea rcx, [rel g_custom_path]
    lea rdx, [rel g_custom_buf]
    mov r8d, [rsp+0x48]
    call write_file_atomic
    test eax, eax
    jz .save_failed
    mov dword [rel g_custom_dirty], 0
    mov eax, 1
    jmp .done
.save_failed:
    mov dword [rel g_custom_dirty], 1
    xor eax, eax
.done:
    add rsp, 0x68
    ret

custom_flush_dirty:
    sub rsp, 0x28
    cmp dword [rel g_custom_dirty], 0
    je .clean
    call custom_save_file
    add rsp, 0x28
    ret
.clean:
    mov eax, 1
    add rsp, 0x28
    ret

custom_sync:
    sub rsp, 0x88
    call custom_build_path
    test eax, eax
    jz .path_failed
    lea rcx, [rel g_custom_path]
    mov edx, 0x80000000
    mov r8d, 1
    xor r9d, r9d
    mov qword [rsp+0x20], 3
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .init_order
    mov [rsp+0x40], rax
    mov dword [rsp+0x48], 0
    mov rcx, rax
    lea rdx, [rel g_custom_buf]
    mov r8d, 16 + MAX_TRACKS*4
    lea r9, [rsp+0x48]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .read_fail
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    cmp dword [rsp+0x48], 16
    jb .init_order
    lea rdx, [rel g_custom_buf]
    cmp dword [rdx], 0x5244524F
    jne .init_order
    mov eax, [rdx+4]
    cmp eax, 2
    je .ver_ok
    cmp eax, 1
    jne .init_order
.ver_ok:
    mov [rsp+0x30], eax
    mov eax, [rsp+0x48]
    sub eax, 16
    shr eax, 2
    mov [rsp+0x20], eax
    mov eax, [rdx+8]
    cmp eax, MAX_TRACKS
    jle .count_ok2
    mov eax, MAX_TRACKS
.count_ok2:
    ; 修复 ：校验实际字节数覆盖 header + count×4，拒绝截断文件
    mov ecx, eax
    shl ecx, 2
    add ecx, 16
    cmp [rsp+0x48], ecx
    jb .init_order
    mov [rsp+0x24], eax
    mov dword [rsp+0x28], 0
    mov dword [rsp+0x2C], 0
.copy_saved:
    mov eax, [rsp+0x2C]
    cmp eax, [rsp+0x24]
    jge .prepare_side
    lea rdx, [rel g_custom_buf]
    mov ecx, [rdx+rax*4+16]
    ; v1 旧文件含 12 首演示曲目偏移
    cmp dword [rsp+0x30], 1
    jne .mig_done
    cmp ecx, LEGACY_TRACKS
    jb .next_saved
    sub ecx, LEGACY_TRACKS
.mig_done:
    cmp ecx, [rel g_track_count]
    jae .next_saved
    xor r8d, r8d
    lea r9, [rel g_custom_order]
.dup_saved:
    cmp r8d, [rsp+0x28]
    jge .append_saved
    cmp [r9+r8*4], ecx
    je .next_saved
    inc r8d
    jmp .dup_saved
.append_saved:
    mov eax, [rsp+0x28]
    mov [r9+rax*4], ecx
    inc dword [rsp+0x28]
.next_saved:
    inc dword [rsp+0x2C]
    jmp .copy_saved
.prepare_side:
    ; 旧格式已经解析完毕；有效侧存只在此时整体改写已保存前缀。随后仍按
    ; 原语义追加新导入曲目，避免侧存条数少于当前库时丢掉新增项。
    call custom_identity_build_path
    test eax, eax
    jz .side_path_failed
    lea rcx, [rel g_custom_identity_path]
    lea rdx, [rel g_custom_buf]
    mov r8d, [rsp+0x48]
    lea r9, [rel g_custom_identity_descriptor]
    call ordered_identity_load
    test eax, eax
    jz .append_all
    lea r10, [rel g_custom_identity_output]
    mov ecx, [r10+MAX_TRACKS*4]
    mov [rsp+0x28], ecx
    lea r9, [rel g_custom_order]
    xor edx, edx
.side_copy:
    cmp edx, ecx
    jge .append_all
    mov eax, [r10+rdx*4]
    mov [r9+rdx*4], eax
    inc edx
    jmp .side_copy
.side_path_failed:
    mov dword [rel g_custom_identity_load_status], ORDERED_IDS_STATUS_PATH
    jmp .append_all
.read_fail:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    jmp .init_order
.init_order:
    mov dword [rsp+0x28], 0
.append_all:
    mov dword [rsp+0x2C], 0
.all_loop:
    mov eax, [rsp+0x2C]
    cmp eax, [rel g_track_count]
    jge .finished
    mov ecx, eax
    xor r8d, r8d
    lea r9, [rel g_custom_order]
.dup_all:
    cmp r8d, [rsp+0x28]
    jge .append_all_track
    cmp [r9+r8*4], ecx
    je .next_all
    inc r8d
    jmp .dup_all
.append_all_track:
    mov eax, [rsp+0x28]
    mov [r9+rax*4], ecx
    inc dword [rsp+0x28]
.next_all:
    inc dword [rsp+0x2C]
    jmp .all_loop
.finished:
    mov eax, [rsp+0x28]
    mov [rel g_custom_count], eax
    mov dword [rel g_custom_dirty], 1
    cmp dword [rel g_custom_identity_save_blocked], 0
    jne .save_blocked
    call custom_save_file
    add rsp, 0x88
    ret
.save_blocked:
    xor eax, eax
    add rsp, 0x88
    ret
.path_failed:
    xor eax, eax
    add rsp, 0x88
    ret

custom_rank_for_track:
    lea r8, [rel g_custom_order]
    mov edx, [rel g_custom_count]
    xor eax, eax
.scan:
    cmp eax, edx
    jge .missing
    cmp [r8+rax*4], ecx
    je .found
    inc eax
    jmp .scan
.found:
    ret
.missing:
    mov eax, 0x7FFFFFFF
    ret

custom_move_track:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    lea r8, [rel g_custom_order]
    mov r9d, [rel g_custom_count]
    xor eax, eax
.find:
    cmp eax, r9d
    jge .done
    cmp [r8+rax*4], ecx
    je .found
    inc eax
    jmp .find
.found:
    mov ecx, eax
    add eax, [rsp+0x24]
    test eax, eax
    js .done
    cmp eax, r9d
    jge .done
    mov edx, [r8+rax*4]
    mov r10d, [r8+rcx*4]
    mov [r8+rax*4], r10d
    mov [r8+rcx*4], edx
    mov dword [rel g_custom_dirty], 1
    call custom_save_file
    cmp dword [rel g_sort_mode], 6
    jne .redraw
    call rebuild_view
    call layout_update
.redraw:
    call invalidate_window
.done:
    add rsp, 0x38
    ret

; ecx=曲目索引；仅修改内存并标 dirty，不保存、不刷新视图。
; 返回 1=已加入，0=已存在，-1=索引/容量无效。
queue_add_track_raw:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    cmp ecx, TRACK_COUNT
    jb .invalid
    cmp ecx, [rel g_track_count]
    jae .invalid
    mov r8d, [rel g_queue_count]
    cmp r8d, MAX_TRACKS
    jae .invalid
    xor eax, eax
    lea r9, [rel g_queue_order]
.scan:
    cmp eax, r8d
    jge .append
    cmp [r9+rax*4], ecx
    je .duplicate
    inc eax
    jmp .scan
.append:
    mov [r9+r8*4], ecx
    inc r8d
    mov [rel g_queue_count], r8d
    mov dword [rel g_queue_dirty], 1
    mov eax, 1
    add rsp, 0x38
    ret
.duplicate:
    xor eax, eax
    add rsp, 0x38
    ret
.invalid:
    mov eax, -1
    add rsp, 0x38
    ret

queue_add_track:
    sub rsp, 0x38
    call queue_add_track_raw
    cmp eax, 1
    jne .done
    cmp dword [rel g_view], VIEW_QUEUE
    jne .redraw
    call rebuild_view
    call layout_update
.redraw:
    call invalidate_window
    mov eax, 1
.done:
    add rsp, 0x38
    ret

; 仅修改内存的队列移除（不写盘、不重建视图）；eax=1 已移除，0 未找到
; 修复 R4/：供批量移除循环复用
queue_remove_track_raw:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov r8d, [rel g_queue_count]
    test r8d, r8d
    jz .not_found
    lea r9, [rel g_queue_order]
    xor eax, eax
.find:
    cmp eax, r8d
    jge .not_found
    cmp [r9+rax*4], ecx
    je .found
    inc eax
    jmp .find
.found:
    mov edx, eax
.shift:
    inc edx
    cmp edx, r8d
    jge .dec
    mov r10d, [r9+rdx*4]
    mov r11d, edx
    dec r11d
    mov [r9+r11*4], r10d
    jmp .shift
.dec:
    dec r8d
    mov [rel g_queue_count], r8d
    mov eax, 1
    add rsp, 0x38
    ret
.not_found:
    xor eax, eax
    add rsp, 0x38
    ret

queue_remove_track:
    sub rsp, 0x28
    call queue_remove_track_raw
    test eax, eax
    jz .done
    call queue_save_file
    cmp dword [rel g_view], VIEW_QUEUE
    jne .redraw
    call rebuild_view
    call layout_update
.redraw:
    call invalidate_window
.done:
    add rsp, 0x28
    ret

queue_clear:
    sub rsp, 0x28
    mov dword [rel g_queue_count], 0
    call queue_save_file
    cmp dword [rel g_view], VIEW_QUEUE
    jne .redraw
    call rebuild_view
    call layout_update
.redraw:
    call invalidate_window
    add rsp, 0x28
    ret


queue_flush_dirty:
    sub rsp, 0x28
    cmp dword [rel g_queue_dirty], 0
    je .done
    mov dword [rel g_queue_dirty_ticks], 0
    call queue_save_file
.done:
    add rsp, 0x28
    ret

; 把一组曲目索引追加到当前 g_view_order，rdx=源数组，ecx=数量
append_import_indices:
    sub rsp, 0x28
    mov r8d, [rel g_view_count]
    xor r9d, r9d
    lea r10, [rel g_view_order]
.loop:
    cmp r9d, ecx
    jge .done
    mov eax, [rdx+r9*4]
    cmp eax, TRACK_COUNT
    jl .skip
    cmp eax, [rel g_track_count]
    jge .skip
    mov [r10+r8*4], eax
    inc r8d
.skip:
    inc r9d
    jmp .loop
.done:
    mov [rel g_view_count], r8d
    add rsp, 0x28
    ret

history_init:
    ; 无内置演示曲目：初始历史为空
    mov dword [rel g_history_count], 0
    ret

history_clear:
    sub rsp, 0x28
    call history_clear_no_notify
    test eax, eax
    jz .failed
    cmp dword [rel g_view], VIEW_HISTORY
    jne .redraw
    call rebuild_view
    call layout_update
.redraw:
    call invalidate_window
    mov eax, 1
    add rsp, 0x28
    ret
.failed:
    call notify_save_failure
    xor eax, eax
    add rsp, 0x28
    ret

; 清空事务核心：先保留内存前像，旧 history 与侧存都提交成功后才承认清空。
; 任一步失败恢复原历史并保留 dirty，供后续保存重试；不弹窗。
history_clear_no_notify:
    sub rsp, 0x128
    mov eax, [rel g_history_count]
    mov [rsp+0x120], eax
    xor ecx, ecx
    lea r8, [rel g_history_order]
.snapshot_loop:
    cmp ecx, eax
    jge .snapshot_done
    mov edx, [r8+rcx*4]
    mov [rsp+rcx*4+0x20], edx
    inc ecx
    jmp .snapshot_loop
.snapshot_done:
    mov dword [rel g_history_count], 0
    mov dword [rel g_history_dirty], 1
    call history_save_file_no_notify
    test eax, eax
    jz .failed
    mov eax, 1
    add rsp, 0x128
    ret
.failed:
    mov eax, [rsp+0x120]
    mov [rel g_history_count], eax
    xor ecx, ecx
    lea r8, [rel g_history_order]
.restore_loop:
    cmp ecx, eax
    jge .restore_done
    mov edx, [rsp+rcx*4+0x20]
    mov [r8+rcx*4], edx
    inc ecx
    jmp .restore_loop
.restore_done:
    mov dword [rel g_history_dirty], 1
    xor eax, eax
    add rsp, 0x128
    ret

; 把当前曲目移到历史最前面；重复调用保持幂等
history_record_current:
    sub rsp, 0x28
    mov eax, [rel g_current]
    cmp eax, TRACK_COUNT
    jl .unchanged
    mov ecx, [rel g_history_count]
    lea rdx, [rel g_history_order]
    test ecx, ecx
    jz .insert_new
    cmp dword [rdx], eax
    je .already_first
    xor r8d, r8d
.find:
    cmp r8d, ecx
    jge .insert_new
    cmp dword [rdx+r8*4], eax
    je .remove
    inc r8d
    jmp .find
.remove:
    mov r9d, r8d
.remove_loop:
    inc r9d
    cmp r9d, ecx
    jge .remove_done
    mov r10d, [rdx+r9*4]
    mov r11d, r9d
    dec r11d
    mov [rdx+r11*4], r10d
    jmp .remove_loop
.remove_done:
    dec ecx
.insert_new:
    cmp ecx, 64
    jl .shift
    dec ecx
.shift:
    mov r9d, ecx
    dec r9d
.shift_loop:
    cmp r9d, 0
    jl .insert
    mov r10d, [rdx+r9*4]
    mov r11d, r9d
    inc r11d
    mov [rdx+r11*4], r10d
    dec r9d
    jmp .shift_loop
.insert:
    mov [rdx], eax
    inc ecx
    mov [rel g_history_count], ecx
    mov dword [rel g_history_dirty], 1
    cmp dword [rel g_view], VIEW_HISTORY
    jne .save
    call rebuild_view
    call invalidate_window
.save:
    call history_save_file
    add rsp, 0x28
    ret
.already_first:
    cmp dword [rel g_history_dirty], 0
    je .unchanged
    call history_save_file
    add rsp, 0x28
    ret
.unchanged:
    mov eax, 1
.done:
    add rsp, 0x28
    ret

; ecx=A 曲目索引, edx=B 曲目索引；返回负/零/正
sort_compare:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    mov eax, [rel g_sort_mode]
    test eax, eax
    jz .equal
    cmp eax, 6
    je .custom
    cmp eax, 4
    je .duration
    cmp eax, 5
    ja .equal
    mov ecx, [rsp+0x20]
    imul ecx, ecx, TRACK_SIZE
    lea r8, [rel g_tracks]
    add r8, rcx
    mov edx, [rsp+0x24]
    imul edx, edx, TRACK_SIZE
    lea r9, [rel g_tracks]
    add r9, rdx
    mov eax, [rel g_sort_mode]
    cmp eax, 5
    jne .mode_string
    mov eax, 24
    jmp .mode_offset
.mode_string:
    dec eax
    shl eax, 3
.mode_offset:
    mov rcx, [r8+rax]
    mov rdx, [r9+rax]
    call [__imp_lstrcmpiW]
    add rsp, 0x38
    ret
.duration:
    mov ecx, [rsp+0x20]
    imul ecx, ecx, TRACK_SIZE
    lea r8, [rel g_tracks]
    add r8, rcx
    mov edx, [rsp+0x24]
    imul edx, edx, TRACK_SIZE
    lea r9, [rel g_tracks]
    add r9, rdx
    mov eax, [r8+32]
    mov edx, [r9+32]
    cmp eax, edx
    jl .less
    jg .greater
    jmp .equal
.custom:
    mov ecx, [rsp+0x20]
    call custom_rank_for_track
    mov [rsp+0x28], eax
    mov ecx, [rsp+0x24]
    call custom_rank_for_track
    mov edx, [rsp+0x28]
    cmp edx, eax
    jl .less
    jg .greater
.equal:
    xor eax, eax
    add rsp, 0x38
    ret
.less:
    mov eax, -1
    add rsp, 0x38
    ret
.greater:
    mov eax, 1
    add rsp, 0x38
    ret

sort_view_order:
    sub rsp, 0x48
    mov eax, [rel g_sort_mode]
    test eax, eax
    jz .done
    cmp eax, 6
    ja .done
    mov eax, [rel g_view_count]
    cmp eax, 2
    jl .done
    mov [rsp+0x20], eax
.outer:
    mov dword [rsp+0x2C], 0
    mov dword [rsp+0x24], 0
.inner:
    mov eax, [rsp+0x24]
    inc eax
    cmp eax, [rsp+0x20]
    jge .inner_done
    lea rdx, [rel g_view_order]
    mov ecx, [rsp+0x24]
    mov ecx, [rdx+rcx*4]
    mov eax, [rsp+0x24]
    inc eax
    mov edx, [rdx+rax*4]
    call sort_compare
    test eax, eax
    jz .no_swap
    cmp dword [rel g_sort_desc], 0
    je .direction_ready
    neg eax
.direction_ready:
    test eax, eax
    jle .no_swap
    lea rdx, [rel g_view_order]
    mov eax, [rsp+0x24]
    mov ecx, [rdx+rax*4]
    mov r8d, [rdx+rax*4+4]
    mov [rdx+rax*4], r8d
    mov [rdx+rax*4+4], ecx
    mov dword [rsp+0x2C], 1
.no_swap:
    inc dword [rsp+0x24]
    jmp .inner
.inner_done:
    cmp dword [rsp+0x2C], 0
    jne .outer
.done:
    add rsp, 0x48
    ret

rebuild_view:
    sub rsp, 0x28
    mov eax, [rel g_view]
    cmp eax, VIEW_SETTINGS
    je .valid
    cmp eax, VIEW_HISTORY
    jbe .valid
    cmp eax, VIEW_MAX
    ja .reset_view
    mov ecx, eax
    sub ecx, VIEW_USER_BASE
    cmp ecx, [rel g_user_playlist_count]
    jb .valid
.reset_view:
    xor eax, eax
    mov [rel g_view], eax
.valid:
    cmp eax, VIEW_SETTINGS
    je .settings_title
    cmp eax, VIEW_HISTORY
    ja .user_title
    lea rdx, [rel view_titles]
    mov rdx, [rdx+rax*8]
    mov [rel g_view_title], rdx
    jmp .title_done
.user_title:
    mov ecx, eax
    sub ecx, VIEW_USER_BASE
    shl ecx, 7
    lea rdx, [rel g_user_playlist_names]
    add rdx, rcx
    mov [rel g_view_title], rdx
    jmp .title_done
.settings_title:
    lea rdx, [rel s_settings]
    mov [rel g_view_title], rdx
.title_done:
    mov dword [rel g_view_count], 0
    cmp eax, VIEW_SETTINGS
    je .done
    cmp eax, VIEW_ALL
    je .all
    cmp eax, VIEW_RECENT
    je .recent
    cmp eax, VIEW_FAV
    je .favorites
    cmp eax, VIEW_QUEUE
    je .queue
    cmp eax, VIEW_HISTORY
    je .history
    cmp eax, VIEW_USER_BASE
    jae .user_playlist
    jmp .done
.all:
    mov ecx, TRACK_COUNT
.all_loop:
    cmp ecx, [rel g_track_count]
    jge .done
    mov edx, [rel g_view_count]
    lea r10, [rel g_view_order]
    mov [r10+rdx*4], ecx
    inc dword [rel g_view_count]
    inc ecx
    jmp .all_loop
.recent:
    mov eax, [rel g_track_count]
    dec eax
    xor ecx, ecx
    lea r10, [rel g_view_order]
.rec_imports:
    cmp eax, TRACK_COUNT
    jl .done
    mov [r10+rcx*4], eax
    inc ecx
    inc dword [rel g_view_count]
    dec eax
    jmp .rec_imports
.favorites:
    mov ecx, TRACK_COUNT
    lea r10, [rel g_view_order]
.fav_loop:
    cmp ecx, [rel g_track_count]
    jge .done
    mov eax, ecx
    imul eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    add rax, rdx
    cmp byte [rax+60], 0
    je .fav_next
    mov edx, [rel g_view_count]
    mov [r10+rdx*4], ecx
    inc dword [rel g_view_count]
.fav_next:
    inc ecx
    jmp .fav_loop
.queue:
    lea rdx, [rel g_queue_order]
    mov ecx, [rel g_queue_count]
    call append_import_indices
    jmp .done
.history:
    lea rdx, [rel g_history_order]
    mov ecx, [rel g_history_count]
    call append_import_indices
    jmp .done
.user_playlist:
    mov eax, [rel g_view]
    sub eax, VIEW_USER_BASE
    mov r8d, eax
    shl eax, 8
    lea rdx, [rel g_user_playlist_tracks]
    add rdx, rax
    lea r9, [rel g_user_playlist_counts]
    mov ecx, [r9+r8*4]
    call append_import_indices
    jmp .done
.done:
    call filter_view_by_search
    call sort_view_order
    add rsp, 0x28
    ret

; 入口：ecx=view id，返回 eax=该视图数量
view_item_count:
    cmp ecx, VIEW_ALL
    je .all
    cmp ecx, VIEW_RECENT
    je .recent
    cmp ecx, VIEW_FAV
    je .favorites
    cmp ecx, VIEW_QUEUE
    je .queue
    cmp ecx, VIEW_HISTORY
    je .history
    cmp ecx, VIEW_USER_BASE
    jae .user_playlist
    xor eax, eax
    ret
.all:
    mov eax, [rel g_track_count]
    sub eax, TRACK_COUNT
    jns .all_ok
    xor eax, eax
.all_ok:
    ret
.recent:
    mov eax, [rel g_track_count]
    sub eax, TRACK_COUNT
    jns .recent_ok
    xor eax, eax
.recent_ok:
    ret
.favorites:
    mov ecx, TRACK_COUNT
    xor eax, eax
.fav_scan:
    cmp ecx, [rel g_track_count]
    jge .fav_done
    mov edx, ecx
    imul edx, TRACK_SIZE
    lea r8, [rel g_tracks]
    add r8, rdx
    cmp byte [r8+60], 0
    je .fav_next
    inc eax
.fav_next:
    inc ecx
    jmp .fav_scan
.fav_done:
    ret
.queue:
    lea r8, [rel g_queue_order]
    mov ecx, [rel g_queue_count]
    jmp .count_imports
.history:
    lea r8, [rel g_history_order]
    mov ecx, [rel g_history_count]
    jmp .count_imports
.user_playlist:
    sub ecx, VIEW_USER_BASE
    cmp ecx, MAX_USER_PLAYLISTS
    jae .none
    mov eax, ecx
    shl eax, 8
    lea r8, [rel g_user_playlist_tracks]
    add r8, rax
    lea r9, [rel g_user_playlist_counts]
    mov ecx, [r9+rcx*4]
.count_imports:
    xor eax, eax
    xor edx, edx
.ci_loop:
    cmp edx, ecx
    jge .ci_done
    mov r9d, [r8+rdx*4]
    cmp r9d, TRACK_COUNT
    jl .ci_next
    cmp r9d, [rel g_track_count]
    jge .ci_next
    inc eax
.ci_next:
    inc edx
    jmp .ci_loop
.ci_done:
    ret
.none:
    xor eax, eax
    ret

set_view:
    sub rsp, 0x28
    call batch_reset
    cmp ecx, VIEW_SETTINGS
    je .view_ok
    cmp ecx, VIEW_HISTORY
    jbe .view_ok
    cmp ecx, VIEW_MAX
    ja .view_bad
    mov eax, ecx
    sub eax, VIEW_USER_BASE
    cmp eax, [rel g_user_playlist_count]
    jb .view_ok
.view_bad:
    xor ecx, ecx
.view_ok:
    mov [rel g_view], ecx
    call rebuild_view
    mov dword [rel g_scroll_top], 0
    mov dword [rel g_hover_row], -1
    call layout_update
    call invalidate_window
    add rsp, 0x28
    ret

toggle_right_panel:
    sub rsp, 0x28
    xor dword [rel g_right_hidden], 1
    call layout_update
    call invalidate_window
    add rsp, 0x28
    ret

toggle_sidebar:
    sub rsp, 0x28
    xor dword [rel g_sidebar_hidden], 1
    call layout_update
    call invalidate_window
    add rsp, 0x28
    ret

toggle_maximize:
    sub rsp, 0x28
    mov rcx, [rel g_hwnd]
    call [__imp_IsZoomed]
    test eax, eax
    jz .maximize_now
    mov rcx, [rel g_hwnd]
    mov edx, SW_RESTORE
    call [__imp_ShowWindow]
    jmp .done
.maximize_now:
    mov rcx, [rel g_hwnd]
    mov edx, SW_MAXIMIZE
    call [__imp_ShowWindow]
.done:
    add rsp, 0x28
    ret

toggle_repeat_mode:
    sub rsp, 0x28
    inc dword [rel g_repeat_mode]
    cmp dword [rel g_repeat_mode], 3
    jb .ok
    mov dword [rel g_repeat_mode], 0
.ok:
    call settings_save
    call invalidate_window
    add rsp, 0x28
    ret

; ecx = APPCOMMAND 媒体命令
media_execute:
    sub rsp, 0x28
    mov [rel g_dbg_last_media_cmd], ecx
    inc dword [rel g_dbg_media_cmd_count]
    cmp ecx, 11
    je .next
    cmp ecx, 12
    je .prev
    cmp ecx, 13
    je .stop
    cmp ecx, 14
    je .toggle
    cmp ecx, 46
    je .play
    cmp ecx, 47
    je .pause
    cmp ecx, 49
    je .ff
    cmp ecx, 50
    je .rew
    jmp .done
.next:
    call next_track
    jmp .done
.prev:
    call prev_track
    jmp .done
.stop:
    call media_stop
    jmp .done
.toggle:
    call toggle_play_sim
    call invalidate_window
    jmp .done
.play:
    call playback_state_reconcile
    call playback_state_read
    test eax, eax
    jne .done
    call toggle_play_sim
    call invalidate_window
    jmp .done
.pause:
    call playback_state_read
    test eax, eax
    je .done
    call toggle_play_sim
    call invalidate_window
    jmp .done
.ff:
    mov ecx, [rel g_settings_seek_step]
    imul ecx, ecx, 10
    call seek_relative_tenths
    jmp .done
.rew:
    mov ecx, [rel g_settings_seek_step]
    imul ecx, ecx, 10
    neg ecx
    call seek_relative_tenths
.done:
    add rsp, 0x28
    ret

; 切换指定曲目的收藏；ecx=曲目索引
toggle_favorite_index:
    sub rsp, 0x28
    cmp ecx, 0
    jl .done
    cmp ecx, [rel g_track_count]
    jge .done
    mov eax, ecx
    imul eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    add rdx, rax
    xor byte [rdx+60], 1
    cmp dword [rel g_view], VIEW_FAV
    jne .done
    call rebuild_view
    call layout_update
.done:
    add rsp, 0x28
    ret

prev_track:
    sub rsp, 0x28
    cmp dword [rel g_track_count], 0
    jle .done
    cmp dword [rel g_view], VIEW_HISTORY
    je .fallback
    xor ecx, ecx
    mov eax, [rel g_current]
    lea rdx, [rel g_view_order]
.find:
    cmp ecx, [rel g_view_count]
    jge .fallback
    cmp dword [rdx+rcx*4], eax
    je .found
    inc ecx
    jmp .find
.found:
    test ecx, ecx
    jz .wrap_last
    dec ecx
    jmp .use
.wrap_last:
    mov ecx, [rel g_view_count]
    dec ecx
.use:
    mov eax, [rdx+rcx*4]
    mov [rel g_current], eax
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    call track_selected
    call invalidate_window
    jmp .done
.fallback:
    dec dword [rel g_current]
    mov eax, [rel g_current]
    cmp eax, TRACK_COUNT
    jge .ok
    mov eax, [rel g_track_count]
    dec eax
    cmp eax, TRACK_COUNT
    jge .wrap_store
    xor eax, eax
.wrap_store:
    mov [rel g_current], eax
.ok:
    mov eax, [rel g_current]
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    call track_selected
    call invalidate_window
.done:
    add rsp, 0x28
    ret

next_track:
    sub rsp, 0x28
    cmp dword [rel g_track_count], 0
    jle .done
    cmp dword [rel g_view], VIEW_HISTORY
    je .fallback
    xor ecx, ecx
    mov eax, [rel g_current]
    lea rdx, [rel g_view_order]
.find:
    cmp ecx, [rel g_view_count]
    jge .fallback
    cmp dword [rdx+rcx*4], eax
    je .found
    inc ecx
    jmp .find
.found:
    inc ecx
    cmp ecx, [rel g_view_count]
    jl .use
    xor ecx, ecx
.use:
    mov eax, [rdx+rcx*4]
    mov [rel g_current], eax
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    call track_selected
    call invalidate_window
    jmp .done
.fallback:
    inc dword [rel g_current]
    mov eax, [rel g_track_count]
    cmp dword [rel g_current], eax
    jl .ok
    mov dword [rel g_current], TRACK_COUNT
    cmp eax, TRACK_COUNT
    jg .ok
    mov dword [rel g_current], 0
.ok:
    mov eax, [rel g_current]
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    call track_selected
    call invalidate_window
.done:
    add rsp, 0x28
    ret

play_view_all:
    sub rsp, 0x28
    cmp dword [rel g_view_count], 0
    jle .done
    mov dword [rel g_scroll_top], 0
    mov eax, [rel g_view_order]
    mov [rel g_current], eax
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    mov ecx, PLAYBACK_INTENT_PLAY
    call playback_state_set_intent
    call track_selected
    call invalidate_window
.done:
    add rsp, 0x28
    ret

play_random:
    sub rsp, 0x28
    mov ecx, [rel g_view_count]
    test ecx, ecx
    jz .done
    rdtsc
    xor eax, edx
    xor edx, edx
    div ecx
    lea r8, [rel g_view_order]
    mov eax, [r8+rdx*4]
    mov [rel g_current], eax
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    mov ecx, PLAYBACK_INTENT_PLAY
    call playback_state_set_intent
    call track_selected
    call invalidate_window
.done:
    add rsp, 0x28
    ret

; rcx=菜单, edx=速度百分比, r8d=命令, r9=文本
append_speed_item_menu:
    mov eax, edx
    xor edx, edx
    cmp eax, [rel g_speed_percent]
    jne .flags_ready
    mov edx, 0x8
.flags_ready:
    jmp [__imp_AppendMenuW]

; rcx=菜单, edx=预设编号, r8d=命令, r9=文本
append_eq_item_menu:
    mov eax, edx
    xor edx, edx
    cmp eax, [rel g_eq_preset]
    jne .flags_ready
    mov edx, 0x8
.flags_ready:
    jmp [__imp_AppendMenuW]

; rcx=菜单, edx=字号百分比, r8d=命令, r9=文本
append_font_item_menu:
    mov eax, edx
    xor edx, edx
    cmp eax, [rel g_settings_ui_scale]
    jne .flags_ready
    mov edx, 0x8
.flags_ready:
    jmp [__imp_AppendMenuW]

; rcx=菜单, edx=密度编号, r8d=命令, r9=文本
append_density_item_menu:
    mov eax, edx
    xor edx, edx
    cmp eax, [rel g_settings_density]
    jne .flags_ready
    mov edx, 0x8
.flags_ready:
    jmp [__imp_AppendMenuW]

build_speed_menu:
    sub rsp, 0x48
    mov [rsp+0x40], rcx
    mov rcx, [rsp+0x40]
    mov edx, 50
    mov r8d, CMD_SPEED_50
    lea r9, [rel s_speed_50]
    call append_speed_item_menu
    mov rcx, [rsp+0x40]
    mov edx, 75
    mov r8d, CMD_SPEED_75
    lea r9, [rel s_speed_75]
    call append_speed_item_menu
    mov rcx, [rsp+0x40]
    mov edx, 100
    mov r8d, CMD_SPEED_100
    lea r9, [rel s_speed_100]
    call append_speed_item_menu
    mov rcx, [rsp+0x40]
    mov edx, 125
    mov r8d, CMD_SPEED_125
    lea r9, [rel s_speed_125]
    call append_speed_item_menu
    mov rcx, [rsp+0x40]
    mov edx, 150
    mov r8d, CMD_SPEED_150
    lea r9, [rel s_speed_150]
    call append_speed_item_menu
    mov rcx, [rsp+0x40]
    mov edx, 200
    mov r8d, CMD_SPEED_200
    lea r9, [rel s_speed_200]
    call append_speed_item_menu
    add rsp, 0x48
    ret

build_eq_menu:
    sub rsp, 0x48
    mov [rsp+0x40], rcx
    mov rcx, [rsp+0x40]
    xor edx, edx
    mov r8d, CMD_EQ_OFF
    lea r9, [rel s_eq_off]
    call append_eq_item_menu
    mov rcx, [rsp+0x40]
    mov edx, 1
    mov r8d, CMD_EQ_BASS
    lea r9, [rel s_eq_bass]
    call append_eq_item_menu
    mov rcx, [rsp+0x40]
    mov edx, 2
    mov r8d, CMD_EQ_VOCAL
    lea r9, [rel s_eq_vocal]
    call append_eq_item_menu
    mov rcx, [rsp+0x40]
    mov edx, 3
    mov r8d, CMD_EQ_TREBLE
    lea r9, [rel s_eq_treble]
    call append_eq_item_menu
    mov rcx, [rsp+0x40]
    mov edx, 4
    mov r8d, CMD_EQ_POP
    lea r9, [rel s_eq_pop]
    call append_eq_item_menu
    mov rcx, [rsp+0x40]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x40]
    xor edx, edx
    cmp dword [rel g_eq_preset], 5
    jne .eq_custom_flags
    or edx, 8
.eq_custom_flags:
    mov r8d, CMD_EQ_CUSTOM
    lea r9, [rel s_eq_custom]
    call [__imp_AppendMenuW]
    add rsp, 0x48
    ret

show_title_menu:
    sub rsp, 0x58
    mov [rsp+0x40], ecx
    call [__imp_CreatePopupMenu]
    test rax, rax
    jz .done
    mov [rsp+0x30], rax
    mov eax, [rsp+0x40]
    cmp eax, 0
    je .file_menu
    cmp eax, 1
    je .play_menu
    cmp eax, 2
    je .view_menu
    cmp eax, 3
    je .help_menu
    cmp eax, 4
    je .speed_menu
    jmp .eq_menu
.file_menu:
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_OPEN
    lea r9, [rel s_mi_open]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_IMPORT_FOLDER
    lea r9, [rel s_mi_import_folder]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_PLAYLIST_IMPORT_M3U_SELECTED
    lea r9, [rel s_m3u_menu_import]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_PLAYLIST_EXPORT_M3U_SELECTED
    lea r9, [rel s_m3u_menu_export]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_EXIT
    lea r9, [rel s_mi_exit]
    call [__imp_AppendMenuW]
    jmp .show
.play_menu:
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TOGGLE_PLAY
    lea r9, [rel s_mi_playpause]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_PLAY_ALL
    lea r9, [rel s_play_all]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_PREV
    lea r9, [rel s_mi_prev]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_NEXT
    lea r9, [rel s_mi_next]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_RANDOM
    lea r9, [rel s_mi_random]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TOGGLE_MUTE
    lea r9, [rel s_mi_toggle_mute]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_AB_SET_A
    lea r9, [rel s_ab_set_a]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_AB_SET_B
    lea r9, [rel s_ab_set_b]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_AB_CLEAR
    lea r9, [rel s_ab_clear]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    call [__imp_CreatePopupMenu]
    test rax, rax
    jz .no_speed_submenu
    mov [rsp+0x48], rax
    mov rcx, [rsp+0x48]
    mov edx, 50
    mov r8d, CMD_SPEED_50
    lea r9, [rel s_speed_50]
    call append_speed_item_menu
    mov rcx, [rsp+0x48]
    mov edx, 75
    mov r8d, CMD_SPEED_75
    lea r9, [rel s_speed_75]
    call append_speed_item_menu
    mov rcx, [rsp+0x48]
    mov edx, 100
    mov r8d, CMD_SPEED_100
    lea r9, [rel s_speed_100]
    call append_speed_item_menu
    mov rcx, [rsp+0x48]
    mov edx, 125
    mov r8d, CMD_SPEED_125
    lea r9, [rel s_speed_125]
    call append_speed_item_menu
    mov rcx, [rsp+0x48]
    mov edx, 150
    mov r8d, CMD_SPEED_150
    lea r9, [rel s_speed_150]
    call append_speed_item_menu
    mov rcx, [rsp+0x48]
    mov edx, 200
    mov r8d, CMD_SPEED_200
    lea r9, [rel s_speed_200]
    call append_speed_item_menu
    mov rcx, [rsp+0x30]
    mov edx, 0x10
    mov r8, [rsp+0x48]
    lea r9, [rel s_mi_speed]
    call [__imp_AppendMenuW]
.no_speed_submenu:
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    call [__imp_CreatePopupMenu]
    test rax, rax
    jz .no_eq_submenu
    mov [rsp+0x48], rax
    mov rcx, [rsp+0x48]
    xor edx, edx
    mov r8d, CMD_EQ_OFF
    lea r9, [rel s_eq_off]
    call append_eq_item_menu
    mov rcx, [rsp+0x48]
    mov edx, 1
    mov r8d, CMD_EQ_BASS
    lea r9, [rel s_eq_bass]
    call append_eq_item_menu
    mov rcx, [rsp+0x48]
    mov edx, 2
    mov r8d, CMD_EQ_VOCAL
    lea r9, [rel s_eq_vocal]
    call append_eq_item_menu
    mov rcx, [rsp+0x48]
    mov edx, 3
    mov r8d, CMD_EQ_TREBLE
    lea r9, [rel s_eq_treble]
    call append_eq_item_menu
    mov rcx, [rsp+0x48]
    mov edx, 4
    mov r8d, CMD_EQ_POP
    lea r9, [rel s_eq_pop]
    call append_eq_item_menu
    mov rcx, [rsp+0x48]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x48]
    xor edx, edx
    cmp dword [rel g_eq_preset], 5
    jne .eq_custom_flags
    or edx, 8
.eq_custom_flags:
    mov r8d, CMD_EQ_CUSTOM
    lea r9, [rel s_eq_custom]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x10
    mov r8, [rsp+0x48]
    lea r9, [rel s_mi_eq]
    call [__imp_AppendMenuW]
.no_eq_submenu:
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    cmp dword [rel g_fade_enabled], 0
    je .fade_menu_flag
    or edx, 8
.fade_menu_flag:
    mov r8d, CMD_FADE_TOGGLE
    lea r9, [rel s_mi_fade]
    call [__imp_AppendMenuW]
    jmp .show
.view_menu:
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_SEARCH_FOCUS
    lea r9, [rel s_mi_search]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TOGGLE_PANEL
    lea r9, [rel s_mi_toggle_panel]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TOGGLE_SIDEBAR
    lea r9, [rel s_mi_toggle_sidebar]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_CLEAR_QUEUE
    lea r9, [rel s_mi_clear_queue]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    cmp dword [rel g_settings_auto_lrc], 0
    je .auto_lrc_menu_flag
    or edx, 8
.auto_lrc_menu_flag:
    mov r8d, CMD_AUTO_LRC
    lea r9, [rel s_mi_auto_lrc]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_STATS_SHOW
    lea r9, [rel s_mi_stats_show]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_STATS_CLEAR
    lea r9, [rel s_mi_stats_clear]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_CHECK_FILES
    lea r9, [rel s_mi_check_files]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    call [__imp_CreatePopupMenu]
    test rax, rax
    jz .no_font_size_submenu
    mov [rsp+0x48], rax
    mov rcx, [rsp+0x48]
    mov edx, 90
    mov r8d, CMD_FONT_90
    lea r9, [rel s_font_90]
    call append_font_item_menu
    mov rcx, [rsp+0x48]
    mov edx, 100
    mov r8d, CMD_FONT_100
    lea r9, [rel s_font_100]
    call append_font_item_menu
    mov rcx, [rsp+0x48]
    mov edx, 110
    mov r8d, CMD_FONT_110
    lea r9, [rel s_font_110]
    call append_font_item_menu
    mov rcx, [rsp+0x48]
    mov edx, 120
    mov r8d, CMD_FONT_120
    lea r9, [rel s_font_120]
    call append_font_item_menu
    mov rcx, [rsp+0x30]
    mov edx, 0x10
    mov r8, [rsp+0x48]
    lea r9, [rel s_mi_font_size]
    call [__imp_AppendMenuW]
.no_font_size_submenu:
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    call [__imp_CreatePopupMenu]
    test rax, rax
    jz .no_density_submenu
    mov [rsp+0x48], rax
    mov rcx, [rsp+0x48]
    xor edx, edx
    mov r8d, CMD_DENSITY_NORMAL
    lea r9, [rel s_density_normal]
    call append_density_item_menu
    mov rcx, [rsp+0x48]
    mov edx, 1
    mov r8d, CMD_DENSITY_COMPACT
    lea r9, [rel s_density_compact]
    call append_density_item_menu
    mov rcx, [rsp+0x48]
    mov edx, 2
    mov r8d, CMD_DENSITY_LOOSE
    lea r9, [rel s_density_loose]
    call append_density_item_menu
    mov rcx, [rsp+0x30]
    mov edx, 0x10
    mov r8, [rsp+0x48]
    lea r9, [rel s_mi_density]
    call [__imp_AppendMenuW]
.no_density_submenu:
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    call [__imp_CreatePopupMenu]
    test rax, rax
    jz .no_font_face_submenu
    mov [rsp+0x48], rax
    mov rcx, [rsp+0x48]
    xor edx, edx
    cmp dword [rel g_settings_font_mode], 0
    jne .font_h_flag
    or edx, 8
.font_h_flag:
    mov r8d, CMD_FONT_HARMONY
    lea r9, [rel s_font_harmony_option]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x48]
    xor edx, edx
    cmp dword [rel g_settings_font_mode], 1
    jne .font_s_flag
    or edx, 8
.font_s_flag:
    mov r8d, CMD_FONT_SYSTEM
    lea r9, [rel s_font_system_option]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x48]
    xor edx, edx
    cmp dword [rel g_settings_font_mode], 2
    jne .font_c_flag
    or edx, 8
.font_c_flag:
    mov r8d, CMD_FONT_CUSTOM
    lea r9, [rel s_font_custom_option]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x10
    mov r8, [rsp+0x48]
    lea r9, [rel s_mi_font_face]
    call [__imp_AppendMenuW]
.no_font_face_submenu:
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_HIDE_TO_TRAY
    lea r9, [rel s_mi_hide_tray]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    cmp dword [rel g_settings_close_to_tray], 0
    je .close_tray_flag
    or edx, 8
.close_tray_flag:
    mov r8d, CMD_TOGGLE_CLOSE_TRAY
    lea r9, [rel s_mi_close_tray]
    call [__imp_AppendMenuW]
%if ENABLE_DESKTOP_LYRICS
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    cmp dword [rel g_desktop_lyrics_enabled], 0
    je .lyrics_menu_flag
    or edx, 8
.lyrics_menu_flag:
    mov r8d, CMD_DESKTOP_LYRICS
    lea r9, [rel s_mi_desktop_lyrics]
    call [__imp_AppendMenuW]
%endif
    jmp .show
.help_menu:
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_SETTINGS
    lea r9, [rel s_mi_settings]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_SHORTCUTS
    lea r9, [rel s_mi_shortcuts]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_BACKUP_HELP
    lea r9, [rel s_mi_backup_help]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_ABOUT
    lea r9, [rel s_mi_about]
    call [__imp_AppendMenuW]
    jmp .show
.speed_menu:
    mov rcx, [rsp+0x30]
    call build_speed_menu
    jmp .show
.eq_menu:
    mov rcx, [rsp+0x30]
    call build_eq_menu
    jmp .show
.show:
    lea rcx, [rsp+0x38]
    call [__imp_GetCursorPos]
    mov rcx, [rel g_hwnd]
    call [__imp_SetForegroundWindow]
    mov rcx, [rsp+0x30]
    mov edx, 0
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

show_track_menu:
    sub rsp, 0x58
    call [__imp_CreatePopupMenu]
    test rax, rax
    jz .done
    mov [rsp+0x30], rax
    mov rcx, rax
    xor edx, edx
    mov r8d, CMD_TRACK_PLAY
    lea r9, [rel s_mi_play_now]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TRACK_FAV
    lea r9, [rel s_mi_toggle_fav]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TRACK_INFO
    lea r9, [rel s_mi_show_info]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TRACK_META
    lea r9, [rel s_mi_edit_meta]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TRACK_LYRICS
    lea r9, [rel s_mi_edit_lyrics]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TRACK_LYRICS_IMPORT
    lea r9, [rel s_mi_import_lyrics]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TRACK_LYRICS_EXPORT
    lea r9, [rel s_mi_export_lyrics]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TRACK_COVER
    lea r9, [rel s_mi_set_cover]
    call [__imp_AppendMenuW]
    mov eax, [rel g_ctx_track]
    cmp eax, [rel g_track_count]
    jae .after_relink_menu
    lea rdx, [rel g_track_file_state]
    mov eax, [rdx+rax*4]
    cmp eax, FILE_STATE_MISSING
    je .add_relink_menu
    cmp eax, FILE_STATE_UNAVAILABLE
    je .add_relink_menu
    cmp eax, FILE_STATE_PERMISSION_DENIED
    jne .after_relink_menu
.add_relink_menu:
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TRACK_RELOCATE
    lea r9, [rel s_mi_relocate]
    call [__imp_AppendMenuW]
.after_relink_menu:
    ;  ：媒体库记录移除只从主库入口出现。
    cmp dword [rel g_view], VIEW_ALL
    jne .after_library_remove_menu
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TRACK_REMOVE_LIBRARY
    cmp dword [rel g_multi_select], 0
    je .library_remove_single_label
    lea r9, [rel s_mi_remove_library_selected]
    jmp .append_library_remove
.library_remove_single_label:
    lea r9, [rel s_mi_remove_library]
.append_library_remove:
    call [__imp_AppendMenuW]
.after_library_remove_menu:
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TRACK_QUEUE_ADD
    lea r9, [rel s_mi_add_queue]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    cmp dword [rel g_view], VIEW_QUEUE
    jne .after_queue_actions
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TRACK_QUEUE_REMOVE
    lea r9, [rel s_mi_remove_queue]
    call [__imp_AppendMenuW]
.after_queue_actions:
    mov eax, [rel g_view]
    sub eax, VIEW_USER_BASE
    cmp eax, [rel g_user_playlist_count]
    jae .after_playlist_actions
    mov [rel g_ctx_playlist], eax
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TRACK_PLAYLIST_REMOVE
    lea r9, [rel s_mi_remove_playlist]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_PLAYLIST_IMPORT_M3U
    lea r9, [rel s_m3u_menu_import]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_PLAYLIST_EXPORT_M3U
    lea r9, [rel s_m3u_menu_export]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    cmp dword [rel g_sort_mode], 0
    jne .after_playlist_actions
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TRACK_MOVE_UP
    lea r9, [rel s_mi_move_up]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TRACK_MOVE_DOWN
    lea r9, [rel s_mi_move_down]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
.after_playlist_actions:
    cmp dword [rel g_sort_mode], 6
    jne .after_custom_move
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TRACK_MOVE_UP
    lea r9, [rel s_mi_move_up]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_TRACK_MOVE_DOWN
    lea r9, [rel s_mi_move_down]
    call [__imp_AppendMenuW]
.after_custom_move:
    call [__imp_CreatePopupMenu]
    test rax, rax
    jz .no_submenu
    mov [rsp+0x40], rax
    mov dword [rsp+0x48], 0
.pl_loop:
    mov eax, [rsp+0x48]
    cmp eax, [rel g_user_playlist_count]
    jge .pl_new
    mov edx, eax
    shl edx, 7
    lea r9, [rel g_user_playlist_names]
    add r9, rdx
    mov r8d, CMD_PLAYLIST_ADD_BASE
    add r8d, eax
    mov rcx, [rsp+0x40]
    xor edx, edx
    call [__imp_AppendMenuW]
    inc dword [rsp+0x48]
    jmp .pl_loop
.pl_new:
    mov rcx, [rsp+0x40]
    xor edx, edx
    mov r8d, CMD_PLAYLIST_NEW_ADD
    lea r9, [rel s_new_playlist]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x10
    mov r8, [rsp+0x40]
    lea r9, [rel s_mi_add_to_playlist]
    call [__imp_AppendMenuW]
.no_submenu:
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

show_playlist_menu:
    sub rsp, 0x58
    call [__imp_CreatePopupMenu]
    test rax, rax
    jz .done
    mov [rsp+0x30], rax
    mov rcx, rax
    xor edx, edx
    mov r8d, CMD_PLAYLIST_RENAME
    lea r9, [rel s_mi_rename_playlist]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_PLAYLIST_DELETE
    lea r9, [rel s_mi_delete_playlist]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_PLAYLIST_COVER
    lea r9, [rel s_mi_playlist_cover]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_PLAYLIST_COVER_CLEAR
    lea r9, [rel s_mi_playlist_cover_clear]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_PLAYLIST_IMPORT_M3U
    lea r9, [rel s_m3u_menu_import]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_PLAYLIST_EXPORT_M3U
    lea r9, [rel s_m3u_menu_export]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_PLAYLIST_NEW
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

right_click:
    sub rsp, 0x28
    cmp dword [rel g_view], VIEW_SETTINGS
    je .done
    cmp dword [rel g_sidebar_hidden], 0
    jne .rows
    cmp ecx, SIDEBAR_W
    jge .rows
    cmp edx, 310
    jl .rows
    mov r8d, [rel g_user_playlist_count]
    test r8d, r8d
    jz .rows
    imul r9d, r8d, 31
    add r9d, 310
    cmp edx, r9d
    jge .rows
    mov eax, edx
    sub eax, 310
    xor edx, edx
    mov r10d, 31
    div r10d
    cmp eax, r8d
    jae .rows
    mov [rel g_ctx_playlist], eax
    call show_playlist_menu
    jmp .done
.rows:
    cmp ecx, [rel g_centerX]
    jl .done
    mov r9d, [rel g_centerX]
    add r9d, [rel g_centerW]
    cmp ecx, r9d
    jge .done
    cmp edx, [rel g_rowStartY]
    jl .done
    mov eax, edx
    sub eax, [rel g_rowStartY]
    xor edx, edx
    mov r10d, [rel g_row_h]
    div r10d
    cmp eax, [rel g_visible_rows]
    jge .done
    add eax, [rel g_scroll_top]
    cmp eax, [rel g_view_count]
    jge .done
    lea r8, [rel g_view_order]
    mov eax, [r8+rax*4]
    mov [rel g_ctx_track], eax
    call show_track_menu
.done:
    add rsp, 0x28
    ret

show_import_menu:
    sub rsp, 0x58
    call [__imp_CreatePopupMenu]
    test rax, rax
    jz .done
    mov [rsp+0x30], rax
    mov rcx, rax
    xor edx, edx
    mov r8d, CMD_OPEN
    lea r9, [rel s_mi_open]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_IMPORT_FOLDER
    lea r9, [rel s_mi_import_folder]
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


show_sort_menu:
    sub rsp, 0x58
    call [__imp_CreatePopupMenu]
    test rax, rax
    jz .done
    mov [rsp+0x30], rax
    mov rcx, rax
    xor edx, edx
    mov r8d, CMD_SORT_DEFAULT
    lea r9, [rel s_sort_default]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_SORT_TITLE
    lea r9, [rel s_sort_title]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_SORT_ARTIST
    lea r9, [rel s_sort_artist]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_SORT_ALBUM
    lea r9, [rel s_sort_album]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_SORT_DURATION
    lea r9, [rel s_sort_duration]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_SORT_FORMAT
    lea r9, [rel s_sort_format]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_SORT_CUSTOM
    lea r9, [rel s_sort_custom]
    call [__imp_AppendMenuW]
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    cmp dword [rel g_sort_desc], 0
    jne .sort_dir_asc
    lea r9, [rel s_sort_desc]
    jmp .sort_dir_add
.sort_dir_asc:
    lea r9, [rel s_sort_asc]
.sort_dir_add:
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, CMD_SORT_DESC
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

handle_menu_command:
    sub rsp, 0x28
    mov eax, ecx
    sub eax, CMD_BATCH_PLAYLIST_BASE
    cmp eax, MAX_USER_PLAYLISTS
    jb .batch_playlist_add
    cmp ecx, CMD_BATCH_PLAYLIST_NEW
    je .batch_playlist_new
    cmp ecx, CMD_BATCH_QUEUE
    je .batch_cmd_queue
    cmp ecx, CMD_BATCH_FAV
    je .batch_cmd_fav
    cmp ecx, CMD_BATCH_ALL
    je .batch_cmd_all
    cmp ecx, CMD_BATCH_DONE
    je .batch_cmd_done
    cmp ecx, CMD_BATCH_REMOVE_PLAYLIST
    je .batch_cmd_remove_playlist
    cmp ecx, CMD_BATCH_REMOVE_QUEUE
    je .batch_cmd_remove_queue
    cmp ecx, CMD_HIDE_TO_TRAY
    je .hide_tray
    cmp ecx, CMD_TOGGLE_CLOSE_TRAY
    je .toggle_close_tray
    cmp ecx, CMD_FONT_HARMONY
    je .font_harmony
    cmp ecx, CMD_FONT_SYSTEM
    je .font_system
    cmp ecx, CMD_FONT_CUSTOM
    je .font_custom
    cmp ecx, CMD_SLEEP_CANCEL
    je .sleep_cancel
    cmp ecx, CMD_SLEEP_15
    je .sleep_15
    cmp ecx, CMD_SLEEP_30
    je .sleep_30
    cmp ecx, CMD_SLEEP_60
    je .sleep_60
    cmp ecx, CMD_SLEEP_TRACK_END
    je .sleep_track_end
    cmp ecx, CMD_STATS_SHOW
    je .stats_show
    cmp ecx, CMD_STATS_CLEAR
    je .stats_clear
    cmp ecx, CMD_CHECK_FILES
    je .check_files
    cmp ecx, CMD_BACKUP_HELP
    je .backup_help
    cmp ecx, CMD_SEARCH_FOCUS
    je .search_focus_cmd
    cmp ecx, CMD_PLAYLIST_IMPORT_M3U_SELECTED
    je .playlist_import_m3u_selected
    cmp ecx, CMD_PLAYLIST_EXPORT_M3U_SELECTED
    je .playlist_export_m3u_selected
    cmp ecx, CMD_OPEN
    je .open
    cmp ecx, CMD_EXIT
    je .exit
    cmp ecx, CMD_TOGGLE_PLAY
    je .toggle
    cmp ecx, CMD_PREV
    je .prev
    cmp ecx, CMD_NEXT
    je .next
    cmp ecx, CMD_RANDOM
    je .random
    cmp ecx, CMD_TOGGLE_PANEL
    je .panel
    cmp ecx, CMD_ABOUT
    je .about
    cmp ecx, CMD_SHORTCUTS
    je .shortcuts
    cmp ecx, CMD_PLAY_ALL
    je .playall
    cmp ecx, CMD_TRACK_PLAY
    je .track_play
    cmp ecx, CMD_TRACK_FAV
    je .track_fav
    cmp ecx, CMD_TRACK_INFO
    je .track_info
    cmp ecx, CMD_TRACK_META
    je .track_meta
    cmp ecx, CMD_TRACK_LYRICS
    je .track_lyrics
    cmp ecx, CMD_TRACK_LYRICS_IMPORT
    je .track_lyrics_import
    cmp ecx, CMD_TRACK_LYRICS_EXPORT
    je .track_lyrics_export
    cmp ecx, CMD_TRACK_COVER
    je .track_cover
    cmp ecx, CMD_TRACK_REMOVE_LIBRARY
    je .track_remove_library
    cmp ecx, CMD_TRACK_RELOCATE
    je .track_relocate
    cmp ecx, CMD_TRACK_QUEUE_ADD
    je .track_queue_add
    cmp ecx, CMD_TRACK_QUEUE_REMOVE
    je .track_queue_remove
    cmp ecx, CMD_CLEAR_QUEUE
    je .clear_queue
    cmp ecx, CMD_TRAY_SHOW
    je .tray_show
    cmp ecx, CMD_TOGGLE_SIDEBAR
    je .sidebar
    cmp ecx, CMD_TOGGLE_MUTE
    je .mute
    cmp ecx, CMD_CLEAR_LIBRARY
    je .clear_library
    cmp ecx, CMD_IMPORT_FOLDER
    je .import_folder
    cmp ecx, CMD_SETTINGS
    je .settings
%ifndef RELEASE_BUILD
    cmp ecx, CMD_TEST_DUMP
    je .test_dump
%endif
    cmp ecx, CMD_PLAYLIST_NEW_ADD
    je .playlist_new_add
    cmp ecx, CMD_SORT_DEFAULT
    je .sort_default
    cmp ecx, CMD_SORT_TITLE
    je .sort_title
    cmp ecx, CMD_SORT_ARTIST
    je .sort_artist
    cmp ecx, CMD_SORT_ALBUM
    je .sort_album
    cmp ecx, CMD_SORT_DURATION
    je .sort_duration
    cmp ecx, CMD_SORT_FORMAT
    je .sort_format
    cmp ecx, CMD_SORT_DESC
    je .sort_desc
    cmp ecx, CMD_SORT_CUSTOM
    je .sort_custom
    cmp ecx, CMD_PLAYLIST_RENAME
    je .playlist_rename
    cmp ecx, CMD_PLAYLIST_DELETE
    je .playlist_delete
    cmp ecx, CMD_PLAYLIST_COVER
    je .playlist_cover
    cmp ecx, CMD_PLAYLIST_COVER_CLEAR
    je .playlist_cover_clear
    cmp ecx, CMD_PLAYLIST_IMPORT_M3U
    je .playlist_import_m3u
    cmp ecx, CMD_PLAYLIST_EXPORT_M3U
    je .playlist_export_m3u
    cmp ecx, CMD_PLAYLIST_NEW
    je .playlist_new
    cmp ecx, CMD_TRACK_PLAYLIST_REMOVE
    je .track_playlist_remove
    cmp ecx, CMD_TRACK_MOVE_UP
    je .track_move_up
    cmp ecx, CMD_TRACK_MOVE_DOWN
    je .track_move_down
    cmp ecx, CMD_AB_SET_A
    je .ab_set_a
    cmp ecx, CMD_AB_SET_B
    je .ab_set_b
    cmp ecx, CMD_AB_CLEAR
    je .ab_clear
    cmp ecx, CMD_SEARCH_HISTORY_CLEAR
    je .search_history_clear
    mov eax, ecx
    sub eax, CMD_SEARCH_HISTORY_BASE
    cmp eax, 7
    ja .not_search_history_command
    mov ecx, eax
    call search_history_apply
    jmp .done
.not_search_history_command:
    mov eax, ecx
    sub eax, CMD_FONT_90
    cmp eax, 3
    ja .not_font_command
    lea rdx, [rel font_scales]
    mov eax, [rdx+rax*4]
    mov [rel g_settings_ui_scale], eax
    call reload_ui_fonts
    call invalidate_window
    call settings_save
    jmp .done
.not_font_command:
    cmp ecx, CMD_DENSITY_NORMAL
    jb .not_density_command
    cmp ecx, CMD_DENSITY_LOOSE
    ja .not_density_command
    mov eax, ecx
    sub eax, CMD_DENSITY_NORMAL
    mov [rel g_settings_density], eax
    call settings_apply_density
    call layout_update
    call invalidate_window
    call settings_save
    jmp .done
.not_density_command:
    cmp ecx, CMD_FADE_TOGGLE
    jne .not_fade_command
    call fade_toggle
    call settings_save
    jmp .done
.not_fade_command:
    cmp ecx, CMD_AUTO_LRC
    jne .not_auto_lrc_command
    xor dword [rel g_settings_auto_lrc], 1
    call lyrics_cache_invalidate
    call settings_save
    call invalidate_window
    jmp .done
.not_auto_lrc_command:
%if ENABLE_DESKTOP_LYRICS
    cmp ecx, CMD_DESKTOP_LYRICS
    jne .not_desktop_lyrics_command
    xor dword [rel g_desktop_lyrics_enabled], 1
    call desktop_lyrics_sync
    call settings_save
    jmp .done
.not_desktop_lyrics_command:
    %endif
    cmp ecx, CMD_EQ_CUSTOM
    je .eq_custom
    mov eax, ecx
    sub eax, CMD_EQ_OFF
    cmp eax, 4
    ja .not_eq_command
    mov [rel g_eq_preset], eax
    call effects_apply
    call settings_save
    jmp .done
.eq_custom:
    call dialog_edit_eq
    jmp .done
.not_eq_command:
    mov eax, ecx
    sub eax, CMD_SPEED_50
    cmp eax, 5
    ja .not_speed_command
    lea rdx, [rel speed_values]
    mov eax, [rdx+rax*4]
    mov [rel g_speed_percent], eax
    call bass_apply_speed
    call settings_save
    jmp .done
.not_speed_command:
    mov eax, ecx
    sub eax, CMD_PLAYLIST_ADD_BASE
    cmp eax, MAX_USER_PLAYLISTS
    jb .playlist_add_existing
    jmp .done
.open:
    call open_audio_dialog
    jmp .done
.exit:
    mov dword [rel g_force_exit], 1
    mov rcx, [rel g_hwnd]
    mov edx, 0x0010
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_PostMessageW]
    jmp .done
.hide_tray:
    call hide_to_tray
    jmp .done
.toggle_close_tray:
    xor dword [rel g_settings_close_to_tray], 1
    call settings_save
    jmp .done
.font_harmony:
    mov dword [rel g_settings_font_mode], 0
    call font_selection_changed
    jmp .done
.font_system:
    mov dword [rel g_settings_font_mode], 1
    call font_selection_changed
    jmp .done
.font_custom:
    call font_pick_custom
    jmp .done
.toggle:
    call toggle_play_sim
    call invalidate_window
    jmp .done
.prev:
    call prev_track
    jmp .done
.next:
    call next_track
    jmp .done
.random:
    call play_random
    jmp .done
.panel:
    call toggle_right_panel
    jmp .done
.about:
    xor ecx, ecx
    lea rdx, [rel s_about_text]
    lea r8, [rel s_app_name]
    mov r9d, 0x40
    call [__imp_MessageBoxW]
    jmp .done
.shortcuts:
    xor ecx, ecx
    lea rdx, [rel s_shortcuts_text]
    lea r8, [rel s_mi_shortcuts]
    mov r9d, 0x40
    call [__imp_MessageBoxW]
    jmp .done
.playall:
    call play_view_all
    jmp .done
.track_play:
    mov eax, [rel g_ctx_track]
    mov [rel g_current], eax
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    mov ecx, PLAYBACK_INTENT_PLAY
    call playback_state_set_intent
    call track_selected
    call invalidate_window
    jmp .done
.track_fav:
    mov ecx, [rel g_ctx_track]
    call toggle_favorite_index
    call invalidate_window
    jmp .done
.track_remove_library:
    call library_remove_ui_command
    jmp .done
.track_info:
    mov eax, [rel g_ctx_track]
    mov [rel g_current], eax
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    call track_selected
    mov dword [rel g_panel_tab], 2
    mov dword [rel g_right_hidden], 0
    call layout_update
    call invalidate_window
    jmp .done
.track_meta:
    mov ecx, [rel g_ctx_track]
    call dialog_edit_metadata
    jmp .done
.track_lyrics:
    mov ecx, [rel g_ctx_track]
    call dialog_edit_lyrics
    jmp .done
.track_lyrics_import:
    call lyrics_ui_import_ctx
    call invalidate_window
    jmp .done
.track_lyrics_export:
    call lyrics_ui_export_ctx
    call invalidate_window
    jmp .done
.track_cover:
    mov ecx, [rel g_ctx_track]
    call pick_cover_for_track
    jmp .done
.track_relocate:
    mov ecx, [rel g_ctx_track]
    call relink_prompt_slot
    jmp .done
.track_queue_add:
    mov ecx, [rel g_ctx_track]
    call queue_add_track
    jmp .done
.track_queue_remove:
    mov ecx, [rel g_ctx_track]
    call queue_remove_track
    jmp .done
.clear_queue:
    call queue_clear
    jmp .done
.tray_show:
    call tray_show_main
    jmp .done
.sleep_cancel:
    call sleep_timer_cancel_runtime
    jmp .done
.sleep_15:
    mov ecx, 900
    call sleep_timer_set_seconds
    jmp .done
.sleep_30:
    mov ecx, 1800
    call sleep_timer_set_seconds
    jmp .done
.sleep_60:
    mov ecx, 3600
    call sleep_timer_set_seconds
    jmp .done
.sleep_track_end:
    call sleep_timer_arm_track_end
    jmp .done
.sidebar:
    call toggle_sidebar
    jmp .done
.mute:
    call toggle_mute
    call invalidate_window
    jmp .done
.clear_library:
    call clear_import_library
    jmp .done
.import_folder:
    call open_folder_dialog
    jmp .done
.settings:
    call open_settings_page
    jmp .done
%ifndef RELEASE_BUILD
.test_dump:
    call debug_dump_state
    jmp .done
%endif
.playlist_new_add:
    mov ecx, 0
    mov edx, [rel g_user_playlist_count]
    call dialog_prompt_playlist_name
    test eax, eax
    jz .done
    lea rcx, [rel g_prompt_result]
    call playlist_create_named
    cmp eax, 0
    jl .playlist_full_msg
    mov [rsp+0x20], eax
    mov ecx, eax
    mov edx, [rel g_ctx_track]
    call playlist_add_track
    mov ecx, [rsp+0x20]
    add ecx, VIEW_USER_BASE
    call set_view
    jmp .done
.playlist_full_msg:
    xor ecx, ecx
    lea rdx, [rel s_playlist_full]
    lea r8, [rel s_app_name]
    xor r9d, r9d
    call [__imp_MessageBoxW]
    jmp .done
.playlist_new:
    call new_user_playlist
    jmp .done
.playlist_rename:
    mov ecx, [rel g_ctx_playlist]
    call playlist_rename
    jmp .done
.playlist_delete:
    mov ecx, [rel g_ctx_playlist]
    call playlist_delete
    jmp .done
.playlist_cover:
    mov ecx, [rel g_ctx_playlist]
    call playlist_pick_cover
    jmp .done
.playlist_cover_clear:
    mov ecx, [rel g_ctx_playlist]
    call playlist_clear_cover
    jmp .done
.playlist_import_m3u:
    call m3u_playlist_ui_import_ctx
    jmp .done
.playlist_export_m3u:
    call m3u_playlist_ui_export_ctx
    jmp .done
.track_playlist_remove:
    mov ecx, [rel g_view]
    sub ecx, VIEW_USER_BASE
    mov edx, [rel g_ctx_track]
    call playlist_remove_track
    jmp .done
.track_move_up:
    cmp dword [rel g_sort_mode], 6
    je .track_move_custom_up
    mov ecx, [rel g_view]
    sub ecx, VIEW_USER_BASE
    mov edx, [rel g_ctx_track]
    mov r8d, -1
    call playlist_move_track
    jmp .done
.track_move_custom_up:
    mov ecx, [rel g_ctx_track]
    mov edx, -1
    call custom_move_track
    jmp .done
.track_move_down:
    cmp dword [rel g_sort_mode], 6
    je .track_move_custom_down
    mov ecx, [rel g_view]
    sub ecx, VIEW_USER_BASE
    mov edx, [rel g_ctx_track]
    mov r8d, 1
    call playlist_move_track
    jmp .done
.track_move_custom_down:
    mov ecx, [rel g_ctx_track]
    mov edx, 1
    call custom_move_track
    jmp .done
.ab_set_a:
    mov eax, [rel g_current]
    cmp eax, [rel g_ab_track]
    je .ab_a_track_ok
    mov [rel g_ab_track], eax
    mov dword [rel g_ab_b], -1
.ab_a_track_ok:
    mov eax, [rel g_pos_tenths]
    mov [rel g_ab_a], eax
    call invalidate_window
    jmp .done
.ab_set_b:
    mov eax, [rel g_current]
    cmp eax, [rel g_ab_track]
    je .ab_b_track_ok
    mov [rel g_ab_track], eax
    mov dword [rel g_ab_a], -1
.ab_b_track_ok:
    mov eax, [rel g_pos_tenths]
    mov [rel g_ab_b], eax
    call invalidate_window
    jmp .done
.ab_clear:
    mov dword [rel g_ab_a], -1
    mov dword [rel g_ab_b], -1
    mov dword [rel g_ab_track], -1
    call invalidate_window
    jmp .done
.search_history_clear:
    call search_history_clear
    jmp .done
.stats_show:
    call show_history_stats
    jmp .done
.stats_clear:
    call show_clear_history_stats
    jmp .done
.check_files:
    call file_state_scan_request
    jmp .done
.backup_help:
    call show_backup_help
    jmp .done
.search_focus_cmd:
    call keyboard_focus_search
    jmp .done
.playlist_import_m3u_selected:
    call m3u_playlist_ui_import_selected
    jmp .done
.playlist_export_m3u_selected:
    call m3u_playlist_ui_export_selected
    jmp .done
.playlist_add_existing:
    mov ecx, eax
    mov edx, [rel g_ctx_track]
    call playlist_add_track
    jmp .done
.batch_playlist_add:
    mov ecx, eax
    call batch_add_to_playlist
    jmp .done
.batch_playlist_new:
    xor ecx, ecx
    mov edx, [rel g_user_playlist_count]
    call dialog_prompt_playlist_name
    test eax, eax
    jz .done
    lea rcx, [rel g_prompt_result]
    call playlist_create_named
    cmp eax, 0
    jl .batch_pl_full
    mov ecx, eax
    call batch_add_to_playlist
    jmp .done
.batch_pl_full:
    xor ecx, ecx
    lea rdx, [rel s_playlist_full]
    lea r8, [rel s_app_name]
    xor r9d, r9d
    call [__imp_MessageBoxW]
    jmp .done
.batch_cmd_queue:
    call batch_add_queue
    jmp .done
.batch_cmd_fav:
    call batch_add_favorites
    jmp .done
.batch_cmd_all:
    call batch_toggle_all
    jmp .done
.batch_cmd_done:
    call batch_exit_mode
    jmp .done
.batch_cmd_remove_playlist:
    call batch_remove_from_playlist
    jmp .done
.batch_cmd_remove_queue:
    call batch_remove_from_queue
    jmp .done
.sort_default:
    mov dword [rel g_sort_mode], 0
    jmp .sort_apply
.sort_title:
    mov dword [rel g_sort_mode], 1
    jmp .sort_apply
.sort_artist:
    mov dword [rel g_sort_mode], 2
    jmp .sort_apply
.sort_album:
    mov dword [rel g_sort_mode], 3
    jmp .sort_apply
.sort_duration:
    mov dword [rel g_sort_mode], 4
    jmp .sort_apply
.sort_format:
    mov dword [rel g_sort_mode], 5
    jmp .sort_apply
.sort_custom:
    mov dword [rel g_sort_mode], 6
    jmp .sort_apply
.sort_desc:
    xor dword [rel g_sort_desc], 1
.sort_apply:
    mov dword [rel g_scroll_top], 0
    call rebuild_view
    call layout_update
    call invalidate_window
    call settings_save
.done:
    add rsp, 0x28
    ret

; 侧栏导航项：rcx=icon, rdx=text, r8d=y, r9d=view
draw_nav_item:
    sub rsp, 0x68
    mov [rsp+0x20], rcx
    mov [rsp+0x28], rdx
    mov [rsp+0x30], r8d
    mov [rsp+0x34], r9d
    mov eax, [rel g_view]
    cmp eax, r9d
    jne .inactive
    mov rcx, 8
    mov rdx, [rsp+0x30]
    sub rdx, 2
    mov r8d, 224
    mov r9d, 29
    mov r10d, 5
    mov r11d, [rel g_clr_accent_soft]
    call round_fill
    mov r10d, [rel g_clr_accent]
    mov rcx, 8
    mov rdx, [rsp+0x30]
    add rdx, 4
    mov r8d, 2
    mov r9d, 17
    call fill_rect
    SET_TEXT g_font_icon_16, g_clr_accent, FLAG_CENTER, 22
    jmp .icon
.inactive:
    SET_TEXT g_font_icon_16, g_clr_text3, FLAG_CENTER, 22
.icon:
    mov rcx, [rsp+0x20]
    mov edx, 18
    mov r8d, [rsp+0x30]
    inc r8d
    mov r9d, 20
    call text_line
    mov eax, [rel g_view]
    cmp eax, [rsp+0x34]
    jne .label_inactive
    SET_TEXT g_font_med_13, g_clr_accent, FLAG_LEFT, 22
    jmp .label
.label_inactive:
    SET_TEXT g_font_13, g_clr_text2, FLAG_LEFT, 22
.label:
    mov rcx, [rsp+0x28]
    mov edx, 42
    mov r8d, [rsp+0x30]
    inc r8d
    mov r9d, 130
    call text_line
    mov ecx, [rsp+0x34]
    call view_item_count
    mov r8d, eax
    lea rcx, [rel g_nav_buf]
    lea rdx, [rel s_num_fmt]
    xor eax, eax
    call [__imp_wsprintfW]
    mov eax, [rel g_view]
    cmp eax, [rsp+0x34]
    jne .count_inactive
    SET_TEXT g_font_11, g_clr_accent, FLAG_RIGHT, 22
    jmp .count
.count_inactive:
    SET_TEXT g_font_11, g_clr_text3, FLAG_RIGHT, 22
.count:
    lea rcx, [rel g_nav_buf]
    mov edx, 184
    mov r8d, [rsp+0x30]
    inc r8d
    mov r9d, 36
    call text_line
    add rsp, 0x68
    ret

; 侧栏歌单项：rcx=cover color, rdx=text, r8d=y, r9d=view
draw_playlist_item:
    sub rsp, 0x68
    mov [rsp+0x38], ecx
    mov [rsp+0x28], rdx
    mov [rsp+0x30], r8d
    mov [rsp+0x34], r9d
    mov eax, [rel g_view]
    cmp eax, r9d
    jne .inactive
    mov rcx, 8
    mov rdx, [rsp+0x30]
    sub rdx, 2
    mov r8d, 224
    mov r9d, 29
    mov r10d, 5
    mov r11d, [rel g_clr_accent_soft]
    call round_fill
    mov r10d, [rel g_clr_accent]
    mov rcx, 8
    mov rdx, [rsp+0x30]
    add rdx, 4
    mov r8d, 2
    mov r9d, 17
    call fill_rect
.inactive:
    mov rcx, 18
    mov rdx, [rsp+0x30]
    add rdx, 3
    mov r8d, 18
    mov r9d, 18
    mov r10d, 4
    mov r11d, [rsp+0x38]
    call round_fill
    mov eax, [rsp+0x34]
    cmp eax, VIEW_USER_BASE
    jb .cover_done
    sub eax, VIEW_USER_BASE
    mov ecx, eax
    mov edx, 18
    mov r8d, [rsp+0x30]
    add r8d, 3
    mov r9d, 18
    call playlist_cover_draw_item
.cover_done:
    mov eax, [rel g_view]
    cmp eax, [rsp+0x34]
    jne .label_inactive
    SET_TEXT g_font_med_13, g_clr_accent, FLAG_LEFT, 22
    jmp .label
.label_inactive:
    SET_TEXT g_font_13, g_clr_text2, FLAG_LEFT, 22
.label:
    mov rcx, [rsp+0x28]
    mov edx, 44
    mov r8d, [rsp+0x30]
    add r8d, 1
    mov r9d, 130
    call text_line
    mov ecx, [rsp+0x34]
    call view_item_count
    mov r8d, eax
    lea rcx, [rel g_nav_buf]
    lea rdx, [rel s_num_fmt]
    xor eax, eax
    call [__imp_wsprintfW]
    mov eax, [rel g_view]
    cmp eax, [rsp+0x34]
    jne .count_inactive
    SET_TEXT g_font_11, g_clr_accent, FLAG_RIGHT, 22
    jmp .count
.count_inactive:
    SET_TEXT g_font_11, g_clr_text3, FLAG_RIGHT, 22
.count:
    lea rcx, [rel g_nav_buf]
    mov edx, 184
    mov r8d, [rsp+0x30]
    add r8d, 1
    mov r9d, 36
    call text_line
    add rsp, 0x68
    ret

; 右侧队列标签页内容
draw_right_queue:
    sub rsp, 0x78
    mov eax, [rel g_playerY]
    sub eax, 8
    mov ecx, [rel g_rightX]
    mov edx, TITLEBAR_H + 98
    sub eax, edx
    xor edx, edx
    mov ecx, 40
    div ecx
    mov [rsp+0x40], eax          ; max rows
    mov dword [rsp+0x20], 0
    mov dword [rsp+0x24], TITLEBAR_H + 98
    mov eax, [rel g_queue_count]
    test eax, eax
    jnz .rows
    SET_TEXT g_font_12, g_clr_text3, FLAG_LEFT, 26
    lea rcx, [rel s_queue_empty]
    mov edx, [rel g_rightX]
    add edx, 14
    mov r8d, TITLEBAR_H + 98
    mov r9d, [rel g_rightW]
    sub r9d, 28
    call text_line
    jmp .done
.rows:
    mov eax, [rel g_queue_count]
    sub eax, [rsp+0x40]
    jns .q_start_ok
    xor eax, eax
.q_start_ok:
    mov [rsp+0x44], eax
    mov eax, [rsp+0x20]
    cmp eax, [rsp+0x40]
    jge .done
    add eax, [rsp+0x44]
    cmp eax, [rel g_queue_count]
    jge .done
    lea rdx, [rel g_queue_order]
    mov ecx, [rdx+rax*4]
    mov [rsp+0x28], ecx
    imul ecx, ecx, TRACK_SIZE
    lea rdx, [rel g_tracks]
    add rdx, rcx
    mov [rsp+0x30], rdx
    mov eax, [rsp+0x28]
    cmp eax, [rel g_current]
    jne .no_hl
    mov rcx, [rel g_rightX]
    add ecx, 10
    mov edx, [rsp+0x24]
    sub edx, 2
    mov r8d, [rel g_rightW]
    sub r8d, 20
    mov r9d, 34
    mov r10d, 5
    mov r11d, [rel g_clr_accent_soft]
    call round_fill
.no_hl:
    mov eax, [rsp+0x28]
    cmp eax, [rel g_current]
    jne .title_normal
    SET_TEXT g_font_13, g_clr_accent, FLAG_LEFT, 26
    jmp .title
.title_normal:
    SET_TEXT g_font_12, g_clr_text, FLAG_LEFT, 26
.title:
    mov rax, [rsp+0x30]
    mov rcx, [rax]
    mov edx, [rel g_rightX]
    add edx, 18
    mov r8d, [rsp+0x24]
    mov r9d, [rel g_rightW]
    sub r9d, 80
    call text_line
    mov rax, [rsp+0x30]
    mov ecx, [rax+32]
    imul ecx, ecx, 10
    lea rdx, [rel g_time_buf]
    call format_time
    SET_TEXT g_font_11, g_clr_text3, FLAG_RIGHT, 26
    lea rcx, [rel g_time_buf]
    mov edx, [rel g_rightX]
    add edx, [rel g_rightW]
    sub edx, 58
    mov r8d, [rsp+0x24]
    mov r9d, 40
    call text_line
    add dword [rsp+0x24], 40
    inc dword [rsp+0x20]
    jmp .rows
.done:
    add rsp, 0x78
    ret

; 右侧信息标签页内容
draw_right_info:
    sub rsp, 0x58
    call current_track
    mov [rsp+0x20], rax
    mov dword [rsp+0x28], TITLEBAR_H + 98
    ; 歌曲
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 22
    lea rcx, [rel s_col_song]
    mov edx, [rel g_rightX]
    add edx, 16
    mov r8d, [rsp+0x28]
    mov r9d, 70
    call text_line
    mov rax, [rsp+0x20]
    mov rcx, [rax]
    SET_TEXT g_font_12, g_clr_text, FLAG_LEFT, 22
    mov edx, [rel g_rightX]
    add edx, 92
    mov r8d, [rsp+0x28]
    mov r9d, [rel g_rightW]
    sub r9d, 108
    call text_line
    add dword [rsp+0x28], 32
    ; 艺术家
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 22
    lea rcx, [rel s_col_artist]
    mov edx, [rel g_rightX]
    add edx, 16
    mov r8d, [rsp+0x28]
    mov r9d, 70
    call text_line
    mov rax, [rsp+0x20]
    mov rcx, [rax+8]
    SET_TEXT g_font_12, g_clr_text, FLAG_LEFT, 22
    mov edx, [rel g_rightX]
    add edx, 92
    mov r8d, [rsp+0x28]
    mov r9d, [rel g_rightW]
    sub r9d, 108
    call text_line
    add dword [rsp+0x28], 32
    ; 专辑
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 22
    lea rcx, [rel s_col_album]
    mov edx, [rel g_rightX]
    add edx, 16
    mov r8d, [rsp+0x28]
    mov r9d, 70
    call text_line
    mov rax, [rsp+0x20]
    mov rcx, [rax+16]
    SET_TEXT g_font_12, g_clr_text, FLAG_LEFT, 22
    mov edx, [rel g_rightX]
    add edx, 92
    mov r8d, [rsp+0x28]
    mov r9d, [rel g_rightW]
    sub r9d, 108
    call text_line
    add dword [rsp+0x28], 32
    ; 时长
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 22
    lea rcx, [rel s_col_duration]
    mov edx, [rel g_rightX]
    add edx, 16
    mov r8d, [rsp+0x28]
    mov r9d, 70
    call text_line
    mov rax, [rsp+0x20]
    mov ecx, [rax+32]
    imul ecx, ecx, 10
    lea rdx, [rel g_time_buf]
    call format_time
    SET_TEXT g_font_12, g_clr_text, FLAG_LEFT, 22
    lea rcx, [rel g_time_buf]
    mov edx, [rel g_rightX]
    add edx, 92
    mov r8d, [rsp+0x28]
    mov r9d, 80
    call text_line
    add dword [rsp+0x28], 32
    ; 格式
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 22
    lea rcx, [rel s_col_format]
    mov edx, [rel g_rightX]
    add edx, 16
    mov r8d, [rsp+0x28]
    mov r9d, 70
    call text_line
    mov rax, [rsp+0x20]
    mov rcx, [rax+24]
    SET_TEXT g_font_12, g_clr_text, FLAG_LEFT, 22
    mov edx, [rel g_rightX]
    add edx, 92
    mov r8d, [rsp+0x28]
    mov r9d, [rel g_rightW]
    sub r9d, 108
    call text_line
    add dword [rsp+0x28], 32
    ; 文件路径（仅导入曲目）
    mov rax, [rsp+0x20]
    mov rcx, [rax+64]
    test rcx, rcx
    jz .buttons
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 22
    lea rcx, [rel s_info_path]
    mov edx, [rel g_rightX]
    add edx, 16
    mov r8d, [rsp+0x28]
    mov r9d, 70
    call text_line
    mov rax, [rsp+0x20]
    mov rcx, [rax+64]
    SET_TEXT g_font_11, g_clr_text2, FLAG_LEFT, 22
    mov edx, [rel g_rightX]
    add edx, 92
    mov r8d, [rsp+0x28]
    mov r9d, [rel g_rightW]
    sub r9d, 108
    call text_line
.buttons:
    mov eax, [rel g_rightW]
    sub eax, 40
    shr eax, 1
    mov [rsp+0x2C], eax
    mov ecx, [rel g_rightX]
    add ecx, 12
    mov [rsp+0x30], ecx
    add ecx, eax
    add ecx, 8
    mov [rsp+0x34], ecx
    mov edx, [rel g_playerY]
    sub edx, 46
    mov [rsp+0x38], edx
    mov rcx, [rsp+0x30]
    mov r8d, [rsp+0x2C]
    mov r9d, 30
    mov r10d, 6
    mov r11d, [rel g_clr_accent_soft]
    call round_fill
    SET_TEXT g_font_med_13, g_clr_accent, FLAG_CENTER, 30
    lea rcx, [rel s_info_edit]
    mov edx, [rsp+0x30]
    mov r8d, [rsp+0x38]
    mov r9d, [rsp+0x2C]
    call text_line
    mov rcx, [rsp+0x34]
    mov edx, [rsp+0x38]
    mov r8d, [rsp+0x2C]
    mov r9d, 30
    mov r10d, 6
    mov r11d, [rel g_clr_hover]
    call round_fill
    SET_TEXT g_font_med_13, g_clr_text2, FLAG_CENTER, 30
    lea rcx, [rel s_info_cover]
    mov edx, [rsp+0x34]
    mov r8d, [rsp+0x38]
    mov r9d, [rsp+0x2C]
    call text_line
.done:
    add rsp, 0x58
    ret
