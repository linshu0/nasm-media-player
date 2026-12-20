; FEAT05 settings 稳定引用侧存 v2 纯内存隔离夹具。
; 全部缓冲位于进程内存；本文件不做文件、路径或 GUI 操作。
bits 64
default rel

%include "settings_identity_v2.inc"

extern __imp_ExitProcess
global feat05_settings_v2_entry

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

%macro BUILD_V2 5
    lea rcx, [rel %1]
    lea rdx, [rel %2]
    mov r8d, %3
    mov r9, %4
    mov rax, %5
    mov qword [rsp + 32], rax
    call settings_identity_v2_build_from_ids
%endmacro

section .bss
align 16
old_settings:   resb 668
old_digest:     resq 1
v1_buf:         resb SIDV2_V1_HEADER_SIZE
v1_snapshot:    resb SIDV2_V1_HEADER_SIZE
v1_work:        resb SIDV2_V1_HEADER_SIZE
v2_state:       resb SIDV2_MAX_FILE_SIZE
v2_serial:      resb SIDV2_MAX_FILE_SIZE
v2_restored:    resb SIDV2_MAX_FILE_SIZE
v2_work:        resb SIDV2_MAX_FILE_SIZE
v2_guard:       resb SIDV2_MAX_FILE_SIZE
ids_main:       resq SIDV2_CAPACITY + 1
fail_count:     resd 1
first_fail:     resd 1

section .data
align 8
ids_small:      dq 0x101, 0x303, 0x202
ids_duplicate:  dq 5, 5, 7
ids_zero:       dq 5, 0, 7
queue_v1_magic: dq 0x313053444951504D
queue_v2_magic: dq 0x323053444951504D

section .text

; rcx=目标，rdx=源，r8d=qword 数。
test_copy_qwords:
    mov rdi, rcx
    mov rsi, rdx
    mov ecx, r8d
    cld
    rep movsq
    ret

; rcx=a，rdx=b，r8d=qword 数；全等返回 1。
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
    push rdi
    mov rdi, rcx
    mov ecx, edx
    mov rax, 0xA5A5A5A5A5A5A5A5
    cld
    rep stosq
    pop rdi
    ret

; rcx=缓冲，edx=qword 数；仍全为 A5 返回 1。
test_pattern_unchanged:
    push rdi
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
    pop rdi
    ret
.no:
    xor eax, eax
    pop rdi
    ret

; rcx=数组，edx=数量；用奇数乘法生成非零且两两不同的语料。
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

; rcx=字节，edx=长度，r8=初值；rax=续接 FNV-1a 64。
test_fnv:
    mov rax, r8
    mov r10, SIDV2_FNV_PRIME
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

; 构造 668 字节旧 settings.dat v9 内存语料，并计算其冻结摘要。
test_prepare_old_settings:
    push rdi
    lea rdi, [rel old_settings]
    mov ecx, 664 / 8
    mov rax, 0xA5A5A5A5A5A5A5A5
    cld
    rep stosq
    mov dword [rdi], 0xA5A5A5A5
    mov dword [rel old_settings], 0x54544553
    mov dword [rel old_settings + 4], 9
    mov dword [rel old_settings + 52], 2
    mov dword [rel old_settings + 56], 77
    lea rcx, [rel old_settings]
    mov edx, 668
    mov r8, SIDV2_FNV_OFFSET
    call test_fnv
    mov [rel old_digest], rax
    pop rdi
    ret

; rcx=真实 v1 头，重算 56 字节布局的整体 checksum。
test_rehash_v1:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    mov edx, SIDV2_V1_HDR_CHECKSUM
    mov r8, SIDV2_FNV_OFFSET
    call test_fnv
    mov [rbx + SIDV2_V1_HDR_CHECKSUM], rax
    add rsp, 0x20
    pop rbx
    ret

