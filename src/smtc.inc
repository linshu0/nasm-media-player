; ============================================================
; SMTC / 系统媒体会话（WinRT interop）
; ============================================================
section .bss
g_smtc_controls           resq 1
g_smtc_inited             resd 1
g_smtc_ro_inited          resd 1
g_smtc_buttons_registered resd 1
g_smtc_token              resq 1
g_smtc_sig_track          resd 1
g_smtc_sig_title          resq 1
g_smtc_sig_artist         resq 1
g_smtc_sig_album          resq 1
g_smtc_last_playing       resd 1
g_smtc_last_button        resd 1
g_smtc_button_count       resd 1

section .data
smtc_iid_unknown:        dq 0x0000000000000000, 0x46000000000000C0
smtc_iid_iactivation:    dq 0x0000000000000035, 0x46000000000000C0
smtc_iid_interop:        dq 0x4A1FC911DDB0472D, 0x5A5FA9713DDCD986
smtc_iid_controls:       dq 0x42A6174299FA3FF4, 0xEC65F9417D082E90
smtc_iid_music2:         dq 0x44B997D300368462, 0x18AFEFFC8A000FB0
smtc_iid_agile:          dq 0x49E0E9CC94EA2B94, 0x905B8FCA64EEFFC0
smtc_iid_delegate:       dq 0x5BAE7B230557E996, 0xA44311670DEA81AA

smtc_empty:
    dw 0
smtc_handler_vtbl:
    dq smtc_handler_query
    dq smtc_handler_addref
    dq smtc_handler_release
    dq smtc_handler_invoke
smtc_handler_obj:
    dq smtc_handler_vtbl
    dq 1

section .text

smtc_handler_query:
    ; rcx=this, rdx=riid, r8=ppv
    mov qword [r8], 0
    mov rax, [rdx]
    cmp rax, [rel smtc_iid_unknown]
    jne .check_agile
    mov rax, [rdx+8]
    cmp rax, [rel smtc_iid_unknown+8]
    je .ok
.check_agile:
    mov rax, [rdx]
    cmp rax, [rel smtc_iid_agile]
    jne .check_delegate
    mov rax, [rdx+8]
    cmp rax, [rel smtc_iid_agile+8]
    je .ok
.check_delegate:
    mov rax, [rdx]
    cmp rax, [rel smtc_iid_delegate]
    jne .no
    mov rax, [rdx+8]
    cmp rax, [rel smtc_iid_delegate+8]
    jne .no
.ok:
    lock inc qword [rcx+8]
    mov [r8], rcx
    xor eax, eax
    ret
.no:
    mov eax, 0x80004002
    ret

smtc_handler_addref:
    lock inc qword [rcx+8]
    mov rax, [rcx+8]
    ret

smtc_handler_release:
    lock dec qword [rcx+8]
    mov rax, [rcx+8]
    ret

smtc_handler_invoke:
    ; rcx=this, rdx=sender, r8=args
    sub rsp, 0x38
    test r8, r8
    jz .done
    mov rax, [r8]
    test rax, rax
    jz .done
    mov rcx, r8
    lea rdx, [rsp+0x28]
    call qword [rax+0x30]
    test eax, eax
    js .done
    mov r8d, [rsp+0x28]
    mov eax, r8d
    mov [rel g_smtc_last_button], eax
    inc dword [rel g_smtc_button_count]
    mov rcx, [rel g_hwnd]
    mov edx, WM_SMTC_BUTTON
    xor r9d, r9d
    call [__imp_PostMessageW]
.done:
    xor eax, eax
    add rsp, 0x38
    ret

smtc_put_string:
    ; rcx=interface, edx=vtable slot, r8=UTF-16 string (0 => empty)
    sub rsp, 0x78
    mov [rsp+0x40], rcx
    mov [rsp+0x48], edx
    mov [rsp+0x50], r8
    test r8, r8
    jnz .have_string
    lea rax, [rel smtc_empty]
    mov [rsp+0x50], rax
