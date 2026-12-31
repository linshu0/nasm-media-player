; ============================================================
; 开发期状态导出：仅由隐藏 WM_COMMAND 0x1F00 触发。
; 默认生产构建定义 RELEASE_BUILD，不编译状态文件缓冲或导出函数。
; ============================================================
section .bss
g_dbg_last_hotkey resd 1
g_dbg_hotkey_count resd 1
g_dbg_last_appcommand resd 1
g_dbg_appcommand_count resd 1
g_dbg_last_media_cmd resd 1
g_dbg_media_cmd_count resd 1
%ifndef RELEASE_BUILD
g_state_path resb MEDIA_PATH_CAPACITY_CHARS*2
g_state_buf resb 2560
%endif

section .text

%ifndef RELEASE_BUILD
debug_dump_state:
    sub rsp, 0x68
    lea rdx, [rel g_state_buf]
    mov dword [rdx+0], 0x54415453
    mov dword [rdx+4], 1
    mov eax, [rel g_view]
    mov [rdx+8], eax
    mov eax, [rel g_view_count]
    mov [rdx+12], eax
    mov eax, [rel g_current]
    mov [rdx+16], eax
    mov eax, [rel g_selected]
    mov [rdx+20], eax
    call playback_state_read
    mov [rdx+24], eax
    mov eax, [rel g_pos_tenths]
    mov [rdx+28], eax
    mov eax, [rel g_track_count]
    mov [rdx+32], eax
    mov eax, [rel g_repeat_mode]
    mov [rdx+36], eax
    mov eax, [rel g_settings_theme]
    mov [rdx+40], eax
    mov eax, [rel g_settings_hotkeys]
    mov [rdx+44], eax
    mov eax, [rel g_settings_seek_step]
    mov [rdx+48], eax
    mov eax, [rel g_settings_remember]
    mov [rdx+52], eax
    mov eax, [rel g_settings_resume]
    mov [rdx+56], eax
    mov eax, [rel g_search_len]
    mov [rdx+60], eax
    mov eax, [rel g_search_active]
    mov [rdx+64], eax
    mov eax, [rel g_panel_tab]
    mov [rdx+68], eax
    mov eax, [rel g_scroll_top]
    mov [rdx+72], eax
    mov eax, [rel g_sort_mode]
    mov [rdx+76], eax
    mov eax, [rel g_muted]
    mov [rdx+80], eax
    mov eax, [rel g_right_hidden]
    mov [rdx+84], eax
    mov eax, [rel g_sidebar_hidden]
    mov [rdx+88], eax
    mov eax, [rel g_settings_last_track]
    mov [rdx+92], eax
    mov eax, [rel g_settings_last_pos]
    mov [rdx+96], eax
    mov eax, [rel g_rightW]
    mov [rdx+100], eax
    mov eax, [rel g_centerW]
    mov [rdx+104], eax
    mov eax, [rel g_playerY]
    mov [rdx+108], eax
    mov eax, [rel g_volume]
    mov [rdx+112], eax
    mov eax, [rel g_lrc_count]
    mov [rdx+116], eax
    mov eax, [rel g_lrc_custom]
    mov [rdx+120], eax
    mov eax, [rel g_tray_added]
    mov [rdx+124], eax
    mov eax, [rel g_queue_count]
    mov [rdx+256], eax
    mov eax, [rel g_sort_desc]
    mov [rdx+260], eax
    mov eax, [rel g_user_playlist_count]
    mov [rdx+264], eax
    mov eax, [rel g_speed_percent]
    mov [rdx+268], eax
    mov eax, [rel g_ab_a]
    mov [rdx+272], eax
    mov eax, [rel g_ab_b]
    mov [rdx+276], eax
    mov eax, [rel g_ab_track]
    mov [rdx+280], eax
    mov eax, [rel g_eq_preset]
    mov [rdx+284], eax
    mov eax, [rel g_bass_fx_ok]
    mov [rdx+288], eax
    mov eax, [rel g_eq_fx_handle]
    mov [rdx+292], eax
    mov eax, [rel g_col_artist_w]
    mov [rdx+296], eax
    mov eax, [rel g_col_album_w]
    mov [rdx+300], eax
    mov eax, [rel g_col_duration_w]
    mov [rdx+304], eax
    mov eax, [rel g_col_format_w]
    mov [rdx+308], eax
    mov eax, [rel g_centerX]
    mov [rdx+312], eax
    mov eax, [rel g_search_history_buf+8]
    mov [rdx+316], eax
    mov eax, [rel g_settings_ui_scale]
    mov [rdx+320], eax
    mov eax, [rel g_settings_density]
    mov [rdx+324], eax
    mov eax, [rel g_row_h]
    mov [rdx+328], eax
    mov eax, [rel g_row_pad]
    mov [rdx+332], eax
    mov eax, [rel g_set_search_mask]
    mov [rdx+336], eax
    mov eax, [rel g_set_search_head_mask]
    mov [rdx+340], eax
    mov eax, [rel g_fade_enabled]
    mov [rdx+344], eax
    mov eax, [rel g_fade_active]
    mov [rdx+348], eax
    mov eax, [rel g_fade_target]
    mov [rdx+352], eax
    mov eax, [rel g_fade_vol]
    mov [rdx+356], eax
    mov eax, [rel g_fade_pause_pending]
    mov [rdx+360], eax
    mov eax, [rel g_desktop_lyrics_enabled]
    mov [rdx+364], eax
    mov eax, [rel g_smtc_inited]
    mov [rdx+368], eax
    mov eax, [rel g_smtc_buttons_registered]
    mov [rdx+372], eax
    mov eax, [rel g_smtc_last_button]
    mov [rdx+376], eax
    mov eax, [rel g_smtc_button_count]
    mov [rdx+380], eax
    mov eax, [rel g_dbg_last_hotkey]
    mov [rdx+384], eax
    mov eax, [rel g_dbg_hotkey_count]
    mov [rdx+388], eax
    mov eax, [rel g_dbg_last_appcommand]
    mov [rdx+392], eax
    mov eax, [rel g_dbg_appcommand_count]
    mov [rdx+396], eax
    mov eax, [rel g_dbg_last_media_cmd]
    mov [rdx+400], eax
    mov eax, [rel g_dbg_media_cmd_count]
    mov [rdx+404], eax
    mov eax, [rel g_dpi]
    mov [rdx+408], eax
    mov eax, [rel g_settings_saved_dpi]
    mov [rdx+412], eax
    mov eax, [rel g_client_phys_w]
    mov [rdx+416], eax
    mov eax, [rel g_client_phys_h]
    mov [rdx+420], eax
    mov eax, [rel g_multi_select]
    mov [rdx+424], eax
    call batch_count_selected
    lea rdx, [rel g_state_buf]
    mov [rdx+428], eax
    ; 文件导出不再准备封面或启动 GDI；保留读取方需要的字段位置。
    mov dword [rdx+440], 0
    mov ecx, FILE_STATE_MISSING
    call file_state_count_state
    lea rdx, [rel g_state_buf]
    mov [rdx+444], eax
    mov ecx, FILE_STATE_UNAVAILABLE
    call file_state_count_state
    lea rdx, [rel g_state_buf]
    mov [rdx+448], eax
    ; synchronous import-task snapshot (hidden diagnostic export only).
    mov eax, [rel g_import_task_scanned]
    mov [rdx+452], eax
    mov eax, [rel g_import_task_imported]
    mov [rdx+456], eax
    mov eax, [rel g_import_task_skipped]
    mov [rdx+460], eax
    mov eax, [rel g_import_task_failed]
    mov [rdx+464], eax
    xor eax, eax
    test dword [rel g_import_task_flags], IMPORT_TASK_FLAG_CANCELED
    setnz al
    mov [rdx+468], eax
    xor eax, eax
    test dword [rel g_import_task_flags], IMPORT_TASK_FLAG_ACTIVE
    setnz al
    mov [rdx+472], eax
    xor eax, eax
    test dword [rel g_import_task_flags], IMPORT_TASK_FLAG_IN_FILE
    setnz al
    mov [rdx+476], eax
    xor eax, eax
    test dword [rel g_import_task_flags], IMPORT_TASK_FLAG_CANCEL_REQUESTED
    setnz al
    mov [rdx+480], eax
    ; B6：只读调试导出热键归属状态（生产构建不含本段）。
    mov eax, [rel g_media_hotkeys_ok]
    mov [rdx+484], eax
    mov eax, [rel g_hotkey_ui_error]
    mov [rdx+488], eax
    mov eax, [rel g_hotkey_register_fail_code]
    mov [rdx+492], eax
    ; F1/E16-E20：拖动交互只读状态（生产构建不含本段）。
    mov eax, [rel g_drag_reorder_ui]
    mov [rdx+496], eax
    mov eax, [rel g_drag_reorder_changed]
    mov [rdx+500], eax
    mov eax, [rel g_drag_reorder_insert]
    mov [rdx+504], eax
    mov eax, [rel g_drag_reorder_destination]
    mov [rdx+508], eax
    mov eax, [rel g_stream_tempo]
    mov [rdx+432], eax
    cvttss2si eax, dword [rel g_stream_base_freq]
    mov [rdx+436], eax
    call current_track
    mov rdx, [rax]
    test rdx, rdx
    jz .no_title
    lea rcx, [rel g_state_buf]
    add rcx, 2060
    mov r8d, 240
    call [__imp_lstrcpynW]
    jmp .title_done