; rcx=真实 v2 状态，重算头前 40 字节和 count 个 ID 的 checksum。
test_rehash_v2:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    mov edx, SIDV2_HDR_CHECKSUM
    mov r8, SIDV2_FNV_OFFSET
    call test_fnv
    mov r8, rax
    lea rcx, [rbx + SIDV2_HEADER_SIZE]
    mov edx, [rbx + SIDV2_HDR_COUNT]
    shl edx, 3
    call test_fnv
    mov [rbx + SIDV2_HDR_CHECKSUM], rax
    add rsp, 0x20
    pop rbx
    ret

; rcx=目标，rdx=ID，r8d=是否活动，r9=generation。
; 按 settings_identity_constants.inc / settings_identity.inc 的真实 v1 布局造夹具。
test_build_v1_fixture:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    mov [rsp + 0x20], r9
    mov [rsp + 0x28], edi
    mov rdi, rbx
    xor eax, eax
    mov ecx, SIDV2_V1_HEADER_SIZE / 8
    cld
    rep stosq
    mov rax, SIDV2_V1_MAGIC
    mov [rbx], rax
    mov dword [rbx + SIDV2_HDR_VERSION], SIDV2_V1_VERSION
    mov dword [rbx + SIDV2_HDR_SIZE], SIDV2_V1_HEADER_SIZE
    mov rax, [rsp + 0x20]
    mov [rbx + SIDV2_V1_HDR_GENERATION], rax
    mov rax, [rel old_digest]
    mov [rbx + SIDV2_V1_HDR_DIGEST], rax
    cmp dword [rsp + 0x28], 0
    jz .inactive
    mov [rbx + SIDV2_V1_HDR_TRACK_ID], rsi
    mov dword [rbx + SIDV2_V1_HDR_FLAGS], SIDV2_V1_FLAG_ACTIVE
.inactive:
    mov rcx, rbx
    call test_rehash_v1
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=有效状态，edx=记录数；验证 serialize/deserialize 字节往返和 ID 顺序。
test_roundtrip_state:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov esi, edx
    mov eax, esi
    shl eax, 3
    add eax, SIDV2_HEADER_SIZE
    mov edi, eax

    lea rcx, [rel v2_serial]
    mov edx, SIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    mov rcx, rbx
    lea rdx, [rel v2_serial]
    mov r8d, edi
    call settings_identity_v2_serialize
    CHECK_EAX SIDV2_OK

    lea rcx, [rel v2_restored]
    mov edx, SIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_serial]
    mov r8d, edi
    call settings_identity_v2_deserialize
    CHECK_EAX SIDV2_OK
    lea rcx, [rel v2_restored]
    call settings_identity_v2_validate
    CHECK_EAX SIDV2_OK

    lea rcx, [rel v2_serial]
    lea rdx, [rel v2_restored]
    mov r8d, edi
    shr r8d, 3
    call test_equal_qwords
    CHECK_EAX 1
    lea rcx, [rbx + SIDV2_HEADER_SIZE]
    lea rdx, [rel v2_restored + SIDV2_HEADER_SIZE]
    mov r8d, esi
    call test_equal_qwords
    CHECK_EAX 1
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=v1 输入，edx=精确长度，r8d=期望迁移错误；目标必须逐字节保持。
test_expect_migration_failure:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov esi, edx
    mov edi, r8d
    lea rcx, [rel v2_guard]
    mov edx, SIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_guard]
    mov rdx, rbx
    mov r8d, esi
    call settings_identity_v2_migrate_from_v1
    CHECK_EAX edi
    lea rcx, [rel v2_guard]
    mov edx, SIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=序列化输入，edx=精确长度，r8d=期望错误；目标必须逐字节保持。
test_expect_deserialize_failure:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov esi, edx
    mov edi, r8d
    lea rcx, [rel v2_guard]
    mov edx, SIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_guard]
    mov rdx, rbx
    mov r8d, esi
    call settings_identity_v2_deserialize
    CHECK_EAX edi
    lea rcx, [rel v2_guard]
    mov edx, SIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; 复制三记录好语料到 v2_work，供逐字段破坏。
test_reset_v2_work:
    lea rcx, [rel v2_work]
    lea rdx, [rel v2_serial]
    mov r8d, 9
    jmp test_copy_qwords

