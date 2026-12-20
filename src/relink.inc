; ============================================================
; 相关功能 v1：丢失曲目的显式 Relink 最小切片
;
; 输入槽必须处于 MISSING/UNAVAILABLE，新文件必须是 BASS 可打开的普通文件。
; 原稳定 ID、slot 映射、generation/next_id/count 与 v1 格式保持不变；
; 身份册确认写成功后写 library.dat，第二段失败会恢复身份册字节与内存。
; ============================================================

RELINK_OK                       equ 0
RELINK_INVALID_SLOT             equ 1
RELINK_INVALID_STATE            equ 2
RELINK_INVALID_PATH             equ 3
RELINK_PATH_NOT_FILE            equ 4
RELINK_BASS_UNAVAILABLE         equ 5
RELINK_BASS_OPEN_FAILED         equ 6
RELINK_CONFLICT                 equ 7
RELINK_IDENTITY_ERROR           equ 8
RELINK_LIBRARY_SAVE_FAILED      equ 9
RELINK_ROLLBACK_FAILED          equ 10

global track_relink, relink_prompt_slot
global g_relink_test_fail_library_save

section .bss
alignb 8
g_relink_slot_paths resb MAX_TRACKS*MEDIA_PATH_CAPACITY_CHARS*2
g_relink_candidate  resb MEDIA_PATH_CAPACITY_CHARS*2
g_relink_test_fail_library_save resd 1

section .data
s_mi_relocate:
    dw 0x91CD,0x65B0,0x5B9A,0x4F4D,0x2026,0
s_relink_ok:
    dw 0x91CD,0x65B0,0x5B9A,0x4F4D,0x6210,0x529F,0x3002,0
s_relink_failed:
    dw 0x91CD,0x65B0,0x5B9A,0x4F4D,0x5931,0x8D25,0x3002,0

section .text

; rcx=输入路径，rdx=固定容量目标。复制并应用身份册的 ASCII/斜杠规范。
relink_canonicalize:
    push rdi
    test rcx, rcx
    jz .no
    test rdx, rdx
    jz .no
    mov r10, rcx
    mov r8, rdx
    mov rdi, rdx
    xor eax, eax
    mov ecx, MEDIA_PATH_CAPACITY_CHARS*2 / 8
    cld
    rep stosq
    mov rdi, r8
    xor r9d, r9d
.copy:
    movzx eax, word [r10]
    test eax, eax
    jz .end
    cmp r9d, MEDIA_PATH_CAPACITY_CHARS-1
    jae .no
    cmp eax, 0x5C
    jne .slash_done
    mov eax, 0x2F
.slash_done:
    cmp eax, 'A'
    jb .case_done
    cmp eax, 'Z'
    ja .case_done
    add eax, 0x20
.case_done:
    mov [rdi+r9*2], ax
    inc r9d
    add r10, 2
    jmp .copy
.end:
    test r9d, r9d
    jz .no
    mov eax, 1
    pop rdi
    ret
.no:
    xor eax, eax
    pop rdi
    ret

; rcx=路径；存在且不是目录/设备时返回 1。
relink_is_regular_file:
    sub rsp, 0x28
    test rcx, rcx
    jz .no
    cmp word [rcx], 0
    je .no
    call [__imp_GetFileAttributesW]
    cmp eax, -1
    je .no
    test eax, 0x50                  ; FILE_ATTRIBUTE_DIRECTORY | DEVICE
    jnz .no
    mov eax, 1
    add rsp, 0x28
    ret
.no:
    xor eax, eax
    add rsp, 0x28
    ret

; rcx=路径；只读属性查询，存在（包括目录）返回 1。
relink_path_exists:
    sub rsp, 0x28
    test rcx, rcx
    jz .no
    cmp word [rcx], 0
    je .no
    call [__imp_GetFileAttributesW]
    cmp eax, -1
    sete al
    movzx eax, al
    xor eax, 1
    add rsp, 0x28
    ret
.no:
    xor eax, eax
    add rsp, 0x28
    ret

