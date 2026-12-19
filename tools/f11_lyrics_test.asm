; F-11 阶段8隔离夹具：所有文件仅位于命令行参数指定的验证目录。
bits 64
default rel

MAX_TRACKS equ 256
TRACK_COUNT equ 0
LYRIC_RAW_BYTES equ 4096
LYRIC_TOTAL_BYTES equ 16 + MAX_TRACKS*LYRIC_RAW_BYTES

%include "lyrics_identity_constants.inc"
%include "track_identity_constants.inc"

extern identity_runtime_init, identity_runtime_tidy, identity_runtime_assign
extern identity_runtime_flush, identity_runtime_prepare_clear
extern identity_runtime_clear_slots
extern lyrics_load, lyrics_save, lyrics_clear_imported, lyrics_build_path
extern lyrics_identity_build_path, lyrics_identity_set_checksum
extern parse_lrc_time_span
extern g_lyrics_buf, g_lyrics_path, g_lyrics_identity_path, g_lyrics_identity_buf
extern g_lyrics_identity_load_status, g_lyrics_identity_save_status
extern g_lyrics_identity_save_blocked, g_identity_runtime_slot_ids
extern g_lyrics_identity_binding_untrusted
extern g_track_count, g_path_buf, g_lrc_loaded, g_lrc_dirty
extern write_file_atomic
extern __imp_GetCommandLineW, __imp_CommandLineToArgvW, __imp_LocalFree
extern __imp_ExitProcess, __imp_DeleteFileW, __imp_CreateDirectoryW
extern __imp_RemoveDirectoryW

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
case_reorder:   dw 'r','e','o','r','d','e','r',0
case_duplicate: dw 'd','u','p','l','i','c','a','t','e',0
case_oor:       dw 'o','o','r',0
case_missing:   dw 'm','i','s','s','i','n','g',0
case_orphan:    dw 'o','r','p','h','a','n',0
case_corrupt:   dw 'c','o','r','r','u','p','t',0
case_future:    dw 'f','u','t','u','r','e',0
case_digest:    dw 'd','i','g','e','s','t',0
case_generation:dw 'g','e','n','e','r','a','t','i','o','n',0
case_clear:     dw 'c','l','e','a','r',0
case_revive:    dw 'r','e','v','i','v','e',0
case_noid:      dw 'n','o','i','d',0
case_sidefail:  dw 's','i','d','e','f','a','i','l',0

path_a: dw 'C',':','\','M','u','s','i','c','\','A','.','m','p','3',0
path_b: dw 'C',':','\','M','u','s','i','c','\','B','.','f','l','a','c',0
path_c: dw 'C',':','\','M','u','s','i','c','\','C','.','w','a','v',0
lyric_a: dw '[', '0','0',':','0','0',']',' ','A',' ',0
lyric_b: dw '[', '0','0',':','0','0',']',' ','B',' ',0
lyric_c: dw '[', '0','0',':','0','0',']',' ','C',' ',0
lyric_new: dw '[', '0','0',':','0','1',']',' ','N','E','W',0
lyric_edit: dw '[', '0','0',':','0','2',']',' ','E','D','I','T',0
tmp_suffix: dw '.','t','m','p',0

time_ok:   dw '3','5','7','9','1','3','9',':','2','4','.','7',0
time_big:  dw '3','5','7','9','1','3','9',':','2','5',0
time_frac: dw '3','5','7','9','1','3','9',':','2','4','.','8',0
time_long: dw '9','9','9','9','9','9','9','9','9','9','9','9','9','9','9','9','9','9','9','9',':','0','0',0

section .text
global f11_lyrics_test_entry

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

; rcx=案例名；在 g_path_buf 形成 base\case\，供所有产品路径 helper 使用。
configure_case:
    sub rsp, 0x28
    ; 每个案例模拟一次独立进程启动，清除上一案例加载器的写封锁诊断态。
    mov dword [rel g_lyrics_identity_save_blocked], 0
    mov dword [rel g_lyrics_identity_binding_untrusted], 0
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
    lea rcx, [rel g_path_buf]
.tail:
    cmp word [rcx], 0
    je .tail_slash
    add rcx, 2
    jmp .tail
.tail_slash:
    mov word [rcx], '\'
    mov word [rcx+2], 0
    add rsp, 0x28
    ret

