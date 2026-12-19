; F-11 阶段4隔离夹具：自定义顺序与历史的侧存闭环，仅使用验证目录语料。
bits 64
default rel

MAX_TRACKS equ 256
%include "ordered_identity_constants.inc"
%include "track_identity_constants.inc"

extern identity_runtime_init, identity_runtime_tidy
extern identity_runtime_assign, identity_runtime_prepare_clear
extern identity_runtime_clear_slots, identity_runtime_get_track_id
extern custom_sync, custom_save_file_no_notify, custom_build_path
extern custom_identity_build_path, write_file_atomic
extern history_load_file, history_save_file_no_notify, history_build_path
extern history_identity_build_path, history_clear_no_notify, history_record_current
extern g_path_buf, g_track_count, g_current
extern g_custom_count, g_custom_order, g_custom_path, g_custom_buf, g_custom_dirty
extern g_custom_identity_path, g_custom_identity_buf
extern g_custom_identity_load_status, g_custom_identity_save_status
extern g_custom_identity_save_blocked
extern g_history_count, g_history_order, g_history_path, g_history_dirty
extern g_history_identity_path, g_history_identity_buf
extern g_history_identity_load_status, g_history_identity_save_status
extern g_history_identity_save_blocked
extern __imp_GetCommandLineW, __imp_CommandLineToArgvW, __imp_LocalFree
extern __imp_ExitProcess, __imp_DeleteFileW, __imp_CreateDirectoryW
extern __imp_RemoveDirectoryW

TRACK_IDENTITY_OK      equ 0
TRACK_IDENTITY_CREATED equ 1
TRACK_IDENTITY_FOUND   equ 2
TRACK_IDENTITY_REVIVED equ 3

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

section .bss
alignb 8
fail_count    resd 1
first_fail    resd 1
argv_ptr      resq 1
identity_path resb TRACK_IDENTITY_PATH_CHARS*2
id_out        resq 1
corpus_valid  resb CUSTOM_IDS_MAX_FILE_SIZE
corpus_temp   resb CUSTOM_IDS_MAX_FILE_SIZE

section .data
s_identity_file:
    dw 't','r','a','c','k','_','i','d','s','_','v','1','.','d','a','t',0
path_a: dw 'C',':','\','M','u','s','i','c','\','A','.','m','p','3',0
path_b: dw 'C',':','\','M','u','s','i','c','\','B','.','f','l','a','c',0
path_c: dw 'C',':','\','M','u','s','i','c','\','C','.','w','a','v',0

section .text
global f11_order_test_entry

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

copy_bytes:
    test r8d, r8d
    jz .done
.loop:
    mov al, [rdx]
    mov [rcx], al
    inc rdx
    inc rcx
    dec r8d
    jnz .loop
.done:
    ret

configure_base:
    lea rcx, [rel g_path_buf]
    call copy_wide
    lea rcx, [rel g_path_buf]
.end:
    cmp word [rcx], 0
    je .append_slash
    add rcx, 2
    jmp .end
.append_slash:
    mov word [rcx], '\'
    mov word [rcx+2], 0
    lea rcx, [rel identity_path]
    lea rdx, [rel g_path_buf]
    call copy_wide
    lea rcx, [rel identity_path]
    lea rdx, [rel s_identity_file]
    call append_wide
    ret

; rcx=数据，edx=字节数，r8=初值；rax=FNV-1a 64。
fnv_bytes:
    mov rax, r8
    mov r9, 0xCBF29CE484222325
    mov r11, 0x00000100000001B3
    test edx, edx
    jz .done
.loop:
    movzx r10d, byte [rcx]
    xor rax, r10
    imul rax, r11
    inc rcx
    dec edx
    jnz .loop
.done:
    ret

; rcx=侧存缓冲；保持头布局，只按 count 重算整体校验。
fix_checksum:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    mov edx, ORDERED_IDS_HEADER_CHECKSUM
    mov r8, 0xCBF29CE484222325
    call fnv_bytes
    mov [rsp+0x28], rax
    mov r10, [rsp+0x20]
    lea rcx, [r10+ORDERED_IDS_HEADER_SIZE]
    mov edx, [r10+32]
    shl edx, 3
    mov r8, [rsp+0x28]
    call fnv_bytes
    mov r10, [rsp+0x20]
    mov [r10+ORDERED_IDS_HEADER_CHECKSUM], rax
    add rsp, 0x38
    ret

