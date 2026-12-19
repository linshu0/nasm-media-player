; F-11 阶段7隔离集成夹具：所有文件都位于命令行指定的 build\verify 子目录。
bits 64
default rel

MAX_TRACKS equ 256
META_HEADER_BYTES equ 16
META_RECORD_BYTES equ 2080
META_TOTAL_BYTES equ META_HEADER_BYTES + MAX_TRACKS*META_RECORD_BYTES
TRACK_SIZE equ 72
%include "metadata_identity_constants.inc"
%include "track_identity_constants.inc"

extern identity_runtime_init, identity_runtime_tidy, identity_runtime_assign
extern identity_runtime_flush, identity_runtime_prepare_clear
extern identity_runtime_clear_slots
extern metadata_load, metadata_save, metadata_clear_imported, metadata_build_path
extern g_meta_buf, g_meta_path
extern g_meta_identity_buf, g_meta_identity_load_status
extern g_meta_identity_save_status, g_meta_identity_save_blocked
extern metadata_identity_set_checksum, metadata_identity_build_path
extern g_meta_identity_path
extern g_identity_runtime_slot_ids, g_track_count, g_tracks, g_path_buf
extern write_file_atomic
extern __imp_GetCommandLineW, __imp_CommandLineToArgvW, __imp_LocalFree
extern __imp_ExitProcess, __imp_SetFileAttributesW

%assign check_site 0
%macro EXPECT_EAX 1
    %assign check_site check_site + 1
    cmp eax, %1
    je %%ok
    inc dword [rel fail_count]
    cmp dword [rel first_fail], 0
    jne %%ok
    mov eax, check_site
    mov [rel first_fail], eax
%%ok:
%endmacro

%macro EXPECT_DWORD 2
    %assign check_site check_site + 1
    cmp dword [rel %1], %2
    je %%ok
    inc dword [rel fail_count]
    cmp dword [rel first_fail], 0
    jne %%ok
    mov eax, check_site
    mov [rel first_fail], eax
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
    mov eax, check_site
    mov [rel first_fail], eax
%%ok:
%endmacro

%macro EXPECT_PAYLOAD 2
    %assign check_site check_site + 1
    cmp word [rel g_meta_buf + META_HEADER_BYTES + (%1)*META_RECORD_BYTES], %2
    je %%ok
    inc dword [rel fail_count]
    cmp dword [rel first_fail], 0
    jne %%ok
    mov eax, check_site
    mov [rel first_fail], eax
%%ok:
%endmacro

section .bss
align 8
fail_count resd 1
first_fail resd 1
argv_count resd 1
argv_ptr resq 1
saved_qword resq 1

section .data
path_a: dw 'C',':','\','M','u','s','i','c','\','A','.','m','p','3',0
path_b: dw 'C',':','\','M','u','s','i','c','\','B','.','f','l','a','c',0
path_c: dw 'C',':','\','M','u','s','i','c','\','C','.','w','a','v',0

section .text
global f11_metadata_test_entry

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

; rcx=验证根目录（未用），rdx=本案例完整目录。
configure_case:
    sub rsp, 0x38
    mov [rsp+0x20], rdx
    lea rcx, [rel g_path_buf]
    mov rdx, [rsp+0x20]
    call copy_wide
    mov word [rcx-2], '\'
    mov word [rcx], 0
    add rsp, 0x38
    ret

; 第三参数是十进制 mode；EAX=数值。
parse_mode:
    xor eax, eax
.loop:
    movzx ecx, word [rdx]
    test ecx, ecx
    jz .done
    sub ecx, '0'
    imul eax, eax, 10
    add eax, ecx
    add rdx, 2
    jmp .loop
.done:
    ret

zero_meta:
    push rdi
    lea rdi, [rel g_meta_buf]
    xor eax, eax
    mov ecx, META_TOTAL_BYTES / 8
    cld
    rep stosq
    pop rdi
    ret

write_title:
    mov eax, edx
    imul eax, eax, META_RECORD_BYTES
    lea r10, [rel g_meta_buf + META_HEADER_BYTES]
    mov [r10+rax], r8w
    ret