feat05_settings_v2_entry:
    sub rsp, 0x28
    mov dword [rel fail_count], 0
    mov dword [rel first_fail], 0
    call test_prepare_old_settings
    lea rcx, [rel ids_main]
    mov edx, SIDV2_CAPACITY + 1
    call test_make_ids

    ; 1：空册初始化和 v2 基本形状。
    lea rcx, [rel v2_guard]
    mov edx, SIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    xor ecx, ecx
    call settings_identity_v2_init
    CHECK_EAX SIDV2_INVALID
    lea rcx, [rel v2_guard]
    mov edx, SIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1

    lea rcx, [rel v2_state]
    call settings_identity_v2_init
    CHECK_EAX SIDV2_OK
    lea rcx, [rel v2_state]
    call settings_identity_v2_validate
    CHECK_EAX SIDV2_OK
    CHECK_QWORD v2_state+SIDV2_HDR_MAGIC_GEN, SIDV2_MAGIC
    CHECK_DWORD v2_state+SIDV2_HDR_VERSION, SIDV2_VERSION
    CHECK_DWORD v2_state+SIDV2_HDR_SIZE, SIDV2_HEADER_SIZE
    CHECK_QWORD v2_state+SIDV2_HDR_GENERATION, 1
    CHECK_QWORD v2_state+SIDV2_HDR_OLD_DAT_DIGEST, 0
    CHECK_DWORD v2_state+SIDV2_HDR_COUNT, 0
    CHECK_DWORD v2_state+SIDV2_HDR_CAPACITY, SIDV2_CAPACITY
    lea rcx, [rel v2_state]
    xor edx, edx
    call test_roundtrip_state

    ; 2：3/300/4096 条构建、顺序检查与完整往返。
    BUILD_V2 v2_state, ids_small, 3, 0x1111, 0xAAAAAAAAAAAAAAAA
    CHECK_EAX SIDV2_OK
    lea rcx, [rel v2_state]
    call settings_identity_v2_validate
    CHECK_EAX SIDV2_OK
    CHECK_QWORD v2_state+SIDV2_HDR_GENERATION, 0x1111
    CHECK_QWORD v2_state+SIDV2_HDR_OLD_DAT_DIGEST, 0xAAAAAAAAAAAAAAAA
    CHECK_DWORD v2_state+SIDV2_HDR_COUNT, 3
    lea rcx, [rel v2_state + SIDV2_HEADER_SIZE]
    lea rdx, [rel ids_small]
    mov r8d, 3
    call test_equal_qwords
    CHECK_EAX 1
    lea rcx, [rel v2_state]
    mov edx, 3
    call test_roundtrip_state

    BUILD_V2 v2_state, ids_main, 300, 0x2222, 0xBBBBBBBBBBBBBBBB
    CHECK_EAX SIDV2_OK
    lea rcx, [rel v2_state]
    call settings_identity_v2_validate
    CHECK_EAX SIDV2_OK
    CHECK_DWORD v2_state+SIDV2_HDR_COUNT, 300
    lea rcx, [rel v2_state + SIDV2_HEADER_SIZE]
    lea rdx, [rel ids_main]
    mov r8d, 300
    call test_equal_qwords
    CHECK_EAX 1
    lea rcx, [rel v2_state]
    mov edx, 300
    call test_roundtrip_state

    BUILD_V2 v2_state, ids_main, SIDV2_CAPACITY, 0x3333, 0xCCCCCCCCCCCCCCCC
    CHECK_EAX SIDV2_OK
    lea rcx, [rel v2_state]
    call settings_identity_v2_validate
    CHECK_EAX SIDV2_OK
    CHECK_DWORD v2_state+SIDV2_HDR_COUNT, SIDV2_CAPACITY
    lea rcx, [rel v2_state + SIDV2_HEADER_SIZE]
    lea rdx, [rel ids_main]
    mov r8d, SIDV2_CAPACITY
    call test_equal_qwords
    CHECK_EAX 1
    lea rcx, [rel v2_state]
    mov edx, SIDV2_CAPACITY
    call test_roundtrip_state

    ; 4097 条、零 ID、重复 ID、零 generation 和不完整输入均不写目标。
    lea rcx, [rel v2_guard]
    mov edx, SIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    BUILD_V2 v2_guard, ids_main, SIDV2_CAPACITY + 1, 1, 0
    CHECK_EAX SIDV2_OVER_CAPACITY
    BUILD_V2 v2_guard, ids_zero, 3, 1, 0
    CHECK_EAX SIDV2_INVALID
    BUILD_V2 v2_guard, ids_duplicate, 3, 1, 0
    CHECK_EAX SIDV2_INVALID
    BUILD_V2 v2_guard, ids_small, 3, 0, 0
    CHECK_EAX SIDV2_INVALID
    lea rcx, [rel v2_guard]
    xor edx, edx
    mov r8d, 3
    mov r9d, 1
    mov qword [rsp + 32], 0
    call settings_identity_v2_build_from_ids
    CHECK_EAX SIDV2_INVALID
    lea rcx, [rel v2_guard]
    mov edx, SIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1

    ; 3：真实 v1 活动夹具迁移；ID、旧设置摘要和 generation 逐字段保留。
    lea rcx, [rel v1_buf]
    mov rdx, 0x801020304050607
    mov r8d, 1
    mov r9, 0x2A
    call test_build_v1_fixture
    CHECK_QWORD v1_buf+0, SIDV2_V1_MAGIC
    CHECK_DWORD v1_buf+SIDV2_HDR_VERSION, SIDV2_V1_VERSION
    CHECK_DWORD v1_buf+SIDV2_HDR_SIZE, SIDV2_V1_HEADER_SIZE
    CHECK_QWORD v1_buf+SIDV2_V1_HDR_GENERATION, 0x2A
    mov rax, [rel old_digest]
    CHECK_QWORD v1_buf+SIDV2_V1_HDR_DIGEST, rax
    CHECK_QWORD v1_buf+SIDV2_V1_HDR_TRACK_ID, 0x801020304050607
    CHECK_DWORD v1_buf+SIDV2_V1_HDR_FLAGS, SIDV2_V1_FLAG_ACTIVE
    lea rcx, [rel v1_snapshot]
    lea rdx, [rel v1_buf]
    mov r8d, 7
    call test_copy_qwords
    lea rcx, [rel v2_work]
    lea rdx, [rel v1_buf]
    mov r8d, SIDV2_V1_HEADER_SIZE
    call settings_identity_v2_migrate_from_v1
    CHECK_EAX SIDV2_OK
    lea rcx, [rel v2_work]
    call settings_identity_v2_validate
    CHECK_EAX SIDV2_OK
    CHECK_QWORD v2_work+SIDV2_HDR_MAGIC_GEN, SIDV2_MAGIC
    CHECK_DWORD v2_work+SIDV2_HDR_VERSION, SIDV2_VERSION
    CHECK_DWORD v2_work+SIDV2_HDR_SIZE, SIDV2_HEADER_SIZE
    CHECK_QWORD v2_work+SIDV2_HDR_GENERATION, 0x2A
    mov rax, [rel old_digest]
    CHECK_QWORD v2_work+SIDV2_HDR_OLD_DAT_DIGEST, rax
    CHECK_DWORD v2_work+SIDV2_HDR_COUNT, 1
    CHECK_DWORD v2_work+SIDV2_HDR_CAPACITY, SIDV2_CAPACITY
    CHECK_QWORD v2_work+SIDV2_HEADER_SIZE, 0x801020304050607
    lea rcx, [rel v2_work]
    mov edx, 1
    call test_roundtrip_state
    lea rcx, [rel v1_snapshot]
    lea rdx, [rel v1_buf]
    mov r8d, 7
    call test_equal_qwords
    CHECK_EAX 1

    ; v1 不活动屏障迁为空册，旧设置摘要和 generation 仍保留。
    lea rcx, [rel v1_buf]
    xor edx, edx
    xor r8d, r8d
    mov r9, 0x2B
    call test_build_v1_fixture
    CHECK_DWORD v1_buf+SIDV2_V1_HDR_FLAGS, 0
    CHECK_QWORD v1_buf+SIDV2_V1_HDR_TRACK_ID, 0
    CHECK_DWORD v1_buf+SIDV2_V1_HDR_RESERVED, 0
    lea rcx, [rel v1_snapshot]
    lea rdx, [rel v1_buf]
    mov r8d, 7
    call test_copy_qwords
    lea rcx, [rel v2_work]
    lea rdx, [rel v1_buf]
    mov r8d, SIDV2_V1_HEADER_SIZE
    call settings_identity_v2_migrate_from_v1
    CHECK_EAX SIDV2_OK
    lea rcx, [rel v2_work]
    call settings_identity_v2_validate
    CHECK_EAX SIDV2_OK
    CHECK_DWORD v2_work+SIDV2_HDR_COUNT, 0
    CHECK_QWORD v2_work+SIDV2_HDR_GENERATION, 0x2B
    mov rax, [rel old_digest]
    CHECK_QWORD v2_work+SIDV2_HDR_OLD_DAT_DIGEST, rax
    lea rcx, [rel v1_snapshot]
    lea rdx, [rel v1_buf]
    mov r8d, 7
    call test_equal_qwords
    CHECK_EAX 1

    ; 4：三记录 v2 序列化后逐项破坏。任何失败都不得部分写目标。
    BUILD_V2 v2_state, ids_small, 3, 0x55, 0x123456789ABCDEF0
    CHECK_EAX SIDV2_OK
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_serial]
    mov r8d, 72
    call settings_identity_v2_serialize
    CHECK_EAX SIDV2_OK

    ; 截断、尾随字节和精确长度错误。
    lea rcx, [rel v2_serial]
    mov edx, 7
    mov r8d, SIDV2_CORRUPT
    call test_expect_deserialize_failure
    lea rcx, [rel v2_serial]
    mov edx, 11
    mov r8d, SIDV2_CORRUPT
    call test_expect_deserialize_failure
    lea rcx, [rel v2_serial]
    mov edx, 47
    mov r8d, SIDV2_CORRUPT
    call test_expect_deserialize_failure
    lea rcx, [rel v2_serial]
    mov edx, 71
    mov r8d, SIDV2_CORRUPT
    call test_expect_deserialize_failure
    lea rcx, [rel v2_serial]
    mov edx, 73
    mov r8d, SIDV2_CORRUPT
    call test_expect_deserialize_failure

    ; 跨域 magic、错误版本、头长、容量和 checksum。
    call test_reset_v2_work
    mov rax, [rel queue_v2_magic]
    mov [rel v2_work], rax
    lea rcx, [rel v2_work]
    call test_rehash_v2
    lea rcx, [rel v2_work]
    mov edx, 72
    mov r8d, SIDV2_CORRUPT
    call test_expect_deserialize_failure

    call test_reset_v2_work
    mov dword [rel v2_work + SIDV2_HDR_VERSION], 3
    lea rcx, [rel v2_work]
    call test_rehash_v2
    lea rcx, [rel v2_work]
    mov edx, 12
    mov r8d, SIDV2_FUTURE
    call test_expect_deserialize_failure

    call test_reset_v2_work
    mov dword [rel v2_work + SIDV2_HDR_VERSION], 0
    lea rcx, [rel v2_work]
    call test_rehash_v2
    lea rcx, [rel v2_work]
    mov edx, 72
    mov r8d, SIDV2_CORRUPT
    call test_expect_deserialize_failure

    call test_reset_v2_work
    mov dword [rel v2_work + SIDV2_HDR_SIZE], 47
    lea rcx, [rel v2_work]
    call test_rehash_v2
    lea rcx, [rel v2_work]
    mov edx, 72
    mov r8d, SIDV2_CORRUPT
    call test_expect_deserialize_failure

    call test_reset_v2_work
    mov dword [rel v2_work + SIDV2_HDR_CAPACITY], SIDV2_CAPACITY - 1
    lea rcx, [rel v2_work]
    call test_rehash_v2
    lea rcx, [rel v2_work]
    mov edx, 72
    mov r8d, SIDV2_CORRUPT
    call test_expect_deserialize_failure

    call test_reset_v2_work
    xor qword [rel v2_work + SIDV2_HDR_CHECKSUM], 1
    lea rcx, [rel v2_work]
    mov edx, 72
    mov r8d, SIDV2_CORRUPT
    call test_expect_deserialize_failure

    ; count 超容量、count 与长度不符、零/重复 ID。
    call test_reset_v2_work
    mov dword [rel v2_work + SIDV2_HDR_COUNT], SIDV2_CAPACITY + 1
    lea rcx, [rel v2_work]
    mov edx, 72
    mov r8d, SIDV2_OVER_CAPACITY
    call test_expect_deserialize_failure

    call test_reset_v2_work
    mov dword [rel v2_work + SIDV2_HDR_COUNT], 2
    lea rcx, [rel v2_work]
    mov edx, 72
    mov r8d, SIDV2_CORRUPT
    call test_expect_deserialize_failure

    call test_reset_v2_work
    mov qword [rel v2_work + SIDV2_HEADER_SIZE], 0
    lea rcx, [rel v2_work]
    call test_rehash_v2
    lea rcx, [rel v2_work]
    mov edx, 72
    mov r8d, SIDV2_CORRUPT
    call test_expect_deserialize_failure

    call test_reset_v2_work
    mov rax, [rel v2_work + SIDV2_HEADER_SIZE]
    mov [rel v2_work + SIDV2_HEADER_SIZE + 8], rax
    lea rcx, [rel v2_work]
    call test_rehash_v2
    lea rcx, [rel v2_work]
    mov edx, 72
    mov r8d, SIDV2_CORRUPT
    call test_expect_deserialize_failure

    ; 5：坏 v1 与跨域迁移、坏 serialize 输出同样不产生部分结果。
    lea rcx, [rel v1_work]
    lea rdx, [rel ids_small]
    mov r8d, 1
    mov r9d, 0x71
    call test_build_v1_fixture
    mov rax, [rel queue_v1_magic]
    mov [rel v1_work], rax
    lea rcx, [rel v1_work]
    call test_rehash_v1
    lea rcx, [rel v1_work]
    mov edx, SIDV2_V1_HEADER_SIZE
    mov r8d, SIDV2_CORRUPT
    call test_expect_migration_failure

    lea rcx, [rel v1_work]
    lea rdx, [rel ids_small]
    mov r8d, 1
    mov r9d, 0x71
    call test_build_v1_fixture
    mov dword [rel v1_work + SIDV2_HDR_VERSION], SIDV2_V1_VERSION + 1
    lea rcx, [rel v1_work]
    mov edx, 12
    mov r8d, SIDV2_FUTURE
    call test_expect_migration_failure

    lea rcx, [rel v1_work]
    lea rdx, [rel ids_small]
    mov r8d, 1
    mov r9d, 0x71
    call test_build_v1_fixture
    lea rcx, [rel v1_work]
    mov edx, 55
    mov r8d, SIDV2_CORRUPT
    call test_expect_migration_failure
    lea rcx, [rel v1_work]
    mov edx, 57
    mov r8d, SIDV2_CORRUPT
    call test_expect_migration_failure

    lea rcx, [rel v1_work]
    lea rdx, [rel ids_small]
    mov r8d, 1
    mov r9d, 0x71
    call test_build_v1_fixture
    mov dword [rel v1_work + SIDV2_HDR_SIZE], SIDV2_V1_HEADER_SIZE - 1
    lea rcx, [rel v1_work]
    call test_rehash_v1
    lea rcx, [rel v1_work]
    mov edx, SIDV2_V1_HEADER_SIZE
    mov r8d, SIDV2_CORRUPT
    call test_expect_migration_failure

    lea rcx, [rel v1_work]
    lea rdx, [rel ids_small]
    mov r8d, 1
    mov r9d, 0x71
    call test_build_v1_fixture
    mov dword [rel v1_work + SIDV2_V1_HDR_RESERVED], 1
    lea rcx, [rel v1_work]
    call test_rehash_v1
    lea rcx, [rel v1_work]
    mov edx, SIDV2_V1_HEADER_SIZE
    mov r8d, SIDV2_CORRUPT
    call test_expect_migration_failure

    lea rcx, [rel v1_work]
    lea rdx, [rel ids_small]
    mov r8d, 1
    mov r9d, 0x71
    call test_build_v1_fixture
    mov dword [rel v1_work + SIDV2_V1_HDR_FLAGS], 2
    lea rcx, [rel v1_work]
    call test_rehash_v1
    lea rcx, [rel v1_work]
    mov edx, SIDV2_V1_HEADER_SIZE
    mov r8d, SIDV2_CORRUPT
    call test_expect_migration_failure

    lea rcx, [rel v1_work]
    lea rdx, [rel ids_small]
    xor r8d, r8d
    mov r9d, 0x71
    call test_build_v1_fixture
    mov qword [rel v1_work + SIDV2_V1_HDR_TRACK_ID], 1
    lea rcx, [rel v1_work]
    call test_rehash_v1
    lea rcx, [rel v1_work]
    mov edx, SIDV2_V1_HEADER_SIZE
    mov r8d, SIDV2_CORRUPT
    call test_expect_migration_failure

    lea rcx, [rel v1_work]
    lea rdx, [rel ids_small]
    mov r8d, 1
    mov r9d, 0x71
    call test_build_v1_fixture
    mov qword [rel v1_work + SIDV2_V1_HDR_TRACK_ID], 0
    lea rcx, [rel v1_work]
    call test_rehash_v1
    lea rcx, [rel v1_work]
    mov edx, SIDV2_V1_HEADER_SIZE
    mov r8d, SIDV2_CORRUPT
    call test_expect_migration_failure

    lea rcx, [rel v1_work]
    lea rdx, [rel ids_small]
    mov r8d, 1
    mov r9d, 0x71
    call test_build_v1_fixture
    mov qword [rel v1_work + SIDV2_V1_HDR_GENERATION], 0
    lea rcx, [rel v1_work]
    call test_rehash_v1
    lea rcx, [rel v1_work]
    mov edx, SIDV2_V1_HEADER_SIZE
    mov r8d, SIDV2_CORRUPT
    call test_expect_migration_failure

    lea rcx, [rel v1_work]
    lea rdx, [rel ids_small]
    mov r8d, 1
    mov r9d, 0x71
    call test_build_v1_fixture
    xor qword [rel v1_work + SIDV2_V1_HDR_CHECKSUM], 1
    lea rcx, [rel v1_work]
    mov edx, SIDV2_V1_HEADER_SIZE
    mov r8d, SIDV2_CORRUPT
    call test_expect_migration_failure

    ; serialize 错误长度或无交叉失败不得改写输出；错状态也不得输出。
    lea rcx, [rel v2_guard]
    mov edx, SIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_guard]
    mov r8d, 71
    call settings_identity_v2_serialize
    CHECK_EAX SIDV2_INVALID
    call test_reset_v2_work
    mov dword [rel v2_work + SIDV2_HDR_COUNT], 2
    lea rcx, [rel v2_work]
    lea rdx, [rel v2_guard]
    mov r8d, 72
    call settings_identity_v2_serialize
    CHECK_EAX SIDV2_CORRUPT
    lea rcx, [rel v2_guard]
    mov edx, SIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1

    call test_reset_v2_work
    lea rcx, [rel v2_work]
    mov rdx, rcx
    mov r8d, 72
    call settings_identity_v2_serialize
    CHECK_EAX SIDV2_INVALID
    lea rcx, [rel v2_work]
    call settings_identity_v2_validate
    CHECK_EAX SIDV2_OK

    ; 最终确认好 v1 原文未受迁移与失败注入影响。
    lea rcx, [rel v1_buf]
    lea rdx, [rel v1_snapshot]
    mov r8d, 7
    call test_equal_qwords
    CHECK_EAX 1

    mov ecx, [rel first_fail]
    test ecx, ecx
    jnz .exit
    mov ecx, [rel fail_count]
.exit:
    call [__imp_ExitProcess]
