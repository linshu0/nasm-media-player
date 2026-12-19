; F-11 阶段5隔离集成夹具：全部语料位于命令行参数指定的验证目录。
bits 64
default rel

MAX_TRACKS equ 256
%include "settings_identity_constants.inc"
%include "track_identity_constants.inc"

extern identity_runtime_init, identity_runtime_tidy, identity_runtime_assign
extern identity_runtime_flush, identity_runtime_prepare_clear
extern identity_runtime_clear_slots
extern settings_load, settings_save
extern settings_identity_build_path, settings_identity_set_checksum
extern settings_identity_apply_pending
extern g_settings_identity_path, g_settings_identity_buf, g_settings_identity_load_status
extern g_settings_identity_save_status, g_settings_identity_save_blocked
extern g_identity_runtime_slot_ids, g_track_count, g_path_buf
extern g_settings_theme, g_settings_resume, g_settings_last_track, g_settings_last_pos
extern write_file_atomic
extern __imp_GetCommandLineW, __imp_CommandLineToArgvW, __imp_LocalFree
extern __imp_ExitProcess, __imp_DeleteFileW, __imp_SetFileAttributesW

%assign check_site 0
%macro EXPECT_EAX 1
    %assign check_site check_site + 1
    cmp eax, %1
    je %%ok
    inc dword [rel fail_count]
    cmp dword [rel first_fail], 0
    jne %%ok
    mov dword [rel first_fail], check_site
%%ok:
%endmacro

%macro EXPECT_DWORD 2
    %assign check_site check_site + 1
    cmp dword [rel %1], %2
    je %%ok
    inc dword [rel fail_count]
    cmp dword [rel first_fail], 0
    jne %%ok
    mov dword [rel first_fail], check_site
%%ok:
%endmacro

%macro EXPECT_QWORD 2
    %assign check_site check_site + 1
    mov rax, %2
    cmp qword [rel %1], rax
    je %%ok
    inc dword [rel fail_count]
    cmp dword [rel first_fail], 0
    jne %%ok
    mov dword [rel first_fail], check_site
%%ok:
%endmacro

section .bss
fail_count resd 1
first_fail resd 1
argv_ptr   resq 1
base_path  resb 1040

section .data
case_legacy:    dw 'l','e','g','a','c','y',0
case_roundtrip: dw 'r','o','u','n','d','t','r','i','p',0
case_late:      dw 'l','a','t','e',0
case_duplicate: dw 'd','u','p','l','i','c','a','t','e',0
case_oor:       dw 'o','o','r',0
case_corrupt:   dw 'c','o','r','r','u','p','t',0
case_future:    dw 'f','u','t','u','r','e',0
case_digest:    dw 'd','i','g','e','s','t',0
case_stale:     dw 's','t','a','l','e',0
case_noid:      dw 'n','o','i','d',0
case_clear:     dw 'c','l','e','a','r',0
case_orphan:    dw 'o','r','p','h','a','n','f','u','t','u','r','e',0
case_default:   dw 'd','e','f','a','u','l','t',0
path_a: dw 'C',':','\','M','u','s','i','c','\','A','.','m','p','3',0
path_b: dw 'C',':','\','M','u','s','i','c','\','B','.','f','l','a','c',0
path_c: dw 'C',':','\','M','u','s','i','c','\','C','.','w','a','v',0

section .text
global f11_settings_test_entry

copy_wide:
.loop:
    mov ax, [rdx]
    mov [rcx], ax
    add rdx, 2
    add rcx, 2
    test ax, ax
    jnz .loop
    ret

append_wide:
.seek:
    cmp word [rcx], 0
    je .copy
    add rcx, 2
    jmp .seek
.copy:
    mov ax, [rdx]
    mov [rcx], ax
    add rdx, 2
    add rcx, 2
    test ax, ax
    jnz .copy
    ret

; rcx=案例名；结果写入 g_path_buf 供产品代码构造本案例文件路径。
configure_case:
    sub rsp, 0x28
    mov [rsp+0x20], rcx
    lea rcx, [rel g_path_buf]
    lea rdx, [rel base_path]
    call copy_wide
    lea rcx, [rel g_path_buf]
.end:
    cmp word [rcx], 0
    je .slash
    add rcx, 2
    jmp .end
