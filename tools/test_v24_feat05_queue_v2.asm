; FEAT05 队列稳定引用侧存 v2 纯内存隔离夹具。
; 本文件不做文件、路径或 GUI 操作；全部缓冲区位于进程内存。
bits 64
default rel

MAX_TRACKS equ 256
%include "queue_identity_constants.inc"
%include "queue_identity_v2.inc"

extern __imp_ExitProcess
global feat05_queue_v2_entry

%assign check_site 0
%macro CHECK_EAX 1
    %assign check_site check_site + 1
    cmp eax, %1
    je %%ok
    inc dword [rel fail_count]
    cmp dword [rel first_fail], 0
    jne %%ok
    mov dword [rel first_fail], check_site
%%ok:
%endmacro

%macro CHECK_DWORD 2
    %assign check_site check_site + 1
    cmp dword [rel %1], %2
    je %%ok
    inc dword [rel fail_count]
    cmp dword [rel first_fail], 0
    jne %%ok
    mov dword [rel first_fail], check_site
%%ok:
%endmacro

%macro CHECK_QWORD 2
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
align 16
v1_buf:        resb 2400
v1_snapshot:   resb 2400
v1_work:       resb 2400
v2_state:      resb QIDV2_MAX_FILE_SIZE
v2_serial:     resb QIDV2_MAX_FILE_SIZE
v2_restored:   resb QIDV2_MAX_FILE_SIZE
v2_work:       resb QIDV2_MAX_FILE_SIZE
ids_main:      resq QIDV2_CAPACITY + 1
ids_bad:       resq 8
fail_count:    resd 1
first_fail:    resd 1

section .data
align 8
ids_small:      dq 0x101, 0x303, 0x202
ids_duplicate:  dq 5, 5, 7
ids_zero:       dq 5, 0, 7
v1_magic:       db 'MPQIDS01'

section .text

; rcx=目标，rdx=源，r8d=qword 数。
test_copy_qwords:
    mov rdi, rcx
    mov rsi, rdx
    mov ecx, r8d
    cld
    rep movsq
    ret

; rcx=a，rdx=b，r8d=qword 数；全部相等返回 1。
test_equal_qwords:
    mov r9, rcx
    mov r10, rdx
    mov ecx, r8d
.loop:
    test ecx, ecx
    jz .yes
    mov rax, [r9]
    cmp rax, [r10]
    jne .no
    add r9, 8
    add r10, 8
    dec ecx
    jmp .loop
.yes:
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

; rcx=缓冲，edx=qword 数；填 A5 哨兵。
test_fill_pattern:
    mov rdi, rcx
    mov ecx, edx
    mov rax, 0xA5A5A5A5A5A5A5A5
    cld
    rep stosq
    ret

; rcx=缓冲，edx=qword 数；仍全是 A5 时返回 1。
test_pattern_unchanged:
    mov rdi, rcx
    mov ecx, edx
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
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

; rcx=数组，edx=数量；乘法为奇数，故低 4096 项两两不同且均非零。
test_make_ids:
    xor r8d, r8d
    mov r9, 0x9E3779B97F4A7C15
.loop:
    cmp r8d, edx
    jae .done
    mov rax, r9
    imul rax, r8
    mov r11, 0x1234000000000001
    add rax, r11
    mov [rcx + r8 * 8], rax
    inc r8d
    jmp .loop
.done:
    ret

; rcx=字节缓冲，edx=长度，r8=初值；rax=续接 FNV-1a 64。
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

; rcx=v1/v2 同布局缓冲；重算前 40 字节及 count 个 ID 的 checksum。
test_rehash_format:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    mov edx, QUEUE_IDS_HEADER_CHECKSUM
    mov r8, QIDV2_FNV_OFFSET
    call test_fnv
    mov r8, rax
    lea rcx, [rbx + QUEUE_IDS_HEADER_SIZE]
    mov edx, [rbx + 32]
    shl edx, 3
    call test_fnv
    mov [rbx + QUEUE_IDS_HEADER_CHECKSUM], rax
    add rsp, 0x20
    pop rbx
    ret

; rcx=v1 缓冲，rdx=ID 数组，r8d=count。按 v1 公开布局生成真实迁移语料。
test_build_v1_fixture:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    mov rax, [rel v1_magic]
    mov [rbx], rax
    mov dword [rbx + 8], QUEUE_IDS_VERSION
    mov dword [rbx + 12], QUEUE_IDS_HEADER_SIZE
    mov qword [rbx + 16], 0x2A
    mov rax, 0x0123456789ABCDEF
    mov [rbx + 24], rax
    mov [rbx + 32], edi
    mov dword [rbx + 36], 0
    mov ecx, edi
    test ecx, ecx
    jz .checksum
    lea rdi, [rbx + QUEUE_IDS_HEADER_SIZE]
    rep movsq
