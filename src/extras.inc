; ============================================================
; BASS 音频、文件对话框、动态媒体库、滚轮滚动
; ============================================================
MAX_IMPORTS equ 256
MAX_TRACKS  equ 256
; 旧版（v2.2 及之前）含 12 首内置演示曲目，索引从 12 开始、总槽位 44；仅用于旧数据迁移
LEGACY_TRACKS equ 12
LEGACY_MAX_TRACKS equ 44
BASS_UNICODE       equ 0x80000000
BASS_STREAM_DECODE equ 0x200000
BASS_FX_FREESOURCE equ 0x10000
BASS_ATTRIB_TEMPO  equ 0x10000

section .bss
g_track_count       resd 1
g_scroll_top        resd 1
g_visible_rows      resd 1
g_btn_import_x      resd 1
g_empty_import_rect resb 16
g_empty_folder_rect resb 16
g_btn_random_x      resd 1
g_btn_playall_x     resd 1
g_btn_sort_x        resd 1
g_tracks            resb MAX_TRACKS*72
g_import_title      resb MAX_IMPORTS*(TAG_TITLE_CAPACITY_CHARS*2)
g_import_artist     resb MAX_IMPORTS*(TAG_ARTIST_CAPACITY_CHARS*2)
g_import_album      resb MAX_IMPORTS*(TAG_ALBUM_CAPACITY_CHARS*2)
g_import_path       resb MAX_IMPORTS*(MEDIA_PATH_CAPACITY_CHARS*2)
g_open_path         resb 32768
g_plugin_path       resb MEDIA_PATH_CAPACITY_CHARS*2
g_ofn               resb 152
g_count_buf         resb 64
g_nav_buf           resb 32
g_bass_hmod         resq 1
g_bass_ok           resd 1
g_bass_fail_stage   resd 1
g_bass_fail_api     resq 1
g_bass_stream       resd 1
g_stream_base_freq  resd 1
g_stream_tempo      resd 1
g_muted             resd 1
g_volume            resd 1
g_volume_drag       resd 1
g_seek_drag         resd 1
g_speed_percent     resd 1
g_ab_a              resd 1
g_ab_b              resd 1
g_ab_track          resd 1
g_repeat_mode       resd 1
g_pBASS_Init        resq 1
g_pBASS_Free        resq 1
g_pBASS_StreamCreateFile resq 1
g_pBASS_ChannelPlay resq 1
g_pBASS_ChannelPause resq 1
g_pBASS_StreamFree  resq 1
g_pBASS_ChannelGetLength resq 1
g_pBASS_ChannelBytes2Seconds resq 1
g_pBASS_PluginLoad  resq 1
g_pBASS_ChannelSetAttribute resq 1
g_pBASS_ChannelSetPosition resq 1
g_pBASS_ChannelGetTags resq 1
g_pBASS_ChannelGetPosition resq 1
g_pBASS_ChannelSetFX resq 1
g_pBASS_ChannelRemoveFX resq 1
g_pBASS_FXSetParameters resq 1
g_pBASS_FX_TempoCreate resq 1
g_pBASS_ChannelGetAttribute resq 1
g_pBASS_ChannelIsActive resq 1

section .data
bass_fn_init        db 'BASS_Init', 0
bass_fn_free        db 'BASS_Free', 0
bass_fn_streamfile  db 'BASS_StreamCreateFile', 0
bass_fn_play        db 'BASS_ChannelPlay', 0
bass_fn_pause       db 'BASS_ChannelPause', 0
bass_fn_streamfree  db 'BASS_StreamFree', 0
bass_fn_getlength   db 'BASS_ChannelGetLength', 0
bass_fn_bytes2sec   db 'BASS_ChannelBytes2Seconds', 0
bass_fn_pluginload  db 'BASS_PluginLoad', 0
bass_fn_setattr     db 'BASS_ChannelSetAttribute', 0
bass_fn_setpos      db 'BASS_ChannelSetPosition', 0
bass_fn_gettags     db 'BASS_ChannelGetTags', 0
bass_fn_getpos      db 'BASS_ChannelGetPosition', 0
bass_fn_setfx       db 'BASS_ChannelSetFX', 0
bass_fn_removefx    db 'BASS_ChannelRemoveFX', 0
bass_fn_fxsetparams db 'BASS_FXSetParameters', 0
bass_fn_getattr     db 'BASS_ChannelGetAttribute', 0
bass_fn_isactive    db 'BASS_ChannelIsActive', 0

bass_api_table:
    dq bass_fn_init,       g_pBASS_Init
    dq bass_fn_free,       g_pBASS_Free
    dq bass_fn_streamfile, g_pBASS_StreamCreateFile
    dq bass_fn_play,       g_pBASS_ChannelPlay
    dq bass_fn_pause,      g_pBASS_ChannelPause
    dq bass_fn_streamfree, g_pBASS_StreamFree
    dq bass_fn_getlength,  g_pBASS_ChannelGetLength
    dq bass_fn_bytes2sec,  g_pBASS_ChannelBytes2Seconds
    dq bass_fn_pluginload, g_pBASS_PluginLoad
    dq bass_fn_setattr,    g_pBASS_ChannelSetAttribute
    dq bass_fn_setpos,     g_pBASS_ChannelSetPosition
    dq bass_fn_gettags,    g_pBASS_ChannelGetTags
    dq bass_fn_getpos,     g_pBASS_ChannelGetPosition
    dq bass_fn_setfx,     g_pBASS_ChannelSetFX
    dq bass_fn_removefx,  g_pBASS_ChannelRemoveFX
    dq bass_fn_fxsetparams, g_pBASS_FXSetParameters
    dq bass_fn_getattr,   g_pBASS_ChannelGetAttribute
    dq bass_fn_isactive,  g_pBASS_ChannelIsActive
