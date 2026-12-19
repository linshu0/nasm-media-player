; F-11 阶段3隔离集成夹具：只在参数指定的验证目录内创建队列侧存语料。
bits 64
default rel

MAX_TRACKS equ 256
%include "queue_identity_constants.inc"
%include "track_identity_constants.inc"

extern identity_runtime_init, identity_runtime_tidy
extern identity_runtime_assign, identity_runtime_prepare_clear
extern identity_runtime_clear_slots, identity_runtime_get_track_id
extern queue_load_file, queue_save_file_no_notify, queue_build_path
extern queue_identity_build_path, write_file_atomic
extern g_path_buf, g_track_count, g_queue_count, g_queue_order
extern g_queue_buf, g_queue_path, g_queue_dirty
extern g_queue_identity_path, g_queue_identity_load_status
extern g_queue_identity_save_status, g_queue_identity_buf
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
fail_count   resd 1
first_fail   resd 1
argv_ptr     resq 1
identity_path resb TRACK_IDENTITY_PATH_CHARS*2
id_out       resq 1
corpus_valid resb QUEUE_IDS_MAX_FILE_SIZE
corpus_temp  resb QUEUE_IDS_MAX_FILE_SIZE

section .data
s_identity_file: dw 't','r','a','c','k','_','i','d','s','_','v','1','.','d','a','t',0
path_a: dw 'C',':','\','M','u','s','i','c','\','A','.','m','p','3',0
path_b: dw 'C',':','\','M','u','s','i','c','\','B','.','f','l','a','c',0
path_c: dw 'C',':','\','M','u','s','i','c','\','C','.','w','a','v',0

section .text
global f11_queue_test_entry

; rcx=目标，rdx=源；复制到 NUL（包括 NUL）。
copy_wide:
.loop:
    mov ax, [rdx]
    mov [rcx], ax
    add rdx, 2
    add rcx, 2
    test ax, ax
    jnz .loop
    ret

; rcx=目标 NUL 结尾串，rdx=追加 NUL 结尾串。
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

; rcx=目标，rdx=源，r8d=字节数。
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

; 设置进程目录夹具。rcx=argv[1] 宽字符串。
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

; eax=1 已写入初版 v3 旧队列（原始槽号 2,0,2,1）。
write_compat_legacy:
    sub rsp, 0x28
    lea rdx, [rel g_queue_buf]
    mov dword [rdx], 0x55455551
    mov dword [rdx+4], 3
    mov dword [rdx+8], 4
    mov dword [rdx+12], 3
    mov dword [rdx+16], 2
    mov dword [rdx+20], 0
    mov dword [rdx+24], 2
    mov dword [rdx+28], 1
    lea rcx, [rel g_queue_path]
    mov r8d, 32
    call write_file_atomic
    add rsp, 0x28
    ret

