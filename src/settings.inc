; ============================================================
; 设置：偏好持久化、窗口位置记忆、设置页绘制与交互
; ============================================================
SET_HEAD_SEG_H    equ 26
SET_HEAD_FONT_W   equ 40
SET_HEAD_FONT_GAP equ 4
SET_HEAD_FONT_TOTAL equ SET_HEAD_FONT_W*4+SET_HEAD_FONT_GAP*5
SET_HEAD_DENS_W   equ 46
SET_HEAD_DENS_GAP equ 4
SET_HEAD_DENS_TOTAL equ SET_HEAD_DENS_W*3+SET_HEAD_DENS_GAP*4

section .bss
g_settings_theme resd 1
g_settings_hotkeys resd 1
g_settings_seek_step resd 1
g_settings_remember resd 1
g_settings_resume resd 1
g_settings_last_track resd 1
g_settings_last_pos resd 1
g_settings_win_valid resd 1
g_settings_win_left resd 1
g_settings_win_top resd 1
g_settings_win_right resd 1
g_settings_win_bottom resd 1
g_settings_win_max resd 1
g_settings_saved_dpi resd 1
g_settings_tray_enabled resd 1
g_settings_close_to_tray resd 1
g_settings_ui_scale resd 1
g_settings_density resd 1
g_set_search_mask resd 1
g_set_search_head_mask resd 1
g_desktop_lyrics_enabled resd 1
g_settings_auto_lrc resd 1
g_eq_custom_pos resd 3
g_settings_font_mode resd 1
g_custom_font_path resb MEDIA_PATH_CAPACITY_CHARS*2
g_start_maximized resd 1
g_prev_view resd 1
g_settings_path resb MEDIA_PATH_CAPACITY_CHARS*2
g_settings_buf resb 1024
g_settings_count_buf resb 96
g_set_theme_rect resb 16
g_set_repeat_rect resb 16
g_set_seek_rect resb 16
g_set_hotkeys_rect resb 16
g_set_hotkeys_rebind_rect resb 16
g_set_remember_rect resb 16
g_set_resume_rect resb 16
g_set_clear_library_rect resb 16
g_set_clear_history_rect resb 16
g_set_back_rect resb 16
g_set_head_font_rect resb 16
g_set_head_density_rect resb 16
g_set_font_rect resb 16
g_set_fade_rect resb 16
g_set_auto_lrc_rect resb 16
g_set_close_tray_rect resb 16
g_set_assoc_rect resb 16

section .data
set_theme_labels:
    dq s_set_theme_system, s_set_theme_light, s_set_theme_dark
set_repeat_labels:
    dq s_set_repeat_all, s_set_repeat_one, s_set_repeat_none
set_seek_labels:
    dq s_set_seek_5, s_set_seek_10, s_set_seek_15
set_font_labels:
    dq s_set_font_harmony, s_set_font_system, s_set_font_custom
set_head_font_labels:
    dq s_font_short_90, s_font_short_100, s_font_short_110, s_font_short_120
set_head_density_labels:
    dq s_density_normal, s_density_compact, s_density_loose
set_shortcut_keys:
    dq s_set_shortcut_space, s_set_shortcut_media, s_set_shortcut_wheel, s_set_shortcut_esc
set_shortcut_descs:
    dq s_set_shortcut_space_desc, s_set_shortcut_media_desc, s_set_shortcut_wheel_desc, s_set_shortcut_esc_desc
row_heights:
    dd 42, 36, 48

set_search_terms_appearance:
    dq s_set_card_appearance, s_set_theme, s_set_theme_system, s_set_theme_light, s_set_theme_dark
    dq s_set_font_size, s_set_density, s_font_90, s_font_100, s_font_110, s_font_120
    dq s_density_normal, s_density_compact, s_density_loose
    dq s_set_font, s_set_font_harmony, s_set_font_system, s_set_font_custom, 0
set_search_terms_playback:
    dq s_set_card_playback, s_set_repeat, s_set_repeat_all, s_set_repeat_one, s_set_repeat_none
    dq s_set_seek, s_set_seek_5, s_set_seek_10, s_set_seek_15, s_set_resume
    dq s_mi_fade, s_mi_auto_lrc, 0
set_search_terms_library:
    dq s_set_card_library, s_set_imported, s_set_playlists, s_set_clear_library, s_set_clear_history
    dq s_set_assoc_label, s_set_assoc_desc, 0
set_search_terms_advanced:
    dq s_set_card_advanced, s_set_hotkeys, s_set_remember, s_mi_close_tray, 0
set_search_terms_about:
    dq s_set_card_about, s_set_about_tagline, s_set_about_engine, s_set_about_font
    dq s_set_about_version, 0
set_search_terms_shortcuts:
    dq s_set_card_shortcuts, s_set_shortcut_space, s_set_shortcut_space_desc
    dq s_set_shortcut_media, s_set_shortcut_media_desc, s_set_shortcut_wheel, s_set_shortcut_wheel_desc
    dq s_set_shortcut_esc, s_set_shortcut_esc_desc, 0
set_search_term_lists:
    dq set_search_terms_appearance, set_search_terms_playback, set_search_terms_library
    dq set_search_terms_advanced, set_search_terms_about, set_search_terms_shortcuts
set_search_terms_head_font:
    dq s_set_font_size, s_mi_font_size, s_set_about_font
    dq s_font_90, s_font_100, s_font_110, s_font_120, 0
set_search_terms_head_density:
    dq s_set_density, s_mi_density, s_density_normal, s_density_compact, s_density_loose, 0

section .text

global g_settings_auto_lrc

settings_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_settings_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_settings_path]
    lea rdx, [rel s_settings_file]
    call path_append
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

settings_apply_density:
    mov eax, [rel g_settings_density]
    cmp eax, 2
    jbe .density_ok
    xor eax, eax
.density_ok:
    lea rdx, [rel row_heights]
    mov eax, [rdx+rax*4]
    mov [rel g_row_h], eax
    sub eax, 42
    sar eax, 1
    mov [rel g_row_pad], eax
    ret

settings_update_search:
    sub rsp, 0x38
    cmp dword [rel g_search_len], 0
    je .all
    mov dword [rsp+0x20], 0
    mov dword [rsp+0x30], 0
.card_loop:
    mov eax, [rsp+0x20]
    cmp eax, 6
    jge .store
    lea rdx, [rel set_search_term_lists]
    mov r8, [rdx+rax*8]
    mov [rsp+0x28], r8
.term_loop:
    mov r8, [rsp+0x28]
    mov rcx, [r8]
    test rcx, rcx
    jz .next_card
    lea rdx, [rel g_search_text]
    call wcs_contains_ci
    test eax, eax
    jnz .matched
    add qword [rsp+0x28], 8
    jmp .term_loop
.matched:
    mov ecx, [rsp+0x20]
    mov eax, 1
    shl eax, cl
    or [rsp+0x30], eax
.next_card:
    inc dword [rsp+0x20]
    jmp .card_loop
.all:
    mov dword [rel g_set_search_mask], 0x3F
    mov dword [rel g_set_search_head_mask], 0
    add rsp, 0x38
    ret
.store:
    mov eax, [rsp+0x30]
    mov [rel g_set_search_mask], eax
    mov dword [rel g_set_search_head_mask], 0
    lea rcx, [rel set_search_terms_head_font]
    call settings_terms_match
    test eax, eax
    jz .no_head_font
    or dword [rel g_set_search_head_mask], 1
.no_head_font:
    lea rcx, [rel set_search_terms_head_density]
    call settings_terms_match
    test eax, eax
    jz .no_head_density
    or dword [rel g_set_search_head_mask], 2
.no_head_density:
    add rsp, 0x38
    ret

settings_terms_match:
    ; rcx = 以 0 结尾的 UTF-16 字符串指针数组；命中返回 1
    sub rsp, 0x28
    mov [rsp+0x20], rcx
.loop:
    mov rax, [rsp+0x20]
    mov rcx, [rax]
    test rcx, rcx
    jz .no
    lea rdx, [rel g_search_text]
    call wcs_contains_ci
    test eax, eax
    jnz .yes
    add qword [rsp+0x20], 8
    jmp .loop
.yes:
    mov eax, 1
    jmp .done
.no:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

global settings_save_no_notify

settings_save:
    sub rsp, 0x28
    call settings_save_core
    test eax, eax
    jnz .done
    call notify_save_failure
    xor eax, eax
.done:
    add rsp, 0x28
    ret

; P2 事务入口；旧设置和稳定 last_track 侧存的状态分别由调用者核对。
settings_save_no_notify:
    sub rsp, 0x28
    call settings_save_core
    add rsp, 0x28
    ret

settings_save_core:
    sub rsp, 0x68
    mov dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_UNUSED
    lea rdx, [rel g_settings_buf]
    mov dword [rdx], 0x54544553
    mov dword [rdx+4], 9
    mov eax, [rel g_settings_theme]
    mov [rdx+8], eax
    mov eax, [rel g_settings_hotkeys]
    mov [rdx+12], eax
    mov eax, [rel g_settings_seek_step]
    mov [rdx+16], eax
    mov eax, [rel g_repeat_mode]
    mov [rdx+20], eax
    mov eax, [rel g_settings_remember]
    mov [rdx+24], eax
    mov eax, [rel g_settings_win_left]
    mov [rdx+28], eax
    mov eax, [rel g_settings_win_top]
    mov [rdx+32], eax
    mov eax, [rel g_settings_win_right]
    mov [rdx+36], eax
    mov eax, [rel g_settings_win_bottom]
    mov [rdx+40], eax
    mov eax, [rel g_settings_win_max]
    mov [rdx+44], eax
    mov eax, [rel g_settings_resume]
    mov [rdx+48], eax
    mov eax, [rel g_settings_last_track]
    mov [rdx+52], eax
    mov eax, [rel g_settings_last_pos]
    mov [rdx+56], eax
    mov eax, [rel g_volume]
    mov [rdx+60], eax
    mov eax, [rel g_sort_mode]
    mov [rdx+64], eax
    mov eax, [rel g_sort_desc]
    mov [rdx+68], eax
    mov eax, [rel g_settings_tray_enabled]
    mov [rdx+72], eax
    mov eax, [rel g_settings_close_to_tray]
    mov [rdx+76], eax
    mov eax, [rel g_settings_ui_scale]
    mov [rdx+80], eax
    mov eax, [rel g_settings_density]
    mov [rdx+84], eax
    mov eax, [rel g_speed_percent]
    mov [rdx+88], eax
    mov eax, [rel g_eq_preset]
    mov [rdx+92], eax
    mov eax, [rel g_col_artist_w]
    mov [rdx+96], eax
    mov eax, [rel g_col_album_w]
    mov [rdx+100], eax
    mov eax, [rel g_col_duration_w]
    mov [rdx+104], eax
    mov eax, [rel g_col_format_w]
    mov [rdx+108], eax
    mov eax, [rel g_fade_enabled]
    mov [rdx+112], eax
    mov eax, [rel g_desktop_lyrics_enabled]
    mov [rdx+116], eax
    mov eax, [rel g_settings_saved_dpi]
    mov [rdx+120], eax
    mov eax, [rel g_eq_custom_pos]
    mov [rdx+124], eax
    mov eax, [rel g_eq_custom_pos+4]
    mov [rdx+128], eax
    mov eax, [rel g_eq_custom_pos+8]
    mov [rdx+132], eax
    mov eax, [rel g_settings_auto_lrc]
    and eax, 1
    mov [rdx+136], eax
    mov dword [rdx+140], 0
    mov eax, [rel g_settings_font_mode]
    mov [rdx+144], eax
    lea rcx, [rel g_settings_buf]
    add rcx, 148
    lea rdx, [rel g_custom_font_path]
    mov r8d, MEDIA_STORED_PATH_CAPACITY_CHARS
    call [__imp_lstrcpynW]
    call settings_build_path
    test eax, eax
    jz .save_failed
    lea rcx, [rel g_settings_path]
    lea rdx, [rel g_settings_buf]
    mov r8d, 668
    call write_file_atomic
    test eax, eax
    jz .save_failed
    ; 旧设置先完成原子提交。侧存是补充索引，缺失稳定 ID、I/O 失败或被
    ; 损坏/未来版本封锁时只记录状态，不改变 settings_save 的成功返回。
    call settings_identity_discard_pending
    lea rcx, [rel g_settings_buf]
    mov edx, 668
    call settings_identity_save
    mov eax, 1
    jmp .saved