bass_api_count equ 18

dbl_ten             dq 0x4024000000000000
float_one           dd 0x3F800000
float_hundred       dd 0x42C80000
flt_hundredth       dd 0x3C23D70A

section .text

bass_get_proc:
    sub rsp, 0x28
    mov rdx, rcx
    mov rcx, [rel g_bass_hmod]
    call [__imp_GetProcAddress]
    add rsp, 0x28
    ret

bass_init:
    sub rsp, 0x48
    ; 修复 F-18：阶段化初始化并记录失败阶段/缺失导出，失败时完整回滚
    mov dword [rel g_bass_ok], 0
    mov qword [rel g_bass_hmod], 0
    mov dword [rel g_bass_fail_stage], 0
    mov qword [rel g_bass_fail_api], 0
    mov qword [rel g_pBASS_FX_TempoCreate], 0
    mov qword [rel g_pBASS_FX_GetVersion], 0
    mov dword [rel g_eq_fx_handle], 0
    mov dword [rel g_fade_vol], 100
    mov dword [rel g_fade_target], 100
    lea r8, [rel bass_api_table]
    xor ecx, ecx
.zero_loop:
    cmp ecx, bass_api_count
    jge .zero_done
    mov eax, ecx
    shl eax, 4
    mov r9, [r8+rax+8]
    mov qword [r9], 0
    inc ecx
    jmp .zero_loop
.zero_done:
    lea rcx, [rel s_bass_dll]
    call [__imp_LoadLibraryW]
    test rax, rax
    jz .fail_load
    mov [rel g_bass_hmod], rax
    mov dword [rel g_bass_fail_stage], 1
    mov dword [rsp+0x28], 0
.resolve_loop:
    mov eax, [rsp+0x28]
    cmp eax, bass_api_count
    jge .resolved
    mov ecx, eax
    shl ecx, 4
    lea rdx, [rel bass_api_table]
    add rdx, rcx
    mov rcx, [rdx]
    call bass_get_proc
    test rax, rax
    jz .fail_api
    mov ecx, [rsp+0x28]
    shl ecx, 4
    lea rdx, [rel bass_api_table]
    add rdx, rcx
    mov rcx, [rdx+8]
    mov [rcx], rax
    inc dword [rsp+0x28]
    jmp .resolve_loop