f11_queue_test_entry:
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
    call queue_build_path
    EXPECT_EAX 1
    call queue_identity_build_path
    EXPECT_EAX 1

    ; 身份册固定落在同一隔离目录；槽位夹具 A/B/C 分配 ID 1/2/3。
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

    ; 1：没有侧存的旧 queue.dat 保持 v3 解析、越界丢弃、槽号去重和顺序。
    mov dword [rel g_track_count], 3
    mov dword [rel g_queue_dirty], 0
    call write_compat_legacy
    EXPECT_EAX 1
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_ABSENT
    EXPECT_DWORD g_queue_count, 3
    EXPECT_DWORD g_queue_order, 2
    EXPECT_DWORD g_queue_order+4, 0
    EXPECT_DWORD g_queue_order+8, 1

    ; 2：保存同时写旧队列和稳定引用侧存；重载由同代 ID 侧存完整叠加。
    mov dword [rel g_queue_dirty], 1
    call queue_save_file_no_notify
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_dirty, 0
    EXPECT_DWORD g_queue_identity_save_status, 1
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_APPLIED
    EXPECT_DWORD g_queue_count, 3
    EXPECT_DWORD g_queue_order, 2
    EXPECT_DWORD g_queue_order+4, 0
    EXPECT_DWORD g_queue_order+8, 1

    ; 3：C/B 压缩到槽 0/1 后，旧槽号 2/1 只能得到错误回退；稳定 ID 3/2
    ; 必须解析成新槽 0/1，并保持 C、B 的队列顺序。
    mov dword [rel g_queue_count], 2
    mov dword [rel g_queue_order], 2
    mov dword [rel g_queue_order+4], 1
    mov dword [rel g_queue_dirty], 1
    call queue_save_file_no_notify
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
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_APPLIED
    EXPECT_DWORD g_queue_count, 2
    EXPECT_DWORD g_queue_order, 0
    EXPECT_DWORD g_queue_order+4, 1

    ; 4：清库式 generation+1 后，把同一 ID 轴换到反序槽位。旧槽号应保持
    ; 0/1；若错用上一代侧存会变成 1/0，必须由代次门拒绝。
    mov dword [rel g_queue_dirty], 1
    call queue_save_file_no_notify
    EXPECT_EAX 1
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
    mov ecx, 0
    lea rdx, [rel id_out]
    call identity_runtime_get_track_id
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_QWORD id_out, 2
    mov ecx, 1
    lea rdx, [rel id_out]
    call identity_runtime_get_track_id
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_QWORD id_out, 3
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_GENERATION
    EXPECT_DWORD g_queue_count, 2
    EXPECT_DWORD g_queue_order, 0
    EXPECT_DWORD g_queue_order+4, 1

    ; 5：当前代有效侧存复制为未来版本与坏校验语料；都保留旧槽号回退，
    ; 且加载是只读，磁盘版本身份仍在内存读回缓冲中可核对。
    mov dword [rel g_queue_dirty], 1
    call queue_save_file_no_notify
    EXPECT_EAX 1
    lea rcx, [rel corpus_valid]
    lea rdx, [rel g_queue_identity_buf]
    mov r8d, QUEUE_IDS_HEADER_SIZE + 2*QUEUE_IDS_ITEM_SIZE
    call copy_bytes
    lea rcx, [rel corpus_temp]
    lea rdx, [rel corpus_valid]
    mov r8d, QUEUE_IDS_HEADER_SIZE + 2*QUEUE_IDS_ITEM_SIZE
    call copy_bytes
    mov dword [rel corpus_temp+8], QUEUE_IDS_VERSION + 1
    lea rcx, [rel g_queue_identity_path]
    lea rdx, [rel corpus_temp]
    mov r8d, QUEUE_IDS_HEADER_SIZE + 2*QUEUE_IDS_ITEM_SIZE
    call write_file_atomic
    EXPECT_EAX 1
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_FUTURE
    EXPECT_DWORD g_queue_count, 2
    EXPECT_DWORD g_queue_order, 0
    EXPECT_DWORD g_queue_order+4, 1
    EXPECT_DWORD g_queue_identity_buf+8, QUEUE_IDS_VERSION+1
    ; 未来版本侧存受保护不覆盖；旧 queue.dat 仍按旧槽号正常保存并清 dirty。
    mov dword [rel g_queue_dirty], 1
    call queue_save_file_no_notify
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_dirty, 0
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_FUTURE

    lea rcx, [rel corpus_temp]
    lea rdx, [rel corpus_valid]
    mov r8d, QUEUE_IDS_HEADER_SIZE + 2*QUEUE_IDS_ITEM_SIZE
    call copy_bytes
    xor qword [rel corpus_temp+QUEUE_IDS_HEADER_CHECKSUM], 1
    lea rcx, [rel g_queue_identity_path]
    lea rdx, [rel corpus_temp]
    mov r8d, QUEUE_IDS_HEADER_SIZE + 2*QUEUE_IDS_ITEM_SIZE
    call write_file_atomic
    EXPECT_EAX 1
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_CORRUPT
    EXPECT_DWORD g_queue_count, 2
    EXPECT_DWORD g_queue_order, 0
    EXPECT_DWORD g_queue_order+4, 1
    mov rax, [rel corpus_temp+QUEUE_IDS_HEADER_CHECKSUM]
    lea rdx, [rel g_queue_identity_buf]
    cmp [rdx+QUEUE_IDS_HEADER_CHECKSUM], rax
    je .corrupt_unchanged
    inc dword [rel fail_count]
