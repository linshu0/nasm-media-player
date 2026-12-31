; ============================================================
; ：热键配置 I/O、捕获与注册事务
; Win32 调用仅限用户实际重绑时执行；文件加载不创建窗口。
; ============================================================
global g_hotkey_cfg, g_hotkey_candidate, g_hotkey_file_state
global g_hotkey_capture_active, g_hotkey_capture_index, g_hotkey_ui_error
global g_media_hotkeys_ok
global g_hotkey_register_fail_code, g_hotkey_occupied_by_other
global hotkey_config_defaults, hotkey_config_set, hotkey_config_capture
global hotkey_config_encode, hotkey_config_decode, hotkey_transaction_decision
global hotkey_config_load, hotkey_format_binding
global hotkey_capture_begin, hotkey_capture_handle_window_key
global hotkey_register_set, media_hotkeys_init, media_hotkeys_status_text
global media_hotkeys_shutdown, media_hotkeys_apply_candidate

section .bss
g_hotkey_cfg            resd 8
g_hotkey_candidate      resd 8
g_hotkey_backup         resd 8
g_hotkey_file_buf       resb HOTKEY_FILE_SIZE+1
g_hotkey_status_buf     resw 512
g_hotkey_path           resb MEDIA_PATH_CAPACITY_CHARS*2
g_hotkey_file_state     resd 1
g_hotkey_loaded         resd 1
g_hotkey_capture_active resd 1
g_hotkey_capture_index  resd 1
g_hotkey_ui_error       resd 1
g_media_hotkeys_ok      resd 1
; O6：最近一次 RegisterHotKey 失败的 Win32 错误码（0=本轮注册集成功或未尝试），
; 以及启动注册因“键已被占用”失败时置 1 的诊断位。全局键为系统级独占：
; 多实例并存时仅首个成功注册的实例拥有媒体键，其余实例保持未接管并走
; WM_APPCOMMAND 11..14 回退，不重试抢占。
g_hotkey_register_fail_code resd 1
g_hotkey_occupied_by_other  resd 1

section .data
s_hotkeys_file:
    dw 0x0068, 0x006F, 0x0074, 0x006B, 0x0065, 0x0079, 0x0073, 0x002E, 0x0064, 0x0061, 0x0074, 0x0000
s_hk_rebind:
    dw 0x91CD, 0x8BBE, 0x5FEB, 0x6377, 0x952E, 0x0000
s_hk_action_prev:
    dw 0x4E0A, 0x4E00, 0x66F2, 0xFF1A, 0x0000
s_hk_action_play:
    dw 0x64AD, 0x653E, 0x0020, 0x002F, 0x0020, 0x6682, 0x505C, 0xFF1A, 0x0000
s_hk_action_next:
    dw 0x4E0B, 0x4E00, 0x66F2, 0xFF1A, 0x0000
s_hk_action_stop:
    dw 0x505C, 0x6B62, 0xFF1A, 0x0000
s_hk_action_names:
    dq s_hk_action_prev, s_hk_action_play, s_hk_action_next, s_hk_action_stop
s_hk_sep:
    dw 0xFF1B, 0x0000
s_hk_prompt_fmt:
    dw 0x6B63, 0x5728, 0x8BBE, 0x7F6E, 0x0020, 0x0025, 0x0073, 0x0020, 0x8BF7, 0x6309, 0x4E0B, 0x65B0
    dw 0x952E, 0xFF08, 0x0045, 0x0073, 0x0063, 0x0020, 0x53D6, 0x6D88, 0xFF09, 0x0000
s_hk_err_invalid:
    dw 0x8BE5, 0x952E, 0x4E0D, 0x53EF, 0x7528, 0xFF0C, 0x8BF7, 0x6309, 0x5176, 0x4ED6, 0x952E, 0xFF08
    dw 0x0045, 0x0073, 0x0063, 0x0020, 0x53D6, 0x6D88, 0xFF09, 0x0000