.resolved:
    mov dword [rel g_bass_fail_stage], 2
    mov rcx, -1
    mov edx, 44100
    xor r8d, r8d
    mov r9, [rel g_hwnd]
    mov qword [rsp+0x20], 0
    call [rel g_pBASS_Init]
    test eax, eax
    jz .fail_init
    mov dword [rel g_bass_ok], 1
    mov dword [rel g_bass_fail_stage], 3
    lea rcx, [rel g_plugin_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .skip_bassflac
    lea rcx, [rel g_plugin_path]
    lea rdx, [rel s_bassflac_dll]
    call path_append
    test eax, eax
    jz .skip_bassflac
    lea rcx, [rel g_plugin_path]
    mov edx, 0x80000000
    call [rel g_pBASS_PluginLoad]
.skip_bassflac:
    lea rcx, [rel g_plugin_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .skip_aac
    lea rcx, [rel g_plugin_path]
    lea rdx, [rel s_bass_aac_dll]
    call path_append
    test eax, eax
    jz .skip_aac
    lea rcx, [rel g_plugin_path]
    mov edx, 0x80000000
    call [rel g_pBASS_PluginLoad]
.skip_aac:
    call effects_init
    mov dword [rel g_bass_fail_stage], 4
    jmp .done
.fail_load:
    mov dword [rel g_bass_fail_stage], 0x10
    jmp .done
.fail_api:
    mov ecx, [rsp+0x28]
    shl ecx, 4
    lea rdx, [rel bass_api_table]
    add rdx, rcx
    mov rax, [rdx]
    mov [rel g_bass_fail_api], rax
    mov dword [rel g_bass_fail_stage], 0x11
    jmp .fail_rollback
.fail_init:
    mov dword [rel g_bass_fail_stage], 0x20
.fail_rollback:
    mov dword [rel g_bass_ok], 0
    lea r8, [rel bass_api_table]
    xor ecx, ecx
.clear_loop:
    cmp ecx, bass_api_count
    jge .clear_done
    mov eax, ecx
    shl eax, 4
    mov r9, [r8+rax+8]
    mov qword [r9], 0
    inc ecx
    jmp .clear_loop
.clear_done:
    mov qword [rel g_pBASS_FX_TempoCreate], 0
    mov rcx, [rel g_bass_hmod]
    test rcx, rcx
    jz .clear_hmod
    call [__imp_FreeLibrary]
.clear_hmod:
    mov qword [rel g_bass_hmod], 0
    mov dword [rel g_eq_fx_handle], 0
.done:
    add rsp, 0x48
    ret

bass_shutdown:
    sub rsp, 0x28
    call bass_release_stream
    cmp dword [rel g_bass_ok], 0
    je .after_free
    call [rel g_pBASS_Free]
    mov dword [rel g_bass_ok], 0
.after_free:
    call effects_shutdown
    mov rcx, [rel g_bass_hmod]
    test rcx, rcx
    jz .clear_mod
    call [__imp_FreeLibrary]
.clear_mod:
    mov qword [rel g_bass_hmod], 0
    mov dword [rel g_eq_fx_handle], 0
.done:
    add rsp, 0x28
    ret

bass_release_stream:
    sub rsp, 0x28
    call fade_reset
    mov eax, [rel g_bass_stream]
    test eax, eax
    jz .done
    mov dword [rel g_bass_stream], 0
    mov dword [rel g_eq_fx_handle], 0
    mov dword [rel g_stream_tempo], 0
    mov dword [rel g_stream_base_freq], 0x472C4400
    cmp dword [rel g_bass_ok], 0
    je .done
    mov ecx, eax
    call [rel g_pBASS_StreamFree]
.done:
    add rsp, 0x28
    ret

; 将解码流包装为保持音高的变速流；成功返回新句柄并设置 g_stream_tempo=1
bass_wrap_tempo:
    sub rsp, 0x28
    mov dword [rel g_stream_tempo], 0
    mov rax, [rel g_pBASS_FX_TempoCreate]
    test rax, rax
    jz .fail
    mov edx, BASS_FX_FREESOURCE
    call rax
    test eax, eax
    jz .fail
    mov dword [rel g_stream_tempo], 1
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

; rcx=文件路径；返回可播放流句柄（优先 BASS_FX 变速流），并记录原始采样率
bass_open_play_stream:
    sub rsp, 0x48
    mov [rsp+0x30], rcx
    mov dword [rel g_stream_tempo], 0
    mov eax, BASS_UNICODE
    cmp qword [rel g_pBASS_FX_TempoCreate], 0
    je .flags_ok
    mov eax, BASS_UNICODE | BASS_STREAM_DECODE
.flags_ok:
    mov [rsp+0x20], rax
    xor ecx, ecx
    mov rdx, [rsp+0x30]
    xor r8d, r8d
    xor r9d, r9d
    call [rel g_pBASS_StreamCreateFile]
    test eax, eax
    jz .fail
    mov [rsp+0x28], eax
    mov ecx, eax
    mov edx, 1
    lea r8, [rel g_stream_base_freq]
    call [rel g_pBASS_ChannelGetAttribute]
    cmp qword [rel g_pBASS_FX_TempoCreate], 0
    je .return_source
    mov ecx, [rsp+0x28]
    call bass_wrap_tempo
    test eax, eax
    jnz .done
    ; 变速流创建失败：释放解码流，退回普通流播放
    mov ecx, [rsp+0x28]
    call [rel g_pBASS_StreamFree]
    mov eax, BASS_UNICODE
    mov [rsp+0x20], rax
    xor ecx, ecx
    mov rdx, [rsp+0x30]
    xor r8d, r8d
    xor r9d, r9d
    call [rel g_pBASS_StreamCreateFile]
    test eax, eax
    jz .fail
    mov [rsp+0x28], eax
    mov ecx, eax
    mov edx, 1
    lea r8, [rel g_stream_base_freq]
    call [rel g_pBASS_ChannelGetAttribute]
    mov dword [rel g_stream_tempo], 0
.return_source:
    mov eax, [rsp+0x28]
.done:
    add rsp, 0x48
    ret
.fail:
    xor eax, eax
    add rsp, 0x48
    ret

bass_start_current:
    sub rsp, 0x38
    cmp dword [rel g_bass_ok], 0
    je .fail
    call bass_release_stream
    call current_track
    mov rcx, [rax+64]
    test rcx, rcx
    jz .fail
    call bass_open_play_stream
    test eax, eax
    jz .fail
    mov [rel g_bass_stream], eax
    mov ecx, [rel g_current]
    call queue_add_track
    call history_record_current
    call fade_begin_track
    mov ecx, [rel g_bass_stream]
    call bass_apply_mute
    call bass_apply_speed
    call effects_apply
    mov ecx, [rel g_bass_stream]
    call bass_seek_handle_to_tenths
    mov ecx, [rel g_bass_stream]
    xor edx, edx
    call [rel g_pBASS_ChannelPlay]
    call fade_start_in
    mov eax, 1
    add rsp, 0x38
    ret
.fail:
    ; 无内置演示曲目：流打开失败统一回滚播放状态
    mov dword [rel g_playing], 0
    xor eax, eax
    add rsp, 0x38
    ret

bass_apply_playing:
    sub rsp, 0x28
    cmp dword [rel g_bass_ok], 0
    je .done
    cmp dword [rel g_playing], 0
    je .pause
    mov eax, [rel g_bass_stream]
    test eax, eax
    jz .start
    mov ecx, eax
    xor edx, edx
    call [rel g_pBASS_ChannelPlay]
    call fade_start_in
    jmp .done
.start:
    call bass_start_current
    jmp .done
.pause:
    mov eax, [rel g_bass_stream]
    test eax, eax
    jz .done
    call fade_start_out
.done:
    add rsp, 0x28
    ret

track_selected:
    sub rsp, 0x28
    call bass_release_stream
    cmp dword [rel g_playing], 0
    je .done
    call history_record_current
    call current_track
    mov rax, [rax+64]
    test rax, rax
    jz .done
    call bass_start_current
.done:
    add rsp, 0x28
    ret

; rcx=源路径, rdx=目标标题, r8d=目标 WCHAR 容量（含 NUL）。文件名是显示字段，
; 超长时保留完整 UTF-16 前缀并返回 TAG_CONVERT_TRUNCATED，禁止写越界。
copy_basename:
    test rdx, rdx
    jz .bad_argument
    test r8d, r8d
    jz .bad_argument
    mov word [rdx], 0
    test rcx, rcx
    jz .bad_argument
    mov r10d, r8d                 ; 容量
    mov r9, rdx                   ; 写指针（用于计算已写数）
    mov r8, rcx
    mov r11, r8                   ; 当前候选文件名起点（最后一个分隔符之后）
.scan:
    movzx eax, word [r8]
    test eax, eax
    jz .copy
    cmp ax, 0x5C
    je .sep
    cmp ax, 0x2F
    je .sep
    add r8, 2
    jmp .scan
.sep:
    add r8, 2
    mov r11, r8                   ; 记住最后一个分隔符后的文件名起点
    jmp .scan
.copy:
    mov r8, r11                   ; 扫描结束 R8 指向 NUL，必须回到文件名起点再复制
    xor eax, eax
.loop:
    movzx r11d, word [r8+rax*2]
    test r11d, r11d
    jz .finished
    mov ecx, r10d
    dec ecx
    cmp eax, ecx
    jae .truncated
    ; 若下一个码元是高代理项，容量只够一个码元时在它之前截断。
    cmp r11d, 0xD800
    jb .store
    cmp r11d, 0xDBFF
    ja .store
    lea ecx, [eax+2]
    mov r11d, r10d
    dec r11d
    cmp ecx, r11d
    ja .truncated
.store:
    movzx r11d, word [r8+rax*2]
    mov [r9+rax*2], r11w
    inc eax
    jmp .loop
.finished:
    test eax, eax
    jz .empty
    mov word [r9+rax*2], 0
    mov eax, TAG_CONVERT_OK
    ret
.truncated:
    mov word [r9+rax*2], 0
    mov eax, TAG_CONVERT_TRUNCATED
    ret
.empty:
    mov eax, TAG_CONVERT_EMPTY
    ret
.bad_argument:
    mov eax, TAG_CONVERT_BAD_ARGUMENT
    ret

open_audio_dialog:
    sub rsp, 0x28
    mov [rsp+0x20], rdi
    lea rdi, [rel g_open_path]
    xor eax, eax
    mov ecx, 32768/8
    cld
    rep stosq
    mov rdi, [rsp+0x20]
    mov dword [rel g_ofn], 152
    mov rax, [rel g_hwnd]
    mov [rel g_ofn+8], rax
    mov rax, [rel g_hInst]
    mov [rel g_ofn+16], rax
    lea rax, [rel s_audio_filter]
    mov [rel g_ofn+24], rax
    lea rax, [rel g_open_path]
    mov [rel g_ofn+48], rax
    mov dword [rel g_ofn+56], 16384
    mov dword [rel g_ofn+44], 1
    lea rax, [rel s_open_title]
    mov [rel g_ofn+88], rax
    mov dword [rel g_ofn+96], 0x00081A0C
    mov word [rel g_open_path], 0
    lea rcx, [rel g_ofn]
    call [__imp_GetOpenFileNameW]
    test eax, eax
    jz .done
    call process_import_selection
.done:
    add rsp, 0x28
    ret

open_image_dialog:
    sub rsp, 0x28
    mov word [rel g_open_path], 0
    mov dword [rel g_ofn], 152
    mov rax, [rel g_hwnd]
    mov [rel g_ofn+8], rax
    mov rax, [rel g_hInst]
    mov [rel g_ofn+16], rax
    lea rax, [rel s_image_filter]
    mov [rel g_ofn+24], rax
    lea rax, [rel g_open_path]
    mov [rel g_ofn+48], rax
    mov dword [rel g_ofn+56], 16384
    mov dword [rel g_ofn+44], 1
    lea rax, [rel s_cover_pick_title]
    mov [rel g_ofn+88], rax
    mov dword [rel g_ofn+96], 0x0008180C
    lea rcx, [rel g_ofn]
    call [__imp_GetOpenFileNameW]
    test eax, eax
    jz .done
    mov eax, 1
.done:
    add rsp, 0x28
    ret

open_font_dialog:
    sub rsp, 0x28
    mov word [rel g_open_path], 0
    mov dword [rel g_ofn], 152
    mov rax, [rel g_hwnd]
    mov [rel g_ofn+8], rax
    mov rax, [rel g_hInst]
    mov [rel g_ofn+16], rax
    lea rax, [rel s_font_filter]
    mov [rel g_ofn+24], rax
    lea rax, [rel g_open_path]
    mov [rel g_ofn+48], rax
    mov dword [rel g_ofn+56], 16384
    mov dword [rel g_ofn+44], 1
    lea rax, [rel s_font_pick_title]
    mov [rel g_ofn+88], rax
    mov dword [rel g_ofn+96], 0x0008180C
    lea rcx, [rel g_ofn]
    call [__imp_GetOpenFileNameW]
    test eax, eax
    jz .done
    mov eax, 1
.done:
    add rsp, 0x28
    ret

; ecx=曲目索引；为指定曲目选择封面并保存
pick_cover_for_track:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    call open_image_dialog
    test eax, eax
    jz .done
    ; 封面路径受既有磁盘字段容量约束，超限时明确拒绝
    lea rcx, [rel g_open_path]
    call [__imp_lstrlenW]
    cmp eax, MEDIA_STORED_PATH_CAPACITY_CHARS-1
    jg .too_long
    mov ecx, [rsp+0x20]
    call metadata_record_for_index
    lea rcx, [rax+META_OFF_COVER]
    lea rdx, [rel g_open_path]
    mov r8d, META_FIELD_CHARS
    call [__imp_lstrcpynW]
    call metadata_save
    call cover_dispose
    call invalidate_window
    jmp .done
.too_long:
    xor ecx, ecx
    lea rdx, [rel s_path_too_long]
    lea r8, [rel s_app_name]
    mov r9d, 0x30
    call [__imp_MessageBoxW]
.done:
    add rsp, 0x38
    ret

; rcx = HDROP
handle_dropfiles:
    sub rsp, 0x88
    mov [rsp+0x30], rcx
    mov eax, [rel g_track_count]
    mov [rsp+0x20], eax
    mov rcx, [rsp+0x30]
    mov edx, -1
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_DragQueryFileW]
    test eax, eax
    jz .finish_no
    mov [rsp+0x24], eax
    mov dword [rel g_folder_depth], 0
    mov dword [rel g_import_silent], 1
    mov dword [rsp+0x28], 0
.loop:
    mov eax, [rsp+0x28]
    cmp eax, [rsp+0x24]
    jge .finish
    mov rcx, [rsp+0x30]
    mov edx, eax
    lea r8, [rel g_open_path]
    mov r9d, 16384
    call [__imp_DragQueryFileW]
    lea rcx, [rel g_open_path]
    call [__imp_GetFileAttributesW]
    cmp eax, -1
    je .file
    test eax, 0x10
    jz .file
    lea rcx, [rel g_open_path]
    call folder_import_recursive
    jmp .next
.file:
    lea rcx, [rel g_open_path]
    call import_audio_path
.next:
    inc dword [rsp+0x28]
    jmp .loop
.finish:
    mov rcx, [rsp+0x30]
    call [__imp_DragFinish]
    mov ecx, [rsp+0x20]
    call finish_batch_import
    jmp .done
.finish_no:
    mov rcx, [rsp+0x30]
    call [__imp_DragFinish]
    mov dword [rel g_import_silent], 0
.done:
    add rsp, 0x88
    ret

; rcx = NUL-terminated file path. Add to the library and start playback.
import_audio_path:
    sub rsp, 0x98
    mov [rsp+0x28], rcx
    call media_path_fits_storage
    test eax, eax
    jz .path_reject
    ; F-19 集成修复：RCX 是 Win64 易失参数，上面的检查调用不保证保留它。
    mov rcx, [rsp+0x28]
    call find_track_by_path
    cmp eax, 0
    jl .check_count
    cmp dword [rel g_import_silent], 0
    jne .done
    mov ecx, eax
    call play_existing_track
    jmp .done
.check_count:
    cmp dword [rel g_track_count], MAX_TRACKS
    jl .check_bass
    cmp dword [rel g_import_silent], 0
    jne .done
    xor ecx, ecx
    lea rdx, [rel s_library_full]
    lea r8, [rel s_app_name]
    xor r9d, r9d
    call [__imp_MessageBoxW]
    jmp .done
.check_bass:
    cmp dword [rel g_bass_ok], 0
    jne .do_import
    cmp dword [rel g_import_silent], 0
    jne .done
    xor ecx, ecx
    lea rdx, [rel s_import_error]
    lea r8, [rel s_app_name]
    xor r9d, r9d
    call [__imp_MessageBoxW]
    jmp .done
.do_import:
    cmp dword [rel g_import_silent], 0
    jne .skip_release
    call bass_release_stream
.skip_release:
    xor ecx, ecx
    mov rdx, [rsp+0x28]
    xor r8d, r8d
    xor r9d, r9d
    mov eax, BASS_UNICODE
    cmp qword [rel g_pBASS_FX_TempoCreate], 0
    je .imp_flags_ok
    mov eax, BASS_UNICODE | BASS_STREAM_DECODE
.imp_flags_ok:
    mov [rsp+0x20], rax
    call [rel g_pBASS_StreamCreateFile]
    test eax, eax
    jnz .stream_ok
    cmp dword [rel g_import_silent], 0
    jne .done
    xor ecx, ecx
    lea rdx, [rel s_import_error]
    lea r8, [rel s_app_name]
    xor r9d, r9d
    call [__imp_MessageBoxW]
    jmp .done
.stream_ok:
    mov [rsp+0x30], eax
    mov ecx, eax
    mov edx, 1
    lea r8, [rel g_stream_base_freq]
    call [rel g_pBASS_ChannelGetAttribute]
    mov ecx, [rsp+0x30]
    xor edx, edx
    call [rel g_pBASS_ChannelGetLength]
    mov rdx, rax
    mov ecx, [rsp+0x30]
    call [rel g_pBASS_ChannelBytes2Seconds]
    movsd xmm1, [rel dbl_ten]
    mulsd xmm0, xmm1
    cvttsd2si eax, xmm0
    add eax, 5
    xor edx, edx
    mov ecx, 10
    div ecx
    test eax, eax
    jnz .dur_ok
    mov eax, 1
.dur_ok:
    mov [rsp+0x38], eax
    mov eax, [rel g_track_count]
    mov [rsp+0x3C], eax
    sub eax, TRACK_COUNT
    imul eax, eax, MEDIA_PATH_CAPACITY_CHARS*2
    lea rdx, [rel g_import_path]
    add rdx, rax
    mov [rsp+0x50], rdx
    mov eax, [rsp+0x3C]
    sub eax, TRACK_COUNT
    imul eax, eax, TAG_TITLE_CAPACITY_CHARS*2
    lea rdx, [rel g_import_title]
    add rdx, rax
    mov [rsp+0x48], rdx
    mov eax, [rsp+0x3C]
    sub eax, TRACK_COUNT
    imul eax, eax, TAG_ARTIST_CAPACITY_CHARS*2
    lea rdx, [rel g_import_artist]
    add rdx, rax
    mov [rsp+0x58], rdx
    mov eax, [rsp+0x3C]
    sub eax, TRACK_COUNT
    imul eax, eax, TAG_ALBUM_CAPACITY_CHARS*2
    lea rdx, [rel g_import_album]
    add rdx, rax
    mov [rsp+0x60], rdx
    mov rcx, [rsp+0x50]
    mov rdx, [rsp+0x28]
    call path_copy
    test eax, eax
    jz .stored_path_fail
    mov rax, [rsp+0x48]
    mov word [rax], 0
    mov rax, [rsp+0x58]
    mov word [rax], 0
    mov rax, [rsp+0x60]
    mov word [rax], 0
    mov eax, [rsp+0x3C]
    imul eax, eax, 72
    lea rdx, [rel g_tracks]
    add rdx, rax
    mov [rsp+0x40], rdx
    mov rax, rdx
    mov rcx, [rsp+0x48]
    mov [rax+0], rcx
    mov rcx, [rsp+0x58]
    mov [rax+8], rcx
    mov rcx, [rsp+0x60]
    mov [rax+16], rcx
    lea rcx, [rel s_local_audio]
    mov [rax+24], rcx
    mov ecx, [rsp+0x38]
    mov [rax+32], ecx
    mov dword [rax+36], 0
    mov qword [rax+40], 0
    mov dword [rax+48], 0x00F7590A
    mov dword [rax+52], 0x00FFB626
    mov dword [rax+56], 0x00AE3F0B
    mov dword [rax+60], 0
    mov rcx, [rsp+0x50]
    mov [rax+64], rcx
    inc dword [rel g_track_count]
    ; 新槽已带完整路径且 COUNT 已计入，随后挂稳定 ID，不改变旧 TRACK 布局。
    mov ecx, [rsp+0x3C]
    mov rdx, [rsp+0x40]
    mov rdx, [rdx+64]
    call identity_runtime_assign
    ; 手动单首立即尽力保存；批量路径只记 dirty，由 finish_batch_import 批尾一次保存。
    cmp dword [rel g_import_silent], 0
    jne .identity_assign_done
    call identity_runtime_flush
.identity_assign_done:
    mov ecx, [rsp+0x30]
    mov rdx, [rsp+0x40]
    call read_tags_for_stream
    mov rax, [rsp+0x48]
    cmp word [rax], 0
    jne .title_ok
    mov rcx, [rsp+0x28]
    mov rdx, rax
    mov r8d, TAG_TITLE_CAPACITY_CHARS
    call copy_basename
    cmp eax, TAG_CONVERT_OK
    je .title_ok
    cmp eax, TAG_CONVERT_TRUNCATED     ; 文件名只作显示，允许带 NUL 的前缀
    je .title_ok                       ; 其他结果保留已终止的空标题
.title_ok:
    mov rax, [rsp+0x58]
    cmp word [rax], 0
    jne .artist_ok
    mov rcx, rax
    lea rdx, [rel s_local_file]
    call [__imp_lstrcpyW]
.artist_ok:
    mov rax, [rsp+0x60]
    cmp word [rax], 0
    jne .album_ok
    mov rcx, rax
    lea rdx, [rel s_local_import]
    call [__imp_lstrcpyW]
.album_ok:
    mov rcx, [rsp+0x28]
    call audio_format_label
    test rax, rax
    jz .fmt_ok
    mov rdx, [rsp+0x40]
    mov [rdx+24], rax
.fmt_ok:
    cmp dword [rel g_import_silent], 0
    je .explicit_continue
    mov ecx, [rsp+0x30]
    call [rel g_pBASS_StreamFree]
    jmp .done
.explicit_continue:
    call search_clear_state
    mov dword [rel g_view], 0
    call queue_sync
    call rebuild_view
    mov eax, [rsp+0x3C]
    mov [rel g_current], eax
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    mov dword [rel g_playing], 1
    call history_record_current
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
    mov dword [rel g_stream_tempo], 0
    cmp qword [rel g_pBASS_FX_TempoCreate], 0
    je .use_source_stream
    mov ecx, [rsp+0x30]
    call bass_wrap_tempo
    test eax, eax
    jnz .store_play_stream
    ; 包装失败：释放解码流后按普通流重新打开
    mov ecx, [rsp+0x30]
    call [rel g_pBASS_StreamFree]
    mov rcx, [rsp+0x28]
    call bass_open_play_stream
    test eax, eax
    jz .done
    jmp .store_play_stream
.use_source_stream:
    mov eax, [rsp+0x30]
.store_play_stream:
    mov [rel g_bass_stream], eax
    mov ecx, [rel g_current]
    call queue_add_track
    call fade_begin_track
    mov ecx, [rel g_bass_stream]
    call bass_apply_mute
    call bass_apply_speed
    call effects_apply
    mov ecx, [rel g_bass_stream]
    xor edx, edx
    call [rel g_pBASS_ChannelPlay]
    call fade_start_in
    call save_library
    call invalidate_window
    jmp .done
.stored_path_fail:
    ; 正常已在打开流前由 media_path_fits_storage 拒绝；仍检查复制结果，
    ; 防止未来调用点变更后保留无路径曲目或泄漏临时流。
    mov ecx, [rsp+0x30]
    call [rel g_pBASS_StreamFree]
    jmp .path_reject
.path_reject:
    cmp dword [rel g_import_silent], 0
    jne .done
    xor ecx, ecx
    lea rdx, [rel s_import_error]
    lea r8, [rel s_app_name]
    xor r9d, r9d
    call [__imp_MessageBoxW]
.done:
    add rsp, 0x98
    ret

parse_cmdline_import:
    sub rsp, 0x58
    call [__imp_GetCommandLineW]
    mov rcx, rax
    lea rdx, [rsp+0x40]
    call [__imp_CommandLineToArgvW]
    test rax, rax
    jz .done
    mov [rsp+0x30], rax
    mov eax, [rsp+0x40]
    cmp eax, 2
    jl .free
    je .single
    mov eax, [rel g_track_count]
    mov [rsp+0x20], eax
    mov dword [rel g_folder_depth], 0
    mov dword [rel g_import_silent], 1
    mov dword [rsp+0x24], 1
.multi_loop:
    mov eax, [rsp+0x24]
    cmp eax, [rsp+0x40]
    jge .multi_finish
    mov rcx, [rsp+0x30]
    mov rdx, [rcx+rax*8]
    test rdx, rdx
    jz .multi_next
    mov [rsp+0x28], rdx
    mov rcx, rdx
    call [__imp_GetFileAttributesW]
    cmp eax, -1
    je .multi_file
    test eax, 0x10
    jz .multi_file
    mov rcx, [rsp+0x28]
    call folder_import_recursive
    jmp .multi_next
.multi_file:
    mov rcx, [rsp+0x28]
    call import_audio_path
.multi_next:
    inc dword [rsp+0x24]
    jmp .multi_loop
.multi_finish:
    mov ecx, [rsp+0x20]
    call finish_batch_import
    jmp .free
.single:
    mov rcx, [rsp+0x30]
    mov rax, [rcx+8]
    test rax, rax
    jz .free
    mov [rsp+0x28], rax
    mov rcx, rax
    call [__imp_GetFileAttributesW]
    cmp eax, -1
    je .single_file
    test eax, 0x10
    jz .single_file
    mov rcx, [rsp+0x28]
    call folder_import_start
    jmp .free
.single_file:
    mov rcx, [rsp+0x28]
    call import_audio_path
.free:
    mov rcx, [rsp+0x30]
    call [__imp_LocalFree]
.done:
    add rsp, 0x58
    ret

mouse_wheel:
    sub rsp, 0x38
    movsx eax, r15w
    mov [rsp+0x20], eax
    mov eax, r15d
    sar eax, 16
    movsx eax, ax
    mov [rsp+0x24], eax
    mov rcx, [rel g_hwnd]
    lea rdx, [rsp+0x20]
    call [__imp_ScreenToClient]
    mov ecx, [rsp+0x20]
    call dpi_unscale_value
    mov [rsp+0x20], eax
    mov ecx, [rsp+0x24]
    call dpi_unscale_value
    mov [rsp+0x24], eax
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x24]
    cmp eax, [rel g_centerX]
    jl .done
    mov edx, [rel g_centerX]
    add edx, [rel g_centerW]
    cmp eax, edx
    jge .done
    cmp ecx, [rel g_rowStartY]
    jl .done
    cmp ecx, [rel g_playerY]
    jge .done
    mov eax, r14d
    sar eax, 16
    test eax, eax
    jz .done
    js .wheel_down
    mov eax, -3
    jmp .wheel_apply