; rcx=规范路径。使用现有 BASS 解码打开能力验证，随后只释放探针句柄。
relink_probe_bass:
    sub rsp, 0x48
    test rcx, rcx
    jz .no
    cmp dword [rel g_bass_ok], 0
    je .no
    cmp qword [rel g_pBASS_StreamFree], 0
    je .no
    mov rax, [rel g_pBASS_StreamCreateFile]
    test rax, rax
    jz .no
    mov r11, rax
    mov rdx, rcx
    mov eax, BASS_UNICODE | BASS_STREAM_DECODE
    mov qword [rsp+0x20], rax
    xor ecx, ecx
    xor r8d, r8d
    xor r9d, r9d
    call r11
    test eax, eax
    jz .no
    mov [rsp+0x30], eax
    mov ecx, eax
    mov rax, [rel g_pBASS_StreamFree]
    call rax
.yes:
    mov eax, 1
    add rsp, 0x48
    ret
.no:
    xor eax, eax
    add rsp, 0x48
    ret

; 生成与现有 save_library 同格式的完整字节，但把指定槽路径替换为候选路径；
; 成功后原子写 library.dat。成功返回 1，本函数不弹错误框。
relink_write_library:
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x30
    mov ebx, ecx
    mov r12, rdx
    call build_library_path
    test eax, eax
    jz .fail
    lea r13, [rel g_library_buf]
    mov word [r13], 0xFEFF
    lea rdi, [r13+2]
    xor r14d, r14d
.track_loop:
    cmp r14d, [rel g_track_count]
    jge .built
    cmp r14d, ebx
    jne .normal_path
    mov rsi, r12
    jmp .path_ready
.normal_path:
    mov eax, r14d
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    mov rsi, [rdx+rax+64]
.path_ready:
    test rsi, rsi
    jz .next
    lea r8, [rel g_library_buf]
    add r8, LIBRARY_BUF_BYTES-2
.copy:
    cmp rdi, r8
    jae .next
    mov ax, [rsi]
    test ax, ax
    jz .eol
    mov [rdi], ax
    add rsi, 2
    add rdi, 2
    jmp .copy
.eol:
    lea r8, [rel g_library_buf]
    add r8, LIBRARY_BUF_BYTES-4
    cmp rdi, r8
    jae .next
    mov word [rdi], 0x000D
    mov word [rdi+2], 0x000A
    add rdi, 4
.next:
    inc r14d
    jmp .track_loop
.built:
    cmp dword [rel g_relink_test_fail_library_save], 0
    jne .fail
    mov r8, rdi
    sub r8, r13
    lea rcx, [rel g_library_path]
    mov rdx, r13
    call write_file_atomic
    add rsp, 0x30
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret
.fail:
    xor eax, eax
    add rsp, 0x30
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; ecx=槽位，rdx=用户选择的新路径。成功返回 RELINK_OK；失败零内存绑定改动。
track_relink:
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x50
    mov ebx, ecx
    mov r12, rdx
    cmp ebx, MAX_TRACKS
    jae .invalid_slot
    cmp ebx, [rel g_track_count]
    jae .invalid_slot
    lea rdx, [rel g_track_file_state]
    mov eax, [rdx+rbx*4]
    cmp eax, FILE_STATE_MISSING
    je .state_ok
    cmp eax, FILE_STATE_UNAVAILABLE
    jne .invalid_state
.state_ok:
    mov rcx, r12
    lea rdx, [rel g_relink_candidate]
    call relink_canonicalize
    test eax, eax
    jz .invalid_path
    lea r13, [rel g_relink_candidate]
    mov rcx, r13
    call relink_is_regular_file
    test eax, eax
    jz .not_file

    mov eax, ebx
    imul rax, rax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    mov r14, [rdx+rax+64]
    test r14, r14
    jz .invalid_path
    mov rcx, r13
    mov rdx, r14
    call paths_equal_w
    test eax, eax
    jnz .conflict_same_path
    ; 缓存即使陈旧，旧路径此刻仍在（包括不可访问的目录）也不覆盖。
    mov rcx, r14
    call relink_path_exists
    test eax, eax
    jnz .conflict_same_path
    mov rcx, r13
    mov rdx, r14
    call identity_same_file_w
    test eax, eax
    jnz .conflict_same_path

    xor r15d, r15d
.other_slot:
    cmp r15d, [rel g_track_count]
    jge .slots_clear
    cmp r15d, ebx
    je .other_next
    mov eax, r15d
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    mov rax, [rdx+rax+64]
    test rax, rax
    jz .other_next
    mov [rsp+0x20], rax
    mov rcx, r13
    mov rdx, rax
    call paths_equal_w
    test eax, eax
    jnz .conflict_other
    mov rcx, r13
    mov rdx, [rsp+0x20]
    call identity_same_file_w
    test eax, eax
    jnz .conflict_other
