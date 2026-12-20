; V24-02..05 isolated probe. Calls production helpers/wrappers from a copied
; product object; never creates a window, tray icon, menu, or BASS stream.
bits 64
default rel

extern __imp_ExitProcess
extern drag_query_result_valid, dpi_value_valid, tray_cursor_ok
extern bass_apply_playing, bass_start_current, timer_desired_interval
extern g_playing, g_pos_tenths, g_bass_ok, g_bass_stream
extern g_fade_active, g_fade_enabled, g_fade_vol, g_fade_target
extern g_fade_pause_pending, g_muted, g_volume
extern g_timer_interval, g_timer_elapsed, g_timer_shutdown, g_hwnd
extern g_queue_dirty, g_desktop_lyrics_enabled, g_smtc_inited
extern g_pBASS_ChannelPlay, g_pBASS_ChannelSetAttribute, g_pBASS_StreamFree

global v24_probe_entry

section .bss
path_buf:       resw 8
fail_count:     resd 1
play_calls:     resd 1
free_calls:     resd 1

section .data
path_abc:       dw 'A','B','C',0
path_no_nul:    dw 'A','B','C','X',0
path_embedded:  dw 'A',0,'C',0

section .text
stub_play_ok:
    inc dword [rel play_calls]
    mov eax, 1
    ret

stub_play_fail:
    inc dword [rel play_calls]
    xor eax, eax
    ret

stub_stream_free:
    inc dword [rel free_calls]
    mov eax, 1
    ret

stub_set_attribute:
    mov eax, 1
    ret

%macro EXPECT_EAX 1
    cmp eax, %1
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_DWORD 2
    cmp dword [rel %1], %2
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

v24_probe_entry:
    sub rsp, 0x28
    mov dword [rel fail_count], 0

    ; DragQueryFileW result contract: only a complete, uniquely terminated path.
    mov ecx, 3
    lea rdx, [rel path_abc]
    mov r8d, 4
    call drag_query_result_valid
    EXPECT_EAX 1
    xor ecx, ecx
    lea rdx, [rel path_abc]
    mov r8d, 4
    call drag_query_result_valid
    EXPECT_EAX 0
    mov ecx, 3
    lea rdx, [rel path_abc]
    mov r8d, 3
    call drag_query_result_valid
    EXPECT_EAX 0
    mov ecx, 3
    lea rdx, [rel path_no_nul]
    mov r8d, 5
    call drag_query_result_valid
    EXPECT_EAX 0
    mov ecx, 3
    lea rdx, [rel path_embedded]
    mov r8d, 4
    call drag_query_result_valid
    EXPECT_EAX 0
    mov ecx, -1
    lea rdx, [rel path_abc]
    mov r8d, 4
    call drag_query_result_valid
    EXPECT_EAX 0

    ; DPI validity boundaries used by both GetDpiForSystem and GDI fallback.
    mov ecx, 47
    call dpi_value_valid
    EXPECT_EAX 0
    mov ecx, 48
    call dpi_value_valid
    EXPECT_EAX 1
    mov ecx, 480
    call dpi_value_valid
    EXPECT_EAX 1
    mov ecx, 481
    call dpi_value_valid
    EXPECT_EAX 0
    xor ecx, ecx
    call dpi_value_valid
    EXPECT_EAX 0

    ; GetCursorPos BOOL normalization; zero must select the menu cleanup path.
    xor ecx, ecx
    call tray_cursor_ok
    EXPECT_EAX 0
    mov ecx, 1
    call tray_cursor_ok
    EXPECT_EAX 1
    mov ecx, -1
    call tray_cursor_ok
    EXPECT_EAX 1

    ; Missing BASS: a pending play request is rolled back, fade/stream are
    ; released, position is retained, and the owner Timer is synchronously off.
    mov dword [rel g_bass_ok], 0
    mov dword [rel g_playing], 1
    mov dword [rel g_pos_tenths], 37
    mov dword [rel g_bass_stream], 123
    mov dword [rel g_fade_active], 1
    mov dword [rel g_timer_interval], 200
    mov dword [rel g_timer_elapsed], 80
    mov qword [rel g_hwnd], 0
    mov dword [rel g_timer_shutdown], 0
    mov dword [rel g_queue_dirty], 0
    mov dword [rel g_desktop_lyrics_enabled], 0
    mov dword [rel g_smtc_inited], 0
    mov dword [rel free_calls], 0
    call bass_apply_playing
    EXPECT_EAX 0
    EXPECT_DWORD g_playing, 0
    EXPECT_DWORD g_pos_tenths, 37
    EXPECT_DWORD g_bass_stream, 0
    EXPECT_DWORD g_fade_active, 0
    EXPECT_DWORD g_timer_interval, 0
    EXPECT_DWORD g_timer_elapsed, 0
    EXPECT_DWORD free_calls, 0

    mov qword [rel g_hwnd], 1
    call timer_desired_interval
    EXPECT_EAX 0
    mov qword [rel g_hwnd], 0

    ; Direct start helper has the same backend-missing rollback contract.
    mov dword [rel g_bass_ok], 0
    mov dword [rel g_playing], 1
    mov dword [rel g_pos_tenths], 22
    mov dword [rel g_timer_interval], 200
    call bass_start_current
    EXPECT_EAX 0
    EXPECT_DWORD g_playing, 0
    EXPECT_DWORD g_pos_tenths, 22
    EXPECT_DWORD g_timer_interval, 0

    ; Normal BASS path with an injected successful ChannelPlay stays playing.
    mov dword [rel g_bass_ok], 1
    mov dword [rel g_playing], 1
    mov dword [rel g_bass_stream], 55
    mov dword [rel g_fade_enabled], 0
    mov dword [rel g_volume], 100
    mov dword [rel g_muted], 0
    mov dword [rel play_calls], 0
    mov dword [rel free_calls], 0
    lea rax, [rel stub_play_ok]
    mov [rel g_pBASS_ChannelPlay], rax
    lea rax, [rel stub_set_attribute]
    mov [rel g_pBASS_ChannelSetAttribute], rax
    lea rax, [rel stub_stream_free]
    mov [rel g_pBASS_StreamFree], rax
    call bass_apply_playing
    EXPECT_EAX 1
    EXPECT_DWORD g_playing, 1
    EXPECT_DWORD g_bass_stream, 55
    EXPECT_DWORD play_calls, 1
    EXPECT_DWORD free_calls, 0

    ; BASS existing but ChannelPlay rejects: release the stream and roll back.
    mov dword [rel g_playing], 1
    mov dword [rel g_bass_stream], 77
    mov dword [rel g_fade_active], 1
    mov dword [rel g_timer_interval], 200
    mov dword [rel play_calls], 0
    mov dword [rel free_calls], 0
    lea rax, [rel stub_play_fail]
    mov [rel g_pBASS_ChannelPlay], rax
    call bass_apply_playing
    EXPECT_EAX 0
    EXPECT_DWORD g_playing, 0
    EXPECT_DWORD g_bass_stream, 0
    EXPECT_DWORD g_fade_active, 0
    EXPECT_DWORD g_timer_interval, 0
    EXPECT_DWORD play_calls, 1
    EXPECT_DWORD free_calls, 1

    mov ecx, [rel fail_count]
    call [rel __imp_ExitProcess]
    add rsp, 0x28
    int3