.wheel_down:
    mov eax, 3
.wheel_apply:
    add eax, [rel g_scroll_top]
    mov ecx, [rel g_view_count]
    sub ecx, [rel g_visible_rows]
    jns .wheel_max_ok
    xor ecx, ecx
.wheel_max_ok:
    test eax, eax
    jns .wheel_min_ok
    xor eax, eax
.wheel_min_ok:
    cmp eax, ecx
    jle .wheel_store
    mov eax, ecx
.wheel_store:
    cmp eax, [rel g_scroll_top]
    je .done
    mov [rel g_scroll_top], eax
    call invalidate_rows_region
.done:
    add rsp, 0x38
    ret

bass_apply_mute:
    sub rsp, 0x28
    cmp dword [rel g_bass_ok], 0
    je .done
    test ecx, ecx
    jz .done
    cmp dword [rel g_muted], 0
    je .unmute
    xorps xmm2, xmm2
    jmp .set
.unmute:
    cvtsi2ss xmm2, dword [rel g_volume]
    divss xmm2, [rel float_hundred]
    cvtsi2ss xmm3, dword [rel g_fade_vol]
    divss xmm3, [rel float_hundred]
    mulss xmm2, xmm3
.set:
    mov edx, 2
    call [rel g_pBASS_ChannelSetAttribute]