.checksum:
    mov rcx, rbx
    call test_rehash_format
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; 复制当前 v2 三 ID 好语料至 v2_work，并重置长度计数供单字段破坏使用。
test_reset_v2_work:
    sub rsp, 0x28
    lea rcx, [rel v2_work]
    lea rdx, [rel v2_serial]
    mov r8d, 9
    call test_copy_qwords
    add rsp, 0x28
    ret

; 复制当前 v1 三 ID 好语料至 v1_work，供单字段破坏使用。
test_reset_v1_work:
    sub rsp, 0x28
    lea rcx, [rel v1_work]
    lea rdx, [rel v1_buf]
    mov r8d, 9
    call test_copy_qwords
    add rsp, 0x28
    ret

feat05_queue_v2_entry:
    sub rsp, 0x28
    mov dword [rel fail_count], 0
    mov dword [rel first_fail], 0

    ; 1：init 建立有效空 v2；序列化/反序列化空队列保持全部绑定字段。
    lea rcx, [rel v2_state]
    call queue_identity_v2_init
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_state]
    call queue_identity_v2_validate
    CHECK_EAX QIDV2_OK
    CHECK_DWORD v2_state+QIDV2_HDR_VERSION, QIDV2_VERSION
    CHECK_DWORD v2_state+QIDV2_HDR_COUNT, 0
    CHECK_DWORD v2_state+QIDV2_HDR_CAPACITY, QIDV2_CAPACITY
    CHECK_QWORD v2_state+QIDV2_HDR_GENERATION, 1
    CHECK_QWORD v2_state+QIDV2_HDR_OLD_QUEUE_DIGEST, 0
    lea rcx, [rel v2_serial]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_serial]
    mov r8d, QIDV2_HEADER_SIZE
    call queue_identity_v2_serialize
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_restored]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_serial]
    mov r8d, QIDV2_HEADER_SIZE
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_restored]
    call queue_identity_v2_validate
    CHECK_EAX QIDV2_OK

    ; 2：按调用者给定 ID 数组建立 v2；顺序、generation、摘要均保留并可往返。
    lea rcx, [rel v2_state]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    sub rsp, 0x30
    lea rcx, [rel v2_state]
    lea rdx, [rel ids_small]
    mov r8d, 3
    mov r9, 42
    mov rax, 0x1122334455667788
    mov [rsp + 0x20], rax
    call queue_identity_v2_build_from_ids
    add rsp, 0x30
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_state]
    call queue_identity_v2_validate
    CHECK_EAX QIDV2_OK
    CHECK_QWORD v2_state+QIDV2_HDR_GENERATION, 42
    CHECK_QWORD v2_state+QIDV2_HDR_OLD_QUEUE_DIGEST, 0x1122334455667788
    CHECK_DWORD v2_state+QIDV2_HDR_COUNT, 3
    lea rcx, [rel v2_serial]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_serial]
    mov r8d, QIDV2_HEADER_SIZE + 3 * QIDV2_ITEM_SIZE
    call queue_identity_v2_serialize
    CHECK_EAX QIDV2_OK
    CHECK_QWORD v2_serial+48, 0x101
    CHECK_QWORD v2_serial+56, 0x303
    CHECK_QWORD v2_serial+64, 0x202
    lea rcx, [rel v2_restored]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_serial]
    mov r8d, 72
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_restored]
    call queue_identity_v2_validate
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_work]
    lea rdx, [rel v2_restored]
    mov r8d, 9
    call test_copy_qwords
    lea rcx, [rel v2_work]
    call test_rehash_format
    lea rcx, [rel v2_serial]
    lea rdx, [rel v2_work]
    mov r8d, 9
    call test_equal_qwords
    CHECK_EAX 1

    ; 3：真实 v1 缓冲只读迁移。v1 快照不变，v2 精确保留 ID 顺序、代次和摘要。
    lea rcx, [rel v1_buf]
    lea rdx, [rel ids_small]
    mov r8d, 3
    call test_build_v1_fixture
    lea rcx, [rel v1_snapshot]
    lea rdx, [rel v1_buf]
    mov r8d, 9
    call test_copy_qwords
    lea rcx, [rel v2_state]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_state]
    lea rdx, [rel v1_buf]
    mov r8d, 72
    call queue_identity_v2_migrate_from_v1
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_state]
    call queue_identity_v2_validate
    CHECK_EAX QIDV2_OK
    CHECK_QWORD v2_state+QIDV2_HDR_GENERATION, 0x2A
    CHECK_QWORD v2_state+QIDV2_HDR_OLD_QUEUE_DIGEST, 0x0123456789ABCDEF
    CHECK_DWORD v2_state+QIDV2_HDR_COUNT, 3
    CHECK_QWORD v2_state+48, 0x101
    CHECK_QWORD v2_state+56, 0x303
    CHECK_QWORD v2_state+64, 0x202
    lea rcx, [rel v1_snapshot]
    lea rdx, [rel v1_buf]
    mov r8d, 9
    call test_equal_qwords
    CHECK_EAX 1

    ; 重新取得三 ID v2 好语料，作为后续序列化破坏测试的输入。
    lea rcx, [rel v2_state]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    sub rsp, 0x30
    lea rcx, [rel v2_state]
    lea rdx, [rel ids_small]
    mov r8d, 3
    mov r9, 42
    mov rax, 0x1122334455667788
    mov [rsp + 0x20], rax
    call queue_identity_v2_build_from_ids
    add rsp, 0x30
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_serial]
    mov r8d, 72
    call queue_identity_v2_serialize
    CHECK_EAX QIDV2_OK

    ; 4：反序列化逐项拒绝坏 magic、版本、布局、capacity、长度、校验与 ID；
    ; 所有失败时目标仍是完整 A5 哨兵，没有部分输出。
    lea rcx, [rel v2_restored]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern

    call test_reset_v2_work
    xor qword [rel v2_work], 1
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_work]
    mov r8d, 72
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v2_work
    mov dword [rel v2_work+8], QIDV2_VERSION + 1
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_work]
    mov r8d, 72
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_FUTURE

    call test_reset_v2_work
    mov dword [rel v2_work+8], QIDV2_VERSION - 1
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_work]
    mov r8d, 72
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v2_work
    mov dword [rel v2_work+12], 40
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_work]
    mov r8d, 72
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v2_work
    mov dword [rel v2_work+36], QIDV2_CAPACITY - 1
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_work]
    mov r8d, 72
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v2_work
    mov dword [rel v2_work+32], QIDV2_CAPACITY + 1
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_work]
    mov r8d, 72
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_OVER_CAPACITY

    call test_reset_v2_work
    xor qword [rel v2_work+40], 1
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_work]
    mov r8d, 72
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v2_work
    xor qword [rel v2_work+24], 1
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_work]
    mov r8d, 72
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v2_work
    mov qword [rel v2_work+48], 0
    lea rcx, [rel v2_work]
    call test_rehash_format
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_work]
    mov r8d, 72
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v2_work
    mov rax, [rel v2_work+48]
    mov [rel v2_work+56], rax
    lea rcx, [rel v2_work]
    call test_rehash_format
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_work]
    mov r8d, 72
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v2_work
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_work]
    mov r8d, 71
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v2_work
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_work]
    mov r8d, 73
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_CORRUPT

    lea rcx, [rel v2_restored]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1

    ; 仅改摘要并重算 checksum 仍可载入，证明摘要是绑定数据而本核心不伪验旧 DAT。
    call test_reset_v2_work
    mov rax, 0xCAFEBABE12345678
    mov [rel v2_work+24], rax
    lea rcx, [rel v2_work]
    call test_rehash_format
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_work]
    mov r8d, 72
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_OK
    CHECK_QWORD v2_restored+24, 0xCAFEBABE12345678

    ; 5：序列化坏状态或错误输出长度也保留输出哨兵；build 的零/重复 ID 与
    ; generation=0 同样在写目标前拒绝。
    lea rcx, [rel v2_work]
    mov rax, [rel v2_state]
    mov [rcx], rax
    mov rdx, [rel v2_state+8]
    mov [rcx+8], rdx
    mov rdx, [rel v2_state+16]
    mov [rcx+16], rdx
    mov rdx, [rel v2_state+24]
    mov [rcx+24], rdx
    mov rdx, [rel v2_state+32]
    mov [rcx+32], rdx
    mov rdx, [rel v2_state+40]
    mov [rcx+40], rdx
    mov rdx, [rel v2_state+48]
    mov [rcx+48], rdx
    mov rdx, [rel v2_state+56]
    mov [rcx+56], rdx
    mov rdx, [rel v2_state+64]
    mov [rcx+64], rdx
    xor qword [rel v2_work+40], 1
    lea rcx, [rel v2_serial]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_work]
    lea rdx, [rel v2_serial]
    mov r8d, 72
    call queue_identity_v2_serialize
    CHECK_EAX QIDV2_CORRUPT
    lea rcx, [rel v2_serial]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1

    lea rcx, [rel v2_serial]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_serial]
    mov r8d, 71
    call queue_identity_v2_serialize
    CHECK_EAX QIDV2_INVALID
    lea rcx, [rel v2_serial]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1

    lea rcx, [rel v2_state]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    sub rsp, 0x30
    lea rcx, [rel v2_state]
    lea rdx, [rel ids_duplicate]
    mov r8d, 3
    mov r9, 1
    mov qword [rsp + 0x20], 1
    call queue_identity_v2_build_from_ids
    add rsp, 0x30
    CHECK_EAX QIDV2_INVALID
    lea rcx, [rel v2_state]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1

    sub rsp, 0x30
    lea rcx, [rel v2_state]
    lea rdx, [rel ids_zero]
    mov r8d, 3
    mov r9, 1
    mov qword [rsp + 0x20], 1
    call queue_identity_v2_build_from_ids
    add rsp, 0x30
    CHECK_EAX QIDV2_INVALID
    lea rcx, [rel v2_state]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1

    sub rsp, 0x30
    lea rcx, [rel v2_state]
    lea rdx, [rel ids_small]
    mov r8d, 3
    xor r9d, r9d
    mov qword [rsp + 0x20], 1
    call queue_identity_v2_build_from_ids
    add rsp, 0x30
    CHECK_EAX QIDV2_INVALID
    lea rcx, [rel v2_state]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1

    ; 6：300 项与 4096 项活动 ID 可构造、校验、序列化并往返；4097 项拒绝。
    lea rcx, [rel ids_main]
    mov edx, 300
    call test_make_ids
    lea rcx, [rel v2_state]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    sub rsp, 0x30
    lea rcx, [rel v2_state]
    lea rdx, [rel ids_main]
    mov r8d, 300
    mov r9, 99
    mov rax, 0x3003003003003003
    mov [rsp + 0x20], rax
    call queue_identity_v2_build_from_ids
    add rsp, 0x30
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_state]
    call queue_identity_v2_validate
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_serial]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_serial]
    mov r8d, QIDV2_HEADER_SIZE + 300 * QIDV2_ITEM_SIZE
    call queue_identity_v2_serialize
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_restored]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_serial]
    mov r8d, QIDV2_HEADER_SIZE + 300 * QIDV2_ITEM_SIZE
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_restored]
    call queue_identity_v2_validate
    CHECK_EAX QIDV2_OK
    lea rcx, [rel ids_main]
    lea rdx, [rel v2_serial + QIDV2_HEADER_SIZE]
    mov r8d, 300
    call test_equal_qwords
    CHECK_EAX 1
    lea rcx, [rel v2_serial]
    lea rdx, [rel v2_restored]
    mov r8d, 306
    call test_equal_qwords
    CHECK_EAX 1

    lea rcx, [rel ids_main]
    mov edx, QIDV2_CAPACITY
    call test_make_ids
    lea rcx, [rel v2_state]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    sub rsp, 0x30
    lea rcx, [rel v2_state]
    lea rdx, [rel ids_main]
    mov r8d, QIDV2_CAPACITY
    mov r9, 100
    mov rax, 0x4096409640964096
    mov [rsp + 0x20], rax
    call queue_identity_v2_build_from_ids
    add rsp, 0x30
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_state]
    call queue_identity_v2_validate
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_serial]
    mov r8d, QIDV2_MAX_FILE_SIZE
    call queue_identity_v2_serialize
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_restored]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_serial]
    mov r8d, QIDV2_MAX_FILE_SIZE
    call queue_identity_v2_deserialize
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_restored]
    call queue_identity_v2_validate
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_serial]
    mov r8d, QIDV2_MAX_FILE_SIZE / 8
    call test_equal_qwords
    CHECK_EAX 1
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_serial]
    mov r8d, QIDV2_MAX_FILE_SIZE / 8
    call test_equal_qwords
    CHECK_EAX 1

    lea rcx, [rel v2_state]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    sub rsp, 0x30
    lea rcx, [rel v2_state]
    lea rdx, [rel ids_main]
    mov r8d, QIDV2_CAPACITY + 1
    mov r9, 101
    mov qword [rsp + 0x20], 1
    call queue_identity_v2_build_from_ids
    add rsp, 0x30
    CHECK_EAX QIDV2_OVER_CAPACITY
    lea rcx, [rel v2_state]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1

    ; 7：v1 迁移逐项拒绝 magic/版本/头大小/count/保留字段/长度/校验/ID；
    ; 坏 v1 原样保留，目标完整 A5 不变。
    lea rcx, [rel v2_work]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern

    call test_reset_v1_work
    xor qword [rel v1_work], 1
    lea rcx, [rel v2_work]
    lea rdx, [rel v1_work]
    mov r8d, 72
    call queue_identity_v2_migrate_from_v1
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v1_work
    mov dword [rel v1_work+8], 2
    lea rcx, [rel v2_work]
    lea rdx, [rel v1_work]
    mov r8d, 72
    call queue_identity_v2_migrate_from_v1
    CHECK_EAX QIDV2_FUTURE

    call test_reset_v1_work
    mov dword [rel v1_work+12], 40
    lea rcx, [rel v2_work]
    lea rdx, [rel v1_work]
    mov r8d, 72
    call queue_identity_v2_migrate_from_v1
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v1_work
    mov dword [rel v1_work+32], 257
    lea rcx, [rel v2_work]
    lea rdx, [rel v1_work]
    mov r8d, 72
    call queue_identity_v2_migrate_from_v1
    CHECK_EAX QIDV2_OVER_CAPACITY

    call test_reset_v1_work
    mov dword [rel v1_work+36], 1
    lea rcx, [rel v2_work]
    lea rdx, [rel v1_work]
    mov r8d, 72
    call queue_identity_v2_migrate_from_v1
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v1_work
    mov qword [rel v1_work+16], 0
    lea rcx, [rel v2_work]
    lea rdx, [rel v1_work]
    mov r8d, 72
    call queue_identity_v2_migrate_from_v1
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v1_work
    lea rcx, [rel v2_work]
    lea rdx, [rel v1_work]
    mov r8d, 71
    call queue_identity_v2_migrate_from_v1
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v1_work
    lea rcx, [rel v2_work]
    lea rdx, [rel v1_work]
    mov r8d, 73
    call queue_identity_v2_migrate_from_v1
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v1_work
    xor qword [rel v1_work+40], 1
    lea rcx, [rel v2_work]
    lea rdx, [rel v1_work]
    mov r8d, 72
    call queue_identity_v2_migrate_from_v1
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v1_work
    mov qword [rel v1_work+48], 0
    lea rcx, [rel v1_work]
    call test_rehash_format
    lea rcx, [rel v2_work]
    lea rdx, [rel v1_work]
    mov r8d, 72
    call queue_identity_v2_migrate_from_v1
    CHECK_EAX QIDV2_CORRUPT

    call test_reset_v1_work
    mov rax, [rel v1_work+48]
    mov [rel v1_work+56], rax
    lea rcx, [rel v1_work]
    call test_rehash_format
    lea rcx, [rel v2_work]
    lea rdx, [rel v1_work]
    mov r8d, 72
    call queue_identity_v2_migrate_from_v1
    CHECK_EAX QIDV2_CORRUPT

    lea rcx, [rel v2_work]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1

    ; 全部拒绝后，真实好 v1 原始缓冲仍逐字节等于迁移前快照。
    lea rcx, [rel v1_snapshot]
    lea rdx, [rel v1_buf]
    mov r8d, 9
    call test_equal_qwords
    CHECK_EAX 1

    ; 8：合法空 v1 也可迁移，v2 的 capacity 独立为 4096。
    lea rcx, [rel v1_work]
    xor edx, edx
    xor r8d, r8d
    call test_build_v1_fixture
    lea rcx, [rel v2_work]
    mov edx, QIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_work]
    lea rdx, [rel v1_work]
    mov r8d, QIDV2_HEADER_SIZE
    call queue_identity_v2_migrate_from_v1
    CHECK_EAX QIDV2_OK
    lea rcx, [rel v2_work]
    call queue_identity_v2_validate
    CHECK_EAX QIDV2_OK
    CHECK_DWORD v2_work+QIDV2_HDR_COUNT, 0
    CHECK_DWORD v2_work+QIDV2_HDR_CAPACITY, QIDV2_CAPACITY

    mov ecx, [rel first_fail]
    test ecx, ecx
    jnz .exit
    mov ecx, [rel fail_count]
.exit:
    call [__imp_ExitProcess]