.save_failed:
    xor eax, eax
.saved:
    add rsp, 0x68
    ret

settings_load:
    sub rsp, 0x68
    mov dword [rsp+0x48], 0
    mov dword [rsp+0x50], 0
    mov dword [rsp+0x54], 0
    mov dword [rel g_settings_theme], 0
    mov dword [rel g_settings_hotkeys], 1
    mov dword [rel g_settings_seek_step], 10
    mov dword [rel g_settings_remember], 1
    mov dword [rel g_settings_resume], 1
    mov dword [rel g_volume], 100
    mov dword [rel g_fade_enabled], 1
    mov dword [rel g_desktop_lyrics_enabled], 0
    mov dword [rel g_settings_auto_lrc], 0
    mov dword [rel g_settings_last_track], 0
    mov dword [rel g_settings_last_pos], 0
    mov dword [rel g_settings_win_valid], 0
    mov dword [rel g_settings_saved_dpi], 96
    mov dword [rel g_repeat_mode], 0
    mov dword [rel g_sort_mode], 0
    mov dword [rel g_sort_desc], 0
    mov dword [rel g_settings_tray_enabled], 1
    mov dword [rel g_settings_close_to_tray], 1
    mov dword [rel g_settings_font_mode], 0
    mov word [rel g_custom_font_path], 0
    mov dword [rel g_settings_ui_scale], 100
    mov dword [rel g_settings_density], 0
    mov dword [rel g_speed_percent], 100
    mov dword [rel g_eq_preset], 0
    mov dword [rel g_eq_custom_pos], 120
    mov dword [rel g_eq_custom_pos+4], 120
    mov dword [rel g_eq_custom_pos+8], 120
    mov dword [rel g_col_artist_w], 160
    mov dword [rel g_col_album_w], 170
    mov dword [rel g_col_duration_w], 64
    mov dword [rel g_col_format_w], 104
    mov dword [rel g_row_h], 42
    mov dword [rel g_row_pad], 0
    call settings_build_path
    test eax, eax
    jz .done
    lea rcx, [rel g_settings_path]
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
    mov [rsp+0x40], rax
    ; 侧存只认磁盘上的精确 v9/668 对象；旧版短文件仍沿原兼容路径读取。
    mov rcx, rax
    lea rdx, [rsp+0x58]
    call [__imp_GetFileSize]
    cmp eax, -1
    je .size_checked
    cmp eax, 668
    jne .size_checked
    cmp dword [rsp+0x58], 0
    jne .size_checked
    mov dword [rsp+0x54], 1
.size_checked:
    mov dword [rsp+0x48], 0
    mov rcx, [rsp+0x40]
    lea rdx, [rel g_settings_buf]
    mov r8d, 668
    lea r9, [rsp+0x48]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .read_fail
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    cmp dword [rsp+0x48], 48
    jb .done
    lea rdx, [rel g_settings_buf]
    cmp dword [rdx], 0x54544553
    jne .done
    mov eax, [rdx+4]
    mov [rsp+0x4C], eax
    cmp eax, 1
    je .version_ok
    cmp eax, 2
    je .version_ok
    cmp eax, 3
    je .version_ok
    cmp eax, 4
    je .version_ok
    cmp eax, 5
    je .version_ok
    cmp eax, 6
    je .version_ok
    cmp eax, 7
    je .version_ok
    cmp eax, 8
    je .version_ok
    cmp eax, 9
    jne .done
    ; 只有本次确实完整读到 668 字节 v9，旧设置摘要才有资格解释侧存。
    cmp dword [rsp+0x54], 0
    je .version_ok
    cmp dword [rsp+0x48], 668
    jne .version_ok
    mov dword [rsp+0x50], 1
.version_ok:
    ; v9 保留字 offset+136 作为自动加载开关。旧版本忽略未知尾字段，
    ; 文件大小、版本和身份侧存摘要契约均保持不变。
    cmp dword [rsp+0x4C], 9
    jne .auto_lrc_done
    cmp dword [rsp+0x48], 140
    jb .auto_lrc_done
    lea rdx, [rel g_settings_buf]
    mov eax, [rdx+136]
    and eax, 1
    mov [rel g_settings_auto_lrc], eax
.auto_lrc_done:
    lea rdx, [rel g_settings_buf]
    cmp dword [rsp+0x4C], 8
    jb .font_load_done
    cmp dword [rsp+0x48], 668
    jb .font_load_done
    mov eax, [rdx+144]
    cmp eax, 2
    jbe .font_mode_ok
    xor eax, eax
.font_mode_ok:
    mov [rel g_settings_font_mode], eax
    lea rcx, [rel g_custom_font_path]
    add rdx, 148
    mov r8d, MEDIA_STORED_PATH_CAPACITY_CHARS
    call [__imp_lstrcpynW]
    lea rdx, [rel g_settings_buf]
.font_load_done:
    mov eax, [rdx+8]
    cmp eax, 2
    jbe .theme_ok
    xor eax, eax
.theme_ok:
    mov [rel g_settings_theme], eax
    mov eax, [rdx+12]
    and eax, 1
    mov [rel g_settings_hotkeys], eax
    mov eax, [rdx+16]
    cmp eax, 5
    je .seek_ok
    cmp eax, 10
    je .seek_ok
    cmp eax, 15
    je .seek_ok
    mov eax, 10
.seek_ok:
    mov [rel g_settings_seek_step], eax
    mov eax, [rdx+20]
    cmp eax, 2
    jbe .repeat_ok
    xor eax, eax
.repeat_ok:
    mov [rel g_repeat_mode], eax
    mov eax, [rdx+24]
    and eax, 1
    mov [rel g_settings_remember], eax
    mov eax, [rdx+28]
    mov [rel g_settings_win_left], eax
    mov eax, [rdx+32]
    mov [rel g_settings_win_top], eax
    mov eax, [rdx+36]
    mov [rel g_settings_win_right], eax
    mov eax, [rdx+40]
    mov [rel g_settings_win_bottom], eax
    mov eax, [rdx+44]
    and eax, 1
    mov [rel g_settings_win_max], eax
    mov dword [rel g_settings_win_valid], 1
    cmp dword [rsp+0x4C], 2
    jb .done
    cmp dword [rsp+0x48], 64
    jb .done
    mov eax, [rdx+48]
    and eax, 1
    mov [rel g_settings_resume], eax
    mov eax, [rdx+52]
    cmp dword [rsp+0x4C], 9
    jae .last_track_ok
    ; 旧版（<=8）曲目索引基于 12 首演示曲目：12..43 前移 12，其余置 0 并清进度
    cmp eax, LEGACY_TRACKS
    jb .last_track_reset
    cmp eax, LEGACY_MAX_TRACKS
    jae .last_track_reset
    sub eax, LEGACY_TRACKS
    jmp .last_track_ok
.last_track_reset:
    xor eax, eax
    mov dword [rdx+56], 0
.last_track_ok:
    mov [rel g_settings_last_track], eax
    mov eax, [rdx+56]
    mov [rel g_settings_last_pos], eax
    cmp dword [rsp+0x4C], 3
    jb .done
    mov eax, [rdx+60]
    cmp eax, 100
    jbe .volume_ok
    mov eax, 100
.volume_ok:
    mov [rel g_volume], eax
    cmp dword [rsp+0x4C], 4
    jb .done
    cmp dword [rsp+0x48], 88
    jb .done
    mov eax, [rdx+64]
    cmp eax, 6
    jbe .sort_mode_ok
    xor eax, eax
.sort_mode_ok:
    mov [rel g_sort_mode], eax
    mov eax, [rdx+68]
    and eax, 1
    mov [rel g_sort_desc], eax
    mov eax, [rdx+72]
    and eax, 1
    mov [rel g_settings_tray_enabled], eax
    mov eax, [rdx+76]
    and eax, 1
    cmp dword [rsp+0x4C], 8
    jae .close_tray_ok
    mov eax, 1
.close_tray_ok:
    mov [rel g_settings_close_to_tray], eax
    mov eax, [rdx+80]
    cmp eax, 80
    jb .scale_default
    cmp eax, 150
    ja .scale_default
    jmp .scale_ok
.scale_default:
    mov eax, 100
.scale_ok:
    mov [rel g_settings_ui_scale], eax
    mov eax, [rdx+84]
    cmp eax, 2
    jbe .density_ok
    xor eax, eax
.density_ok:
    mov [rel g_settings_density], eax
    call settings_apply_density
    lea rdx, [rel g_settings_buf]
    cmp dword [rsp+0x48], 92
    jb .done
    mov eax, [rdx+88]
    cmp eax, 50
    je .speed_ok
    cmp eax, 75
    je .speed_ok
    cmp eax, 100
    je .speed_ok
    cmp eax, 125
    je .speed_ok
    cmp eax, 150
    je .speed_ok
    cmp eax, 200
    jne .done
.speed_ok:
    mov [rel g_speed_percent], eax
    cmp dword [rsp+0x48], 96
    jb .done
    mov eax, [rdx+92]
    cmp eax, 5
    ja .done
    mov [rel g_eq_preset], eax
    cmp dword [rsp+0x48], 112
    jb .done
    mov eax, [rdx+96]
    cmp eax, 80
    jb .cols_skip
    cmp eax, 320
    ja .cols_skip
    mov ecx, [rdx+100]
    cmp ecx, 80
    jb .cols_skip
    cmp ecx, 320
    ja .cols_skip
    mov r8d, [rdx+104]
    cmp r8d, 40
    jb .cols_skip
    cmp r8d, 120
    ja .cols_skip
    mov r9d, [rdx+108]
    cmp r9d, 50
    jb .cols_skip
    cmp r9d, 180
    ja .cols_skip
    add eax, ecx
    add eax, r8d
    add eax, r9d
    cmp eax, 498
    jne .cols_skip
    mov eax, [rdx+96]
    mov [rel g_col_artist_w], eax
    mov eax, [rdx+100]
    mov [rel g_col_album_w], eax
    mov eax, [rdx+104]
    mov [rel g_col_duration_w], eax
    mov eax, [rdx+108]
    mov [rel g_col_format_w], eax