.done:
    add rsp, 0x28
    ret

volume_set_from_x:
    ; ecx = 鼠标 x；播放条音量滑条范围固定
    sub rsp, 0x28
    mov eax, [rel g_clientW]
    sub eax, 240
    mov edx, ecx
    sub edx, eax
    test edx, edx
    jns .low_ok
    xor edx, edx
.low_ok:
    cmp edx, 88
    jle .range_ok
    mov edx, 88
.range_ok:
    mov eax, edx
    imul eax, eax, 100
    xor edx, edx
    mov ecx, 88
    div ecx
    mov [rel g_volume], eax
    mov dword [rel g_muted], 0
    mov ecx, [rel g_bass_stream]
    test ecx, ecx
    jz .redraw
    call bass_apply_mute
.redraw:
    call invalidate_volume_region
    add rsp, 0x28
    ret

toggle_mute:
    sub rsp, 0x28
    xor dword [rel g_muted], 1
    mov ecx, [rel g_bass_stream]
    test ecx, ecx
    jz .done
    call bass_apply_mute
.done:
    add rsp, 0x28
    ret

bass_apply_speed:
    sub rsp, 0x28
    cmp dword [rel g_bass_ok], 0
    je .done
    mov ecx, [rel g_bass_stream]
    test ecx, ecx
    jz .done
    cmp dword [rel g_stream_tempo], 0
    je .fallback_freq
    ; BASS_ATTRIB_TEMPO 为相对百分比：0 = 原速，+25 = 125%，音高不变
    mov eax, [rel g_speed_percent]
    sub eax, 100
    cvtsi2ss xmm2, eax
    mov edx, BASS_ATTRIB_TEMPO
    call [rel g_pBASS_ChannelSetAttribute]
    jmp .done