; 只写旧 v2 custom，不改侧存。
write_custom_legacy:
    sub rsp, 0x28
    lea rdx, [rel g_custom_buf]
    mov dword [rdx], 0x5244524F
    mov dword [rdx+4], 2
    mov ecx, [rel g_custom_count]
    mov [rdx+8], ecx
    mov dword [rdx+12], 0
    xor eax, eax
    lea r9, [rel g_custom_order]
.loop:
    cmp eax, ecx
    jge .write
    mov r8d, [r9+rax*4]
    mov [rdx+rax*4+16], r8d
    inc eax
    jmp .loop
.write:
    lea r8d, [ecx*4+16]
    lea rcx, [rel g_custom_path]
    call write_file_atomic
    add rsp, 0x28
    ret

; 只写旧 v2 history，不改侧存。
write_history_legacy:
    sub rsp, 0x28
    lea rdx, [rel g_history_buf]
    mov dword [rdx], 0x54534948
    mov dword [rdx+4], 2
    mov ecx, [rel g_history_count]
    mov [rdx+8], ecx
    xor eax, eax
    lea r9, [rel g_history_order]
.loop:
    cmp eax, ecx
    jge .write
    mov r8d, [r9+rax*4]
    mov [rdx+rax*4+12], r8d
    inc eax
    jmp .loop
.write:
    lea r8d, [ecx*4+12]
    lea rcx, [rel g_history_path]
    call write_file_atomic
    add rsp, 0x28
    ret

; 写回旧 history，但不动侧存；供摘要不匹配夹具使用。
extern g_history_buf