.cols_skip:
    cmp dword [rsp+0x4C], 5
    jb .done
    cmp dword [rsp+0x48], 116
    jb .done
    lea rdx, [rel g_settings_buf]
    mov eax, [rdx+112]
    and eax, 1
    mov [rel g_fade_enabled], eax
    cmp dword [rsp+0x48], 120
    jb .done
    lea rdx, [rel g_settings_buf]
    mov eax, [rdx+116]
    and eax, 1
    mov [rel g_desktop_lyrics_enabled], eax
    cmp dword [rsp+0x4C], 6
    jb .done
    cmp dword [rsp+0x48], 124
    jb .done
    lea rdx, [rel g_settings_buf]
    mov eax, [rdx+120]
    cmp eax, 48
    jb .after_dpi
    cmp eax, 480
    ja .after_dpi
    mov [rel g_settings_saved_dpi], eax
.after_dpi:
    cmp dword [rsp+0x4C], 7
    jb .done
    cmp dword [rsp+0x48], 136
    jb .done
    lea rdx, [rel g_settings_buf]
    mov eax, [rdx+124]
    cmp eax, 240
    ja .pos1
    mov [rel g_eq_custom_pos], eax
.pos1:
    mov eax, [rdx+128]
    cmp eax, 240
    ja .pos2
    mov [rel g_eq_custom_pos+4], eax
.pos2:
    mov eax, [rdx+132]
    cmp eax, 240
    ja .done
    mov [rel g_eq_custom_pos+8], eax
.done:
    lea rcx, [rel g_settings_buf]
    mov edx, [rsp+0x48]
    mov r8d, [rsp+0x50]
    call settings_identity_load
    add rsp, 0x68
    ret
.read_fail:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    jmp .done

settings_capture_window:
    sub rsp, 0x48
    mov rcx, [rel g_hwnd]
    test rcx, rcx
    jz .done
    call [__imp_IsIconic]
    test eax, eax
    jnz .done
    mov rcx, [rel g_hwnd]
    call [__imp_IsZoomed]
    mov [rsp+0x20], eax
    mov rcx, [rel g_hwnd]
    lea rdx, [rsp+0x30]
    call [__imp_GetWindowRect]
    test eax, eax
    jz .done
    mov eax, [rsp+0x30]
    mov [rel g_settings_win_left], eax
    mov eax, [rsp+0x34]
    mov [rel g_settings_win_top], eax
    mov eax, [rsp+0x38]
    mov [rel g_settings_win_right], eax
    mov eax, [rsp+0x3C]
    mov [rel g_settings_win_bottom], eax
    mov eax, [rel g_dpi]
    mov [rel g_settings_saved_dpi], eax
    mov eax, [rsp+0x20]
    mov [rel g_settings_win_max], eax
    mov dword [rel g_settings_win_valid], 1
.done:
    add rsp, 0x48
    ret

settings_restore_window:
    sub rsp, 0xC8
    cmp dword [rel g_settings_remember], 0
    je .done
    cmp dword [rel g_settings_win_valid], 0
    je .done
    mov eax, [rel g_settings_win_left]
    mov [rsp+0x40], eax
    mov eax, [rel g_settings_win_top]
    mov [rsp+0x44], eax
    mov eax, [rel g_settings_win_right]
    sub eax, [rel g_settings_win_left]
    mov ecx, [rel g_dpi]
    imul eax, ecx
    cdq
    mov ecx, [rel g_settings_saved_dpi]
    idiv ecx
    mov [rsp+0x48], eax
    mov eax, [rel g_settings_win_bottom]
    sub eax, [rel g_settings_win_top]
    mov ecx, [rel g_dpi]
    imul eax, ecx
    cdq
    mov ecx, [rel g_settings_saved_dpi]
    idiv ecx
    mov [rsp+0x4C], eax
    mov ecx, MIN_WIN_W
    call dpi_scale_value
    cmp [rsp+0x48], eax
    jl .done
    mov ecx, MIN_WIN_H
    call dpi_scale_value
    cmp [rsp+0x4C], eax
    jl .done
    ; 按保存的窗口矩形定位最近的显示器工作区（支持多显示器）
    mov eax, [rel g_settings_win_left]
    mov [rsp+0x70], eax
    mov eax, [rel g_settings_win_top]
    mov [rsp+0x74], eax
    mov eax, [rel g_settings_win_right]
    mov [rsp+0x78], eax
    mov eax, [rel g_settings_win_bottom]
    mov [rsp+0x7C], eax
    lea rcx, [rsp+0x70]
    mov edx, 2                    ; MONITOR_DEFAULTTONEAREST
    call [__imp_MonitorFromRect]
    test rax, rax
    jz .fallback_workarea
    mov dword [rsp+0x80], 40      ; MONITORINFO.cbSize
    mov rcx, rax
    lea rdx, [rsp+0x80]
    call [__imp_GetMonitorInfoW]
    test eax, eax
    jz .fallback_workarea
    mov eax, [rsp+0x80+20]        ; rcWork.left
    mov [rsp+0x50], eax
    mov eax, [rsp+0x80+24]        ; rcWork.top
    mov [rsp+0x54], eax
    mov eax, [rsp+0x80+28]        ; rcWork.right
    mov [rsp+0x58], eax
    mov eax, [rsp+0x80+32]        ; rcWork.bottom
    mov [rsp+0x5C], eax
    jmp .workarea_ready
.fallback_workarea:
    mov dword [rsp+0x50], 0
    mov dword [rsp+0x54], 0
    mov dword [rsp+0x58], 0
    mov dword [rsp+0x5C], 0
    mov ecx, 0x30
    xor edx, edx
    lea r8, [rsp+0x50]
    xor r9d, r9d
    call [__imp_SystemParametersInfoW]
    test eax, eax
    jz .done
.workarea_ready:
    mov eax, [rsp+0x58]
    sub eax, [rsp+0x50]
    mov [rsp+0x60], eax
    mov eax, [rsp+0x5C]
    sub eax, [rsp+0x54]
    mov [rsp+0x64], eax
    mov eax, [rsp+0x48]
    cmp eax, [rsp+0x60]
    jle .w_ok
    mov eax, [rsp+0x60]
.w_ok:
    mov [rsp+0x48], eax
    mov eax, [rsp+0x4C]
    cmp eax, [rsp+0x64]
    jle .h_ok
    mov eax, [rsp+0x64]
.h_ok:
    mov [rsp+0x4C], eax
    mov eax, [rsp+0x40]
    cmp eax, [rsp+0x50]
    jge .left_ok
    mov eax, [rsp+0x50]
.left_ok:
    mov [rsp+0x40], eax
    mov eax, [rsp+0x40]
    add eax, [rsp+0x48]
    cmp eax, [rsp+0x58]
    jle .left_high_ok
    mov eax, [rsp+0x58]
    sub eax, [rsp+0x48]
    mov [rsp+0x40], eax
.left_high_ok:
    mov eax, [rsp+0x44]
    cmp eax, [rsp+0x54]
    jge .top_ok
    mov eax, [rsp+0x54]
.top_ok:
    mov [rsp+0x44], eax
    mov eax, [rsp+0x44]
    add eax, [rsp+0x4C]
    cmp eax, [rsp+0x5C]
    jle .top_high_ok
    mov eax, [rsp+0x5C]
    sub eax, [rsp+0x4C]
    mov [rsp+0x44], eax
.top_high_ok:
    mov eax, [rel g_settings_win_max]
    mov [rel g_start_maximized], eax
    mov rcx, [rel g_hwnd]
    xor edx, edx
    mov r8d, [rsp+0x40]
    mov r9d, [rsp+0x44]
    mov eax, [rsp+0x48]
    mov [rsp+0x20], eax
    mov eax, [rsp+0x4C]
    mov [rsp+0x28], eax
    mov qword [rsp+0x30], 0x14
    call [__imp_SetWindowPos]
.done:
    add rsp, 0xC8
    ret

settings_capture_playback:
    call settings_identity_discard_pending
    mov eax, [rel g_current]
    mov [rel g_settings_last_track], eax
    mov eax, [rel g_pos_tenths]
    mov [rel g_settings_last_pos], eax
    ret

settings_restore_playback:
    sub rsp, 0x38
    call settings_identity_apply_pending
    cmp dword [rel g_settings_resume], 0
    je .done
    mov eax, [rel g_settings_last_track]
    test eax, eax
    js .done
    cmp eax, [rel g_track_count]
    jae .done
    cmp eax, TRACK_COUNT
    jae .track_ok
    mov eax, TRACK_COUNT
    cmp eax, [rel g_track_count]
    jae .done
    mov dword [rel g_settings_last_pos], 0
.track_ok:
    mov [rel g_current], eax
    mov [rel g_selected], eax
    imul edx, eax, TRACK_SIZE
    lea rcx, [rel g_tracks]
    add rdx, rcx
    mov edx, [rdx+32]
    imul edx, edx, 10
    mov eax, [rel g_settings_last_pos]
    test eax, eax
    jns .pos_nonneg
    xor eax, eax
.pos_nonneg:
    test edx, edx
    jle .zero
    cmp eax, edx
    jl .store
    dec edx
    mov eax, edx
    jmp .store
.zero:
    xor eax, eax
.store:
    mov [rel g_pos_tenths], eax
    call invalidate_window
.done:
    add rsp, 0x38
    ret

settings_apply_hotkeys:
    sub rsp, 0x28
    cmp dword [rel g_settings_hotkeys], 0
    je .disable
    cmp dword [rel g_media_hotkeys_ok], 0
    jne .done
    call media_hotkeys_init
    jmp .done
.disable:
    call media_hotkeys_shutdown
.done:
    add rsp, 0x28
    ret

open_settings_page:
    sub rsp, 0x28
    cmp dword [rel g_view], VIEW_SETTINGS
    je .done
    mov eax, [rel g_view]
    mov [rel g_prev_view], eax
    call search_clear_state
    mov ecx, VIEW_SETTINGS
    call set_view
.done:
    add rsp, 0x28
    ret

close_settings_page:
    sub rsp, 0x28
    call search_clear_state
    mov ecx, [rel g_prev_view]
    call set_view
    add rsp, 0x28
    ret

round_outline:
    ; rcx=x, edx=y, r8d=w, r9d=h, r10d=radius, r11d=color
    sub rsp, 0x78
    mov [rsp+0x58], ecx
    mov [rsp+0x5C], edx
    add ecx, r8d
    mov [rsp+0x60], ecx
    add edx, r9d
    mov [rsp+0x64], edx
    mov [rsp+0x68], r10d
    mov [rsp+0x6C], r11d
    mov rax, [rel g_draw_dc]
    mov [rsp+0x38], rax
    mov ecx, [rsp+0x6C]
    call get_solid_pen
    mov [rsp+0x40], rax
    mov rcx, [rsp+0x38]
    cmp rax, [rel g_sel_pen]
    je .pen_ok
    mov rdx, rax
    call [__imp_SelectObject]
    mov rax, [rsp+0x40]
    mov [rel g_sel_pen], rax
