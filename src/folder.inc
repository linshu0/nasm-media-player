; ============================================================
; 文件夹导入
; ============================================================
section .bss
g_folder_display resb MEDIA_PATH_CAPACITY_CHARS*2
g_folder_path    resb MEDIA_PATH_CAPACITY_CHARS*2
g_folder_depth   resd 1
g_folder_full_stop resd 1

FOLDER_MAX_DEPTH equ 32

section .data
w_star dw 0x002A, 0

section .text

; rcx=目标（MEDIA_PATH_CAPACITY_CHARS 个 WCHAR），rdx=父路径，r8=子项；
; 自动补反斜杠。返回 eax=1 完整构造，0 表示超长/无效且不得继续使用目标。
build_child_path:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    mov [rsp+0x28], r8
    call path_copy
    test eax, eax
    jz .fail
    mov rcx, [rsp+0x20]
    call [__imp_lstrlenW]
    test eax, eax
    jz .append_name
    mov rdx, [rsp+0x20]
    movzx eax, word [rdx+rax*2-2]
    cmp eax, 0x5C
    je .append_name
    cmp eax, 0x2F
    je .append_name
    mov rcx, [rsp+0x20]
    lea rdx, [rel w_backslash]
    call path_append
    test eax, eax
    jz .fail
.append_name:
    mov rcx, [rsp+0x20]
    mov rdx, [rsp+0x28]
    call path_append
    test eax, eax
    jz .fail
    mov eax, 1
    add rsp, 0x38
    ret
.fail:
    mov rcx, [rsp+0x20]
    mov word [rcx], 0
    xor eax, eax
    add rsp, 0x38
    ret

; rcx=文件夹路径；递归导入音频文件（最大深度 FOLDER_MAX_DEPTH）
folder_import_recursive:
    sub rsp, 0x6F8
    mov [rsp+0x20], rcx
    call import_task_should_cancel
    test eax, eax
    jnz .cancel_before_depth
    cmp dword [rel g_folder_full_stop], 0
    jne .cancel_before_depth
    inc dword [rel g_folder_depth]
    cmp dword [rel g_folder_depth], FOLDER_MAX_DEPTH
    jle .depth_ok
    dec dword [rel g_folder_depth]
    add rsp, 0x6F8
    ret
.depth_ok:
    mov rcx, [rsp+0x20]
    call media_path_fits_storage
    test eax, eax
    jz .done
    lea rcx, [rsp+0x40]
    mov rdx, [rsp+0x20]
    lea r8, [rel w_star]
    call build_child_path
    test eax, eax
    jz .done
    lea rcx, [rsp+0x40]
    lea rdx, [rsp+0x460]
    call [__imp_FindFirstFileW]
    mov rdx, -1
    cmp rax, rdx
    je .done
    mov [rsp+0x28], rax
.loop:
    call import_progress_ui_poll_cancel
    call import_task_should_cancel
    test eax, eax
    jnz .full_stop
    cmp dword [rel g_folder_full_stop], 0
    jne .full_stop
    lea r8, [rsp+0x460+44]
    cmp word [r8], '.'
    jne .not_dot
    cmp word [r8+2], 0
    je .next
    cmp word [r8+2], '.'
    jne .not_dot
    cmp word [r8+4], 0
    je .next
.not_dot:
    lea rcx, [rsp+0x40]
    mov rdx, [rsp+0x20]
    lea r8, [rsp+0x460+44]
    call build_child_path
    test eax, eax
    jz .next
    mov eax, [rsp+0x460]
    test eax, 0x10
    jz .file
    test eax, 0x400
    jnz .next
    lea rcx, [rsp+0x40]
    call folder_import_recursive
    jmp .next
.file:
    lea rcx, [rsp+0x40]
    call audio_format_label
    test rax, rax
    jz .next
    ; 歌单视图导入：音频候选交给歌单导入（库中已有直接引用，新文件先入库）
    cmp dword [rel g_import_target_playlist], 0
    jge .playlist_file
    ; F-04仍在一个音频候选边界停止；该候选由统一结果码记为“曲库满”，
    ; 不把目录项或非音频文件误计为导入失败。
    cmp dword [rel g_track_count], MAX_TRACKS
    jge .full_file
    lea rcx, [rsp+0x40]
    call import_batch_audio_path
    jmp .next