s_hk_err_duplicate:
    dw 0x8BE5, 0x7EC4, 0x5408, 0x5DF2, 0x7528, 0x4E8E, 0x5176, 0x4ED6, 0x52A8, 0x4F5C, 0xFF0C, 0x8BF7
    dw 0x6362, 0x4E00, 0x4E2A, 0x7EC4, 0x5408, 0xFF08, 0x0045, 0x0073, 0x0063, 0x0020, 0x53D6, 0x6D88
    dw 0xFF09, 0x0000
s_hk_err_register:
    dw 0x7CFB, 0x7EDF, 0x51B2, 0x7A81, 0xFF1A, 0x65B0, 0x7ED1, 0x5B9A, 0x672A, 0x542F, 0x7528, 0xFF0C
    dw 0x5DF2, 0x6062, 0x590D, 0x539F, 0x5FEB, 0x6377, 0x952E, 0x0000
s_hk_err_register_occupied:
    dw 0x5168, 0x5C40, 0x5A92, 0x4F53, 0x952E, 0x5DF2, 0x88AB, 0x5176, 0x5B83, 0x7A0B, 0x5E8F, 0x6216, 0x53E6, 0x4E00, 0x5B9E, 0x4F8B, 0x5360, 0x7528, 0xFF0C
    dw 0x672C, 0x7A97, 0x53E3, 0x6539, 0x7528, 0x7CFB, 0x7EDF, 0x5A92, 0x4F53, 0x952E, 0x6D88, 0x606F, 0x3002, 0x0000
s_hk_err_save:
    dw 0x4FDD, 0x5B58, 0x5931, 0x8D25, 0xFF1A, 0x5DF2, 0x6062, 0x590D, 0x539F, 0x5FEB, 0x6377, 0x952E
    dw 0x548C, 0x539F, 0x914D, 0x7F6E, 0x0000
s_hk_err_file:
    dw 0x0068, 0x006F, 0x0074, 0x006B, 0x0065, 0x0079, 0x0073, 0x002E, 0x0064, 0x0061, 0x0074, 0x0020
    dw 0x635F, 0x574F, 0x6216, 0x7248, 0x672C, 0x4E0D, 0x53D7, 0x652F, 0x6301, 0xFF1B, 0x5DF2, 0x4F7F
    dw 0x7528, 0x9ED8, 0x8BA4, 0x952E, 0x4E14, 0x4E0D, 0x4F1A, 0x8986, 0x76D6, 0x8BE5, 0x6587, 0x4EF6
    dw 0x0000
s_hk_mod_ctrl:
    dw 0x0043, 0x0074, 0x0072, 0x006C, 0x002B, 0x0000
s_hk_mod_alt:
    dw 0x0041, 0x006C, 0x0074, 0x002B, 0x0000
s_hk_mod_shift:
    dw 0x0053, 0x0068, 0x0069, 0x0066, 0x0074, 0x002B, 0x0000
s_hk_mod_win:
    dw 0x0057, 0x0069, 0x006E, 0x002B, 0x0000
s_hk_vk_fmt:
    dw 0x0056, 0x004B, 0x0020, 0x0030, 0x0078, 0x0025, 0x0030, 0x0032, 0x0058, 0x0000
s_hk_enabled_prefix:
    dw 0x5DF2, 0x5F00, 0x542F, 0xFF1A, 0x0000

section .text

hotkey_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_hotkey_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .done
    lea rcx, [rel g_hotkey_path]
    lea rdx, [rel s_hotkeys_file]
    call path_append
.done:
    add rsp, 0x28
    ret

; 启动加载独立 hotkeys.dat。缺失/坏文件/未来版本均保留内存默认值；后两者封锁覆盖。
hotkey_config_load:
    sub rsp, 0x48
    lea rcx, [rel g_hotkey_cfg]
    call hotkey_config_defaults
    mov dword [rel g_hotkey_file_state], 0
    mov dword [rel g_hotkey_ui_error], 0
    mov dword [rel g_hotkey_loaded], 1
    call hotkey_build_path
    test eax, eax
    jz .reject_file
    lea rcx, [rel g_hotkey_path]
    mov edx, 0x80000000
    mov r8d, 1
    xor r9d, r9d
    mov qword [rsp+0x20], 3
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    cmp rax, -1
    jne .opened
    call [__imp_GetLastError]
    cmp eax, 2
    je .done
    jmp .reject_file