.pen_ok:
    mov rax, [rel g_stock_null_brush]
    test rax, rax
    jnz .brush_ready
    mov ecx, 5
    call [__imp_GetStockObject]
    mov [rel g_stock_null_brush], rax
.brush_ready:
    mov [rsp+0x48], rax
    mov rcx, [rsp+0x38]
    cmp rax, [rel g_sel_brush]
    je .brush_ok
    mov rdx, rax
    call [__imp_SelectObject]
    mov rax, [rsp+0x48]
    mov [rel g_sel_brush], rax
.brush_ok:
    mov eax, [rsp+0x64]
    mov [rsp+0x20], eax
    mov eax, [rsp+0x68]
    mov [rsp+0x28], eax
    mov [rsp+0x30], eax
    mov rcx, [rsp+0x38]
    mov edx, [rsp+0x58]
    mov r8d, [rsp+0x5C]
    mov r9d, [rsp+0x60]
    call [__imp_RoundRect]
    add rsp, 0x78
    ret

draw_set_card:
    sub rsp, 0x48
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    mov [rsp+0x28], r8d
    mov [rsp+0x2C], r9d
    mov r10d, 10
    mov r11d, [rel g_clr_card]
    call round_fill
    mov rcx, [rsp+0x20]
    mov edx, [rsp+0x24]
    mov r8d, [rsp+0x28]
    mov r9d, [rsp+0x2C]
    mov r10d, 10
    mov r11d, [rel g_clr_card_border]
    call round_outline
    add rsp, 0x48
    ret

draw_set_heading:
    ; rcx=cardLeft, edx=cardTop, r8=icon, r9=title
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    mov [rsp+0x28], r8
    mov [rsp+0x30], r9
    SET_TEXT g_font_icon_16, g_clr_accent, FLAG_CENTER, 22
    mov rcx, [rsp+0x28]
    mov edx, [rsp+0x20]
    add edx, 16
    mov r8d, [rsp+0x24]
    add r8d, 14
    mov r9d, 20
    call text_line
    SET_TEXT g_font_med_13, g_clr_text, FLAG_LEFT, 22
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x20]
    add edx, 42
    mov r8d, [rsp+0x24]
    add r8d, 14
    mov r9d, 240
    call text_line
    add rsp, 0x38
    ret

draw_set_row_label:
    ; rcx=x, edx=y, r8=label, r9=desc(optional), r10d=width
    sub rsp, 0x48
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    mov [rsp+0x28], r8
    mov [rsp+0x30], r9
    mov [rsp+0x38], r10d
    SET_TEXT g_font_13, g_clr_text, FLAG_LEFT, 22
    mov rcx, [rsp+0x28]
    mov edx, [rsp+0x20]
    mov r8d, [rsp+0x24]
    mov r9d, [rsp+0x38]
    call text_line
    mov rax, [rsp+0x30]
    test rax, rax
    jz .done
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 18
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x20]
    mov r8d, [rsp+0x24]
    add r8d, 22
    mov r9d, [rsp+0x38]
    call text_line
.done:
    add rsp, 0x48
    ret

draw_set_button:
    ; rcx=x, edx=y, r8d=w, r9d=h, r10=label, r11d=style (0 normal, 1 danger)
    sub rsp, 0x68
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    mov [rsp+0x28], r8d
    mov [rsp+0x2C], r9d
    mov [rsp+0x30], r10
    mov [rsp+0x38], r11d
    mov r10d, 8
    mov r11d, [rel g_clr_sidebar]
    call round_fill
    mov rcx, [rsp+0x20]
    mov edx, [rsp+0x24]
    mov r8d, [rsp+0x28]
    mov r9d, [rsp+0x2C]
    mov r10d, 8
    mov r11d, [rel g_clr_card_border]
    call round_outline
    SET_TEXT g_font_12, g_clr_text, FLAG_CENTER, 30
    mov eax, [rsp+0x38]
    cmp eax, 1
    jne .text_color_ok
    mov eax, [rel g_clr_close_hover]
    mov [rel g_txt_color], eax
.text_color_ok:
    mov eax, [rsp+0x2C]
    mov [rel g_txt_h], eax
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x20]
    mov r8d, [rsp+0x24]
    mov r9d, [rsp+0x28]
    call text_line
    add rsp, 0x68
    ret

draw_seg3:
    ; rcx=x, edx=y, r8=labels, r9d=selected
    sub rsp, 0x68
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    mov [rsp+0x28], r8
    mov [rsp+0x30], r9d
    mov r8d, SET_SEG_TOTAL
    mov r9d, SET_SEG_H
    mov r10d, 8
    mov r11d, [rel g_clr_sidebar]
    call round_fill
    mov rcx, [rsp+0x20]
    mov edx, [rsp+0x24]
    mov r8d, SET_SEG_TOTAL
    mov r9d, SET_SEG_H
    mov r10d, 8
    mov r11d, [rel g_clr_card_border]
    call round_outline
    mov dword [rsp+0x34], 0
.loop:
    mov eax, [rsp+0x34]
    cmp eax, 3
    jge .done
    imul ecx, eax, SET_SEG_W+SET_SEG_GAP
    add ecx, [rsp+0x20]
    add ecx, SET_SEG_GAP
    mov [rsp+0x38], ecx
    mov eax, [rsp+0x24]
    add eax, SET_SEG_GAP
    mov [rsp+0x3C], eax
    mov eax, [rsp+0x34]
    cmp eax, [rsp+0x30]
    jne .text
    mov rcx, [rsp+0x38]
    mov edx, [rsp+0x3C]
    mov r8d, SET_SEG_W
    mov r9d, SET_SEG_H-4
    mov r10d, 6
    mov r11d, [rel g_clr_accent_soft]
    call round_fill
.text:
    mov eax, [rsp+0x34]
    mov rcx, [rsp+0x28]
    mov rcx, [rcx+rax*8]
    mov [rsp+0x40], rcx
    mov eax, [rsp+0x34]
    cmp eax, [rsp+0x30]
    jne .inactive_text
    SET_TEXT g_font_12, g_clr_accent, FLAG_CENTER, 26
    jmp .draw_text
.inactive_text:
    SET_TEXT g_font_12, g_clr_text2, FLAG_CENTER, 26
.draw_text:
    mov rcx, [rsp+0x40]
    mov edx, [rsp+0x38]
    mov r8d, [rsp+0x3C]
    mov r9d, SET_SEG_W
    call text_line
    inc dword [rsp+0x34]
    jmp .loop
.done:
    add rsp, 0x68
    ret

settings_font_index:
    mov eax, [rel g_settings_ui_scale]
    cmp eax, 90
    jle .i0
    cmp eax, 100
    jle .i1
    cmp eax, 110
    jle .i2
    mov eax, 3
    ret
.i0:
    xor eax, eax
    ret
.i1:
    mov eax, 1
    ret
.i2:
    mov eax, 2
    ret

draw_head_segments:
    ; rcx=x, edx=y, r8=labels, r9d=count, r10d=selected
    sub rsp, 0x78
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    mov [rsp+0x58], r8
    mov [rsp+0x2C], r9d
    mov [rsp+0x30], r10d
    mov dword [rsp+0x34], SET_HEAD_FONT_W
    mov dword [rsp+0x38], SET_HEAD_FONT_GAP
    mov dword [rsp+0x3C], SET_HEAD_FONT_TOTAL
    cmp dword [rsp+0x2C], 4
    je .geom_ok
    mov dword [rsp+0x34], SET_HEAD_DENS_W
    mov dword [rsp+0x38], SET_HEAD_DENS_GAP
    mov dword [rsp+0x3C], SET_HEAD_DENS_TOTAL
.geom_ok:
    mov rcx, [rsp+0x20]
    mov edx, [rsp+0x24]
    mov r8d, [rsp+0x3C]
    mov r9d, SET_HEAD_SEG_H
    mov r10d, 8
    mov r11d, [rel g_clr_sidebar]
    call round_fill
    mov rcx, [rsp+0x20]
    mov edx, [rsp+0x24]
    mov r8d, [rsp+0x3C]
    mov r9d, SET_HEAD_SEG_H
    mov r10d, 8
    mov r11d, [rel g_clr_card_border]
    call round_outline
    mov dword [rsp+0x40], 0
.loop:
    mov eax, [rsp+0x40]
    cmp eax, [rsp+0x2C]
    jge .done
    mov eax, [rsp+0x34]
    add eax, [rsp+0x38]
    imul eax, [rsp+0x40]
    add eax, [rsp+0x20]
    add eax, [rsp+0x38]
    mov [rsp+0x44], eax
    mov eax, [rsp+0x24]
    add eax, [rsp+0x38]
    mov [rsp+0x48], eax
    mov eax, [rsp+0x40]
    cmp eax, [rsp+0x30]
    jne .text
    mov rcx, [rsp+0x44]
    mov edx, [rsp+0x48]
    mov r8d, [rsp+0x34]
    mov r9d, SET_HEAD_SEG_H-4
    mov r10d, 6
    mov r11d, [rel g_clr_accent_soft]
    call round_fill
.text:
    mov eax, [rsp+0x40]
    mov rcx, [rsp+0x58]
    mov rcx, [rcx+rax*8]
    mov [rsp+0x50], rcx
    mov eax, [rsp+0x40]
    cmp eax, [rsp+0x30]
    jne .inactive
    SET_TEXT g_font_11, g_clr_accent, FLAG_CENTER, 22
    jmp .draw_text
.inactive:
    SET_TEXT g_font_11, g_clr_text2, FLAG_CENTER, 22
.draw_text:
    mov rcx, [rsp+0x50]
    mov edx, [rsp+0x44]
    mov r8d, [rsp+0x48]
    mov r9d, [rsp+0x34]
    call text_line
    inc dword [rsp+0x40]
    jmp .loop
.done:
    add rsp, 0x78
    ret

draw_set_head_controls:
    sub rsp, 0x58
    mov eax, TITLEBAR_H+18
    mov [rsp+0x24], eax
    mov eax, [rel g_clientW]
    sub eax, 120
    sub eax, SET_HEAD_DENS_TOTAL
    mov [rsp+0x28], eax
    sub eax, 36
    mov [rsp+0x30], eax
    sub eax, 12
    sub eax, SET_HEAD_FONT_TOTAL
    mov [rsp+0x20], eax
    sub eax, 36
    mov [rsp+0x2C], eax
    mov eax, [rsp+0x20]
    mov [rel g_set_head_font_rect], eax
    mov edx, [rsp+0x24]
    mov [rel g_set_head_font_rect+4], edx
    add eax, SET_HEAD_FONT_TOTAL
    mov [rel g_set_head_font_rect+8], eax
    add edx, SET_HEAD_SEG_H
    mov [rel g_set_head_font_rect+12], edx
    mov eax, [rsp+0x28]
    mov [rel g_set_head_density_rect], eax
    mov edx, [rsp+0x24]
    mov [rel g_set_head_density_rect+4], edx
    add eax, SET_HEAD_DENS_TOTAL
    mov [rel g_set_head_density_rect+8], eax
    add edx, SET_HEAD_SEG_H
    mov [rel g_set_head_density_rect+12], edx
    ; 修复 F-08/R6：搜索过滤时头部控件与卡片一致，只绘制/响应匹配的控件
    cmp dword [rel g_search_len], 0
    je .draw_head_font
    test dword [rel g_set_search_head_mask], 1
    jz .draw_head_density