.slash:
    mov word [rcx], '\'
    add rcx, 2
    mov rdx, [rsp+0x20]
    call copy_wide
    mov word [rcx-2], '\'
    mov word [rcx], 0
    add rsp, 0x28
    ret

; 新案例的默认旧设置、A/B/C 槽及身份册初始代次。
seed_abc:
    sub rsp, 0x28
    xor ecx, ecx
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_OK
    call settings_load
    xor ecx, ecx
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_CREATED
    mov ecx, 1
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_CREATED
    mov ecx, 2
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_CREATED
    mov dword [rel g_track_count], 3
    call identity_runtime_flush
    EXPECT_EAX TRACK_IDENTITY_OK
    add rsp, 0x28
    ret

; 重开已存在的身份册；槽位并行映射由随后 assign 重建。
reopen_seed_abc:
    sub rsp, 0x28
    xor ecx, ecx
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_OK
    xor ecx, ecx
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 1
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 2
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov dword [rel g_track_count], 3
    add rsp, 0x28
    ret

; 重启并故意按 C/A/B 排列；若侧存被采用，B 应从槽1跟到槽2。
reopen_order_cab:
    sub rsp, 0x28
    xor ecx, ecx
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_OK
    xor ecx, ecx
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 1
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 2
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov dword [rel g_track_count], 3
    add rsp, 0x28
    ret

write_side_current:
    sub rsp, 0x28
    call settings_identity_build_path
    test eax, eax
    jz .fail
    lea rcx, [rel g_settings_identity_path]
    lea rdx, [rel g_settings_identity_buf]
    mov r8d, SETTINGS_IDS_HEADER_SIZE
    call write_file_atomic
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

delete_side:
    sub rsp, 0x28
    call settings_identity_build_path
    test eax, eax
    jz .fail
    lea rcx, [rel g_settings_identity_path]
    call [__imp_DeleteFileW]
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

; edx=文件属性。
set_side_attributes:
    sub rsp, 0x28
    mov [rsp+0x20], edx
    call settings_identity_build_path
    test eax, eax
    jz .fail
    lea rcx, [rel g_settings_identity_path]
    mov edx, [rsp+0x20]
    call [__imp_SetFileAttributesW]
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

