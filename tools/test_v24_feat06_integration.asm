; FEAT-06 production-linked fixture: real temporary directory traversal and
; library save, with only the BASS decoder boundary stubbed for determinism.
bits 64
default rel
%include "mediaplayer.asm"

%assign check_id 0
%macro EXPECT 1
    %assign check_id check_id+1
    cmp eax, %1
    je %%ok
    mov r11d, check_id
    call feat06_fail
%%ok:
%endmacro

%macro EXPECT_DWORD 2
    %assign check_id check_id+1
    cmp dword [rel %1], %2
    je %%ok
    mov r11d, check_id
    call feat06_fail
%%ok:
%endmacro

%macro EXPECT_SNAPSHOT 2
    %assign check_id check_id+1
    cmp dword [rel feat06_snapshot+%1], %2
    je %%ok
    mov r11d, check_id
    call feat06_fail
%%ok:
%endmacro

section .bss
align 4
feat06_failed   resd 1
feat06_first    resd 1
feat06_tag_calls resd 1
feat06_in_file_poll resd 1
feat06_after_request_poll resd 1
feat06_boundary_poll resd 1
feat06_snapshot resb IMPORT_TASK_SNAPSHOT_SIZE
feat06_argv     resq 1
feat06_work     resb MEDIA_PATH_CAPACITY_CHARS*2
feat06_identity_path resb MEDIA_PATH_CAPACITY_CHARS*2

section .data
feat06_identity_file:
    dw 't','r','a','c','k','_','i','d','s','_','v','1','.','d','a','t',0

section .text
feat06_fail:
    inc dword [rel feat06_failed]
    cmp dword [rel feat06_first], 0
    jne .done
    mov [rel feat06_first], r11d
.done:
    ret

feat06_copy_wide:
    mov ax, [rdx]
    mov [rcx], ax
    add rdx, 2
    add rcx, 2
    test ax, ax
    jnz feat06_copy_wide
    ret

feat06_set_root:
    sub rsp, 0x28
    lea rcx, [rel feat06_work]
    mov rdx, r8
    call feat06_copy_wide
    lea rcx, [rel feat06_work]
.scan:
    cmp word [rcx], 0
    je .slash
    add rcx, 2
    jmp .scan
.slash:
    mov word [rcx], 0x005C
    mov word [rcx+2], 0
    lea rcx, [rel g_path_buf]
    lea rdx, [rel feat06_work]
    call feat06_copy_wide
    lea rcx, [rel feat06_identity_path]
    lea rdx, [rel feat06_work]
    call feat06_copy_wide
    lea rcx, [rel feat06_identity_path]
.identity_end:
    cmp word [rcx], 0
    je .identity_name
    add rcx, 2
    jmp .identity_end
.identity_name:
    lea rdx, [rel feat06_identity_file]
    call feat06_copy_wide
    lea rcx, [rel feat06_identity_path]
    call identity_runtime_init
    add rsp, 0x28
    ret

; BASS boundary stubs.  The fixture uses real files and the production import
; transaction, while this boundary supplies deterministic stream facts.
feat06_bass_stream_create:
    mov eax, 0x106
    ret

feat06_bass_stream_free:
    mov eax, 1
    ret

feat06_bass_get_attribute:
    mov dword [r8], 44100
    mov eax, 1
    ret

feat06_bass_get_length:
    mov rax, 441000
    ret

feat06_bass_bytes_to_seconds:
    mov rax, 0x3FF0000000000000
    movq xmm0, rax
    ret

; First tag query occurs after the new row and identity have been committed,
; while the production task is still inside that file.  Request cancel here to
; prove the in-file boundary and the following enumeration boundary separately.
feat06_bass_get_tags:
    sub rsp, 0x28
    inc dword [rel feat06_tag_calls]
    call import_task_should_cancel
    mov [rel feat06_in_file_poll], eax
    call import_task_request_cancel
    call import_task_should_cancel
    mov [rel feat06_after_request_poll], eax
    xor eax, eax
    add rsp, 0x28
    ret

global feat06_integration_entry
feat06_integration_entry:
    sub rsp, 0x58
    call [__imp_GetCommandLineW]
    mov rcx, rax
    lea rdx, [rsp+0x20]
    call [__imp_CommandLineToArgvW]
    test rax, rax
    jz .no_argv
    mov [rel feat06_argv], rax
    cmp dword [rsp+0x20], 2
    jl .no_argv
    mov rax, [rel feat06_argv]
    mov r8, [rax+8]
    call feat06_set_root

    mov dword [rel g_track_count], 0
    mov dword [rel g_hwnd], 0
    mov dword [rel g_folder_depth], 0
    mov dword [rel g_bass_ok], 1
    lea rax, [rel feat06_bass_stream_create]
    mov [rel g_pBASS_StreamCreateFile], rax
    lea rax, [rel feat06_bass_stream_free]
    mov [rel g_pBASS_StreamFree], rax
    lea rax, [rel feat06_bass_get_attribute]
    mov [rel g_pBASS_ChannelGetAttribute], rax
    lea rax, [rel feat06_bass_get_length]
    mov [rel g_pBASS_ChannelGetLength], rax
    lea rax, [rel feat06_bass_bytes_to_seconds]
    mov [rel g_pBASS_ChannelBytes2Seconds], rax
    lea rax, [rel feat06_bass_get_tags]
    mov [rel g_pBASS_ChannelGetTags], rax

    call import_task_reset
    call import_progress_ui_begin
    EXPECT_DWORD g_import_progress_ui_visible, 1
    mov dword [rel g_import_silent], 1
    lea rcx, [rel feat06_work]
    call folder_import_recursive

    ; The request made in the tag callback did not interrupt that file, but is
    ; immediately visible at the next directory-loop boundary.
    call import_task_should_cancel
    mov [rel feat06_boundary_poll], eax
    EXPECT_DWORD feat06_in_file_poll, 0
    EXPECT_DWORD feat06_after_request_poll, 0
    EXPECT_DWORD feat06_boundary_poll, 1
    EXPECT_DWORD feat06_tag_calls, 7
    EXPECT_DWORD g_folder_depth, 0
    EXPECT_DWORD g_track_count, 1

    lea rcx, [rel feat06_snapshot]
    call import_task_snapshot
    EXPECT 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_SCANNED, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_IMPORTED, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_SKIPPED, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_FAILED, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_CANCELED, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_ACTIVE, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_IN_FILE, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_CANCEL_REQUESTED, 1

    ; Production batch tail flushes identity and library once.  Disable playback
    ; for the fixture so no audio device/window is involved.
    mov dword [rel g_bass_ok], 0
    xor ecx, ecx
    call finish_batch_import
    EXPECT_DWORD g_import_silent, 0
    EXPECT_DWORD g_import_progress_ui_visible, 0
    EXPECT_DWORD g_identity_runtime_pending_save, 0
    EXPECT_DWORD g_identity_runtime_save_attempts, 1
    EXPECT_DWORD g_track_count, 1
    lea rcx, [rel feat06_snapshot]
    call import_task_snapshot
    EXPECT 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_SCANNED, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_IMPORTED, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_SKIPPED, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_FAILED, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_CANCELED, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_ACTIVE, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_IN_FILE, 0
    call import_task_should_cancel
    EXPECT 0

    mov ecx, [rel feat06_first]
    call [__imp_ExitProcess]
.no_argv:
    mov ecx, 250
    call [__imp_ExitProcess]