.have_string:
    mov rcx, [rsp+0x50]
    call [__imp_lstrlenW]
    mov [rsp+0x58], eax
    mov qword [rsp+0x60], 0
    mov rcx, [rsp+0x50]
    mov edx, [rsp+0x58]
    lea r8, [rsp+0x60]
    call [__imp_WindowsCreateString]
    test eax, eax
    js .done
    mov rcx, [rsp+0x40]
    mov rax, [rcx]
    mov edx, [rsp+0x48]
    mov rdx, [rax+rdx*8]
    mov [rsp+0x68], rdx
    mov rcx, [rsp+0x40]
    mov rdx, [rsp+0x60]
    call qword [rsp+0x68]
    mov [rsp+0x70], eax
    mov rcx, [rsp+0x60]
    call [__imp_WindowsDeleteString]
    mov eax, [rsp+0x70]
.done:
    add rsp, 0x78
    ret

smtc_update_status:
    sub rsp, 0x28
    mov rcx, [rel g_smtc_controls]
    test rcx, rcx
    jz .done
    mov eax, [rel g_playing]
    mov edx, 4
    test eax, eax
    jz .set
    mov edx, 3
.set:
    mov rax, [rcx]
    call qword [rax+0x38]
    mov eax, [rel g_playing]
    mov [rel g_smtc_last_playing], eax
.done:
    add rsp, 0x28
    ret

smtc_update_metadata:
    sub rsp, 0x88
    cmp qword [rel g_smtc_controls], 0
    je .done
    call current_track
    mov [rsp+0x70], rax
    mov rdx, [rax]
    mov [rsp+0x40], rdx
    mov rdx, [rax+8]
    mov [rsp+0x48], rdx
    mov rdx, [rax+16]
    mov [rsp+0x50], rdx
    mov eax, [rel g_current]
    mov [rel g_smtc_sig_track], eax
    mov rax, [rsp+0x40]
    mov [rel g_smtc_sig_title], rax
    mov rax, [rsp+0x48]
    mov [rel g_smtc_sig_artist], rax
    mov rax, [rsp+0x50]
    mov [rel g_smtc_sig_album], rax
    mov rcx, [rel g_smtc_controls]
    mov rax, [rcx]
    lea rdx, [rsp+0x58]
    mov qword [rsp+0x58], 0
    call qword [rax+0x40]
    test eax, eax
    js .done
    mov rcx, [rsp+0x58]
    test rcx, rcx
    jz .done
    mov rax, [rcx]
    mov edx, 1
    call qword [rax+0x38]
    mov rcx, [rsp+0x58]
    mov rax, [rcx]
    lea rdx, [rsp+0x60]
    mov qword [rsp+0x60], 0
    call qword [rax+0x60]
    test eax, eax
    js .release_updater
    mov rcx, [rsp+0x60]
    test rcx, rcx
    jz .release_updater
    mov edx, 7
    mov r8, [rsp+0x40]
    call smtc_put_string
    mov rcx, [rsp+0x60]
    mov edx, 11
    mov r8, [rsp+0x48]
    call smtc_put_string
    mov rcx, [rsp+0x60]
    mov rax, [rcx]
    lea rdx, [rel smtc_iid_music2]
    lea r8, [rsp+0x68]
    mov qword [rsp+0x68], 0
    call qword [rax]
    test eax, eax
    js .release_music
    mov rcx, [rsp+0x68]
    test rcx, rcx
    jz .release_music
    mov edx, 7
    mov r8, [rsp+0x50]
    call smtc_put_string
    mov rcx, [rsp+0x68]
    mov rax, [rcx]
    call qword [rax+0x10]
.release_music:
    mov rcx, [rsp+0x60]
    mov rax, [rcx]
    call qword [rax+0x10]
.release_updater:
    mov rcx, [rsp+0x58]
    mov rax, [rcx]
    call qword [rax+0x88]
    mov rcx, [rsp+0x58]
    mov rax, [rcx]
    call qword [rax+0x10]
.done:
    add rsp, 0x88
    ret