.corrupt_unchanged:
    ; 校验坏侧存同样只跳过，不能把正常旧数据保存变成用户可见失败。
    mov dword [rel g_queue_dirty], 1
    call queue_save_file_no_notify
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_dirty, 0

    ; 外部恢复为当前版本后才解除封锁，确认旧数据不会由损坏样本反写。
    lea rcx, [rel g_queue_identity_path]
    lea rdx, [rel corpus_valid]
    mov r8d, QUEUE_IDS_HEADER_SIZE + 2*QUEUE_IDS_ITEM_SIZE
    call write_file_atomic
    EXPECT_EAX 1
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_APPLIED

    ; 恢复有效侧存后，用同名目录阻断侧存原子替换。保存核心必须返回 0，
    ; 旧 queue.dat 保持原内容，dirty 保持 1；全程不调用错误对话框。
    mov dword [rel g_queue_dirty], 1
    call queue_save_file_no_notify
    EXPECT_EAX 1
    mov dword [rel g_queue_count], 2
    mov dword [rel g_queue_order], 1
    mov dword [rel g_queue_order+4], 0
    mov dword [rel g_queue_dirty], 1
    lea rcx, [rel g_queue_identity_path]
    call [__imp_DeleteFileW]
    EXPECT_EAX 1
    lea rcx, [rel g_queue_identity_path]
    xor edx, edx
    call [__imp_CreateDirectoryW]
    EXPECT_EAX 1
    call queue_save_file_no_notify
    EXPECT_EAX 0
    EXPECT_DWORD g_queue_dirty, 1
    EXPECT_DWORD g_queue_identity_save_status, 0
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_count, 2
    EXPECT_DWORD g_queue_order, 0
    EXPECT_DWORD g_queue_order+4, 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_IO
    lea rcx, [rel g_queue_identity_path]
    call [__imp_RemoveDirectoryW]
    EXPECT_EAX 1

    ; 反向半事务：侧存写成功而旧队列目标被目录阻断，整体仍返回失败并
    ; 保留 dirty。随后放回原旧队列，配对摘要使未提交的新侧存不得盖回。
    mov dword [rel g_queue_count], 2
    mov dword [rel g_queue_order], 0
    mov dword [rel g_queue_order+4], 1
    mov dword [rel g_queue_dirty], 1
    call queue_save_file_no_notify
    EXPECT_EAX 1
    mov dword [rel g_queue_order], 1
    mov dword [rel g_queue_order+4], 0
    mov dword [rel g_queue_dirty], 1
    lea rcx, [rel g_queue_path]
    call [__imp_DeleteFileW]
    EXPECT_EAX 1
    lea rcx, [rel g_queue_path]
    xor edx, edx
    call [__imp_CreateDirectoryW]
    EXPECT_EAX 1
    call queue_save_file_no_notify
    EXPECT_EAX 0
    EXPECT_DWORD g_queue_dirty, 1
    EXPECT_DWORD g_queue_identity_save_status, 1
    lea rcx, [rel g_queue_path]
    call [__imp_RemoveDirectoryW]
    EXPECT_EAX 1
    lea rdx, [rel g_queue_buf]
    mov dword [rdx], 0x55455551
    mov dword [rdx+4], 3
    mov dword [rdx+8], 2
    mov dword [rdx+12], 2
    mov dword [rdx+16], 0
    mov dword [rdx+20], 1
    lea rcx, [rel g_queue_path]
    mov r8d, 24
    call write_file_atomic
    EXPECT_EAX 1
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_DIGEST_MISMATCH
    EXPECT_DWORD g_queue_count, 2
    EXPECT_DWORD g_queue_order, 0
    EXPECT_DWORD g_queue_order+4, 1

    ; 6：清库事务先令身份册 generation+1，旧 ID 轴立即可见地失效；随后
    ; queue_sync 的空队列语义写出新代空侧存。同路径复活原 ID 3 后，旧侧存
    ; 与旧队列均不得污染新代，队列仍为空。
    mov dword [rel g_queue_count], 2
    mov dword [rel g_queue_order], 0
    mov dword [rel g_queue_order+4], 1
    mov dword [rel g_queue_dirty], 1
    call queue_save_file_no_notify
    EXPECT_EAX 1
    call identity_runtime_prepare_clear
    EXPECT_EAX TRACK_IDENTITY_OK
    call identity_runtime_clear_slots
    mov dword [rel g_track_count], 0
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_GENERATION
    EXPECT_DWORD g_queue_count, 0
    mov dword [rel g_queue_dirty], 1
    call queue_save_file_no_notify
    EXPECT_EAX 1
    mov dword [rel g_track_count], 1
    xor ecx, ecx
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    mov ecx, 0
    lea rdx, [rel id_out]
    call identity_runtime_get_track_id
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_QWORD id_out, 3
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_APPLIED
    EXPECT_DWORD g_queue_count, 0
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