.draw_head_font:
    SET_TEXT g_font_11, g_clr_text2, FLAG_LEFT, 26
    lea rcx, [rel s_set_font_size]
    mov edx, [rsp+0x2C]
    mov r8d, [rsp+0x24]
    mov r9d, 32
    call text_line
    call settings_font_index
    mov [rsp+0x34], eax
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel set_head_font_labels]
    mov r9d, 4
    mov r10d, [rsp+0x34]
    call draw_head_segments
.draw_head_density:
    cmp dword [rel g_search_len], 0
    je .draw_head_density_do
    test dword [rel g_set_search_head_mask], 2
    jz .head_draw_done
.draw_head_density_do:
    SET_TEXT g_font_11, g_clr_text2, FLAG_LEFT, 26
    lea rcx, [rel s_set_density]
    mov edx, [rsp+0x30]
    mov r8d, [rsp+0x24]
    mov r9d, 32
    call text_line
    mov eax, [rel g_settings_density]
    mov [rsp+0x38], eax
    mov ecx, [rsp+0x28]
    mov edx, [rsp+0x24]
    lea r8, [rel set_head_density_labels]
    mov r9d, 3
    mov r10d, [rsp+0x38]
    call draw_head_segments
.head_draw_done:
    cmp dword [rel g_search_len], 0
    je .done
    test dword [rel g_set_search_head_mask], 1
    jz .skip_font
    mov eax, [rel g_set_head_font_rect]
    mov edx, [rel g_set_head_font_rect+4]
    mov r8d, [rel g_set_head_font_rect+8]
    sub r8d, eax
    mov r9d, [rel g_set_head_font_rect+12]
    sub r9d, edx
    mov ecx, eax
    mov r10d, 8
    mov r11d, [rel g_clr_accent]
    call round_outline
.skip_font:
    test dword [rel g_set_search_head_mask], 2
    jz .done
    mov eax, [rel g_set_head_density_rect]
    mov edx, [rel g_set_head_density_rect+4]
    mov r8d, [rel g_set_head_density_rect+8]
    sub r8d, eax
    mov r9d, [rel g_set_head_density_rect+12]
    sub r9d, edx
    mov ecx, eax
    mov r10d, 8
    mov r11d, [rel g_clr_accent]
    call round_outline
.done:
    add rsp, 0x58
    ret

draw_toggle:
    ; rcx=x, edx=y, r8d=state
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    mov [rsp+0x28], r8d
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    mov r8d, 44
    mov r9d, 24
    mov r10d, 12
    mov r11d, [rel g_clr_text3]
    cmp dword [rsp+0x28], 0
    je .track
    mov r11d, [rel g_clr_accent]
.track:
    call round_fill
    mov ecx, [rsp+0x20]
    cmp dword [rsp+0x28], 0
    je .off
    add ecx, 44-18-3
    jmp .knob
.off:
    add ecx, 3
.knob:
    mov edx, [rsp+0x24]
    add edx, 3
    mov r8d, 18
    mov r9d, 18
    mov r10d, 9
    mov r11d, [rel g_clr_white]
    call round_fill
    add rsp, 0x38
    ret

draw_settings_page:
    sub rsp, 0x118
    call settings_update_search
    ; 页面背景（覆盖中区与右侧面板）
    mov eax, [rel g_clientW]
    sub eax, [rel g_centerX]
    mov [rsp+0x40], eax
    mov edx, TITLEBAR_H
    mov r8d, eax
    mov edx, TITLEBAR_H
    mov ecx, [rel g_centerX]
    mov r9d, [rel g_playerY]
    sub r9d, TITLEBAR_H
    mov r10d, [rel g_clr_window]
    call fill_rect
    ; 两列卡片几何
    mov eax, [rsp+0x40]
    sub eax, 56
    sub eax, 20
    shr eax, 1
    mov [rsp+0x44], eax
    mov eax, [rel g_centerX]
    add eax, 28
    mov [rsp+0x48], eax
    add eax, [rsp+0x44]
    add eax, 20
    mov [rsp+0x4C], eax
    ; 标题
    SET_TEXT g_font_bold_20, g_clr_text, FLAG_LEFT, 36
    lea rcx, [rel s_settings]
    mov edx, [rsp+0x48]
    mov r8d, TITLEBAR_H+14
    mov r9d, 300
    call text_line
    SET_TEXT g_font_12, g_clr_text3, FLAG_LEFT, 20
    lea rcx, [rel s_settings_subtitle]
    cmp dword [rel g_search_len], 0
    je .settings_subtitle_draw
    lea rcx, [rel s_set_search_found]
    mov eax, [rel g_set_search_mask]
    or eax, [rel g_set_search_head_mask]
    test eax, eax
    jnz .settings_subtitle_accent
    lea rcx, [rel s_set_search_none]
.settings_subtitle_accent:
    mov eax, [rel g_clr_accent]
    mov [rel g_txt_color], eax
.settings_subtitle_draw:
    mov edx, [rsp+0x48]
    mov r8d, TITLEBAR_H+50
    mov r9d, 400
    call text_line
    ; 返回按钮
    mov eax, [rel g_clientW]
    sub eax, 108
    mov [rsp+0x88], eax
    mov rcx, rax
    mov edx, TITLEBAR_H+18
    mov r8d, 80
    mov r9d, 30
    mov r10d, 8
    mov r11d, [rel g_clr_sidebar]
    call round_fill
    mov rcx, [rsp+0x88]
    mov edx, TITLEBAR_H+18
    mov r8d, 80
    mov r9d, 30
    mov r10d, 8
    mov r11d, [rel g_clr_card_border]
    call round_outline
    SET_TEXT g_font_icon_14, g_clr_text2, FLAG_CENTER, 30
    lea rcx, [rel s_ico_back]
    mov edx, [rsp+0x88]
    add edx, 10
    mov r8d, TITLEBAR_H+18
    mov r9d, 20
    call text_line
    SET_TEXT g_font_12, g_clr_text2, FLAG_LEFT, 30
    lea rcx, [rel s_settings_back]
    mov edx, [rsp+0x88]
    add edx, 34
    mov r8d, TITLEBAR_H+18
    mov r9d, 40
    call text_line
    mov eax, [rsp+0x88]
    mov [rel g_set_back_rect], eax
    mov dword [rel g_set_back_rect+4], TITLEBAR_H+18
    add eax, 80
    mov [rel g_set_back_rect+8], eax
    mov dword [rel g_set_back_rect+12], TITLEBAR_H+48
    call draw_set_head_controls
    ; 卡片区域与高度
    mov eax, TITLEBAR_H+84
    mov [rsp+0x50], eax
    mov eax, [rel g_playerY]
    sub eax, 16
    sub eax, [rsp+0x50]
    mov [rsp+0x54], eax
    mov eax, [rsp+0x54]
    imul eax, eax, 22
    xor edx, edx
    mov ecx, 100
    div ecx
    cmp eax, 104
    jge .h1_ok
    mov eax, 104
.h1_ok:
    mov [rsp+0x58], eax
    mov eax, [rsp+0x54]
    imul eax, eax, 38
    xor edx, edx
    mov ecx, 100
    div ecx
    cmp eax, 176
    jge .h2_ok
    mov eax, 176
.h2_ok:
    mov [rsp+0x5C], eax
    mov eax, [rsp+0x54]
    sub eax, [rsp+0x58]
    sub eax, [rsp+0x5C]
    sub eax, 28
    mov [rsp+0x60], eax
    mov eax, [rsp+0x54]
    imul eax, eax, 32
    xor edx, edx
    mov ecx, 100
    div ecx
    cmp eax, 150
    jge .r1_ok
    mov eax, 150
.r1_ok:
    mov [rsp+0x64], eax
    mov eax, [rsp+0x54]
    imul eax, eax, 34
    xor edx, edx
    mov ecx, 100
    div ecx
    cmp eax, 176
    jge .r2_ok
    mov eax, 176
.r2_ok:
    mov [rsp+0x68], eax
    mov eax, [rsp+0x54]
    sub eax, [rsp+0x64]
    sub eax, [rsp+0x68]
    sub eax, 28
    mov [rsp+0x6C], eax
    ; 卡片 Y 坐标
    mov eax, [rsp+0x50]
    mov [rsp+0x70], eax
    add eax, [rsp+0x58]
    add eax, 14
    mov [rsp+0x74], eax
    add eax, [rsp+0x5C]
    add eax, 14
    mov [rsp+0x78], eax
    mov eax, [rsp+0x50]
    mov [rsp+0x7C], eax
    add eax, [rsp+0x64]
    add eax, 14
    mov [rsp+0x80], eax
    add eax, [rsp+0x68]
    add eax, 14
    mov [rsp+0x84], eax
    ; 卡片底板（搜索时只绘制匹配分组）
    test dword [rel g_set_search_mask], 1
    jz .bg_playback
    mov rcx, [rsp+0x48]
    mov edx, [rsp+0x70]
    mov r8d, [rsp+0x44]
    mov r9d, [rsp+0x58]
    call draw_set_card
.bg_playback:
    test dword [rel g_set_search_mask], 2
    jz .bg_library
    mov rcx, [rsp+0x48]
    mov edx, [rsp+0x74]
    mov r8d, [rsp+0x44]
    mov r9d, [rsp+0x5C]
    call draw_set_card
.bg_library:
    test dword [rel g_set_search_mask], 4
    jz .bg_advanced
    mov rcx, [rsp+0x48]
    mov edx, [rsp+0x78]
    mov r8d, [rsp+0x44]
    mov r9d, [rsp+0x60]
    call draw_set_card
.bg_advanced:
    test dword [rel g_set_search_mask], 8
    jz .bg_about
    mov rcx, [rsp+0x4C]
    mov edx, [rsp+0x7C]
    mov r8d, [rsp+0x44]
    mov r9d, [rsp+0x64]
    call draw_set_card
.bg_about:
    test dword [rel g_set_search_mask], 16
    jz .bg_shortcuts
    mov rcx, [rsp+0x4C]
    mov edx, [rsp+0x80]
    mov r8d, [rsp+0x44]
    mov r9d, [rsp+0x68]
    call draw_set_card
.bg_shortcuts:
    test dword [rel g_set_search_mask], 32
    jz .bg_done
    mov rcx, [rsp+0x4C]
    mov edx, [rsp+0x84]
    mov r8d, [rsp+0x44]
    mov r9d, [rsp+0x6C]
    call draw_set_card