smtc_tick:
    sub rsp, 0x48
    cmp dword [rel g_smtc_inited], 0
    je .done
    cmp qword [rel g_smtc_controls], 0
    je .done
    call current_track
    mov [rsp+0x40], rax
    mov eax, [rel g_current]
    cmp eax, [rel g_smtc_sig_track]
    jne .need_meta
    mov rdx, [rsp+0x40]
    mov rcx, [rdx]
    cmp rcx, [rel g_smtc_sig_title]
    jne .need_meta
    mov rcx, [rdx+8]
    cmp rcx, [rel g_smtc_sig_artist]
    jne .need_meta
    mov rcx, [rdx+16]
    cmp rcx, [rel g_smtc_sig_album]
    jne .need_meta
    jmp .check_status
.need_meta:
    call smtc_update_metadata
.check_status:
    mov eax, [rel g_playing]
    cmp eax, [rel g_smtc_last_playing]
    je .done
    call smtc_update_status
.done:
    add rsp, 0x48
    ret

smtc_handle_button:
    ; ecx = SystemMediaTransportControlsButton
    cmp ecx, 0
    je .play
    cmp ecx, 1
    je .pause
    cmp ecx, 2
    je .stop
    cmp ecx, 4
    je .fast_forward
    cmp ecx, 5
    je .rewind
    cmp ecx, 6
    je .next
    cmp ecx, 7
    je .previous
    ret
.play:
    mov ecx, 46
    jmp media_execute
.pause:
    mov ecx, 47
    jmp media_execute
.stop:
    mov ecx, 13
    jmp media_execute
.fast_forward:
    mov ecx, 49
    jmp media_execute
.rewind:
    mov ecx, 50
    jmp media_execute
.next:
    mov ecx, 11
    jmp media_execute
.previous:
    mov ecx, 12
    jmp media_execute

smtc_init:
    sub rsp, 0x98
    cmp dword [rel g_smtc_inited], 0
    jne .done
    ; 修复 历史校验：局部接口指针先清零，失败出口统一逆序释放
    mov qword [rsp+0x48], 0
    mov qword [rsp+0x50], 0
    mov qword [rsp+0x58], 0
    ; 修复 边界校验：主 UI 线程统一 STA（RO_INIT_SINGLETHREADED=0），
    ; 与 Shell 文件夹选择器要求的 COINIT_APARTMENTTHREADED 一致
    xor ecx, ecx
    call [__imp_RoInitialize]
    test eax, eax
    js .done
    mov dword [rel g_smtc_ro_inited], 1
    lea rcx, [rel s_smtc_class]
    call [__imp_lstrlenW]
    mov edx, eax
    lea rcx, [rel s_smtc_class]
    lea r8, [rsp+0x40]
    mov qword [rsp+0x40], 0
    call [__imp_WindowsCreateString]
    test eax, eax
    js .fail_ro
    mov rcx, [rsp+0x40]
    lea rdx, [rel smtc_iid_iactivation]
    lea r8, [rsp+0x48]
    mov qword [rsp+0x48], 0
    call [__imp_RoGetActivationFactory]
    mov [rsp+0x60], eax
    mov rcx, [rsp+0x40]
    call [__imp_WindowsDeleteString]
    cmp dword [rsp+0x60], 0
    jl .fail_ro
    mov rcx, [rsp+0x48]
    mov rax, [rcx]
    lea rdx, [rel smtc_iid_interop]
    lea r8, [rsp+0x50]
    mov qword [rsp+0x50], 0
    call qword [rax]
    mov [rsp+0x64], eax
    mov rcx, [rsp+0x48]
    mov rax, [rcx]
    call qword [rax+0x10]
    mov qword [rsp+0x48], 0
    cmp dword [rsp+0x64], 0
    jl .fail_ro
    mov rcx, [rsp+0x50]
    mov rax, [rcx]
    mov rdx, [rel g_hwnd]
    lea r8, [rel smtc_iid_controls]
    lea r9, [rsp+0x58]
    mov qword [rsp+0x58], 0
    call qword [rax+0x30]
    mov [rsp+0x68], eax
    mov rcx, [rsp+0x50]
    mov rax, [rcx]
    call qword [rax+0x10]
    mov qword [rsp+0x50], 0
    cmp dword [rsp+0x68], 0
    jl .fail_ro
    mov rax, [rsp+0x58]
    test rax, rax
    jz .fail_ro
    mov [rel g_smtc_controls], rax
    mov rcx, rax
    mov r8, [rcx]
    mov edx, 1
    call qword [r8+0x58]
    mov rcx, [rel g_smtc_controls]
    mov r8, [rcx]
    mov edx, 1
    call qword [r8+0x68]
    mov rcx, [rel g_smtc_controls]
    mov r8, [rcx]
    mov edx, 1
    call qword [r8+0x78]
    mov rcx, [rel g_smtc_controls]
    mov r8, [rcx]
    mov edx, 1
    call qword [r8+0x88]
    mov rcx, [rel g_smtc_controls]
    mov r8, [rcx]
    mov edx, 1
    call qword [r8+0xA8]
    mov rcx, [rel g_smtc_controls]
    mov r8, [rcx]
    mov edx, 1
    call qword [r8+0xB8]
    mov rcx, [rel g_smtc_controls]
    mov r8, [rcx]
    mov edx, 1
    call qword [r8+0xC8]
    mov rcx, [rel g_smtc_controls]
    mov r8, [rcx]
    mov edx, 1
    call qword [r8+0xD8]
    mov dword [rel g_smtc_buttons_registered], 0
    mov rcx, [rel g_smtc_controls]
    mov rax, [rcx]
    lea rdx, [rel smtc_handler_obj]
    lea r8, [rel g_smtc_token]
    call qword [rax+0x100]
    test eax, eax
    js .no_handler
    mov dword [rel g_smtc_buttons_registered], 1