.other_next:
    inc r15d
    jmp .other_slot
.slots_clear:
    cmp dword [rel g_bass_ok], 0
    je .bass_unavailable
    mov rcx, r13
    call relink_probe_bass
    test eax, eax
    jz .bass_failed

    mov ecx, ebx
    mov rdx, r13
    call identity_runtime_relink_prepare
    test eax, eax
    jnz .identity_failed
    mov ecx, ebx
    mov rdx, r13
    call relink_write_library
    test eax, eax
    jnz .library_saved
    call identity_runtime_relink_restore
    test eax, eax
    jnz .rollback_failed
    mov eax, RELINK_LIBRARY_SAVE_FAILED
    jmp .done
.rollback_failed:
    mov eax, RELINK_ROLLBACK_FAILED
    jmp .done
.library_saved:
    call identity_runtime_relink_commit
    test eax, eax
    jnz .identity_failed
    mov eax, ebx
    imul eax, eax, MEDIA_PATH_CAPACITY_CHARS*2
    lea rdi, [rel g_relink_slot_paths]
    add rdi, rax
    mov rsi, r13
    mov ecx, MEDIA_PATH_CAPACITY_CHARS*2 / 8
    cld
    rep movsq
    mov eax, ebx
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    mov [rdx+rax+64], rdi
    sub qword [rdx+rax+64], MEDIA_PATH_CAPACITY_CHARS*2
    mov ecx, ebx
    call file_state_refresh_slot
    cmp ebx, [rel g_current]
    jne .success
    call bass_release_stream
    mov dword [rel g_playing], 0
    call cover_dispose
.success:
    xor eax, eax
    jmp .done
.identity_failed:
    cmp eax, TRACK_IDENTITY_CONFLICT
    jne .identity_generic
    mov eax, RELINK_CONFLICT
    jmp .done
.identity_generic:
    mov eax, RELINK_IDENTITY_ERROR
    jmp .done
.invalid_slot:
    mov eax, RELINK_INVALID_SLOT
    jmp .done
.invalid_state:
    mov eax, RELINK_INVALID_STATE
    jmp .done
.invalid_path:
    mov eax, RELINK_INVALID_PATH
    jmp .done
.not_file:
    mov eax, RELINK_PATH_NOT_FILE
    jmp .done
.bass_unavailable:
    mov eax, RELINK_BASS_UNAVAILABLE
    jmp .done
.bass_failed:
    mov eax, RELINK_BASS_OPEN_FAILED
    jmp .done
.conflict_same_path:
.conflict_other:
    mov eax, RELINK_CONFLICT
.done:
    add rsp, 0x50
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; 模态文件选择器。成功返回 1，取消返回 0；不直接导入或改库。
relink_choose_file:
    push rdi
    sub rsp, 0x20
    lea rdi, [rel g_open_path]
    xor eax, eax
    mov ecx, 32768/8
    cld
    rep stosq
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
    lea rcx, [rel g_ofn]
    call [__imp_GetOpenFileNameW]
    add rsp, 0x20
    pop rdi
    ret

; UI 入口：ecx=右键槽位。选择器取消时完全无副作用；成功后刷新视图并提示。
relink_prompt_slot:
    push rbx
    sub rsp, 0x30
    mov ebx, ecx
    cmp ebx, MAX_TRACKS
    jae .done
    cmp ebx, [rel g_track_count]
    jae .done
    mov ecx, ebx
    call file_state_get
    cmp eax, FILE_STATE_MISSING
    je .choose
    cmp eax, FILE_STATE_UNAVAILABLE
    jne .done
.choose:
    call relink_choose_file
    test eax, eax
    jz .done
    mov ecx, ebx
    lea rdx, [rel g_open_path]
    call track_relink
    test eax, eax
    jnz .failed
    call rebuild_view
    call layout_update
    call invalidate_window
    xor ecx, ecx
    lea rdx, [rel s_relink_ok]
    lea r8, [rel s_app_name]
    mov r9d, 0x40
    call [__imp_MessageBoxW]
    jmp .done
.failed:
    xor ecx, ecx
    lea rdx, [rel s_relink_failed]
    lea r8, [rel s_app_name]
    mov r9d, 0x30
    call [__imp_MessageBoxW]
.done:
    add rsp, 0x30
    pop rbx
    ret