.fallback_freq:
    mov eax, [rel g_speed_percent]
    cvtsi2ss xmm2, eax
    mulss xmm2, dword [rel g_stream_base_freq]
    mulss xmm2, dword [rel flt_hundredth]
    mov edx, 1
    call [rel g_pBASS_ChannelSetAttribute]
.done:
    add rsp, 0x28
    ret

; 把当前播放位置应用到传入的 BASS 流句柄
bass_seek_handle_to_tenths:
    sub rsp, 0x38
    cmp dword [rel g_bass_ok], 0
    je .done
    test ecx, ecx
    jz .done
    mov [rsp+0x30], ecx
    call current_track
    mov edx, [rax+32]
    imul edx, edx, 10
    test edx, edx
    jz .done
    mov [rsp+0x34], edx
    mov ecx, [rsp+0x30]
    xor edx, edx
    call [rel g_pBASS_ChannelGetLength]
    mov r8, rax
    mov eax, [rel g_pos_tenths]
    mov r9d, eax
    mov r10d, [rsp+0x34]
    mov rax, r8
    mul r9
    mov ecx, r10d
    div rcx
    mov rdx, rax
    mov ecx, [rsp+0x30]
    xor r8d, r8d
    call [rel g_pBASS_ChannelSetPosition]
.done:
    add rsp, 0x38
    ret