.no_handler:
    mov dword [rel g_smtc_inited], 1
    call smtc_update_metadata
    call smtc_update_status
    jmp .done
.fail_ro:
    ; 修复 历史校验：按取得顺序的逆序释放局部接口（controls → interop → activation factory）
    mov rcx, [rsp+0x58]
    test rcx, rcx
    jz .fail_interop
    mov rax, [rcx]
    call qword [rax+0x10]
    mov qword [rsp+0x58], 0
.fail_interop:
    mov rcx, [rsp+0x50]
    test rcx, rcx
    jz .fail_factory
    mov rax, [rcx]
    call qword [rax+0x10]
    mov qword [rsp+0x50], 0
.fail_factory:
    mov rcx, [rsp+0x48]
    test rcx, rcx
    jz .fail_uninit
    mov rax, [rcx]
    call qword [rax+0x10]
    mov qword [rsp+0x48], 0
.fail_uninit:
    mov qword [rel g_smtc_controls], 0
    cmp dword [rel g_smtc_ro_inited], 0
    je .done
    call [__imp_RoUninitialize]
    mov dword [rel g_smtc_ro_inited], 0
.done:
    add rsp, 0x98
    ret

smtc_shutdown:
    sub rsp, 0x28
    mov rax, [rel g_smtc_controls]
    test rax, rax
    jz .release
    cmp dword [rel g_smtc_buttons_registered], 0
    je .disable
    mov rcx, rax
    mov rax, [rcx]
    mov rdx, [rel g_smtc_token]
    call qword [rax+0x108]
    mov dword [rel g_smtc_buttons_registered], 0
.disable:
    mov rcx, [rel g_smtc_controls]
    mov rax, [rcx]
    xor edx, edx
    call qword [rax+0x38]
    mov rcx, [rel g_smtc_controls]
    mov rax, [rcx]
    xor edx, edx
    call qword [rax+0x58]
.release:
    mov rax, [rel g_smtc_controls]
    test rax, rax
    jz .uninit
    mov rcx, rax
    mov rax, [rcx]
    call qword [rax+0x10]
    mov qword [rel g_smtc_controls], 0
.uninit:
    mov dword [rel g_smtc_inited], 0
    cmp dword [rel g_smtc_ro_inited], 0
    je .done
    call [__imp_RoUninitialize]
    mov dword [rel g_smtc_ro_inited], 0
.done:
    add rsp, 0x28
    ret