.opened:
    mov [rsp+0x38], rax
    mov dword [rsp+0x40], 0
    mov rcx, rax
    lea rdx, [rel g_hotkey_file_buf]
    mov r8d, HOTKEY_FILE_SIZE+1
    lea r9, [rsp+0x40]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .read_reject
    mov edx, [rsp+0x40]
    lea rcx, [rel g_hotkey_file_buf]
    lea r8, [rel g_hotkey_cfg]
    call hotkey_config_decode
    mov [rsp+0x44], eax
    mov rcx, [rsp+0x38]
    call [__imp_CloseHandle]
    cmp dword [rsp+0x44], HOTKEY_DECODE_OK
    jne .reject_file
    mov dword [rel g_hotkey_file_state], 1
    jmp .done
.read_reject:
    mov rcx, [rsp+0x38]
    call [__imp_CloseHandle]
.reject_file:
    mov dword [rel g_hotkey_file_state], 2
    mov dword [rel g_hotkey_ui_error], 5
.done:
    add rsp, 0x48
    ret

hotkey_save_candidate:
    sub rsp, 0x38
    cmp dword [rel g_hotkey_file_state], 2
    je .no
    lea rcx, [rel g_hotkey_candidate]
    lea rdx, [rel g_hotkey_file_buf]
    call hotkey_config_encode
    call hotkey_build_path
    test eax, eax
    jz .no
    lea rcx, [rel g_hotkey_path]
    lea rdx, [rel g_hotkey_file_buf]
    mov r8d, HOTKEY_FILE_SIZE
    call write_file_atomic
    test eax, eax
    jz .no
    mov dword [rel g_hotkey_file_state], 1
    mov eax, 1
    jmp .done
.no:
    xor eax, eax
.done:
    add rsp, 0x38
    ret

; rcx=配置；按动作索引 1..4 注册。任一失败时撤销本集已成功的全部键。
hotkey_register_set:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    mov dword [rsp+0x28], 0
.register_loop:
    mov eax, [rsp+0x28]
    cmp eax, HOTKEY_COUNT
    jge .ok
    mov r8, [rsp+0x20]
    mov ecx, eax
    shl ecx, 3
    add r8, rcx
    mov rcx, [rel g_hwnd]
    lea edx, [rax+1]
    mov r9d, [r8]
    mov r8d, [r8+4]
    call [__imp_RegisterHotKey]
    test eax, eax
    jz .rollback
    inc dword [rsp+0x28]
    jmp .register_loop
.rollback:
    ; 先取错误码再回滚：UnregisterHotKey 可能改写 last-error。
    call [__imp_GetLastError]
    mov [rel g_hotkey_register_fail_code], eax
.rollback_loop:
    cmp dword [rsp+0x28], 0
    je .no
    dec dword [rsp+0x28]
    mov rcx, [rel g_hwnd]
    mov edx, [rsp+0x28]
    inc edx
    call [__imp_UnregisterHotKey]
    jmp .rollback_loop
.ok:
    mov dword [rel g_hotkey_register_fail_code], 0
    mov eax, 1
    jmp .done
.no:
    xor eax, eax
.done:
    add rsp, 0x38
    ret

; rcx=配置；edx=要注销的连续项数。
hotkey_unregister_records:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    mov [rsp+0x28], edx
.loop:
    cmp dword [rsp+0x28], 0
    je .done
    dec dword [rsp+0x28]
    mov rcx, [rel g_hwnd]
    mov edx, [rsp+0x28]
    inc edx
    call [__imp_UnregisterHotKey]
    jmp .loop
.done:
    add rsp, 0x38
    ret

media_hotkeys_shutdown:
    sub rsp, 0x28
    cmp dword [rel g_media_hotkeys_ok], 0
    je .done
    lea rcx, [rel g_hotkey_cfg]
    mov edx, HOTKEY_COUNT
    call hotkey_unregister_records
    mov dword [rel g_media_hotkeys_ok], 0
.done:
    add rsp, 0x28
    ret

media_hotkeys_init:
    sub rsp, 0x28
    cmp dword [rel g_hotkey_loaded], 0
    jne .loaded
    call hotkey_config_load