.bg_done:

    ; 外观卡片
    test dword [rel g_set_search_mask], 1
    jz .card_appearance_done
    mov rcx, [rsp+0x48]
    mov edx, [rsp+0x70]
    lea r8, [rel s_ico_settings]
    lea r9, [rel s_set_card_appearance]
    call draw_set_heading
    mov eax, [rsp+0x58]
    sub eax, 50
    sub eax, SET_SEG_H*2
    xor edx, edx
    mov ecx, 3
    div ecx
    mov edx, eax
    mov eax, [rsp+0x70]
    add eax, 34
    add eax, edx
    mov [rsp+0x8C], eax
    add eax, SET_SEG_H
    add eax, edx
    mov [rsp+0xB0], eax
    mov eax, [rsp+0x48]
    add eax, [rsp+0x44]
    sub eax, 20
    sub eax, SET_SEG_TOTAL
    mov [rsp+0x90], eax
    mov [rel g_set_theme_rect], eax
    mov edx, [rsp+0x8C]
    mov [rel g_set_theme_rect+4], edx
    add eax, SET_SEG_TOTAL
    mov [rel g_set_theme_rect+8], eax
    add edx, SET_SEG_H
    mov [rel g_set_theme_rect+12], edx
    mov edx, [rsp+0x90]
    sub edx, [rsp+0x48]
    sub edx, 28
    mov [rsp+0x94], edx
    SET_TEXT g_font_13, g_clr_text, FLAG_LEFT, SET_SEG_H
    lea rcx, [rel s_set_theme]
    mov edx, [rsp+0x48]
    add edx, 20
    mov r8d, [rsp+0x8C]
    mov r9d, [rsp+0x94]
    call text_line
    mov rcx, [rsp+0x90]
    mov edx, [rsp+0x8C]
    lea r8, [rel set_theme_labels]
    mov r9d, [rel g_settings_theme]
    call draw_seg3
    ; 界面字体来源
    mov eax, [rsp+0x90]
    mov [rel g_set_font_rect], eax
    mov edx, [rsp+0xB0]
    mov [rel g_set_font_rect+4], edx
    add eax, SET_SEG_TOTAL
    mov [rel g_set_font_rect+8], eax
    add edx, SET_SEG_H
    mov [rel g_set_font_rect+12], edx
    SET_TEXT g_font_13, g_clr_text, FLAG_LEFT, SET_SEG_H
    lea rcx, [rel s_set_font]
    mov edx, [rsp+0x48]
    add edx, 20
    mov r8d, [rsp+0xB0]
    mov r9d, [rsp+0x94]
    call text_line
    mov eax, [rel g_settings_font_mode]
    cmp eax, 2
    jbe .font_mode_ok
    xor eax, eax
.font_mode_ok:
    mov r9d, eax
    mov rcx, [rsp+0x90]
    mov edx, [rsp+0xB0]
    lea r8, [rel set_font_labels]
    call draw_seg3
.card_appearance_done:
    test dword [rel g_set_search_mask], 2
    jz .card_playback_done

    ; 播放卡片
    mov rcx, [rsp+0x48]
    mov edx, [rsp+0x74]
    lea r8, [rel s_ico_play]
    lea r9, [rel s_set_card_playback]
    call draw_set_heading
    mov eax, [rsp+0x5C]
    sub eax, 50
    sub eax, 160
    xor edx, edx
    mov ecx, 6
    div ecx
    mov edx, eax
    mov eax, [rsp+0x74]
    add eax, 34
    add eax, edx
    mov [rsp+0x8C], eax
    add eax, 32
    add eax, edx
    mov [rsp+0x98], eax
    add eax, 32
    add eax, edx
    mov [rsp+0x9C], eax
    add eax, 32
    add eax, edx
    mov [rsp+0xAC], eax
    add eax, 32
    add eax, edx
    mov [rsp+0xB0], eax
    mov eax, [rsp+0x48]
    add eax, [rsp+0x44]
    sub eax, 20
    sub eax, SET_SEG_TOTAL
    mov [rsp+0x90], eax
    mov edx, [rsp+0x90]
    sub edx, [rsp+0x48]
    sub edx, 28
    mov [rsp+0x94], edx
    ; 循环模式
    mov eax, [rsp+0x90]
    mov [rel g_set_repeat_rect], eax
    mov edx, [rsp+0x8C]
    mov [rel g_set_repeat_rect+4], edx
    add eax, SET_SEG_TOTAL
    mov [rel g_set_repeat_rect+8], eax
    add edx, SET_SEG_H
    mov [rel g_set_repeat_rect+12], edx
    SET_TEXT g_font_13, g_clr_text, FLAG_LEFT, SET_SEG_H
    lea rcx, [rel s_set_repeat]
    mov edx, [rsp+0x48]
    add edx, 20
    mov r8d, [rsp+0x8C]
    mov r9d, [rsp+0x94]
    call text_line
    mov rcx, [rsp+0x90]
    mov edx, [rsp+0x8C]
    lea r8, [rel set_repeat_labels]
    mov r9d, [rel g_repeat_mode]
    call draw_seg3
    ; 跳转步长
    mov eax, [rsp+0x90]
    mov [rel g_set_seek_rect], eax
    mov edx, [rsp+0x98]
    mov [rel g_set_seek_rect+4], edx
    add eax, SET_SEG_TOTAL
    mov [rel g_set_seek_rect+8], eax
    add edx, SET_SEG_H
    mov [rel g_set_seek_rect+12], edx
    SET_TEXT g_font_13, g_clr_text, FLAG_LEFT, SET_SEG_H
    lea rcx, [rel s_set_seek]
    mov edx, [rsp+0x48]
    add edx, 20
    mov r8d, [rsp+0x98]
    mov r9d, [rsp+0x94]
    call text_line
    mov eax, [rel g_settings_seek_step]
    sub eax, 5
    xor edx, edx
    mov ecx, 5
    div ecx
    mov r9d, eax
    mov rcx, [rsp+0x90]
    mov edx, [rsp+0x98]
    lea r8, [rel set_seek_labels]
    call draw_seg3
    ; 记住播放位置
    mov eax, [rsp+0x48]
    add eax, [rsp+0x44]
    sub eax, 64
    mov [rsp+0xA0], eax
    mov edx, eax
    sub edx, [rsp+0x48]
    sub edx, 28
    mov [rsp+0xA4], edx
    mov eax, [rsp+0x48]
    add eax, 12
    mov [rel g_set_resume_rect], eax
    mov eax, [rsp+0x9C]
    mov [rel g_set_resume_rect+4], eax
    mov edx, [rsp+0x48]
    add edx, [rsp+0x44]
    sub edx, 12
    mov [rel g_set_resume_rect+8], edx
    mov eax, [rsp+0x9C]
    add eax, 32
    mov [rel g_set_resume_rect+12], eax
    SET_TEXT g_font_13, g_clr_text, FLAG_LEFT, 30
    lea rcx, [rel s_set_resume]
    mov edx, [rsp+0x48]
    add edx, 20
    mov r8d, [rsp+0x9C]
    mov r9d, [rsp+0xA4]
    call text_line
    mov rcx, [rsp+0xA0]
    mov edx, [rsp+0x9C]
    add edx, 4
    mov r8d, [rel g_settings_resume]
    call draw_toggle
    ; 淡入淡出
    mov eax, [rsp+0x48]
    add eax, [rsp+0x44]
    sub eax, 64
    mov [rsp+0xA0], eax
    mov edx, eax
    sub edx, [rsp+0x48]
    sub edx, 28
    mov [rsp+0xA4], edx
    mov eax, [rsp+0x48]
    add eax, 12
    mov [rel g_set_fade_rect], eax
    mov eax, [rsp+0xAC]
    mov [rel g_set_fade_rect+4], eax
    mov edx, [rsp+0x48]
    add edx, [rsp+0x44]
    sub edx, 12
    mov [rel g_set_fade_rect+8], edx
    mov eax, [rsp+0xAC]
    add eax, 32
    mov [rel g_set_fade_rect+12], eax
    SET_TEXT g_font_13, g_clr_text, FLAG_LEFT, 30
    lea rcx, [rel s_mi_fade]
    mov edx, [rsp+0x48]
    add edx, 20
    mov r8d, [rsp+0xAC]
    mov r9d, [rsp+0xA4]
    call text_line
    mov rcx, [rsp+0xA0]
    mov edx, [rsp+0xAC]
    add edx, 4
    mov r8d, [rel g_fade_enabled]
    call draw_toggle
    ; 自动加载同名 LRC
    mov eax, [rsp+0x48]
    add eax, 12
    mov [rel g_set_auto_lrc_rect], eax
    mov eax, [rsp+0xB0]
    mov [rel g_set_auto_lrc_rect+4], eax
    mov edx, [rsp+0x48]
    add edx, [rsp+0x44]
    sub edx, 12
    mov [rel g_set_auto_lrc_rect+8], edx
    mov eax, [rsp+0xB0]
    add eax, 32
    mov [rel g_set_auto_lrc_rect+12], eax
    SET_TEXT g_font_13, g_clr_text, FLAG_LEFT, 30
    lea rcx, [rel s_mi_auto_lrc]
    mov edx, [rsp+0x48]
    add edx, 20
    mov r8d, [rsp+0xB0]
    mov r9d, [rsp+0xA4]
    call text_line
    mov rcx, [rsp+0xA0]
    mov edx, [rsp+0xB0]
    add edx, 4
    mov r8d, [rel g_settings_auto_lrc]
    call draw_toggle
.card_playback_done:
    test dword [rel g_set_search_mask], 4
    jz .card_library_done

    ; 媒体库卡片
    mov rcx, [rsp+0x48]
    mov edx, [rsp+0x78]
    lea r8, [rel s_ico_library]
    lea r9, [rel s_set_card_library]
    call draw_set_heading
    mov eax, [rsp+0x60]
    sub eax, 50
    sub eax, 120
    xor edx, edx
    mov ecx, 4
    div ecx
    mov edx, eax
    mov eax, [rsp+0x78]
    add eax, 34
    add eax, edx
    mov [rsp+0x8C], eax
    add eax, 24
    add eax, edx
    mov [rsp+0x98], eax
    add eax, 24
    add eax, edx
    mov [rsp+0xAC], eax
    add eax, 40
    add eax, edx
    mov [rsp+0xB0], eax
    mov eax, [rel g_track_count]
    sub eax, TRACK_COUNT
    test eax, eax
    jns .imported_ok
    xor eax, eax