f11_settings_test_entry:
    sub rsp, 0x38
    mov dword [rel fail_count], 0
    mov dword [rel first_fail], 0
    call [__imp_GetCommandLineW]
    mov rcx, rax
    lea rdx, [rsp+0x20]
    call [__imp_CommandLineToArgvW]
    test rax, rax
    jz .done
    mov [rel argv_ptr], rax
    cmp dword [rsp+0x20], 2
    jl .free_done
    mov rax, [rel argv_ptr]
    mov rdx, [rax+8]
    lea rcx, [rel base_path]
    call copy_wide

    ; 1：旧 v9 / 668 字节且无侧存，完整保留旧槽与进度。
    lea rcx, [rel case_legacy]
    call configure_case
    call seed_abc
    mov dword [rel g_settings_resume], 1
    mov dword [rel g_settings_theme], 1
    mov dword [rel g_settings_last_track], 1
    mov dword [rel g_settings_last_pos], 234
    call settings_save
    EXPECT_EAX 1
    EXPECT_DWORD g_settings_identity_save_status, SETTINGS_IDS_SAVE_ACTIVE
    call delete_side
    EXPECT_EAX 1
    mov dword [rel g_settings_last_track], 99
    mov dword [rel g_settings_last_pos], 99
    call settings_load
    EXPECT_DWORD g_settings_identity_load_status, SETTINGS_IDS_LOAD_ABSENT
    EXPECT_DWORD g_settings_last_track, 1
    EXPECT_DWORD g_settings_last_pos, 234
    EXPECT_DWORD g_settings_theme, 1
    call identity_runtime_tidy

    ; 2/3：同代重开保持同一 ID；槽位重排后仍跟 B，且进度不变。
    lea rcx, [rel case_roundtrip]
    call configure_case
    call seed_abc
    mov dword [rel g_settings_resume], 1
    mov dword [rel g_settings_theme], 2
    mov dword [rel g_settings_last_track], 1
    mov dword [rel g_settings_last_pos], 345
    call settings_save
    EXPECT_EAX 1
    EXPECT_DWORD g_settings_identity_save_status, SETTINGS_IDS_SAVE_ACTIVE
    call identity_runtime_tidy
    call reopen_seed_abc
    mov dword [rel g_settings_last_track], 99
    mov dword [rel g_settings_last_pos], 99
    call settings_load
    EXPECT_DWORD g_settings_identity_load_status, SETTINGS_IDS_LOAD_APPLIED
    EXPECT_DWORD g_settings_last_track, 1
    EXPECT_DWORD g_settings_last_pos, 345
    EXPECT_DWORD g_settings_theme, 2
    call identity_runtime_tidy
    call reopen_order_cab
    mov dword [rel g_settings_last_track], 99
    mov dword [rel g_settings_last_pos], 99
    call settings_load
    EXPECT_DWORD g_settings_identity_load_status, SETTINGS_IDS_LOAD_APPLIED
    EXPECT_DWORD g_settings_last_track, 2
    EXPECT_DWORD g_settings_last_pos, 345
    call identity_runtime_tidy

    ; 4：真实启动顺序先在无槽映射时读完旧设置，库映射建立后一次性补解析。
    lea rcx, [rel case_late]
    call configure_case
    call seed_abc
    mov dword [rel g_settings_resume], 1
    mov dword [rel g_settings_last_track], 1
    mov dword [rel g_settings_last_pos], 345
    call settings_save
    EXPECT_EAX 1
    call identity_runtime_tidy
    xor ecx, ecx
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_OK
    mov dword [rel g_track_count], 0
    call settings_load
    EXPECT_DWORD g_settings_identity_load_status, SETTINGS_IDS_LOAD_UNRESOLVED
    EXPECT_DWORD g_settings_last_track, 1
    EXPECT_DWORD g_settings_last_pos, 345
    xor ecx, ecx
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 1
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 2
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov dword [rel g_track_count], 3
    call settings_identity_apply_pending
    EXPECT_EAX 1
    EXPECT_DWORD g_settings_identity_load_status, SETTINGS_IDS_LOAD_APPLIED
    EXPECT_DWORD g_settings_last_track, 2
    EXPECT_DWORD g_settings_last_pos, 345
    call identity_runtime_tidy

    ; 5：身份册同一 ID 重复挂槽时拒绝任选，回退旧槽。
    lea rcx, [rel case_duplicate]
    call configure_case
    call seed_abc
    mov dword [rel g_settings_resume], 1
    mov dword [rel g_settings_last_track], 1
    mov dword [rel g_settings_last_pos], 111
    call settings_save
    EXPECT_EAX 1
    mov rax, [rel g_identity_runtime_slot_ids+8]
    mov [rel g_identity_runtime_slot_ids+16], rax
    call settings_load
    EXPECT_DWORD g_settings_identity_load_status, SETTINGS_IDS_LOAD_UNRESOLVED
    EXPECT_DWORD g_settings_last_track, 1
    EXPECT_DWORD g_settings_last_pos, 111
    call identity_runtime_tidy

    ; 6：解析槽已不属于当前媒体库时整体回退。
    lea rcx, [rel case_oor]
    call configure_case
    call seed_abc
    mov dword [rel g_settings_resume], 1
    mov dword [rel g_settings_last_track], 1
    mov dword [rel g_settings_last_pos], 222
    call settings_save
    EXPECT_EAX 1
    mov dword [rel g_track_count], 1
    call settings_load
    EXPECT_DWORD g_settings_identity_load_status, SETTINGS_IDS_LOAD_UNRESOLVED
    EXPECT_DWORD g_settings_last_track, 1
    EXPECT_DWORD g_settings_last_pos, 222
    call identity_runtime_tidy

    ; 7：损坏侧存只回退；封锁后普通设置保存仍成功且不覆盖未知侧存。
    lea rcx, [rel case_corrupt]
    call configure_case
    call seed_abc
    mov dword [rel g_settings_resume], 1
    mov dword [rel g_settings_last_track], 1
    mov dword [rel g_settings_last_pos], 77
    call settings_save
    EXPECT_EAX 1
    xor byte [rel g_settings_identity_buf], 1
    call write_side_current
    EXPECT_EAX 1
    call settings_load
    EXPECT_DWORD g_settings_identity_load_status, SETTINGS_IDS_LOAD_CORRUPT
    EXPECT_DWORD g_settings_identity_save_blocked, 1
    EXPECT_DWORD g_settings_last_track, 1
    EXPECT_DWORD g_settings_last_pos, 77
    mov dword [rel g_settings_theme], 2
    call settings_save
    EXPECT_EAX 1
    EXPECT_DWORD g_settings_identity_save_status, SETTINGS_IDS_SAVE_BLOCKED
    call identity_runtime_tidy

    ; 8：未来版本同样回退并封锁覆盖。
    lea rcx, [rel case_future]
    call configure_case
    call seed_abc
    mov dword [rel g_settings_resume], 1
    mov dword [rel g_settings_last_track], 1
    mov dword [rel g_settings_last_pos], 88
    call settings_save
    EXPECT_EAX 1
    mov dword [rel g_settings_identity_buf+8], SETTINGS_IDS_VERSION+1
    call write_side_current
    EXPECT_EAX 1
    call settings_load
    EXPECT_DWORD g_settings_identity_load_status, SETTINGS_IDS_LOAD_FUTURE
    EXPECT_DWORD g_settings_identity_save_blocked, 1
    EXPECT_DWORD g_settings_last_track, 1
    EXPECT_DWORD g_settings_last_pos, 88
    mov dword [rel g_settings_theme], 1
    call settings_save
    EXPECT_EAX 1
    EXPECT_DWORD g_settings_identity_save_status, SETTINGS_IDS_SAVE_BLOCKED
    call identity_runtime_tidy

    ; 9：摘要不符即使 ID 能解析到另一槽，也保留旧槽号。
    lea rcx, [rel case_digest]
    call configure_case
    call seed_abc
    mov dword [rel g_settings_resume], 1
    mov dword [rel g_settings_last_track], 1
    mov dword [rel g_settings_last_pos], 199
    call settings_save
    EXPECT_EAX 1
    inc qword [rel g_settings_identity_buf+24]
    call settings_identity_set_checksum
    call write_side_current
    EXPECT_EAX 1
    call identity_runtime_clear_slots
    xor ecx, ecx
    lea rdx, [rel path_c]
    call identity_runtime_assign
    mov ecx, 1
    lea rdx, [rel path_a]
    call identity_runtime_assign
    mov ecx, 2
    lea rdx, [rel path_b]
    call identity_runtime_assign
    call settings_load
    EXPECT_DWORD g_settings_identity_load_status, SETTINGS_IDS_LOAD_DIGEST
    EXPECT_DWORD g_settings_last_track, 1
    EXPECT_DWORD g_settings_last_pos, 199
    call identity_runtime_tidy

    ; 10：旧文件成功后侧存写失败；旧摘要侧存不得被下一次启动采用，随后可重试。
    lea rcx, [rel case_stale]
    call configure_case
    call seed_abc
    mov dword [rel g_settings_resume], 1
    mov dword [rel g_settings_theme], 1
    mov dword [rel g_settings_last_track], 1
    mov dword [rel g_settings_last_pos], 345
    call settings_save
    EXPECT_EAX 1
    mov edx, 1
    call set_side_attributes
    EXPECT_EAX 1
    mov dword [rel g_settings_theme], 2
    mov dword [rel g_settings_last_track], 0
    mov dword [rel g_settings_last_pos], 567
    call settings_save
    EXPECT_EAX 1
    EXPECT_DWORD g_settings_identity_save_status, SETTINGS_IDS_SAVE_IO
    call settings_load
    EXPECT_DWORD g_settings_identity_load_status, SETTINGS_IDS_LOAD_DIGEST
    EXPECT_DWORD g_settings_last_track, 0
    EXPECT_DWORD g_settings_last_pos, 567
    EXPECT_DWORD g_settings_theme, 2
    EXPECT_QWORD g_settings_identity_buf+32, 2
    mov edx, 0x80
    call set_side_attributes
    EXPECT_EAX 1
    call settings_save
    EXPECT_EAX 1
    EXPECT_DWORD g_settings_identity_save_status, SETTINGS_IDS_SAVE_ACTIVE
    call identity_runtime_tidy

    ; 11：同摘要保存但当前槽已无 ID，写不活动屏障；重排后不得错绑到 B。
    lea rcx, [rel case_noid]
    call configure_case
    call seed_abc
    mov dword [rel g_settings_resume], 1
    mov dword [rel g_settings_last_track], 1
    mov dword [rel g_settings_last_pos], 401
    call settings_save
    EXPECT_EAX 1
    call identity_runtime_clear_slots
    call settings_save
    EXPECT_EAX 1
    EXPECT_DWORD g_settings_identity_save_status, SETTINGS_IDS_SAVE_NO_ID
    call settings_load
    EXPECT_DWORD g_settings_identity_load_status, SETTINGS_IDS_LOAD_INACTIVE
    EXPECT_DWORD g_settings_last_track, 1
    EXPECT_DWORD g_settings_last_pos, 401
    call identity_runtime_tidy

    ; 12：清库推进 generation；同路径复活原 ID 也不跨代采用旧侧存。
    lea rcx, [rel case_clear]
    call configure_case
    call seed_abc
    mov dword [rel g_settings_resume], 1
    mov dword [rel g_settings_last_track], 1
    mov dword [rel g_settings_last_pos], 612
    call settings_save
    EXPECT_EAX 1
    call identity_runtime_prepare_clear
    EXPECT_EAX 0
    call identity_runtime_clear_slots
    xor ecx, ecx
    lea rdx, [rel path_c]
    call identity_runtime_assign
    mov ecx, 1
    lea rdx, [rel path_a]
    call identity_runtime_assign
    mov ecx, 2
    lea rdx, [rel path_b]
    call identity_runtime_assign
    call settings_load
    EXPECT_DWORD g_settings_identity_load_status, SETTINGS_IDS_LOAD_GENERATION
    EXPECT_DWORD g_settings_last_track, 1
    EXPECT_DWORD g_settings_last_pos, 612
    call identity_runtime_tidy

    ; 13：旧设置缺失时也先识别未来侧存，保存默认设置不得覆盖未知格式。
    lea rcx, [rel case_orphan]
    call configure_case
    xor ecx, ecx
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_OK
    lea rdi, [rel g_settings_identity_buf]
    xor eax, eax
    mov ecx, SETTINGS_IDS_HEADER_SIZE / 8
    cld
    rep stosq
    mov rax, 0x313053444953504D
    mov [rel g_settings_identity_buf], rax
    mov dword [rel g_settings_identity_buf+8], SETTINGS_IDS_VERSION+1
    mov dword [rel g_settings_identity_buf+12], SETTINGS_IDS_HEADER_SIZE
    call write_side_current
    EXPECT_EAX 1
    call settings_load
    EXPECT_DWORD g_settings_identity_load_status, SETTINGS_IDS_LOAD_FUTURE
    EXPECT_DWORD g_settings_identity_save_blocked, 1
    call settings_save
    EXPECT_EAX 1
    EXPECT_DWORD g_settings_identity_save_status, SETTINGS_IDS_SAVE_BLOCKED
    call identity_runtime_tidy

    ; 14：缺失 settings 与默认 last_track=0 不误建活动绑定。
    lea rcx, [rel case_default]
    call configure_case
    xor ecx, ecx
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_OK
    mov dword [rel g_track_count], 0
    call settings_load
    EXPECT_DWORD g_settings_identity_load_status, SETTINGS_IDS_LOAD_ABSENT
    EXPECT_DWORD g_settings_last_track, 0
    EXPECT_DWORD g_settings_last_pos, 0
    call settings_save
    EXPECT_EAX 1
    EXPECT_DWORD g_settings_identity_save_status, SETTINGS_IDS_SAVE_NO_ID
    call settings_load
    EXPECT_DWORD g_settings_identity_load_status, SETTINGS_IDS_LOAD_INACTIVE
    EXPECT_DWORD g_settings_last_track, 0
    EXPECT_DWORD g_settings_last_pos, 0
    call identity_runtime_tidy

.free_done:
    mov rcx, [rel argv_ptr]
    call [__imp_LocalFree]
.done:
    mov ecx, [rel first_fail]
    test ecx, ecx
    jnz .exit
    mov ecx, [rel fail_count]
.exit:
    call [__imp_ExitProcess]