.loaded:
    cmp dword [rel g_settings_hotkeys], 0
    je .disabled
    lea rcx, [rel g_hotkey_cfg]
    call hotkey_register_set
    test eax, eax
    jz .failed
    mov dword [rel g_media_hotkeys_ok], 1
    mov dword [rel g_hotkey_occupied_by_other], 0
    cmp dword [rel g_hotkey_ui_error], 1
    jne .done
    mov dword [rel g_hotkey_ui_error], 0
    jmp .done
.failed:
    mov dword [rel g_media_hotkeys_ok], 0
    ; O6：ERROR_HOTKEY_ALREADY_REGISTERED(1409) 表示该全局键已被其它程序或
    ; 本播放器另一实例占用。此时不接管全局键，状态行给出占用说明；媒体键
    ; 消息仍由既有 WM_APPCOMMAND 11..14 回退处理。其它失败保持原“注册失败”。
    cmp dword [rel g_hotkey_register_fail_code], 1409
    jne .failed_other
    mov dword [rel g_hotkey_occupied_by_other], 1
    mov dword [rel g_hotkey_ui_error], 6
    jmp .done
.failed_other:
    mov dword [rel g_hotkey_occupied_by_other], 0
    mov dword [rel g_hotkey_ui_error], 1
    jmp .done
.disabled:
    mov dword [rel g_media_hotkeys_ok], 0
    mov dword [rel g_hotkey_occupied_by_other], 0
.done:
    add rsp, 0x28
    ret

; 逐动作捕获。Esc 取消；纯修饰键等待主键；重复/非法保留步骤并给明确反馈。
hotkey_capture_begin:
    cmp dword [rel g_hotkey_file_state], 2
    jne .start
    mov dword [rel g_hotkey_ui_error], 5
    ret
.start:
    sub rsp, 0x28
    lea r8, [rel g_hotkey_candidate]
    lea rdx, [rel g_hotkey_cfg]
    mov eax, 0
.copy:
    mov ecx, [rdx+rax*4]
    mov [r8+rax*4], ecx
    inc eax
    cmp eax, 8
    jl .copy
    mov dword [rel g_hotkey_capture_active], 1
    mov dword [rel g_hotkey_capture_index], 0
    mov dword [rel g_hotkey_ui_error], 0
    add rsp, 0x28
    ret

; ecx=vk，edx=WM_KEYDOWN lParam；返回 1 表示设置页已吞下该键。
hotkey_capture_handle_window_key:
    sub rsp, 0x48
    cmp dword [rel g_hotkey_capture_active], 0
    je .not_handled
    test edx, 0x40000000
    jnz .handled
    cmp ecx, VK_ESCAPE
    jne .collect
    mov dword [rel g_hotkey_capture_active], 0
    mov dword [rel g_hotkey_ui_error], 0
    jmp .handled
.collect:
    mov [rsp+0x20], ecx
    ; 修饰键自己的 WM_KEYDOWN 先忽略，按下组合中的主键时再读取全套状态。
    cmp ecx, 0x10
    je .handled
    cmp ecx, 0x11
    je .handled
    cmp ecx, 0x12
    je .handled
    cmp ecx, 0x5B
    je .handled
    cmp ecx, 0x5C
    je .handled
    cmp ecx, 0xA0
    jb .mods
    cmp ecx, 0xA5
    jbe .handled
.mods:
    mov dword [rsp+0x24], 0
    mov ecx, VK_CONTROL
    call [__imp_GetKeyState]
    test eax, 0x8000
    jz .mod_alt
    or dword [rsp+0x24], HOTKEY_MOD_CONTROL
.mod_alt:
    mov ecx, VK_MENU
    call [__imp_GetKeyState]
    test eax, 0x8000
    jz .mod_shift
    or dword [rsp+0x24], HOTKEY_MOD_ALT
.mod_shift:
    mov ecx, VK_SHIFT
    call [__imp_GetKeyState]
    test eax, 0x8000
    jz .mod_win
    or dword [rsp+0x24], HOTKEY_MOD_SHIFT
.mod_win:
    mov ecx, 0x5B
    call [__imp_GetKeyState]
    test eax, 0x8000
    jnz .win_on
    mov ecx, 0x5C
    call [__imp_GetKeyState]
    test eax, 0x8000
    jz .set_key