.imported_ok:
    lea rcx, [rel g_settings_count_buf]
    lea rdx, [rel s_set_imported_line_fmt]
    mov r8d, eax
    xor eax, eax
    call [__imp_wsprintfW]
    SET_TEXT g_font_12, g_clr_text2, FLAG_LEFT, 24
    lea rcx, [rel g_settings_count_buf]
    mov edx, [rsp+0x48]
    add edx, 20
    mov r8d, [rsp+0x8C]
    mov r9d, [rsp+0x44]
    sub r9d, 40
    call text_line
    lea rcx, [rel g_settings_count_buf]
    lea rdx, [rel s_set_playlists_line_fmt]
    mov r8d, [rel g_user_playlist_count]
    xor eax, eax
    call [__imp_wsprintfW]
    SET_TEXT g_font_12, g_clr_text2, FLAG_LEFT, 24
    lea rcx, [rel g_settings_count_buf]
    mov edx, [rsp+0x48]
    add edx, 20
    mov r8d, [rsp+0x98]
    mov r9d, [rsp+0x44]
    sub r9d, 40
    call text_line
    ; 设为默认音乐播放器（可逆注册 11 种格式；关闭后恢复原关联）
    mov rcx, [rsp+0x48]
    add rcx, 20
    mov edx, [rsp+0xAC]
    lea r8, [rel s_set_assoc_label]
    lea r9, [rel s_set_assoc_desc]
    mov r10d, [rsp+0x44]
    sub r10d, 96
    call draw_set_row_label
    mov rcx, [rsp+0x48]
    add rcx, [rsp+0x44]
    sub rcx, 64
    mov edx, [rsp+0xAC]
    add edx, 4
    mov r8d, [rel g_assoc_enabled]
    call draw_toggle
    mov eax, [rsp+0x48]
    add eax, 12
    mov [rel g_set_assoc_rect], eax
    mov edx, [rsp+0xAC]
    mov [rel g_set_assoc_rect+4], edx
    mov eax, [rsp+0x48]
    add eax, [rsp+0x44]
    sub eax, 12
    mov [rel g_set_assoc_rect+8], eax
    mov edx, [rsp+0xAC]
    add edx, 40
    mov [rel g_set_assoc_rect+12], edx
    ; 两个按钮
    mov eax, [rsp+0x44]
    sub eax, 44
    shr eax, 1
    mov [rsp+0xA0], eax
    mov eax, [rsp+0x48]
    add eax, 16
    mov [rsp+0xA4], eax
    mov rcx, rax
    mov edx, [rsp+0xB0]
    mov r8d, [rsp+0xA0]
    mov r9d, 32
    lea r10, [rel s_set_clear_library]
    mov r11d, 1
    call draw_set_button
    mov eax, [rsp+0xA4]
    mov [rel g_set_clear_library_rect], eax
    mov edx, [rsp+0xB0]
    mov [rel g_set_clear_library_rect+4], edx
    add eax, [rsp+0xA0]
    mov [rel g_set_clear_library_rect+8], eax
    add edx, 32
    mov [rel g_set_clear_library_rect+12], edx
    mov eax, [rsp+0xA4]
    add eax, [rsp+0xA0]
    add eax, 12
    mov [rsp+0xA8], eax
    mov rcx, rax
    mov edx, [rsp+0xB0]
    mov r8d, [rsp+0xA0]
    mov r9d, 32
    lea r10, [rel s_set_clear_history]
    mov r11d, 1
    call draw_set_button
    mov eax, [rsp+0xA8]
    mov [rel g_set_clear_history_rect], eax
    mov edx, [rsp+0xB0]
    mov [rel g_set_clear_history_rect+4], edx
    add eax, [rsp+0xA0]
    mov [rel g_set_clear_history_rect+8], eax
    add edx, 32
    mov [rel g_set_clear_history_rect+12], edx
.card_library_done:
    test dword [rel g_set_search_mask], 8
    jz .card_advanced_done

    ; 高级卡片
    mov rcx, [rsp+0x4C]
    mov edx, [rsp+0x7C]
    lea r8, [rel s_ico_panel]
    lea r9, [rel s_set_card_advanced]
    call draw_set_heading
    mov eax, [rsp+0x64]
    sub eax, 50
    sub eax, 144
    xor edx, edx
    mov ecx, 4
    div ecx
    mov edx, eax
    mov eax, [rsp+0x7C]
    add eax, 34
    add eax, edx
    mov [rsp+0x8C], eax
    add eax, 48
    add eax, edx
    mov [rsp+0x98], eax
    add eax, 48
    add eax, edx
    mov [rsp+0xAC], eax
    mov eax, [rsp+0x4C]
    add eax, [rsp+0x44]
    sub eax, 64
    mov [rsp+0x90], eax
    mov edx, eax
    sub edx, [rsp+0x4C]
    sub edx, 28
    mov [rsp+0x94], edx
    mov rcx, [rsp+0x4C]
    add rcx, 20
    mov edx, [rsp+0x8C]
    lea r8, [rel s_set_hotkeys]
    call media_hotkeys_status_text
    mov r9, rax
    mov r10d, [rsp+0x94]
    sub r10d, 132
    call draw_set_row_label
    mov eax, [rsp+0x90]
    sub eax, 124
    mov [rsp+0x9C], eax
    mov edx, [rsp+0x8C]
    add edx, 8
    mov [rsp+0xA0], edx
    mov rcx, rax
    mov r8d, 112
    mov r9d, 30
    lea r10, [rel s_hk_rebind]
    xor r11d, r11d
    call draw_set_button
    mov eax, [rsp+0x9C]
    mov [rel g_set_hotkeys_rebind_rect], eax
    mov edx, [rsp+0xA0]
    mov [rel g_set_hotkeys_rebind_rect+4], edx
    add eax, 112
    mov [rel g_set_hotkeys_rebind_rect+8], eax
    add edx, 30
    mov [rel g_set_hotkeys_rebind_rect+12], edx
    mov rcx, [rsp+0x90]
    mov edx, [rsp+0x8C]
    add edx, 12
    mov r8d, [rel g_settings_hotkeys]
    call draw_toggle
    mov eax, [rsp+0x4C]
    add eax, 12
    mov [rel g_set_hotkeys_rect], eax
    mov edx, [rsp+0x8C]
    mov [rel g_set_hotkeys_rect+4], edx
    mov eax, [rsp+0x4C]
    add eax, [rsp+0x44]
    sub eax, 12
    mov [rel g_set_hotkeys_rect+8], eax
    mov edx, [rsp+0x8C]
    add edx, 48
    mov [rel g_set_hotkeys_rect+12], edx
    mov rcx, [rsp+0x4C]
    add rcx, 20
    mov edx, [rsp+0x98]
    lea r8, [rel s_set_remember]
    lea r9, [rel s_set_remember_desc]
    mov r10d, [rsp+0x94]
    call draw_set_row_label
    mov rcx, [rsp+0x90]
    mov edx, [rsp+0x98]
    add edx, 12
    mov r8d, [rel g_settings_remember]
    call draw_toggle
    mov eax, [rsp+0x4C]
    add eax, 12
    mov [rel g_set_remember_rect], eax
    mov edx, [rsp+0x98]
    mov [rel g_set_remember_rect+4], edx
    mov eax, [rsp+0x4C]
    add eax, [rsp+0x44]
    sub eax, 12
    mov [rel g_set_remember_rect+8], eax
    mov edx, [rsp+0x98]
    add edx, 48
    mov [rel g_set_remember_rect+12], edx
    ; 关闭窗口时隐藏到托盘
    mov rcx, [rsp+0x4C]
    add rcx, 20
    mov edx, [rsp+0xAC]
    lea r8, [rel s_mi_close_tray]
    xor r9d, r9d
    mov r10d, [rsp+0x94]
    call draw_set_row_label
    mov rcx, [rsp+0x90]
    mov edx, [rsp+0xAC]
    add edx, 12
    mov r8d, [rel g_settings_close_to_tray]
    call draw_toggle
    mov eax, [rsp+0x4C]
    add eax, 12
    mov [rel g_set_close_tray_rect], eax
    mov edx, [rsp+0xAC]
    mov [rel g_set_close_tray_rect+4], edx
    mov eax, [rsp+0x4C]
    add eax, [rsp+0x44]
    sub eax, 12
    mov [rel g_set_close_tray_rect+8], eax
    mov edx, [rsp+0xAC]
    add edx, 48
    mov [rel g_set_close_tray_rect+12], edx
.card_advanced_done:
    test dword [rel g_set_search_mask], 16
    jz .card_about_done

    ; 关于卡片
    mov rcx, [rsp+0x4C]
    mov edx, [rsp+0x80]
    lea r8, [rel s_ico_musicnote]
    lea r9, [rel s_set_card_about]
    call draw_set_heading
    mov eax, [rsp+0x4C]
    add eax, 20
    mov [rsp+0x8C], eax
    mov edx, [rsp+0x80]
    add edx, 48
    mov ecx, eax
    mov r8d, 36
    mov r9d, 36
    mov r10d, 8
    mov r11d, [rel g_clr_accent]
    call round_fill
    mov edx, [rsp+0x80]
    add edx, 48
    mov ecx, [rsp+0x8C]
    SET_TEXT g_font_icon_18, g_clr_white, FLAG_CENTER, 36
    lea rcx, [rel s_ico_musicnote]
    mov edx, [rsp+0x8C]
    mov r8d, [rsp+0x80]
    add r8d, 48
    mov r9d, 36
    call text_line
    SET_TEXT g_font_bold_16, g_clr_text, FLAG_LEFT, 30
    lea rcx, [rel s_app_name]
    mov edx, [rsp+0x4C]
    add edx, 68
    mov r8d, [rsp+0x80]
    add r8d, 44
    mov r9d, [rsp+0x44]
    sub r9d, 88
    call text_line
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 18
    lea rcx, [rel s_set_about_tagline]
    mov edx, [rsp+0x4C]
    add edx, 68
    mov r8d, [rsp+0x80]
    add r8d, 74
    mov r9d, [rsp+0x44]
    sub r9d, 88
    call text_line
    SET_TEXT g_font_12, g_clr_text2, FLAG_LEFT, 20
    lea rcx, [rel s_set_about_version]
    mov edx, [rsp+0x4C]
    add edx, 20
    mov r8d, [rsp+0x80]
    add r8d, 104
    mov r9d, [rsp+0x44]
    sub r9d, 40
    call text_line
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 18
    lea rcx, [rel s_set_about_engine]
    mov edx, [rsp+0x4C]
    add edx, 20
    mov r8d, [rsp+0x80]
    add r8d, 126
    mov r9d, [rsp+0x44]
    sub r9d, 40
    call text_line
    cmp dword [rsp+0x68], 170
    jl .about_done
    lea rcx, [rel s_set_about_font]
    mov edx, [rsp+0x4C]
    add edx, 20
    mov r8d, [rsp+0x80]
    add r8d, 148
    mov r9d, [rsp+0x44]
    sub r9d, 40
    call text_line
.about_done:
.card_about_done:
    test dword [rel g_set_search_mask], 32
    jz .card_shortcuts_done

    ; 快捷键卡片
    mov rcx, [rsp+0x4C]
    mov edx, [rsp+0x84]
    lea r8, [rel s_ico_clock]
    lea r9, [rel s_set_card_shortcuts]
    call draw_set_heading
    mov eax, [rsp+0x6C]
    sub eax, 50
    sub eax, 66
    xor edx, edx
    mov ecx, 4
    div ecx
    mov edx, eax
    mov eax, [rsp+0x84]
    add eax, 34
    add eax, edx
    mov [rsp+0x8C], eax
    mov [rsp+0x9C], edx
    mov dword [rsp+0x98], 0