; ecx=播放条点击的客户区 X
seek_preview_from_x:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    call current_track
    mov edx, [rax+32]
    imul edx, edx, 10
    test edx, edx
    jz .done
    mov [rsp+0x24], edx
    mov eax, [rel g_clientW]
    shr eax, 1
    sub eax, 210
    mov ecx, [rsp+0x20]
    sub ecx, eax
    test ecx, ecx
    jns .low_ok
    xor ecx, ecx
.low_ok:
    cmp ecx, 420
    jle .range_ok
    mov ecx, 420
.range_ok:
    mov [rsp+0x28], ecx
    mov eax, [rsp+0x24]
    mov edx, [rsp+0x28]
    imul eax, edx
    xor edx, edx
    mov ecx, 420
    div ecx
    mov [rel g_pos_tenths], eax
    call refresh_playback_display
.done:
    add rsp, 0x38
    ret

seek_relative_tenths:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    call current_track
    mov edx, [rax+32]
    imul edx, edx, 10
    mov eax, [rel g_pos_tenths]
    add eax, [rsp+0x20]
    test eax, eax
    jns .low_ok
    xor eax, eax
.low_ok:
    cmp eax, edx
    jle .high_ok
    mov eax, edx
.high_ok:
    mov [rel g_pos_tenths], eax
    mov ecx, [rel g_bass_stream]
    test ecx, ecx
    jz .done
    call bass_seek_handle_to_tenths