fill_abc:
    sub rsp, 0x28
    call zero_meta
    lea rax, [rel g_meta_buf]
    mov dword [rax], 0x4154454D
    mov dword [rax+4], 2
    mov edx, 0
    mov r8d, 'A'
    call write_title
    mov edx, 1
    mov r8d, 'B'
    call write_title
    mov edx, 2
    mov r8d, 'C'
    call write_title
    add rsp, 0x28
    ret

fill_cab:
    sub rsp, 0x28
    call zero_meta
    lea rax, [rel g_meta_buf]
    mov dword [rax], 0x4154454D
    mov dword [rax+4], 2
    mov edx, 0
    mov r8d, 'C'
    call write_title
    mov edx, 1
    mov r8d, 'A'
    call write_title
    mov edx, 2
    mov r8d, 'B'
    call write_title
    add rsp, 0x28
    ret

; 清掉槽 1 的 payload 后改为 D，模拟跨曲修改。
replace_b_with_d:
    push rdi
    lea rdi, [rel g_meta_buf + META_HEADER_BYTES + META_RECORD_BYTES]
    xor eax, eax
    mov ecx, META_RECORD_BYTES / 8
    cld
    rep stosq
    lea rax, [rel g_meta_buf + META_HEADER_BYTES + META_RECORD_BYTES]
    mov word [rax], 'D'
    pop rdi
    ret

direct_write_old:
    sub rsp, 0x28
    call metadata_build_path
    test eax, eax
    jz .fail
    lea rcx, [rel g_meta_path]
    lea rdx, [rel g_meta_buf]
    mov r8d, META_TOTAL_BYTES
    call write_file_atomic
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

init_new_abc:
    sub rsp, 0x28
    xor ecx, ecx
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_OK
    mov ecx, 0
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

reopen_abc:
    sub rsp, 0x28
    call identity_runtime_tidy
    xor ecx, ecx
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_OK
    mov ecx, 0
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

; 当前槽顺序故意为 C/A/B。
reopen_cab:
    sub rsp, 0x28
    call identity_runtime_tidy
    xor ecx, ecx
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_OK
    mov ecx, 0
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

; 清库后的墓碑按 C/A/B 槽顺序复活；三个返回值必须都是 REVIVED。
revive_cab:
    sub rsp, 0x28
    mov ecx, 0
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    mov ecx, 1
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    mov ecx, 2
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    mov dword [rel g_track_count], 3
    call identity_runtime_flush
    EXPECT_EAX TRACK_IDENTITY_OK
    add rsp, 0x28
    ret

write_side_current:
    sub rsp, 0x28
    call metadata_identity_build_path
    test eax, eax
    jz .fail
    lea rcx, [rel g_meta_identity_path]
    lea rdx, [rel g_meta_identity_buf]
    mov r8d, META_IDS_FILE_SIZE
    call write_file_atomic
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

f11_metadata_test_entry:
    sub rsp, 0x38
    mov dword [rel fail_count], 0
    mov dword [rel first_fail], 0
    call [__imp_GetCommandLineW]
    mov rcx, rax
    lea rdx, [rsp+0x20]
    call [__imp_CommandLineToArgvW]
    test rax, rax
    jz test_exit_fail
    mov [rel argv_ptr], rax
    mov ecx, [rsp+0x20]
    mov [rel argv_count], ecx
    cmp ecx, 4
    jb test_exit_fail
    mov rax, [rel argv_ptr]
    mov rcx, [rax+8]
    mov rdx, [rax+16]
    call configure_case
    mov rax, [rel argv_ptr]
    mov rdx, [rax+24]
    call parse_mode
    cmp eax, 1
    je test_mode_1
    cmp eax, 2
    je test_mode_2
    cmp eax, 3
    je test_mode_3
    cmp eax, 4
    je test_mode_4
    cmp eax, 5
    je test_mode_5
    cmp eax, 6
    je test_mode_6
    cmp eax, 7
    je test_mode_7
    cmp eax, 8
    je test_mode_8
    cmp eax, 9
    je test_mode_9
    cmp eax, 10
    je test_mode_10
    cmp eax, 11
    je test_mode_11
    cmp eax, 12
    je test_mode_12
    cmp eax, 13
    je test_mode_13
    cmp eax, 14
    je test_mode_14
    cmp eax, 15
    je test_mode_15
    cmp eax, 16
    je test_mode_16
    jmp test_exit_fail