.shortcut_loop:
    mov eax, [rsp+0x98]
    cmp eax, 4
    jge .shortcut_done
    ; 行 Y = 起始 + i*(22+gap)
    mov edx, eax
    imul edx, edx, 22
    add edx, [rsp+0x8C]
    mov ecx, eax
    imul ecx, [rsp+0x9C]
    add edx, ecx
    mov [rsp+0xA0], edx
    ; 键帽
    mov ecx, [rsp+0x4C]
    add ecx, 20
    mov r8d, 92
    mov r9d, 22
    mov r10d, 6
    mov r11d, [rel g_clr_sidebar]
    call round_fill
    mov eax, [rsp+0x98]
    lea rcx, [rel set_shortcut_keys]
    mov rcx, [rcx+rax*8]
    SET_TEXT g_font_11, g_clr_text2, FLAG_CENTER, 22
    mov edx, [rsp+0x4C]
    add edx, 20
    mov r8d, [rsp+0xA0]
    mov r9d, 92
    call text_line
    mov eax, [rsp+0x98]
    lea rcx, [rel set_shortcut_descs]
    mov rcx, [rcx+rax*8]
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 22
    mov edx, [rsp+0x4C]
    add edx, 124
    mov r8d, [rsp+0xA0]
    mov r9d, [rsp+0x44]
    sub r9d, 144
    call text_line
    inc dword [rsp+0x98]
    jmp .shortcut_loop
.shortcut_done:
.card_shortcuts_done:
    cmp dword [rel g_search_len], 0
    je .search_hl_done
    test dword [rel g_set_search_mask], 1
    jz .search_hl_playback
    mov rcx, [rsp+0x48]
    mov edx, [rsp+0x70]
    mov r8d, [rsp+0x44]
    mov r9d, [rsp+0x58]
    mov r10d, 10
    mov r11d, [rel g_clr_accent]
    call round_outline
.search_hl_playback:
    test dword [rel g_set_search_mask], 2
    jz .search_hl_library
    mov rcx, [rsp+0x48]
    mov edx, [rsp+0x74]
    mov r8d, [rsp+0x44]
    mov r9d, [rsp+0x5C]
    mov r10d, 10
    mov r11d, [rel g_clr_accent]
    call round_outline
.search_hl_library:
    test dword [rel g_set_search_mask], 4
    jz .search_hl_advanced
    mov rcx, [rsp+0x48]
    mov edx, [rsp+0x78]
    mov r8d, [rsp+0x44]
    mov r9d, [rsp+0x60]
    mov r10d, 10
    mov r11d, [rel g_clr_accent]
    call round_outline
.search_hl_advanced:
    test dword [rel g_set_search_mask], 8
    jz .search_hl_about
    mov rcx, [rsp+0x4C]
    mov edx, [rsp+0x7C]
    mov r8d, [rsp+0x44]
    mov r9d, [rsp+0x64]
    mov r10d, 10
    mov r11d, [rel g_clr_accent]
    call round_outline
.search_hl_about:
    test dword [rel g_set_search_mask], 16
    jz .search_hl_shortcuts
    mov rcx, [rsp+0x4C]
    mov edx, [rsp+0x80]
    mov r8d, [rsp+0x44]
    mov r9d, [rsp+0x68]
    mov r10d, 10
    mov r11d, [rel g_clr_accent]
    call round_outline
.search_hl_shortcuts:
    test dword [rel g_set_search_mask], 32
    jz .search_hl_done
    mov rcx, [rsp+0x4C]
    mov edx, [rsp+0x84]
    mov r8d, [rsp+0x44]
    mov r9d, [rsp+0x6C]
    mov r10d, 10
    mov r11d, [rel g_clr_accent]
    call round_outline
.search_hl_done:
    add rsp, 0x118
    ret

settings_point_in_rect:
    ; ecx=x, edx=y, r8=rect; eax=1/0
    cmp ecx, [r8]
    jl .no
    cmp ecx, [r8+8]
    jge .no
    cmp edx, [r8+4]
    jl .no
    cmp edx, [r8+12]
    jge .no
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

settings_segment_at:
    ; ecx=x, edx=y, r8=rect; eax=0..2 / -1
    mov r9d, [r8]
    mov r10d, [r8+4]
    cmp ecx, r9d
    jl .none
    mov r11d, [r8+8]
    cmp ecx, r11d
    jge .none
    cmp edx, r10d
    jl .none
    mov r11d, [r8+12]
    cmp edx, r11d
    jge .none
    mov eax, ecx
    sub eax, r9d
    sub eax, SET_SEG_GAP
    jl .none
    cmp eax, SET_SEG_W*3+SET_SEG_GAP*2
    jge .none
    xor edx, edx
    mov ecx, SET_SEG_W+SET_SEG_GAP
    div ecx
    cmp eax, 3
    jae .none
    cmp edx, SET_SEG_W
    jae .none
    ret
.none:
    mov eax, -1
    ret

settings_header_segment_at:
    ; ecx=x, edx=y, r8=rect, r9d=count; eax=0..count-1 / -1
    mov r10d, SET_HEAD_FONT_W
    mov r11d, SET_HEAD_FONT_GAP
    cmp r9d, 4
    je .geom
    mov r10d, SET_HEAD_DENS_W
    mov r11d, SET_HEAD_DENS_GAP
.geom:
    mov eax, [r8]
    cmp ecx, eax
    jl .none
    mov eax, [r8+8]
    cmp ecx, eax
    jge .none
    mov eax, [r8+4]
    cmp edx, eax
    jl .none
    mov eax, [r8+12]
    cmp edx, eax
    jge .none
    mov eax, ecx
    sub eax, [r8]
    sub eax, r11d
    jl .none
    mov r8d, eax
    mov eax, r10d
    add eax, r11d
    mov r11d, eax
    mov eax, r8d
    xor edx, edx
    div r11d
    cmp eax, r9d
    jae .none
    cmp edx, r10d
    jae .none
    ret
.none:
    mov eax, -1
    ret

settings_click:
    ; ecx=x, edx=y; eax=1 if consumed
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    lea r8, [rel g_set_back_rect]
    call settings_point_in_rect
    test eax, eax
    jz .check_head_font
    call close_settings_page
    mov eax, 1
    add rsp, 0x38
    ret
.check_head_font:
    cmp dword [rel g_search_len], 0
    je .head_font_hit
    test dword [rel g_set_search_head_mask], 1
    jz .check_head_density
.head_font_hit:
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_set_head_font_rect]
    mov r9d, 4
    call settings_header_segment_at
    cmp eax, 0
    jl .check_head_density
    lea rdx, [rel font_scales]
    mov eax, [rdx+rax*4]
    mov [rel g_settings_ui_scale], eax
    call reload_ui_fonts
    call settings_save
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.check_head_density:
    cmp dword [rel g_search_len], 0
    je .head_density_hit
    test dword [rel g_set_search_head_mask], 2
    jz .check_theme
.head_density_hit:
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_set_head_density_rect]
    mov r9d, 3
    call settings_header_segment_at
    cmp eax, 0
    jl .check_theme
    mov [rel g_settings_density], eax
    call settings_apply_density
    call layout_update
    call settings_save
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.check_theme:
    test dword [rel g_set_search_mask], 1
    jz .check_repeat
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_set_theme_rect]
    call settings_segment_at
    cmp eax, 0
    jl .check_font
    mov [rel g_settings_theme], eax
    call settings_save
    call theme_apply
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.check_font:
    test dword [rel g_set_search_mask], 1
    jz .check_repeat
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_set_font_rect]
    call settings_segment_at
    cmp eax, 0
    jl .check_repeat
    test eax, eax
    jz .font_harmony_click
    cmp eax, 1
    je .font_system_click
    mov ecx, CMD_FONT_CUSTOM
    call handle_menu_command
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.font_harmony_click:
    mov ecx, CMD_FONT_HARMONY
    call handle_menu_command
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.font_system_click:
    mov ecx, CMD_FONT_SYSTEM
    call handle_menu_command
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.check_repeat:
    test dword [rel g_set_search_mask], 2
    jz .check_seek
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_set_repeat_rect]
    call settings_segment_at
    cmp eax, 0
    jl .check_seek
    mov [rel g_repeat_mode], eax
    call settings_save
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.check_seek:
    test dword [rel g_set_search_mask], 2
    jz .check_resume
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_set_seek_rect]
    call settings_segment_at
    cmp eax, 0
    jl .check_resume
    imul eax, eax, 5
    add eax, 5
    mov [rel g_settings_seek_step], eax
    call settings_save
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.check_resume:
    test dword [rel g_set_search_mask], 2
    jz .check_hotkeys
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_set_resume_rect]
    call settings_point_in_rect
    test eax, eax
    jz .check_fade
    xor dword [rel g_settings_resume], 1
    cmp dword [rel g_settings_resume], 0
    je .resume_save
    call settings_capture_playback
.resume_save:
    call settings_save
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.check_fade:
    test dword [rel g_set_search_mask], 2
    jz .check_auto_lrc
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_set_fade_rect]
    call settings_point_in_rect
    test eax, eax
    jz .check_auto_lrc
    call fade_toggle
    call settings_save
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.check_auto_lrc:
    test dword [rel g_set_search_mask], 2
    jz .check_hotkeys
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_set_auto_lrc_rect]
    call settings_point_in_rect
    test eax, eax
    jz .check_hotkeys
    xor dword [rel g_settings_auto_lrc], 1
    call lyrics_cache_invalidate
    call settings_save
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.check_hotkeys:
    test dword [rel g_set_search_mask], 8
    jz .check_assoc
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_set_hotkeys_rebind_rect]
    call settings_point_in_rect
    test eax, eax
    jz .check_hotkeys_toggle
    call hotkey_capture_begin
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.check_hotkeys_toggle:
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_set_hotkeys_rect]
    call settings_point_in_rect
    test eax, eax
    jz .check_remember
    xor dword [rel g_settings_hotkeys], 1
    call settings_apply_hotkeys
    call settings_save
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.check_remember:
    test dword [rel g_set_search_mask], 8
    jz .check_assoc
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_set_remember_rect]
    call settings_point_in_rect
    test eax, eax
    jz .check_close_tray
    xor dword [rel g_settings_remember], 1
    cmp dword [rel g_settings_remember], 0
    je .remember_save
    call settings_capture_window
.remember_save:
    call settings_save
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.check_close_tray:
    test dword [rel g_set_search_mask], 8
    jz .check_assoc
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_set_close_tray_rect]
    call settings_point_in_rect
    test eax, eax
    jz .check_assoc
    xor dword [rel g_settings_close_to_tray], 1
    call settings_save
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.check_assoc:
    test dword [rel g_set_search_mask], 4
    jz .check_clear_library
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_set_assoc_rect]
    call settings_point_in_rect
    test eax, eax
    jz .check_clear_library
    call assoc_toggle
    test eax, eax
    jnz .assoc_done
    xor ecx, ecx
    lea rdx, [rel s_assoc_fail]
    lea r8, [rel s_app_name]
    mov r9d, 0x30
    call [__imp_MessageBoxW]
.assoc_done:
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.check_clear_library:
    test dword [rel g_set_search_mask], 4
    jz .check_clear_history
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_set_clear_library_rect]
    call settings_point_in_rect
    test eax, eax
    jz .check_clear_history
    mov ecx, CMD_CLEAR_LIBRARY
    call handle_menu_command
    call invalidate_window
    mov eax, 1
    add rsp, 0x38
    ret
.check_clear_history:
    test dword [rel g_set_search_mask], 4
    jz .none
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_set_clear_history_rect]
    call settings_point_in_rect
    test eax, eax
    jz .none
    call history_clear
    mov eax, 1
    add rsp, 0x38
    ret
.none:
    xor eax, eax
    add rsp, 0x38
    ret
