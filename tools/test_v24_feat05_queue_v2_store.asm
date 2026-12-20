bits 64
default rel

%include "queue_identity_v2_store.inc"

extern __imp_ExitProcess, __imp_CreateFileW, __imp_WriteFile
extern __imp_FlushFileBuffers, __imp_CloseHandle, __imp_DeleteFileW
extern __imp_GetFileAttributesW

global feat05_queue_v2_store_entry

%assign test_step 0
%macro MUST_EAX 1
    %assign test_step test_step + 1
    cmp eax, %1
    je %%ok
    mov ecx, test_step
    call [__imp_ExitProcess]
%%ok:
%endmacro

%macro MUST_TRUE 0
    %assign test_step test_step + 1
    test eax, eax
    jnz %%ok
    mov ecx, test_step
    call [__imp_ExitProcess]
%%ok:
%endmacro

section .bss
align 16
v2_out:        resb QIDV2_MAX_FILE_SIZE
v2_work:       resb QIDV2_MAX_FILE_SIZE
v2_expected:   resb QIDV2_MAX_FILE_SIZE
v2_modified:   resb QIDV2_MAX_FILE_SIZE
v2_saved:      resb QIDV2_MAX_FILE_SIZE
v2_bad:        resb QIDV2_MAX_FILE_SIZE + 8
v1_work:       resb QIDV2_V1_MAX_FILE_SIZE
v1_saved:      resb QIDV2_V1_MAX_FILE_SIZE
v1_alt:        resb QIDV2_V1_MAX_FILE_SIZE
buffers:       resq 3
lock_handle:   resq 1

section .data
align 8
ids_three:     dq 0x111, 0x333, 0x222

; “数据”目录验证 Unicode 路径，其余独立路径保留各拒绝场景供 Python 复核。
u_v1:          dw 0x6570,0x636E,'\','q','_','v','1','.','d','a','t',0
u_v2:          dw 0x6570,0x636E,'\','q','_','v','2','.','d','a','t',0
u_bak:         dw 0x6570,0x636E,'\','q','_','v','1','.','d','a','t','.','b','a','k',0
missing_v1:    dw 'n','o','_','s','u','c','h','_','q','_','v','1','.','d','a','t',0
c_v2:          dw 'c','_','v','2','.','d','a','t',0
f_v2:          dw 'f','_','v','2','.','d','a','t',0
t_v2:          dw 't','_','v','2','.','d','a','t',0
x_v2:          dw 'x','_','v','2','.','d','a','t',0
mm_v1:         dw 'm','m','_','v','1','.','d','a','t',0
mm_v2:         dw 'm','m','_','v','2','.','d','a','t',0
mm_bak:        dw 'm','m','_','v','1','.','d','a','t','.','b','a','k',0
dv1:           dw 'd','v','1','.','d','a','t',0
dv2:           dw 'd','v','2','.','d','a','t',0
dbak:          dw 'd','v','1','.','d','a','t','.','b','a','k',0
fv1:           dw 'f','v','1','.','d','a','t',0
fv2:           dw 'f','v','2','.','d','a','t',0
fbak:          dw 'f','v','1','.','d','a','t','.','b','a','k',0
n_v1:          dw 'n','_','v','1','.','d','a','t',0
n_v2:          dw 'n','_','v','2','.','d','a','t',0
n_bak:         dw 'n','_','v','1','.','d','a','t','.','b','a','k',0
mf_v1:         dw 'm','f','_','v','1','.','d','a','t',0
mf_v2:         dw 'm','f','_','v','2','.','d','a','t',0
mf_bak:        dw 'm','f','_','v','1','.','d','a','t','.','b','a','k',0
s_v2:          dw 's','_','v','2','.','d','a','t',0
s_old:         dw 's','_','o','l','d','.','d','a','t',0
s_tmp:         dw 's','_','v','2','.','d','a','t','.','t','m','p',0
sbad:          dw 's','b','a','d','.','d','a','t',0

section .text

; rcx=目标，rdx=源，r8d=qword 数。
test_copy_qwords:
    push rsi
    push rdi
    mov rdi, rcx
    mov rsi, rdx
    mov ecx, r8d
    cld
    rep movsq
    pop rdi
    pop rsi
    ret