test_mode_1:
    call init_new_abc
    call fill_abc
    call direct_write_old
    EXPECT_EAX 1
    call zero_meta
    call metadata_load
    EXPECT_DWORD g_meta_identity_load_status,META_IDS_LOAD_ABSENT
    EXPECT_PAYLOAD 0,'A'
    EXPECT_PAYLOAD 1,'B'
    EXPECT_PAYLOAD 2,'C'
    jmp test_done
test_mode_2:
    call init_new_abc
    call fill_abc
    call metadata_save
    EXPECT_EAX 1
    EXPECT_DWORD g_meta_identity_save_status,META_IDS_SAVE_ACTIVE
    call reopen_abc
    call zero_meta
    call metadata_load
    EXPECT_DWORD g_meta_identity_load_status,META_IDS_LOAD_APPLIED
    EXPECT_PAYLOAD 0,'A'
    EXPECT_PAYLOAD 1,'B'
    EXPECT_PAYLOAD 2,'C'
    jmp test_done
test_mode_3:
    call init_new_abc
    call fill_abc
    call metadata_save
    EXPECT_EAX 1
    call reopen_cab
    call zero_meta
    call metadata_load
    EXPECT_DWORD g_meta_identity_load_status,META_IDS_LOAD_APPLIED
    EXPECT_PAYLOAD 0,'C'
    EXPECT_PAYLOAD 1,'A'
    EXPECT_PAYLOAD 2,'B'
    lea rax, [rel g_meta_buf + META_HEADER_BYTES]
    lea rdx, [rel g_tracks]
    cmp [rdx], rax
    je .apply_ok
    inc dword [rel fail_count]
    mov dword [rel first_fail], 9999
.apply_ok:
    jmp test_done
test_mode_4:
    call init_new_abc
    call fill_abc
    call metadata_save
    EXPECT_EAX 1
    mov rax, [rel g_meta_identity_buf + META_IDS_HDR_DIGEST]
    mov [rel saved_qword], rax
    call replace_b_with_d
    call metadata_save
    EXPECT_EAX 1
    mov rax, [rel g_meta_identity_buf + META_IDS_HDR_DIGEST]
    cmp rax, [rel saved_qword]
    jne .digest_changed
    inc dword [rel fail_count]
    mov dword [rel first_fail], 9998
.digest_changed:
    call reopen_abc
    call zero_meta
    call metadata_load
    EXPECT_DWORD g_meta_identity_load_status,META_IDS_LOAD_APPLIED
    EXPECT_PAYLOAD 0,'A'
    EXPECT_PAYLOAD 1,'D'
    EXPECT_PAYLOAD 2,'C'
    jmp test_done
test_mode_5:
    call init_new_abc
    call fill_abc
    call metadata_save
    EXPECT_EAX 1
    EXPECT_DWORD g_meta_identity_save_status,META_IDS_SAVE_ACTIVE
    mov qword [rel g_identity_runtime_slot_ids+8], 0
    call replace_b_with_d
    call metadata_save
    EXPECT_EAX 1
    EXPECT_DWORD g_meta_identity_save_status,META_IDS_SAVE_NO_ID
    EXPECT_DWORD g_meta_identity_buf+META_IDS_HDR_FLAGS,META_IDS_FLAG_INACTIVE
    EXPECT_DWORD g_meta_identity_buf+META_IDS_HDR_COUNT,0
    call reopen_cab
    call zero_meta
    call metadata_load
    EXPECT_DWORD g_meta_identity_load_status,META_IDS_LOAD_INACTIVE
    EXPECT_PAYLOAD 0,'A'
    EXPECT_PAYLOAD 1,'D'
    EXPECT_PAYLOAD 2,'C'
    jmp test_done