.playlist_file:
    lea rcx, [rsp+0x40]
    call playlist_import_batch_path
    jmp .next
.full_file:
    lea rcx, [rsp+0x40]
    call import_batch_audio_path
    call import_result_last
    cmp eax, IMPORT_RESULT_LIBRARY_FULL
    jne .next
    mov dword [rel g_folder_full_stop], 1
    jmp .full_stop
.next:
    mov rcx, [rsp+0x28]
    lea rdx, [rsp+0x460]
    call [__imp_FindNextFileW]
    test eax, eax
    jnz .loop
.full_stop:
    mov rcx, [rsp+0x28]
    call [__imp_FindClose]
.done:
    dec dword [rel g_folder_depth]
    add rsp, 0x6F8
    ret
.cancel_before_depth:
    add rsp, 0x6F8
    ret

; rcx=文件夹路径；开始静默批量导入
folder_import_start:
    sub rsp, 0x38
    test rcx, rcx
    jz .done
    cmp word [rcx], 0
    je .done
    mov [rsp+0x20], rcx
    mov eax, [rel g_track_count]
    mov [rsp+0x28], eax
    mov dword [rel g_folder_depth], 0
    mov dword [rel g_folder_full_stop], 0
    call import_task_reset
    call import_result_reset_batch
    call import_progress_ui_begin
    mov dword [rel g_import_silent], 1
    cmp dword [rel g_import_target_playlist], 0
    jl .no_pl_reset
    call playlist_import_reset_counts
.no_pl_reset:
    mov rcx, [rsp+0x20]
    call folder_import_recursive
    mov ecx, [rsp+0x28]
    cmp dword [rel g_import_target_playlist], 0
    jl .finish_library
    call finish_playlist_import
    jmp .done
.finish_library:
    call finish_batch_import
.done:
    add rsp, 0x38
    ret

open_folder_dialog:
    sub rsp, 0x78
    xor ecx, ecx
    mov edx, 2
    call [__imp_CoInitializeEx]
    mov [rsp+0x60], eax
    ; 修复 F-15：HRESULT < 0（如 RPC_E_CHANGED_MODE）时不得继续调用 Shell API
    test eax, eax
    js .done
    mov rax, [rel g_hwnd]
    mov [rsp+0x20], rax
    mov qword [rsp+0x28], 0
    lea rax, [rel g_folder_display]
    mov [rsp+0x30], rax
    lea rax, [rel s_folder_title]
    mov [rsp+0x38], rax
    mov dword [rsp+0x40], 0x51
    mov dword [rsp+0x44], 0
    mov qword [rsp+0x48], 0
    mov qword [rsp+0x50], 0
    mov dword [rsp+0x58], 0
    mov dword [rsp+0x5C], 0
    lea rcx, [rsp+0x20]
    call [__imp_SHBrowseForFolderW]
    test rax, rax
    jz .cleanup
    mov [rsp+0x68], rax
    mov rcx, rax
    lea rdx, [rel g_folder_path]
    call [__imp_SHGetPathFromIDListW]
    test eax, eax
    jz .free_pidl
    mov rcx, [rsp+0x68]
    call [__imp_CoTaskMemFree]
    mov qword [rsp+0x68], 0
    lea rcx, [rel g_folder_path]
    cmp word [rcx], 0
    je .cleanup
    call folder_import_start
    jmp .cleanup
.free_pidl:
    mov rcx, [rsp+0x68]
    call [__imp_CoTaskMemFree]
.cleanup:
    mov eax, [rsp+0x60]
    cmp eax, 0
    je .uninit
    cmp eax, 1
    jne .done
.uninit:
    call [__imp_CoUninitialize]
.done:
    add rsp, 0x78
    ret