; rcx=缓冲，r8d=qword 数；填 A5 哨兵。
test_fill_pattern:
    push rdi
    mov rdi, rcx
    mov ecx, r8d
    mov rax, 0xA5A5A5A5A5A5A5A5
    cld
    rep stosq
    pop rdi
    ret

; rcx=缓冲，r8d=qword 数；仍全是 A5 返回 1。
test_pattern_unchanged:
    push rdi
    mov rdi, rcx
    mov ecx, r8d
    mov rdx, 0xA5A5A5A5A5A5A5A5
.loop:
    test ecx, ecx
    jz .yes
    cmp [rdi], rdx
    jne .no
    add rdi, 8
    dec ecx
    jmp .loop
.yes:
    pop rdi
    mov eax, 1
    ret
.no:
    pop rdi
    xor eax, eax
    ret

; rcx=路径，rdx=字节，r8d=长度；直接建立测试夹具。
test_write_any:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x50
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    mov rcx, rbx
    mov edx, 0x40000000
    xor r8d, r8d
    xor r9d, r9d
    mov qword [rsp + 0x20], 2
    mov qword [rsp + 0x28], 0x80
    mov qword [rsp + 0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .fail
    mov [rsp + 0x38], rax
    mov rcx, rax
    mov rdx, rsi
    mov r8d, edi
    lea r9, [rsp + 0x40]
    mov qword [rsp + 0x20], 0
    call [__imp_WriteFile]
    test eax, eax
    jz .fail_close
    cmp [rsp + 0x40], edi
    jne .fail_close
    mov rcx, [rsp + 0x38]
    call [__imp_FlushFileBuffers]
    test eax, eax
    jz .fail_close
    mov rcx, [rsp + 0x38]
    call [__imp_CloseHandle]
    test eax, eax
    jz .fail
    mov eax, 1
    jmp .done
.fail_close:
    mov rcx, [rsp + 0x38]
    call [__imp_CloseHandle]
.fail:
    xor eax, eax
.done:
    add rsp, 0x50
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=路径；文件或目录存在返回 1。
test_exists:
    sub rsp, 0x28
    call [__imp_GetFileAttributesW]
    add rsp, 0x28
    cmp eax, -1
    jne .yes
    xor eax, eax
    ret
.yes:
    mov eax, 1
    ret

; rcx=数据，edx=长度，r8=初值；rax=续接 FNV-1a 64。
test_fnv:
    mov rax, r8
    mov r10, QIDV2_FNV_PRIME
    test edx, edx
    jz .done
.loop:
    movzx r11d, byte [rcx]
    xor rax, r11
    imul rax, r10
    inc rcx
    dec edx
    jnz .loop
.done:
    ret

; rcx=v1/v2 同布局缓冲；按公开格式重算 checksum。
test_rehash_layout:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    mov edx, QIDV2_HDR_CHECKSUM
    mov r8, QIDV2_FNV_OFFSET
    call test_fnv
    mov r8, rax
    lea rcx, [rbx + QIDV2_HEADER_SIZE]
    mov edx, [rbx + QIDV2_HDR_COUNT]
    shl edx, 3
    call test_fnv
    mov [rbx + QIDV2_HDR_CHECKSUM], rax
    add rsp, 0x20
    pop rbx
    ret

; rcx=v1 目标，rdx=ID 数组，r8d=count；生成带非默认代次/摘要的真实 v1。
test_build_v1:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov rsi, rdx
    mov [rsp + 0x20], r8d
    mov rdi, rbx
    xor eax, eax
    mov ecx, QIDV2_V1_HEADER_SIZE / 8
    cld
    rep stosq
    mov rax, QIDV2_V1_MAGIC
    mov [rbx + QIDV2_HDR_MAGIC_GEN], rax
    mov dword [rbx + QIDV2_HDR_VERSION], QIDV2_V1_VERSION
    mov dword [rbx + QIDV2_HDR_SIZE], QIDV2_V1_HEADER_SIZE
    mov qword [rbx + QIDV2_V1_HDR_GENERATION], 42
    mov rax, 0x0123456789ABCDEF
    mov [rbx + QIDV2_V1_HDR_DIGEST], rax
    mov eax, [rsp + 0x20]
    mov dword [rbx + QIDV2_V1_HDR_COUNT], eax
    mov ecx, eax
    test ecx, ecx
    jz .checksum
    lea rdi, [rbx + QIDV2_V1_HEADER_SIZE]
    rep movsq
.checksum:
    mov rcx, rbx
    call test_rehash_layout
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=路径，rdx=完整期望字节，r8d=精确长度；文件逐字节一致返回 1。
test_file_equals:
    push rbx
    push rsi
    push r12
    sub rsp, 0x40
    mov rbx, rcx
    mov rsi, rdx
    mov r12d, r8d
    mov rcx, rbx
    lea rdx, [rel v2_work]
    mov r8d, QIDV2_MAX_FILE_SIZE
    lea r9, [rsp + 0x20]
    call qidv2s_read_raw
    cmp eax, QIDV2_STORE_OK
    jne .no
    mov rax, [rsp + 0x20]
    mov edx, r12d
    cmp rax, rdx
    jne .no
    lea rcx, [rel v2_work]
    mov rdx, rsi
    mov r8d, r12d
    call qidv2s_equal
    add rsp, 0x40
    pop r12
    pop rsi
    pop rbx
    ret
.no:
    xor eax, eax
    add rsp, 0x40
    pop r12
    pop rsi
    pop rbx
    ret

; rcx=v2 路径，edx=期望状态，r8=期望原文件字节，r9d=长度。
; 同时确认文件未被覆盖、输出态仍为完整 A5 哨兵。成功返回 1。
test_v2_reject:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    sub rsp, 0x20
    mov rbx, rcx
    mov r12d, edx
    mov r13, r8
    mov edi, r9d
    lea rcx, [rel v2_out]
    mov r8d, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rsi, [rel missing_v1]
    mov rcx, rsi
    mov rdx, rbx
    lea r8, [rel buffers]
    call queue_identity_v2_store_load_or_migrate
    cmp eax, r12d
    jne .no
    mov rcx, rbx
    mov rdx, r13
    mov r8d, edi
    call test_file_equals
    test eax, eax
    jz .no
    lea rcx, [rel v2_out]
    mov r8d, QIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    jmp .done
.no:
    xor eax, eax
.done:
    add rsp, 0x20
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; 把 v2_bad 恢复成当前 expected 的三项合法语料。
test_reset_v2_bad:
    sub rsp, 0x28
    lea rcx, [rel v2_bad]
    lea rdx, [rel v2_expected]
    mov r8d, 9
    call test_copy_qwords
    add rsp, 0x28
    ret

feat05_queue_v2_store_entry:
    sub rsp, 0x28
    lea rax, [rel v2_out]
    mov [rel buffers], rax
    lea rax, [rel v2_work]
    mov [rel buffers + 8], rax
    lea rax, [rel v1_work]
    mov [rel buffers + 16], rax

    ; 真实 v1 布局与核心迁移期望；generation、旧队列摘要和 ID 顺序均保留。
    lea rcx, [rel v1_saved]
    lea rdx, [rel ids_three]
    mov r8d, 3
    call test_build_v1
    lea rcx, [rel v2_expected]
    lea rdx, [rel v1_saved]
    mov r8d, 72
    call queue_identity_v2_migrate_from_v1
    MUST_EAX QIDV2_OK
    mov rax, [rel v2_expected + QIDV2_HDR_GENERATION]
    cmp rax, [rel v1_saved + QIDV2_V1_HDR_GENERATION]
    sete cl
    movzx eax, cl
    MUST_TRUE
    mov rax, [rel v2_expected + QIDV2_HDR_OLD_QUEUE_DIGEST]
    cmp rax, [rel v1_saved + QIDV2_V1_HDR_DIGEST]
    sete cl
    movzx eax, cl
    MUST_TRUE

    ; Unicode 路径首次迁移：输出、v2、原 v1 和重读复核过的备份完全一致。
    lea rcx, [rel u_v1]
    lea rdx, [rel v1_saved]
    mov r8d, 72
    call test_write_any
    MUST_TRUE
    lea rcx, [rel u_v1]
    lea rdx, [rel u_v2]
    lea r8, [rel buffers]
    call queue_identity_v2_store_load_or_migrate
    MUST_EAX QIDV2_STORE_MIGRATED
    lea rcx, [rel u_v2]
    lea rdx, [rel v2_expected]
    mov r8d, 72
    call test_file_equals
    MUST_TRUE
    lea rcx, [rel v2_out]
    lea rdx, [rel v2_expected]
    mov r8d, 9
    call qidv2s_equal
    MUST_TRUE
    lea rcx, [rel u_v1]
    lea rdx, [rel v1_saved]
    mov r8d, 72
    call test_file_equals
    MUST_TRUE
    lea rcx, [rel u_bak]
    lea rdx, [rel v1_saved]
    mov r8d, 72
    call test_file_equals
    MUST_TRUE

    ; 重复加载不迁移；保存另一个合法册后加载仍取 v2，而不是旧 v1。
    lea rcx, [rel u_v1]
    lea rdx, [rel u_v2]
    lea r8, [rel buffers]
    call queue_identity_v2_store_load_or_migrate
    MUST_EAX QIDV2_STORE_OK
    sub rsp, 0x30
    lea rcx, [rel v2_modified]
    lea rdx, [rel ids_three]
    mov r8d, 3
    mov r9, 99
    mov rax, 0xCAFEBABE12345678
    mov [rsp + 0x20], rax
    call queue_identity_v2_build_from_ids
    add rsp, 0x30
    MUST_EAX QIDV2_OK
    lea rcx, [rel v2_modified]
    lea rdx, [rel u_v2]
    call queue_identity_v2_store_save
    MUST_EAX QIDV2_STORE_OK
    lea rcx, [rel u_v2]
    lea rdx, [rel v2_modified]
    mov r8d, 72
    call test_file_equals
    MUST_TRUE
    lea rcx, [rel u_v1]
    lea rdx, [rel u_v2]
    lea r8, [rel buffers]
    call queue_identity_v2_store_load_or_migrate
    MUST_EAX QIDV2_STORE_OK
    lea rcx, [rel v2_out]
    lea rdx, [rel v2_modified]
    mov r8d, 9
    call qidv2s_equal
    MUST_TRUE

    ; 删除 v2 后重试迁移；已有同字节备份被复核并复用，v1/backup 不变。
    lea rcx, [rel u_v2]
    call [__imp_DeleteFileW]
    MUST_TRUE
    lea rcx, [rel u_v1]
    lea rdx, [rel u_v2]
    lea r8, [rel buffers]
    call queue_identity_v2_store_load_or_migrate
    MUST_EAX QIDV2_STORE_MIGRATED
    lea rcx, [rel u_v2]
    lea rdx, [rel v2_expected]
    mov r8d, 72
    call test_file_equals
    MUST_TRUE
    lea rcx, [rel u_v1]
    lea rdx, [rel v1_saved]
    mov r8d, 72
    call test_file_equals
    MUST_TRUE
    lea rcx, [rel u_bak]
    lea rdx, [rel v1_saved]
    mov r8d, 72
    call test_file_equals
    MUST_TRUE

    ; 已有备份只要有一个字节不同就拒绝，不能覆盖备份、v1 或创建 v2。
    lea rcx, [rel v1_alt]
    lea rdx, [rel v1_saved]
    mov r8d, 9
    call test_copy_qwords
    xor byte [rel v1_alt + QIDV2_V1_HDR_GENERATION], 1
    lea rcx, [rel mm_v1]
    lea rdx, [rel v1_saved]
    mov r8d, 72
    call test_write_any
    MUST_TRUE
    lea rcx, [rel mm_bak]
    lea rdx, [rel v1_alt]
    mov r8d, 72
    call test_write_any
    MUST_TRUE
    lea rcx, [rel v2_out]
    mov r8d, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel mm_v1]
    lea rdx, [rel mm_v2]
    lea r8, [rel buffers]
    call queue_identity_v2_store_load_or_migrate
    MUST_EAX QIDV2_STORE_CORRUPT
    lea rcx, [rel v2_out]
    mov r8d, QIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    MUST_TRUE
    lea rcx, [rel mm_bak]
    lea rdx, [rel v1_alt]
    mov r8d, 72
    call test_file_equals
    MUST_TRUE
    lea rcx, [rel mm_v2]
    call test_exists
    test eax, eax
    sete cl
    movzx eax, cl
    MUST_TRUE

    ; 坏 v1 必须先由核心完整验证拒绝，不能创建备份或 v2，也不能改输出。
    lea rcx, [rel v2_bad]
    lea rdx, [rel v1_saved]
    mov r8d, 9
    call test_copy_qwords
    xor qword [rel v2_bad + QIDV2_V1_HDR_CHECKSUM], 1
    lea rcx, [rel dv1]
    lea rdx, [rel v2_bad]
    mov r8d, 72
    call test_write_any
    MUST_TRUE
    lea rcx, [rel v2_out]
    mov r8d, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel dv1]
    lea rdx, [rel dv2]
    lea r8, [rel buffers]
    call queue_identity_v2_store_load_or_migrate
    MUST_EAX QIDV2_STORE_CORRUPT
    lea rcx, [rel v2_out]
    mov r8d, QIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    MUST_TRUE
    lea rcx, [rel dv1]
    lea rdx, [rel v2_bad]
    mov r8d, 72
    call test_file_equals
    MUST_TRUE
    lea rcx, [rel dv2]
    call test_exists
    test eax, eax
    sete cl
    movzx eax, cl
    MUST_TRUE
    lea rcx, [rel dbak]
    call test_exists
    test eax, eax
    sete cl
    movzx eax, cl
    MUST_TRUE

    ; v1 未来版本独立分类；没有 v2/backup，输出不变。
    lea rcx, [rel v2_bad]
    lea rdx, [rel v1_saved]
    mov r8d, 9
    call test_copy_qwords
    mov dword [rel v2_bad + QIDV2_HDR_VERSION], QIDV2_V1_VERSION + 1
    lea rcx, [rel fv1]
    lea rdx, [rel v2_bad]
    mov r8d, 72
    call test_write_any
    MUST_TRUE
    lea rcx, [rel v2_out]
    mov r8d, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel fv1]
    lea rdx, [rel fv2]
    lea r8, [rel buffers]
    call queue_identity_v2_store_load_or_migrate
    MUST_EAX QIDV2_STORE_FUTURE
    lea rcx, [rel v2_out]
    mov r8d, QIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    MUST_TRUE
    lea rcx, [rel fv2]
    call test_exists
    test eax, eax
    sete cl
    movzx eax, cl
    MUST_TRUE
    lea rcx, [rel fbak]
    call test_exists
    test eax, eax
    sete cl
    movzx eax, cl
    MUST_TRUE

    ; 两文件都缺失：只在内存建立有效空 v2；保存新册不创建 v1 备份。
    lea rcx, [rel v2_out]
    mov r8d, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel n_v1]
    lea rdx, [rel n_v2]
    lea r8, [rel buffers]
    call queue_identity_v2_store_load_or_migrate
    MUST_EAX QIDV2_STORE_ABSENT
    lea rcx, [rel v2_out]
    call queue_identity_v2_validate
    MUST_EAX QIDV2_OK
    mov dword [rel v2_out + QIDV2_HDR_COUNT], 0
    lea rcx, [rel n_v2]
    call test_exists
    test eax, eax
    sete cl
    movzx eax, cl
    MUST_TRUE
    lea rcx, [rel v2_out]
    lea rdx, [rel n_v2]
    call queue_identity_v2_store_save
    MUST_EAX QIDV2_STORE_OK
    lea rcx, [rel n_v1]
    lea rdx, [rel n_v2]
    lea r8, [rel buffers]
    call queue_identity_v2_store_load_or_migrate
    MUST_EAX QIDV2_STORE_OK
    lea rcx, [rel n_bak]
    call test_exists
    test eax, eax
    sete cl
    movzx eax, cl
    MUST_TRUE

    ; v2 坏 magic 与未来版本保留原字节，输出完全不改。
    lea rcx, [rel v2_bad]
    lea rdx, [rel v2_expected]
    mov r8d, 9
    call test_copy_qwords
    xor byte [rel v2_bad], 1
    lea rcx, [rel c_v2]
    lea rdx, [rel v2_bad]
    mov r8d, 72
    call test_write_any
    MUST_TRUE
    lea rcx, [rel c_v2]
    mov edx, QIDV2_STORE_CORRUPT
    lea r8, [rel v2_bad]
    mov r9d, 72
    call test_v2_reject
    MUST_TRUE

    lea rcx, [rel v2_bad]
    lea rdx, [rel v2_expected]
    mov r8d, 9
    call test_copy_qwords
    mov dword [rel v2_bad + QIDV2_HDR_VERSION], QIDV2_VERSION + 1
    lea rcx, [rel f_v2]
    lea rdx, [rel v2_bad]
    mov r8d, 72
    call test_write_any
    MUST_TRUE
    lea rcx, [rel f_v2]
    mov edx, QIDV2_STORE_FUTURE
    lea r8, [rel v2_bad]
    mov r9d, 72
    call test_v2_reject
    MUST_TRUE

    ; 截断只有 10 字节，不按 header 缺失回退迁移。
    lea rcx, [rel t_v2]
    lea rdx, [rel v2_expected]
    mov r8d, 10
    call test_write_any
    MUST_TRUE
    lea rcx, [rel t_v2]
    mov edx, QIDV2_STORE_CORRUPT
    lea r8, [rel v2_expected]
    mov r9d, 10
    call test_v2_reject
    MUST_TRUE

    ; 头大小、capacity、count/实际 size、checksum、摘要、zero、dup 都拒绝。
    call test_reset_v2_bad
    mov dword [rel v2_bad + QIDV2_HDR_SIZE], 40
    lea rcx, [rel x_v2]
    lea rdx, [rel v2_bad]
    mov r8d, 72
    call test_write_any
    MUST_TRUE
    lea rcx, [rel x_v2]
    mov edx, QIDV2_STORE_CORRUPT
    lea r8, [rel v2_bad]
    mov r9d, 72
    call test_v2_reject
    MUST_TRUE

    call test_reset_v2_bad
    mov dword [rel v2_bad + QIDV2_HDR_CAPACITY], QIDV2_CAPACITY - 1
    lea rcx, [rel x_v2]
    lea rdx, [rel v2_bad]
    mov r8d, 72
    call test_write_any
    MUST_TRUE
    lea rcx, [rel x_v2]
    mov edx, QIDV2_STORE_CORRUPT
    lea r8, [rel v2_bad]
    mov r9d, 72
    call test_v2_reject
    MUST_TRUE

    call test_reset_v2_bad
    mov dword [rel v2_bad + QIDV2_HDR_COUNT], 4
    lea rcx, [rel x_v2]
    lea rdx, [rel v2_bad]
    mov r8d, 72
    call test_write_any
    MUST_TRUE
    lea rcx, [rel x_v2]
    mov edx, QIDV2_STORE_CORRUPT
    lea r8, [rel v2_bad]
    mov r9d, 72
    call test_v2_reject
    MUST_TRUE

    call test_reset_v2_bad
    xor qword [rel v2_bad + QIDV2_HDR_CHECKSUM], 1
    lea rcx, [rel x_v2]
    lea rdx, [rel v2_bad]
    mov r8d, 72
    call test_write_any
    MUST_TRUE
    lea rcx, [rel x_v2]
    mov edx, QIDV2_STORE_CORRUPT
    lea r8, [rel v2_bad]
    mov r9d, 72
    call test_v2_reject
    MUST_TRUE

    call test_reset_v2_bad
    xor qword [rel v2_bad + QIDV2_HDR_OLD_QUEUE_DIGEST], 1
    lea rcx, [rel x_v2]
    lea rdx, [rel v2_bad]
    mov r8d, 72
    call test_write_any
    MUST_TRUE
    lea rcx, [rel x_v2]
    mov edx, QIDV2_STORE_CORRUPT
    lea r8, [rel v2_bad]
    mov r9d, 72
    call test_v2_reject
    MUST_TRUE

    call test_reset_v2_bad
    mov qword [rel v2_bad + QIDV2_HEADER_SIZE], 0
    lea rcx, [rel v2_bad]
    call test_rehash_layout
    lea rcx, [rel x_v2]
    lea rdx, [rel v2_bad]
    mov r8d, 72
    call test_write_any
    MUST_TRUE
    lea rcx, [rel x_v2]
    mov edx, QIDV2_STORE_CORRUPT
    lea r8, [rel v2_bad]
    mov r9d, 72
    call test_v2_reject
    MUST_TRUE

    call test_reset_v2_bad
    mov rax, [rel v2_bad + QIDV2_HEADER_SIZE]
    mov [rel v2_bad + QIDV2_HEADER_SIZE + 8], rax
    lea rcx, [rel v2_bad]
    call test_rehash_layout
    lea rcx, [rel x_v2]
    lea rdx, [rel v2_bad]
    mov r8d, 72
    call test_write_any
    MUST_TRUE
    lea rcx, [rel x_v2]
    mov edx, QIDV2_STORE_CORRUPT
    lea r8, [rel v2_bad]
    mov r9d, 72
    call test_v2_reject
    MUST_TRUE

    ; 实际 size 多一字节也拒绝，证明 size 与 count 精确相等。
    call test_reset_v2_bad
    mov byte [rel v2_bad + 72], 0
    lea rcx, [rel x_v2]
    lea rdx, [rel v2_bad]
    mov r8d, 73
    call test_write_any
    MUST_TRUE
    lea rcx, [rel x_v2]
    mov edx, QIDV2_STORE_CORRUPT
    lea r8, [rel v2_bad]
    mov r9d, 73
    call test_v2_reject
    MUST_TRUE

    ; 非法内存册保存失败，不创建目标；错误指针独立返回 INVALID。
    lea rcx, [rel v2_out]
    mov r8d, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_out]
    lea rdx, [rel sbad]
    call queue_identity_v2_store_save
    MUST_EAX QIDV2_STORE_CORRUPT
    lea rcx, [rel sbad]
    call test_exists
    test eax, eax
    sete cl
    movzx eax, cl
    MUST_TRUE
    xor ecx, ecx
    xor edx, edx
    xor r8d, r8d
    call queue_identity_v2_store_load_or_migrate
    MUST_EAX QIDV2_STORE_INVALID

    ; 迁移最终原子发布失败：备份可保留，但 v2/输出不变，注入目录不删除。
    lea rcx, [rel mf_v1]
    lea rdx, [rel v1_saved]
    mov r8d, 72
    call test_write_any
    MUST_TRUE
    lea rcx, [rel v2_out]
    mov r8d, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel mf_v1]
    lea rdx, [rel mf_v2]
    lea r8, [rel buffers]
    call queue_identity_v2_store_load_or_migrate
    MUST_EAX QIDV2_STORE_IO
    lea rcx, [rel v2_out]
    mov r8d, QIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    MUST_TRUE
    lea rcx, [rel mf_v2]
    call test_exists
    test eax, eax
    sete cl
    movzx eax, cl
    MUST_TRUE
    lea rcx, [rel mf_bak]
    lea rdx, [rel v1_saved]
    mov r8d, 72
    call test_file_equals
    MUST_TRUE

    ; 原子保存被目标只读共享锁拒绝时旧 v2 保留，.tmp 必须清理。
    lea rcx, [rel s_old]
    lea rdx, [rel v2_expected]
    mov r8d, 72
    call test_write_any
    MUST_TRUE
    lea rcx, [rel v2_expected]
    lea rdx, [rel s_v2]
    call queue_identity_v2_store_save
    MUST_EAX QIDV2_STORE_OK
    lea rcx, [rel s_v2]
    mov edx, 0x80000000
    mov r8d, 1
    xor r9d, r9d
    mov qword [rsp + 0x20], 3
    mov qword [rsp + 0x28], 0x80
    mov qword [rsp + 0x30], 0
    call [__imp_CreateFileW]
    mov [rel lock_handle], rax
    mov rdx, -1
    cmp rax, rdx
    setne cl
    movzx eax, cl
    MUST_TRUE
    lea rcx, [rel v2_modified]
    lea rdx, [rel s_v2]
    call queue_identity_v2_store_save
    MUST_EAX QIDV2_STORE_IO
    mov rcx, [rel lock_handle]
    call [__imp_CloseHandle]
    MUST_TRUE
    lea rcx, [rel s_v2]
    lea rdx, [rel v2_expected]
    mov r8d, 72
    call test_file_equals
    MUST_TRUE
    lea rcx, [rel s_tmp]
    call test_exists
    test eax, eax
    sete cl
    movzx eax, cl
    MUST_TRUE

    xor ecx, ecx
    call [__imp_ExitProcess]