test_mode_6:
    call init_new_abc
    call fill_abc
    call metadata_save
    EXPECT_EAX 1
    mov rax, [rel g_meta_identity_buf + META_IDS_RECORDS]
    mov [rel g_meta_identity_buf + META_IDS_RECORDS + 8], rax
    call metadata_identity_set_checksum
    call write_side_current
    EXPECT_EAX 1
    call reopen_cab
    call zero_meta
    call metadata_load
    EXPECT_DWORD g_meta_identity_load_status,META_IDS_LOAD_DUPLICATE
    EXPECT_PAYLOAD 0,'A'
    EXPECT_PAYLOAD 1,'B'
    EXPECT_PAYLOAD 2,'C'
    jmp test_done
test_mode_7:
    call init_new_abc
    call fill_abc
    call metadata_save
    EXPECT_EAX 1
    mov qword [rel g_meta_identity_buf + META_IDS_RECORDS + 16], 0
    call metadata_identity_set_checksum
    call write_side_current
    EXPECT_EAX 1
    call reopen_cab
    call zero_meta
    call metadata_load
    EXPECT_DWORD g_meta_identity_load_status,META_IDS_LOAD_NO_ID
    EXPECT_PAYLOAD 0,'A'
    EXPECT_PAYLOAD 1,'B'
    EXPECT_PAYLOAD 2,'C'
    jmp test_done
test_mode_8:
    call init_new_abc
    call fill_abc
    call metadata_save
    EXPECT_EAX 1
    call reopen_cab
    mov rax, [rel g_identity_runtime_slot_ids]
    mov [rel g_identity_runtime_slot_ids+24], rax
    mov qword [rel g_identity_runtime_slot_ids], 0
    call zero_meta
    call metadata_load
    EXPECT_DWORD g_meta_identity_load_status,META_IDS_LOAD_OUT_OF_RANGE
    EXPECT_PAYLOAD 0,'A'
    EXPECT_PAYLOAD 1,'B'
    EXPECT_PAYLOAD 2,'C'
    jmp test_done
test_mode_9:
    call init_new_abc
    call fill_abc
    call metadata_save
    EXPECT_EAX 1
    call reopen_cab
    mov qword [rel g_identity_runtime_slot_ids], 0
    call zero_meta
    call metadata_load
    EXPECT_DWORD g_meta_identity_load_status,META_IDS_LOAD_UNRESOLVED
    EXPECT_PAYLOAD 0,'A'
    EXPECT_PAYLOAD 1,'B'
    EXPECT_PAYLOAD 2,'C'
    jmp test_done
test_mode_10:
    call init_new_abc
    call fill_abc
    call metadata_save
    EXPECT_EAX 1
    xor byte [rel g_meta_identity_buf + META_IDS_RECORDS], 1
    call write_side_current
    EXPECT_EAX 1
    call zero_meta
    call metadata_load
    EXPECT_DWORD g_meta_identity_load_status,META_IDS_LOAD_CORRUPT
    EXPECT_DWORD g_meta_identity_save_blocked,1
    call metadata_save
    EXPECT_EAX 1
    EXPECT_DWORD g_meta_identity_save_status,META_IDS_SAVE_BLOCKED
    jmp test_done
test_mode_11:
    call init_new_abc
    call fill_abc
    call metadata_save
    EXPECT_EAX 1
    mov dword [rel g_meta_identity_buf + META_IDS_HDR_VERSION], 2
    call write_side_current
    EXPECT_EAX 1
    call zero_meta
    call metadata_load
    EXPECT_DWORD g_meta_identity_load_status,META_IDS_LOAD_FUTURE
    EXPECT_DWORD g_meta_identity_save_blocked,1
    call metadata_save
    EXPECT_EAX 1
    EXPECT_DWORD g_meta_identity_save_status,META_IDS_SAVE_BLOCKED
    jmp test_done
test_mode_12:
    call init_new_abc
    call fill_abc
    call metadata_save
    EXPECT_EAX 1
    inc qword [rel g_meta_identity_buf + META_IDS_HDR_GENERATION]
    call metadata_identity_set_checksum
    call write_side_current
    EXPECT_EAX 1
    call reopen_cab
    call zero_meta
    call metadata_load
    EXPECT_DWORD g_meta_identity_load_status,META_IDS_LOAD_GENERATION
    EXPECT_PAYLOAD 0,'A'
    EXPECT_PAYLOAD 1,'B'
    EXPECT_PAYLOAD 2,'C'
    jmp test_done