clear_domain:
    push rdi
    lea rdi, [rel g_lyrics_buf]
    xor eax, eax
    mov ecx, LYRIC_TOTAL_BYTES / 8
    cld
    rep stosq
    pop rdi
    ret

; ecx=槽，rdx=UTF-16 文本；整槽先清零再复制。
write_lyric:
    mov eax, ecx
    imul eax, eax, LYRIC_RAW_BYTES
    lea r8, [rel g_lyrics_buf]
    add r8, 16
    add r8, rax
    push rdi
    mov rdi, r8
    xor eax, eax
    mov ecx, LYRIC_RAW_BYTES / 8
    cld
    rep stosq
    pop rdi
    mov r9, r8
.copy:
    mov ax, [rdx]
    mov [r9], ax
    add rdx, 2
    add r9, 2
    test ax, ax
    jnz .copy
    ret

; ecx=槽，rdx=期望 UTF-16 文本；完全相等返回 1。
verify_lyric:
    mov eax, ecx
    imul eax, eax, LYRIC_RAW_BYTES
    lea r8, [rel g_lyrics_buf]
    add r8, 16
    add r8, rax
.loop:
    movzx eax, word [r8]
    movzx r9d, word [rdx]
    cmp eax, r9d
    jne .bad
    add r8, 2
    add rdx, 2
    test eax, eax
    jnz .loop
    mov eax, 1
    ret
.bad:
    xor eax, eax
    ret

; rcx=宽字符串，rdx=末尾 NUL 指针。
wide_end:
    mov rdx, rcx
.loop:
    cmp word [rdx], 0
    je .done
    add rdx, 2
    jmp .loop
.done:
    ret

seed_abc:
    sub rsp, 0x28
    xor ecx, ecx
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_OK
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

reopen_abc:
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

reopen_cab:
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
    call lyrics_identity_build_path
    test eax, eax
    jz .fail
    lea rcx, [rel g_lyrics_identity_path]
    lea rdx, [rel g_lyrics_identity_buf]
    mov r8d, LYRICS_IDS_FILE_SIZE
    call write_file_atomic
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

delete_side:
    sub rsp, 0x28
    call lyrics_identity_build_path
    test eax, eax
    jz .fail
    lea rcx, [rel g_lyrics_identity_path]
    call [__imp_DeleteFileW]
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

block_side_tmp:
    sub rsp, 0x28
    call lyrics_identity_build_path
    test eax, eax
    jz .fail
    lea rcx, [rel g_lyrics_identity_path]
.end:
    cmp word [rcx], 0
    je .copy
    add rcx, 2
    jmp .end
.copy:
    lea rdx, [rel tmp_suffix]
    call append_wide
    lea rcx, [rel g_lyrics_identity_path]
    xor edx, edx
    call [__imp_CreateDirectoryW]
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

unblock_side_tmp:
    sub rsp, 0x28
    call lyrics_identity_build_path
    test eax, eax
    jz .fail
    lea rcx, [rel g_lyrics_identity_path]
.end:
    cmp word [rcx], 0
    je .copy
    add rcx, 2
    jmp .end
.copy:
    lea rdx, [rel tmp_suffix]
    call append_wide
    lea rcx, [rel g_lyrics_identity_path]
    call [__imp_RemoveDirectoryW]
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

harness_fnv:
    mov rax, r8
    mov r9, 0x00000100000001B3
    test edx, edx
    jz .done
.loop:
    movzx r10d, byte [rcx]
    xor rax, r10
    imul rax, r9
    inc rcx
    dec edx
    jnz .loop
.done:
    ret