f11_order_test_entry:
    sub rsp, 0x48
    mov dword [rel fail_count], 0
    mov dword [rel first_fail], 0
    call [__imp_GetCommandLineW]
    mov rcx, rax
    lea rdx, [rsp+0x20]
    call [__imp_CommandLineToArgvW]
    test rax, rax
    jz .no_argv
    mov [rel argv_ptr], rax
    cmp dword [rsp+0x20], 2
    jl .free_bad
    mov rax, [rel argv_ptr]
    mov rcx, [rax+8]
    mov rdx, rcx
    call configure_base
    call custom_build_path
    EXPECT_EAX 1
    call custom_identity_build_path
    EXPECT_EAX 1
    call history_build_path
    EXPECT_EAX 1
    call history_identity_build_path
    EXPECT_EAX 1
    lea rcx, [rel identity_path]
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
    ; 1：旧 custom 无侧存仍按原格式解析，并保持越界丢弃/缺少项追加语义。
    mov dword [rel g_custom_count], 3
    mov dword [rel g_custom_order], 2
    mov dword [rel g_custom_order+4], 0
    mov dword [rel g_custom_order+8], 1
    mov dword [rel g_custom_dirty], 0
    call write_custom_legacy
    EXPECT_EAX 1
    mov dword [rel g_custom_count], 0
    mov dword [rel g_custom_order], 99
    call custom_sync
    EXPECT_EAX 1
    EXPECT_DWORD g_custom_identity_load_status, ORDERED_IDS_STATUS_ABSENT
    EXPECT_DWORD g_custom_count, 3
    EXPECT_DWORD g_custom_order, 2
    EXPECT_DWORD g_custom_order+4, 0
    EXPECT_DWORD g_custom_order+8, 1
    EXPECT_DWORD g_custom_dirty, 0

    ; 2：顺序保存后重载，侧存与旧 custom 配对并恢复同一顺序。
    mov dword [rel g_custom_count], 3
    mov dword [rel g_custom_order], 1
    mov dword [rel g_custom_order+4], 2
    mov dword [rel g_custom_order+8], 0
    mov dword [rel g_custom_dirty], 1
    call custom_save_file_no_notify
    EXPECT_EAX 1
    EXPECT_DWORD g_custom_dirty, 0
    mov dword [rel g_custom_count], 0
    mov dword [rel g_custom_order], 99
    call custom_sync
    EXPECT_EAX 1
    EXPECT_DWORD g_custom_identity_load_status, ORDERED_IDS_STATUS_APPLIED
    EXPECT_DWORD g_custom_count, 3
    EXPECT_DWORD g_custom_order, 1
    EXPECT_DWORD g_custom_order+4, 2
    EXPECT_DWORD g_custom_order+8, 0

    ; 3：保留有效侧存语料，然后分别构造重复 ID、越界 ID、坏校验和未来版本。
    lea rcx, [rel corpus_valid]
    lea rdx, [rel g_custom_identity_buf]
    mov r8d, ORDERED_IDS_HEADER_SIZE + 3*ORDERED_IDS_ITEM_SIZE
    call copy_bytes
    lea rcx, [rel corpus_temp]
    lea rdx, [rel corpus_valid]
    mov r8d, ORDERED_IDS_HEADER_SIZE + 3*ORDERED_IDS_ITEM_SIZE
    call copy_bytes
    mov rax, [rel corpus_temp+ORDERED_IDS_HEADER_SIZE]
    mov [rel corpus_temp+ORDERED_IDS_HEADER_SIZE+8], rax
    lea rcx, [rel corpus_temp]
    call fix_checksum
    lea rcx, [rel g_custom_identity_path]
    lea rdx, [rel corpus_temp]
    mov r8d, ORDERED_IDS_HEADER_SIZE + 3*ORDERED_IDS_ITEM_SIZE
    call write_file_atomic
    EXPECT_EAX 1
    call custom_sync
    EXPECT_EAX 1
    EXPECT_DWORD g_custom_identity_load_status, ORDERED_IDS_STATUS_UNRESOLVED
    EXPECT_DWORD g_custom_order, 1
    EXPECT_DWORD g_custom_order+4, 2
    EXPECT_DWORD g_custom_order+8, 0

    lea rcx, [rel corpus_temp]
    lea rdx, [rel corpus_valid]
    mov r8d, ORDERED_IDS_HEADER_SIZE + 3*ORDERED_IDS_ITEM_SIZE
    call copy_bytes
    mov qword [rel corpus_temp+ORDERED_IDS_HEADER_SIZE], -1
    lea rcx, [rel corpus_temp]
    call fix_checksum
    lea rcx, [rel g_custom_identity_path]
    lea rdx, [rel corpus_temp]
    mov r8d, ORDERED_IDS_HEADER_SIZE + 3*ORDERED_IDS_ITEM_SIZE
    call write_file_atomic
    EXPECT_EAX 1
    call custom_sync
    EXPECT_EAX 1
    EXPECT_DWORD g_custom_identity_load_status, ORDERED_IDS_STATUS_UNRESOLVED
    EXPECT_DWORD g_custom_order, 1
    EXPECT_DWORD g_custom_order+4, 2

    lea rcx, [rel corpus_temp]
    lea rdx, [rel corpus_valid]
    mov r8d, ORDERED_IDS_HEADER_SIZE + 3*ORDERED_IDS_ITEM_SIZE
    call copy_bytes
    xor qword [rel corpus_temp+ORDERED_IDS_HEADER_CHECKSUM], 1
    lea rcx, [rel g_custom_identity_path]
    lea rdx, [rel corpus_temp]
    mov r8d, ORDERED_IDS_HEADER_SIZE + 3*ORDERED_IDS_ITEM_SIZE
    call write_file_atomic
    EXPECT_EAX 1
    call custom_sync
    EXPECT_EAX 0
    EXPECT_DWORD g_custom_identity_load_status, ORDERED_IDS_STATUS_CORRUPT
    EXPECT_DWORD g_custom_identity_save_blocked, 1
    EXPECT_DWORD g_custom_order, 1
    EXPECT_DWORD g_custom_order+4, 2
    ; 损坏侧存受保护不覆盖；旧 custom 仍可正常保存并清 dirty。
    mov dword [rel g_custom_dirty], 1
    call custom_save_file_no_notify
    EXPECT_EAX 1
    EXPECT_DWORD g_custom_dirty, 0

    lea rcx, [rel corpus_temp]
    lea rdx, [rel corpus_valid]
    mov r8d, ORDERED_IDS_HEADER_SIZE + 3*ORDERED_IDS_ITEM_SIZE
    call copy_bytes
    mov dword [rel corpus_temp+8], ORDERED_IDS_VERSION+1
    lea rcx, [rel g_custom_identity_path]
    lea rdx, [rel corpus_temp]
    mov r8d, ORDERED_IDS_HEADER_SIZE + 3*ORDERED_IDS_ITEM_SIZE
    call write_file_atomic
    EXPECT_EAX 1
    call custom_sync
    EXPECT_EAX 0
    EXPECT_DWORD g_custom_identity_load_status, ORDERED_IDS_STATUS_FUTURE
    EXPECT_DWORD g_custom_identity_save_blocked, 1

    lea rcx, [rel g_custom_identity_path]
    lea rdx, [rel corpus_valid]
    mov r8d, ORDERED_IDS_HEADER_SIZE + 3*ORDERED_IDS_ITEM_SIZE
    call write_file_atomic
    EXPECT_EAX 1
    call custom_sync
    EXPECT_EAX 1
    EXPECT_DWORD g_custom_identity_load_status, ORDERED_IDS_STATUS_APPLIED

    ; 4：旧 custom 改序而侧存仍是上一摘要，必须回退新旧文件顺序。
    mov dword [rel g_custom_count], 3
    mov dword [rel g_custom_order], 2
    mov dword [rel g_custom_order+4], 1
    mov dword [rel g_custom_order+8], 0
    call write_custom_legacy
    EXPECT_EAX 1
    mov dword [rel g_custom_count], 0
    call custom_sync
    EXPECT_EAX 1
    EXPECT_DWORD g_custom_identity_load_status, ORDERED_IDS_STATUS_DIGEST_MISMATCH
    EXPECT_DWORD g_custom_count, 3
    EXPECT_DWORD g_custom_order, 2
    EXPECT_DWORD g_custom_order+4, 1
    EXPECT_DWORD g_custom_order+8, 0

    ; 5：把 C/B 压缩到槽 0/1；旧槽号 2/1 不完整，侧存必须解析 ID 3/2。
    mov dword [rel g_custom_count], 2
    mov dword [rel g_custom_order], 2
    mov dword [rel g_custom_order+4], 1
    mov dword [rel g_custom_dirty], 1
    call custom_save_file_no_notify
    EXPECT_EAX 1
    call identity_runtime_clear_slots
    mov dword [rel g_track_count], 2
    xor ecx, ecx
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 1
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov dword [rel g_custom_count], 0
    call custom_sync
    EXPECT_EAX 1
    EXPECT_DWORD g_custom_identity_load_status, ORDERED_IDS_STATUS_APPLIED
    EXPECT_DWORD g_custom_count, 2
    EXPECT_DWORD g_custom_order, 0
    EXPECT_DWORD g_custom_order+4, 1

    ; 6：旧 custom 已写成功但侧存写失败，返回失败并保留新内存/dirty；解除
    ; 阻断后重试成功。目录替换只用于制造 I/O 失败，不触发错误对话框。
    mov dword [rel g_custom_count], 2
    mov dword [rel g_custom_order], 1
    mov dword [rel g_custom_order+4], 0
    mov dword [rel g_custom_dirty], 1
    lea rcx, [rel g_custom_identity_path]
    call [__imp_DeleteFileW]
    EXPECT_EAX 1
    lea rcx, [rel g_custom_identity_path]
    xor edx, edx
    call [__imp_CreateDirectoryW]
    EXPECT_EAX 1
    call custom_save_file_no_notify
    EXPECT_EAX 0
    EXPECT_DWORD g_custom_dirty, 1
    EXPECT_DWORD g_custom_identity_save_status, 0
    EXPECT_DWORD g_custom_order, 1
    EXPECT_DWORD g_custom_order+4, 0
    lea rcx, [rel g_custom_identity_path]
    call [__imp_RemoveDirectoryW]
    EXPECT_EAX 1
    call custom_save_file_no_notify
    EXPECT_EAX 1
    EXPECT_DWORD g_custom_dirty, 0
    EXPECT_DWORD g_custom_identity_save_status, 1

    ; 7：清库令 generation+1；把 B/C 反向放到槽 0/1，旧代 ID 侧存若误用会
    ; 得到 0/1，必须由代次门拒绝并保留旧槽号结果 1/0。
    call identity_runtime_prepare_clear
    EXPECT_EAX TRACK_IDENTITY_OK
    call identity_runtime_clear_slots
    mov dword [rel g_track_count], 2
    xor ecx, ecx
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    mov ecx, 1
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    mov dword [rel g_custom_count], 0
    call custom_sync
    EXPECT_EAX 1
    EXPECT_DWORD g_custom_identity_load_status, ORDERED_IDS_STATUS_GENERATION
    EXPECT_DWORD g_custom_order, 1
    EXPECT_DWORD g_custom_order+4, 0

    ; 恢复三槽映射 B/C/A，开始历史域。
    mov ecx, 2
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    mov dword [rel g_track_count], 3

    ; 8：旧 history 无侧存按 v2 兼容解析。
    mov dword [rel g_history_count], 3
    mov dword [rel g_history_order], 2
    mov dword [rel g_history_order+4], 0
    mov dword [rel g_history_order+8], 1
    call write_history_legacy
    EXPECT_EAX 1
    mov dword [rel g_history_count], 0
    mov dword [rel g_history_order], 99
    call history_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_history_identity_load_status, ORDERED_IDS_STATUS_ABSENT
    EXPECT_DWORD g_history_count, 3
    EXPECT_DWORD g_history_order, 2
    EXPECT_DWORD g_history_order+4, 0
    EXPECT_DWORD g_history_order+8, 1

    ; 9：历史保存后重载，侧存恢复同一内存历史顺序。
    mov dword [rel g_history_count], 3
    mov dword [rel g_history_order], 1
    mov dword [rel g_history_order+4], 2
    mov dword [rel g_history_order+8], 0
    mov dword [rel g_history_dirty], 1
    call history_save_file_no_notify
    EXPECT_EAX 1
    EXPECT_DWORD g_history_dirty, 0
    mov dword [rel g_history_count], 0
    call history_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_history_identity_load_status, ORDERED_IDS_STATUS_APPLIED
    EXPECT_DWORD g_history_count, 3
    EXPECT_DWORD g_history_order, 1
    EXPECT_DWORD g_history_order+4, 2
    EXPECT_DWORD g_history_order+8, 0

    ; 10：历史 A/B 压缩换槽，旧槽 2/0 只能得到 A；有效侧存按 ID 恢复 A/B。
    mov dword [rel g_history_count], 2
    mov dword [rel g_history_order], 2
    mov dword [rel g_history_order+4], 0
    mov dword [rel g_history_dirty], 1
    call history_save_file_no_notify
    EXPECT_EAX 1
    call identity_runtime_clear_slots
    mov dword [rel g_track_count], 2
    xor ecx, ecx
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 1
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov dword [rel g_history_count], 0
    call history_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_history_identity_load_status, ORDERED_IDS_STATUS_APPLIED
    EXPECT_DWORD g_history_count, 2
    EXPECT_DWORD g_history_order, 0
    EXPECT_DWORD g_history_order+4, 1

    ; 恢复 B/C/A，记录当前 A：应移到最前并保存两文件。
    call identity_runtime_clear_slots
    mov dword [rel g_track_count], 3
    xor ecx, ecx
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 1
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 2
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov dword [rel g_history_count], 3
    mov dword [rel g_history_order], 0
    mov dword [rel g_history_order+4], 1
    mov dword [rel g_history_order+8], 2
    mov dword [rel g_history_dirty], 0
    mov dword [rel g_current], 2
    call history_record_current
    EXPECT_EAX 1
    EXPECT_DWORD g_history_dirty, 0
    EXPECT_DWORD g_history_order, 2
    EXPECT_DWORD g_history_order+4, 0
    EXPECT_DWORD g_history_order+8, 1
    mov dword [rel g_history_count], 0
    call history_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_history_identity_load_status, ORDERED_IDS_STATUS_APPLIED
    EXPECT_DWORD g_history_order, 2

    ; 11：清空成功提交空历史与匹配侧存；重载仍为空。
    call history_clear_no_notify
    EXPECT_EAX 1
    EXPECT_DWORD g_history_count, 0
    EXPECT_DWORD g_history_dirty, 0
    mov dword [rel g_history_count], 3
    call history_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_history_identity_load_status, ORDERED_IDS_STATUS_APPLIED
    EXPECT_DWORD g_history_count, 0

    ; 12：清空在旧文件已写、侧存失败时返回 0，恢复原内存历史且 dirty=1；
    ; 解除阻断后普通保存可重试恢复两文件。
    mov dword [rel g_history_count], 3
    mov dword [rel g_history_order], 1
    mov dword [rel g_history_order+4], 2
    mov dword [rel g_history_order+8], 0
    mov dword [rel g_history_dirty], 1
    call history_save_file_no_notify
    EXPECT_EAX 1
    lea rcx, [rel g_history_identity_path]
    call [__imp_DeleteFileW]
    EXPECT_EAX 1
    lea rcx, [rel g_history_identity_path]
    xor edx, edx
    call [__imp_CreateDirectoryW]
    EXPECT_EAX 1
    call history_clear_no_notify
    EXPECT_EAX 0
    EXPECT_DWORD g_history_dirty, 1
    EXPECT_DWORD g_history_count, 3
    EXPECT_DWORD g_history_order, 1
    EXPECT_DWORD g_history_order+4, 2
    EXPECT_DWORD g_history_order+8, 0
    lea rcx, [rel g_history_identity_path]
    call [__imp_RemoveDirectoryW]
    EXPECT_EAX 1
    call history_save_file_no_notify
    EXPECT_EAX 1
    EXPECT_DWORD g_history_dirty, 0
    mov dword [rel g_history_count], 0
    call history_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_history_identity_load_status, ORDERED_IDS_STATUS_APPLIED
    EXPECT_DWORD g_history_order, 1

    ; 13：旧 history 改序后摘要不匹配，回退旧槽号结果；再保存新配对。
    mov dword [rel g_history_count], 3
    mov dword [rel g_history_order], 0
    mov dword [rel g_history_order+4], 2
    mov dword [rel g_history_order+8], 1
    call write_history_legacy
    EXPECT_EAX 1
    mov dword [rel g_history_count], 0
    call history_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_history_identity_load_status, ORDERED_IDS_STATUS_DIGEST_MISMATCH
    EXPECT_DWORD g_history_order, 0
    EXPECT_DWORD g_history_order+4, 2
    EXPECT_DWORD g_history_order+8, 1
    mov dword [rel g_history_dirty], 1
    call history_save_file_no_notify
    EXPECT_EAX 1

    ; 14：清库代次变化后，同一 history 旧槽号与旧代 ID 映射有意不同；
    ; 侧存必须被 generation 门拒绝，历史保留重新按槽号解释的旧结果。
    call identity_runtime_prepare_clear
    EXPECT_EAX TRACK_IDENTITY_OK
    call identity_runtime_clear_slots
    mov dword [rel g_track_count], 3
    xor ecx, ecx
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    mov ecx, 1
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    mov ecx, 2
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    mov dword [rel g_history_count], 0
    call history_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_history_identity_load_status, ORDERED_IDS_STATUS_GENERATION
    EXPECT_DWORD g_history_count, 3
    EXPECT_DWORD g_history_order, 0
    EXPECT_DWORD g_history_order+4, 2
    EXPECT_DWORD g_history_order+8, 1

    call identity_runtime_tidy
    mov rcx, [rel argv_ptr]
    call [__imp_LocalFree]
    mov ecx, [rel first_fail]
    call [__imp_ExitProcess]

.free_bad:
    mov rcx, [rel argv_ptr]
    call [__imp_LocalFree]
.no_argv:
    mov ecx, 1
    call [__imp_ExitProcess]