test_mode_13:
    call init_new_abc
    call fill_abc
    call metadata_save
    EXPECT_EAX 1
    call replace_b_with_d
    call direct_write_old
    EXPECT_EAX 1
    call reopen_cab
    call zero_meta
    call metadata_load
    EXPECT_DWORD g_meta_identity_load_status,META_IDS_LOAD_DIGEST
    EXPECT_PAYLOAD 0,'A'
    EXPECT_PAYLOAD 1,'D'
    EXPECT_PAYLOAD 2,'C'
    jmp test_done
test_mode_14:
    call init_new_abc
    call fill_abc
    call metadata_save
    EXPECT_EAX 1
    mov rax, [rel g_meta_identity_buf + META_IDS_HDR_GENERATION]
    mov [rel saved_qword], rax
    call identity_runtime_prepare_clear
    EXPECT_EAX 0
    call identity_runtime_clear_slots
    mov dword [rel g_track_count], 0
    call metadata_clear_imported
    EXPECT_EAX 1
    EXPECT_DWORD g_meta_identity_save_status,META_IDS_SAVE_ACTIVE
    EXPECT_DWORD g_meta_identity_buf+META_IDS_HDR_FLAGS,META_IDS_FLAG_ACTIVE
    EXPECT_DWORD g_meta_identity_buf+META_IDS_HDR_COUNT,0
    mov rax, [rel g_meta_identity_buf + META_IDS_HDR_GENERATION]
    cmp rax, [rel saved_qword]
    ja .clear_generation_ok
    inc dword [rel fail_count]
    mov dword [rel first_fail], 9997
.clear_generation_ok:
    EXPECT_PAYLOAD 0,0
    EXPECT_PAYLOAD 1,0
    EXPECT_PAYLOAD 2,0
    call metadata_load
    EXPECT_DWORD g_meta_identity_load_status,META_IDS_LOAD_APPLIED
    jmp test_done
test_mode_15:
    call init_new_abc
    call fill_abc
    call metadata_save
    EXPECT_EAX 1
    call replace_b_with_d
    call metadata_identity_build_path
    lea rcx, [rel g_meta_identity_path]
    mov edx, 1
    call [__imp_SetFileAttributesW]
    test eax, eax
    jnz .readonly_ready
    inc dword [rel fail_count]
    mov dword [rel first_fail], 9996
.readonly_ready:
    call metadata_save
    EXPECT_EAX 1
    EXPECT_DWORD g_meta_identity_save_status,META_IDS_SAVE_IO
    EXPECT_PAYLOAD 1,'D'
    lea rcx, [rel g_meta_identity_path]
    mov edx, 0x80
    call [__imp_SetFileAttributesW]
    jmp test_done
test_mode_16:
    call init_new_abc
    call fill_abc
    call metadata_save
    EXPECT_EAX 1
    call identity_runtime_prepare_clear
    EXPECT_EAX 0
    call identity_runtime_clear_slots
    mov dword [rel g_track_count], 0
    call metadata_clear_imported
    EXPECT_EAX 1
    call revive_cab
    call fill_cab
    call metadata_save
    EXPECT_EAX 1
    call reopen_abc
    call zero_meta
    call metadata_load
    EXPECT_DWORD g_meta_identity_load_status,META_IDS_LOAD_APPLIED
    EXPECT_PAYLOAD 0,'A'
    EXPECT_PAYLOAD 1,'B'
    EXPECT_PAYLOAD 2,'C'
    jmp test_done

test_done:
    mov rcx, [rel argv_ptr]
    call [__imp_LocalFree]
    mov eax, [rel first_fail]
    cmp dword [rel fail_count], 0
    jne .finish
    xor eax, eax
.finish:
    mov ecx, eax
    call [__imp_ExitProcess]
test_exit_fail:
    mov ecx, 65000
    call [__imp_ExitProcess]