f11_lyrics_test_entry:
    sub rsp, 0x38
    mov dword [rel fail_count], 0
    mov dword [rel first_fail], 0
    call [__imp_GetCommandLineW]
    mov rcx, rax
    lea rdx, [rsp+0x20]
    call [__imp_CommandLineToArgvW]
    test rax, rax
    jz .finish
    mov [rel argv_ptr], rax
    cmp dword [rsp+0x20], 2
    jl .free_done
    mov rax, [rel argv_ptr]
    mov rdx, [rax+8]
    lea rcx, [rel base_path]
    call copy_wide

    ; 1：旧 v3 无侧存完全兼容，原槽歌词保持不变。
    lea rcx, [rel case_legacy]
    call configure_case
    call clear_domain
    call seed_abc
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call write_lyric
    mov ecx, 1
    lea rdx, [rel lyric_b]
    call write_lyric
    mov ecx, 2
    lea rdx, [rel lyric_c]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    call delete_side
    EXPECT_EAX 1
    call clear_domain
    call lyrics_load
    EXPECT_DWORD g_lyrics_identity_load_status, LYRICS_IDS_LOAD_ABSENT
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call verify_lyric
    EXPECT_EAX 1
    mov ecx, 1
    lea rdx, [rel lyric_b]
    call verify_lyric
    EXPECT_EAX 1
    call identity_runtime_tidy

    ; 2：保存重载与同顺序 ID 映射。
    lea rcx, [rel case_roundtrip]
    call configure_case
    call clear_domain
    call seed_abc
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call write_lyric
    mov ecx, 1
    lea rdx, [rel lyric_b]
    call write_lyric
    mov ecx, 2
    lea rdx, [rel lyric_c]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    EXPECT_DWORD g_lyrics_identity_save_status, LYRICS_IDS_SAVE_ACTIVE
    call identity_runtime_tidy
    call reopen_abc
    call clear_domain
    call lyrics_load
    EXPECT_DWORD g_lyrics_identity_load_status, LYRICS_IDS_LOAD_APPLIED
    mov ecx, 1
    lea rdx, [rel lyric_b]
    call verify_lyric
    EXPECT_EAX 1
    call identity_runtime_tidy

    ; 3：内存槽重排为 C/A/B，歌词按稳定 ID 落到 C/A/B。
    lea rcx, [rel case_reorder]
    call configure_case
    call clear_domain
    call seed_abc
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call write_lyric
    mov ecx, 1
    lea rdx, [rel lyric_b]
    call write_lyric
    mov ecx, 2
    lea rdx, [rel lyric_c]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    call identity_runtime_tidy
    call reopen_cab
    call clear_domain
    call lyrics_load
    EXPECT_DWORD g_lyrics_identity_load_status, LYRICS_IDS_LOAD_APPLIED
    xor ecx, ecx
    lea rdx, [rel lyric_c]
    call verify_lyric
    EXPECT_EAX 1
    mov ecx, 1
    lea rdx, [rel lyric_a]
    call verify_lyric
    EXPECT_EAX 1
    mov ecx, 2
    lea rdx, [rel lyric_b]
    call verify_lyric
    EXPECT_EAX 1
    call identity_runtime_tidy

    ; 4：侧存重复 ID，整域回退到旧槽 A/B/C。
    lea rcx, [rel case_duplicate]
    call configure_case
    call clear_domain
    call seed_abc
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call write_lyric
    mov ecx, 1
    lea rdx, [rel lyric_b]
    call write_lyric
    mov ecx, 2
    lea rdx, [rel lyric_c]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    mov rax, [rel g_lyrics_identity_buf + LYRICS_IDS_RECORDS + 8]
    mov [rel g_lyrics_identity_buf + LYRICS_IDS_RECORDS + 16], rax
    call lyrics_identity_set_checksum
    call write_side_current
    EXPECT_EAX 1
    call identity_runtime_tidy
    call reopen_cab
    call clear_domain
    call lyrics_load
    EXPECT_DWORD g_lyrics_identity_load_status, LYRICS_IDS_LOAD_DUPLICATE
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call verify_lyric
    EXPECT_EAX 1
    call identity_runtime_tidy

    ; 5：越界/已删除目标不得重排，整域回退。
    lea rcx, [rel case_oor]
    call configure_case
    call clear_domain
    call seed_abc
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call write_lyric
    mov ecx, 1
    lea rdx, [rel lyric_b]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    mov qword [rel g_lyrics_identity_buf + LYRICS_IDS_RECORDS + 16], 999
    call lyrics_identity_set_checksum
    call write_side_current
    EXPECT_EAX 1
    call identity_runtime_tidy
    call reopen_cab
    call clear_domain
    call lyrics_load
    EXPECT_DWORD g_lyrics_identity_load_status, LYRICS_IDS_LOAD_UNRESOLVED
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call verify_lyric
    EXPECT_EAX 1
    call identity_runtime_tidy

    ; 6：完整标志下缺一条 ID，拒绝部分混合。
    lea rcx, [rel case_missing]
    call configure_case
    call clear_domain
    call seed_abc
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call write_lyric
    mov ecx, 1
    lea rdx, [rel lyric_b]
    call write_lyric
    mov ecx, 2
    lea rdx, [rel lyric_c]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    mov qword [rel g_lyrics_identity_buf + LYRICS_IDS_RECORDS + 16], 0
    mov dword [rel g_lyrics_identity_buf + LYRICS_IDS_HDR_COUNT], 2
    call lyrics_identity_set_checksum
    call write_side_current
    EXPECT_EAX 1
    call identity_runtime_tidy
    call reopen_cab
    call clear_domain
    call lyrics_load
    EXPECT_DWORD g_lyrics_identity_load_status, LYRICS_IDS_LOAD_COUNT
    mov ecx, 2
    lea rdx, [rel lyric_c]
    call verify_lyric
    EXPECT_EAX 1
    call identity_runtime_tidy

    ; 7：旧文件含库外孤儿载荷；摘要一致也整域回退，不丢孤儿或部分混合。
    lea rcx, [rel case_orphan]
    call configure_case
    call clear_domain
    call seed_abc
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call write_lyric
    mov ecx, 1
    lea rdx, [rel lyric_b]
    call write_lyric
    mov ecx, 2
    lea rdx, [rel lyric_c]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    mov ecx, 200
    lea rdx, [rel lyric_new]
    call write_lyric
    ; 直接更新旧 DAT，并手工把侧存摘要改成相符，专门验证加载器的孤儿门。
    call lyrics_build_path
    lea rcx, [rel g_lyrics_path]
    lea rdx, [rel g_lyrics_buf]
    mov r8d, LYRIC_TOTAL_BYTES
    call write_file_atomic
    EXPECT_EAX 1
    lea rcx, [rel g_lyrics_buf]
    mov edx, LYRIC_TOTAL_BYTES
    mov r8, 0xCBF29CE484222325
    call harness_fnv
    mov [rel g_lyrics_identity_buf + LYRICS_IDS_HDR_DIGEST], rax
    call lyrics_identity_set_checksum
    call write_side_current
    EXPECT_EAX 1
    call identity_runtime_tidy
    call reopen_cab
    call clear_domain
    call lyrics_load
    EXPECT_DWORD g_lyrics_identity_load_status, LYRICS_IDS_LOAD_ORPHAN
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call verify_lyric
    EXPECT_EAX 1
    mov ecx, 200
    lea rdx, [rel lyric_new]
    call verify_lyric
    EXPECT_EAX 1
    call identity_runtime_tidy

    ; 8：损坏侧存回退并封锁覆盖；普通旧 DAT 保存仍成功。
    lea rcx, [rel case_corrupt]
    call configure_case
    call clear_domain
    call seed_abc
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call write_lyric
    mov ecx, 1
    lea rdx, [rel lyric_b]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    xor byte [rel g_lyrics_identity_buf], 1
    call write_side_current
    EXPECT_EAX 1
    call identity_runtime_tidy
    call reopen_cab
    call clear_domain
    call lyrics_load
    EXPECT_DWORD g_lyrics_identity_load_status, LYRICS_IDS_LOAD_CORRUPT
    EXPECT_DWORD g_lyrics_identity_save_blocked, 1
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call verify_lyric
    EXPECT_EAX 1
    call lyrics_save
    EXPECT_EAX 1
    EXPECT_DWORD g_lyrics_identity_save_status, LYRICS_IDS_SAVE_BLOCKED
    call identity_runtime_tidy

    ; 9：未来版本同样回退、封锁，不覆盖未知侧存。
    lea rcx, [rel case_future]
    call configure_case
    call clear_domain
    call seed_abc
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    mov dword [rel g_lyrics_identity_buf + LYRICS_IDS_HDR_VERSION], LYRICS_IDS_VERSION+1
    call lyrics_identity_set_checksum
    call write_side_current
    EXPECT_EAX 1
    call identity_runtime_tidy
    call reopen_cab
    call clear_domain
    call lyrics_load
    EXPECT_DWORD g_lyrics_identity_load_status, LYRICS_IDS_LOAD_FUTURE
    EXPECT_DWORD g_lyrics_identity_save_blocked, 1
    call lyrics_save
    EXPECT_EAX 1
    EXPECT_DWORD g_lyrics_identity_save_status, LYRICS_IDS_SAVE_BLOCKED
    call identity_runtime_tidy

    ; 10：摘要失配回退并保持旧槽。
    lea rcx, [rel case_digest]
    call configure_case
    call clear_domain
    call seed_abc
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call write_lyric
    mov ecx, 1
    lea rdx, [rel lyric_b]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    inc qword [rel g_lyrics_identity_buf + LYRICS_IDS_HDR_DIGEST]
    call lyrics_identity_set_checksum
    call write_side_current
    EXPECT_EAX 1
    call identity_runtime_tidy
    call reopen_cab
    call clear_domain
    call lyrics_load
    EXPECT_DWORD g_lyrics_identity_load_status, LYRICS_IDS_LOAD_DIGEST
    mov ecx, 1
    lea rdx, [rel lyric_b]
    call verify_lyric
    EXPECT_EAX 1
    call identity_runtime_tidy

    ; 11：清库推进 generation；旧侧存失效，同路径复活原 ID 后新快照可恢复。
    lea rcx, [rel case_generation]
    call configure_case
    call clear_domain
    call seed_abc
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call write_lyric
    mov ecx, 1
    lea rdx, [rel lyric_b]
    call write_lyric
    mov ecx, 2
    lea rdx, [rel lyric_c]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    call identity_runtime_prepare_clear
    EXPECT_EAX TRACK_IDENTITY_OK
    call identity_runtime_clear_slots
    xor ecx, ecx
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    EXPECT_QWORD g_identity_runtime_slot_ids, 3
    mov ecx, 1
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    mov ecx, 2
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    call clear_domain
    call lyrics_load
    EXPECT_DWORD g_lyrics_identity_load_status, LYRICS_IDS_LOAD_GENERATION
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call verify_lyric
    EXPECT_EAX 1
    ; 回退载荷即使重排回原槽，也不能在当前进程被提升为新代绑定。
    call identity_runtime_clear_slots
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
    call lyrics_save
    EXPECT_EAX 1
    EXPECT_DWORD g_lyrics_identity_save_status, LYRICS_IDS_SAVE_BARRIER
    call identity_runtime_tidy
    call reopen_cab
    call clear_domain
    call lyrics_load
    EXPECT_DWORD g_lyrics_identity_load_status, LYRICS_IDS_LOAD_INACTIVE
    mov ecx, 1
    lea rdx, [rel lyric_b]
    call verify_lyric
    EXPECT_EAX 1
    call identity_runtime_tidy

    ; 12：生产清库顺序先推进代次、清 ID，再由歌词保存写新代空屏障。
    lea rcx, [rel case_clear]
    call configure_case
    call clear_domain
    call seed_abc
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    call identity_runtime_prepare_clear
    EXPECT_EAX TRACK_IDENTITY_OK
    call identity_runtime_clear_slots
    mov dword [rel g_track_count], 0
    call lyrics_clear_imported
    EXPECT_DWORD g_lyrics_identity_save_status, LYRICS_IDS_SAVE_BARRIER
    call clear_domain
    call lyrics_load
    EXPECT_DWORD g_lyrics_identity_load_status, LYRICS_IDS_LOAD_INACTIVE
    call identity_runtime_tidy

    ; 13：清库屏障形成空且受信的干净基线；墓碑复活原 ID 后，新建歌词可安全
    ; 生成下一代快照，并在槽位重排后仍跟到同路径曲目。
    lea rcx, [rel case_revive]
    call configure_case
    call clear_domain
    call seed_abc
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    call identity_runtime_prepare_clear
    EXPECT_EAX TRACK_IDENTITY_OK
    call identity_runtime_clear_slots
    mov dword [rel g_track_count], 0
    call lyrics_clear_imported
    EXPECT_DWORD g_lyrics_identity_save_status, LYRICS_IDS_SAVE_BARRIER
    xor ecx, ecx
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    EXPECT_QWORD g_identity_runtime_slot_ids, 1
    mov ecx, 1
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    mov ecx, 2
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    mov dword [rel g_track_count], 3
    xor ecx, ecx
    lea rdx, [rel lyric_new]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    EXPECT_DWORD g_lyrics_identity_save_status, LYRICS_IDS_SAVE_ACTIVE
    call identity_runtime_tidy
    call reopen_cab
    call clear_domain
    call lyrics_load
    EXPECT_DWORD g_lyrics_identity_load_status, LYRICS_IDS_LOAD_APPLIED
    mov ecx, 1
    lea rdx, [rel lyric_new]
    call verify_lyric
    EXPECT_EAX 1
    call identity_runtime_tidy

    ; 14：当前槽无 ID 时写屏障；即使稍后恢复同槽映射也不能误绑保存时代次。
    lea rcx, [rel case_noid]
    call configure_case
    call clear_domain
    call seed_abc
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call write_lyric
    mov ecx, 1
    lea rdx, [rel lyric_b]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    call identity_runtime_clear_slots
    mov ecx, 1
    lea rdx, [rel lyric_new]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    EXPECT_DWORD g_lyrics_identity_save_status, LYRICS_IDS_SAVE_BARRIER
    xor ecx, ecx
    lea rdx, [rel path_a]
    call identity_runtime_assign
    mov ecx, 1
    lea rdx, [rel path_b]
    call identity_runtime_assign
    mov ecx, 2
    lea rdx, [rel path_c]
    call identity_runtime_assign
    call clear_domain
    call lyrics_load
    EXPECT_DWORD g_lyrics_identity_load_status, LYRICS_IDS_LOAD_INACTIVE
    mov ecx, 1
    lea rdx, [rel lyric_new]
    call verify_lyric
    EXPECT_EAX 1
    call identity_runtime_tidy

    ; 15：旧 DAT 已成功后侧存写失败；普通保存仍成功，解析标记不变，随后可重试。
    lea rcx, [rel case_sidefail]
    call configure_case
    call clear_domain
    call seed_abc
    xor ecx, ecx
    lea rdx, [rel lyric_a]
    call write_lyric
    mov ecx, 1
    lea rdx, [rel lyric_b]
    call write_lyric
    call lyrics_save
    EXPECT_EAX 1
    mov ecx, 1
    lea rdx, [rel lyric_edit]
    call write_lyric
    mov dword [rel g_lrc_dirty], 1
    call block_side_tmp
    EXPECT_EAX 1
    call lyrics_save
    EXPECT_EAX 1
    EXPECT_DWORD g_lyrics_identity_save_status, LYRICS_IDS_SAVE_IO
    EXPECT_DWORD g_lrc_dirty, 1
    call unblock_side_tmp
    EXPECT_EAX 1
    call lyrics_save
    EXPECT_EAX 1
    EXPECT_DWORD g_lyrics_identity_save_status, LYRICS_IDS_SAVE_ACTIVE
    call identity_runtime_tidy
    call reopen_abc
    call clear_domain
    call lyrics_load
    EXPECT_DWORD g_lyrics_identity_load_status, LYRICS_IDS_LOAD_APPLIED
    mov ecx, 1
    lea rdx, [rel lyric_edit]
    call verify_lyric
    EXPECT_EAX 1
    call identity_runtime_tidy

    ; 16：F-12 歌词时间解析越界修复回归样本。
    lea rcx, [rel time_ok]
    call wide_end
    lea rcx, [rel time_ok]
    call parse_lrc_time_span
    EXPECT_EAX 2147483647
    lea rcx, [rel time_big]
    call wide_end
    lea rcx, [rel time_big]
    call parse_lrc_time_span
    EXPECT_EAX -1
    lea rcx, [rel time_frac]
    call wide_end
    lea rcx, [rel time_frac]
    call parse_lrc_time_span
    EXPECT_EAX -1
    lea rcx, [rel time_long]
    call wide_end
    lea rcx, [rel time_long]
    call parse_lrc_time_span
    EXPECT_EAX -1

.free_done:
    mov rcx, [rel argv_ptr]
    call [__imp_LocalFree]
.finish:
    mov ecx, [rel first_fail]
    test ecx, ecx
    jnz .exit
    mov ecx, [rel fail_count]
.exit:
    call [__imp_ExitProcess]