.done:
    call invalidate_playback_region
    add rsp, 0x38
    ret

media_stop:
    sub rsp, 0x28
    mov dword [rel g_playing], 0
    mov dword [rel g_pos_tenths], 0
    call bass_release_stream
    call invalidate_window
    add rsp, 0x28
    ret

; ============================================================
; 原子写文件：先写 .tmp 并刷盘，再原子替换目标文件
; rcx=目标路径, rdx=缓冲, r8d=字节数；成功 eax=1
; ============================================================
section .bss
g_atomic_path resb MEDIA_PATH_CAPACITY_CHARS*2
g_queue_dirty resd 1
g_queue_dirty_ticks resd 1
g_sel_brush resq 1
g_sel_pen resq 1

section .data
s_tmp_suffix:
    dw '.', 't', 'm', 'p', 0
s_save_failed:
    dw 0x4FDD, 0x5B58, 0x5931, 0x8D25, 0xFF1A, 0x65E0, 0x6CD5, 0x5199, 0x5165, 0x6570, 0x636E, 0x6587
    dw 0x4EF6, 0x3002, 0x8BF7, 0x68C0, 0x67E5, 0x78C1, 0x76D8, 0x7A7A, 0x95F4, 0x3001, 0x5199, 0x5165
    dw 0x6743, 0x9650, 0x6216, 0x6587, 0x4EF6, 0x662F, 0x5426, 0x88AB, 0x5360, 0x7528, 0x3002, 0x5F53
    dw 0x524D, 0x66F4, 0x6539, 0x5C1A, 0x672A, 0x4FDD, 0x5B58, 0x5230, 0x78C1, 0x76D8, 0x3002, 0

section .text
write_file_atomic:
    sub rsp, 0x68
    mov [rsp+0x38], rcx
    mov [rsp+0x40], rdx
    mov [rsp+0x48], r8d
    lea rcx, [rel g_atomic_path]
    mov rdx, [rsp+0x38]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_atomic_path]
    lea rdx, [rel s_tmp_suffix]
    call path_append
    test eax, eax
    jz .fail
    lea rcx, [rel g_atomic_path]
    mov edx, 0x40000000
    xor r8d, r8d
    xor r9d, r9d
    mov qword [rsp+0x20], 2
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .fail
    mov [rsp+0x50], rax
    mov rcx, rax
    mov rdx, [rsp+0x40]
    mov r8d, [rsp+0x48]
    lea r9, [rsp+0x4C]
    mov qword [rsp+0x20], 0
    call [__imp_WriteFile]
    test eax, eax
    jz .fail_close
    mov eax, [rsp+0x4C]
    cmp eax, [rsp+0x48]
    jne .fail_close
    mov rcx, [rsp+0x50]
    call [__imp_FlushFileBuffers]
    test eax, eax
    jz .fail_close
    mov rcx, [rsp+0x50]
    call [__imp_CloseHandle]
    mov qword [rsp+0x50], 0
    mov dword [rsp+0x58], 3
.retry_move:
    lea rcx, [rel g_atomic_path]
    mov rdx, [rsp+0x38]
    mov r8d, 9
    call [__imp_MoveFileExW]
    test eax, eax
    jnz .move_ok
    dec dword [rsp+0x58]
    jz .fail_del
    mov ecx, 30
    call [__imp_Sleep]
    jmp .retry_move
.move_ok:
    mov eax, 1
    add rsp, 0x68
    ret
.fail_close:
    mov rcx, [rsp+0x50]
    call [__imp_CloseHandle]
.fail_del:
    lea rcx, [rel g_atomic_path]
    call [__imp_DeleteFileW]
.fail:
    xor eax, eax
    add rsp, 0x68
    ret

; 保存失败的交互提示。仅在调用者已判定 write_file_atomic 失败时调用，
; 保留失败返回约定 eax=0；不修改底层原子写算法或其它全局状态。
notify_save_failure:
    sub rsp, 0x28
    xor ecx, ecx
    lea rdx, [rel s_save_failed]
    lea r8, [rel s_app_name]
    mov r9d, 0x30
    call [__imp_MessageBoxW]
    xor eax, eax
    add rsp, 0x28
    ret