.win_on:
    or dword [rsp+0x24], HOTKEY_MOD_WIN
.set_key:
    lea rcx, [rel g_hotkey_candidate]
    mov edx, [rel g_hotkey_capture_index]
    mov r8d, [rsp+0x20]
    mov r9d, [rsp+0x24]
    call hotkey_config_capture
    test eax, eax
    jz .accepted
    cmp eax, HOTKEY_SET_DUPLICATE
    je .duplicate
    mov dword [rel g_hotkey_ui_error], 3
    jmp .handled
.duplicate:
    mov dword [rel g_hotkey_ui_error], 4
    jmp .handled
.accepted:
    mov dword [rel g_hotkey_ui_error], 0
    inc dword [rel g_hotkey_capture_index]
    cmp dword [rel g_hotkey_capture_index], HOTKEY_COUNT
    jl .handled
    mov dword [rel g_hotkey_capture_active], 0
    call media_hotkeys_apply_candidate
    jmp .handled
.not_handled:
    xor eax, eax
    jmp .done
.handled:
    mov eax, 1
.done:
    add rsp, 0x48
    ret

; 注册新集合并原子保存；失败按纯事务决策恢复旧配置及旧注册。
media_hotkeys_apply_candidate:
    sub rsp, 0x48
    cmp dword [rel g_hotkey_file_state], 2
    jne .file_ok
    mov dword [rel g_hotkey_ui_error], 5
    jmp .fail
.file_ok:
    mov eax, 0
.backup_loop:
    lea rcx, [rel g_hotkey_cfg]
    mov edx, [rcx+rax*4]
    lea r8, [rel g_hotkey_backup]
    mov [r8+rax*4], edx
    inc eax
    cmp eax, 8
    jl .backup_loop
    cmp dword [rel g_settings_hotkeys], 0
    jne .enabled
    call hotkey_save_candidate
    test eax, eax
    jz .save_failed
    jmp .commit
.enabled:
    mov eax, [rel g_media_hotkeys_ok]
    mov [rsp+0x20], eax
    test eax, eax
    jz .old_not_registered
    call media_hotkeys_shutdown
.old_not_registered:
    lea rcx, [rel g_hotkey_candidate]
    call hotkey_register_set
    mov [rsp+0x24], eax
    mov dword [rsp+0x28], 0
    test eax, eax
    jz .decision
    call hotkey_save_candidate
    mov [rsp+0x28], eax
.decision:
    mov ecx, [rsp+0x24]
    mov edx, [rsp+0x28]
    mov r8d, [rsp+0x20]
    call hotkey_transaction_decision
    test eax, eax
    jz .commit_enabled
    cmp dword [rsp+0x24], 0
    je .registration_rolled_back
    lea rcx, [rel g_hotkey_candidate]
    mov edx, HOTKEY_COUNT
    call hotkey_unregister_records
.registration_rolled_back:
    cmp dword [rsp+0x20], 0
    je .restore_unregistered
    lea rcx, [rel g_hotkey_cfg]
    call hotkey_register_set
    mov [rel g_media_hotkeys_ok], eax
    jmp .rollback_error
.restore_unregistered:
    mov dword [rel g_media_hotkeys_ok], 0
.rollback_error:
    cmp dword [rsp+0x24], 0
    je .register_failed
    mov dword [rel g_hotkey_ui_error], 2
    jmp .restore_config
.register_failed:
    mov dword [rel g_hotkey_ui_error], 1
.restore_config:
    mov eax, 0
.restore_loop:
    lea rcx, [rel g_hotkey_backup]
    mov edx, [rcx+rax*4]
    lea r8, [rel g_hotkey_cfg]
    mov [r8+rax*4], edx
    inc eax
    cmp eax, 8
    jl .restore_loop
    jmp .fail
.save_failed:
    mov dword [rel g_hotkey_ui_error], 2
    jmp .fail
.commit_enabled:
    mov dword [rel g_media_hotkeys_ok], 1