.no_title:
    lea rdx, [rel g_state_buf]
    mov word [rdx+2060], 0
.title_done:
    lea rcx, [rel g_state_buf]
    add rcx, 128
    lea rdx, [rel g_search_text]
    call [__imp_lstrcpyW]
    lea rcx, [rel g_state_buf]
    add rcx, 512
    lea rdx, [rel g_prompt_result]
    call [__imp_lstrcpyW]
    call current_track
    mov rdx, [rax+64]
    test rdx, rdx
    jz .no_track_path
    lea rcx, [rel g_state_buf]
    add rcx, 1536
    mov r8d, 260
    call [__imp_lstrcpynW]
.no_track_path:
    lea rcx, [rel g_state_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .done
    lea rcx, [rel g_state_path]
    lea rdx, [rel s_state_file]
    call path_append
    test eax, eax
    jz .done
    lea rcx, [rel g_state_path]
    mov edx, 0x40000000
    mov r8d, 1                          ; FILE_SHARE_READ
    xor r9d, r9d
    mov qword [rsp+0x20], 2
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .done
    mov [rsp+0x40], rax
    mov rcx, rax
    lea rdx, [rel g_state_buf]
    mov r8d, 2560
    lea r9, [rsp+0x48]
    mov qword [rsp+0x20], 0
    call [__imp_WriteFile]
    test eax, eax
    jz .close_state
    mov eax, [rsp+0x48]
    cmp eax, 2560
.close_state:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
.done:
    add rsp, 0x68
    ret
%endif