.commit:
    lea rcx, [rel g_hotkey_cfg]
    lea rdx, [rel g_hotkey_candidate]
    xor r8d, r8d
    call hotkey_config_commit_result
    mov dword [rel g_hotkey_ui_error], 0
    mov eax, 1
    jmp .done
.fail:
    xor eax, eax
.done:
    add rsp, 0x48
    ret

; 将一条绑定格式化到 r8 指向的 UTF-16 缓冲，显示实际 modifiers 与 VK。
hotkey_format_binding:
    sub rsp, 0x48
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    mov [rsp+0x28], r8
    mov word [r8], 0
    test edx, HOTKEY_MOD_CONTROL
    jz .alt
    mov rcx, [rsp+0x28]
    lea rdx, [rel s_hk_mod_ctrl]
    call [__imp_lstrcatW]
.alt:
    test dword [rsp+0x24], HOTKEY_MOD_ALT
    jz .shift
    mov rcx, [rsp+0x28]
    lea rdx, [rel s_hk_mod_alt]
    call [__imp_lstrcatW]
.shift:
    test dword [rsp+0x24], HOTKEY_MOD_SHIFT
    jz .win
    mov rcx, [rsp+0x28]
    lea rdx, [rel s_hk_mod_shift]
    call [__imp_lstrcatW]
.win:
    test dword [rsp+0x24], HOTKEY_MOD_WIN
    jz .vk
    mov rcx, [rsp+0x28]
    lea rdx, [rel s_hk_mod_win]
    call [__imp_lstrcatW]
.vk:
    mov rcx, [rsp+0x28]
    call [__imp_lstrlenW]
    mov rcx, [rsp+0x28]
    lea rcx, [rcx+rax*2]
    lea rdx, [rel s_hk_vk_fmt]
    mov r8d, [rsp+0x20]
    xor eax, eax
    call [__imp_wsprintfW]
    add rsp, 0x48
    ret

; 返回当前设置行文本。正常开启态每次按内存配置重建，立即显示实际绑定。
media_hotkeys_status_text:
    sub rsp, 0x38
    cmp dword [rel g_hotkey_capture_active], 0
    je .normal
    cmp dword [rel g_hotkey_ui_error], 3
    je .invalid
    cmp dword [rel g_hotkey_ui_error], 4
    je .duplicate
    mov eax, [rel g_hotkey_capture_index]
    lea rdx, [rel s_hk_action_names]
    mov r8, [rdx+rax*8]
    lea rcx, [rel g_hotkey_status_buf]
    lea rdx, [rel s_hk_prompt_fmt]
    xor eax, eax
    call [__imp_wsprintfW]
    lea rax, [rel g_hotkey_status_buf]
    jmp .done
.invalid:
    lea rax, [rel s_hk_err_invalid]
    jmp .done
.duplicate:
    lea rax, [rel s_hk_err_duplicate]
    jmp .done
.normal:
    cmp dword [rel g_hotkey_ui_error], 5
    je .file_error
    cmp dword [rel g_hotkey_ui_error], 2
    je .save_error
    cmp dword [rel g_hotkey_ui_error], 6
    je .register_occupied
    cmp dword [rel g_settings_hotkeys], 0
    je .disabled
    cmp dword [rel g_hotkey_ui_error], 1
    je .register_error
    cmp dword [rel g_media_hotkeys_ok], 0
    je .conflict
    ; Stability hotfix: do not rebuild a compound status string during paint.
    ; Use an immutable NUL-terminated label; the actual bindings remain
    ; editable and persisted by hotkey_runtime, and the help identifies that
    ; the settings capture UI is authoritative for a custom combination.
    lea rax, [rel s_set_hotkeys_desc_enabled]
    jmp .done
.file_error:
    lea rax, [rel s_hk_err_file]
    jmp .done
.save_error:
    lea rax, [rel s_hk_err_save]
    jmp .done
.register_error:
    lea rax, [rel s_hk_err_register]
    jmp .done
.register_occupied:
    lea rax, [rel s_hk_err_register_occupied]
    jmp .done
.disabled:
    lea rax, [rel s_set_hotkeys_desc_disabled]
    jmp .done
.conflict:
    lea rax, [rel s_set_hotkeys_desc_conflict]
.done:
    add rsp, 0x38
    ret
