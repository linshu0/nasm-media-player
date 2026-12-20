; FEAT05 顺序稳定引用侧存 v2 纯内存隔离夹具。
; 不做文件、路径或 GUI 操作；所有缓冲区均属于当前进程。
bits 64
default rel

MAX_TRACKS equ 256
%include "ordered_identity_constants.inc"
%include "ordered_identity_v2.inc"

extern __imp_ExitProcess
global feat05_ordered_v2_entry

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

%macro BUILD_V2 6
    sub rsp, 16
    lea rcx, [rel %1]
    lea rdx, [rel %2]
    mov r8d, %3
    mov r9, %4
    mov rax, %5
    mov [rsp + 32], rax
    mov dword [rsp + 40], %6
    call ordered_identity_v2_build_from_ids
    add rsp, 16
%endmacro

section .bss
align 16
v1_buf:        resb 2400
v1_snapshot:   resb 2400
v1_work:       resb 2400
v2_state:      resb OIDV2_MAX_FILE_SIZE
v2_serial:     resb OIDV2_MAX_FILE_SIZE
v2_restored:   resb OIDV2_MAX_FILE_SIZE
v2_work:       resb OIDV2_MAX_FILE_SIZE
v2_guard:      resb OIDV2_MAX_FILE_SIZE
ids_main:      resq OIDV2_CAPACITY + 1
fail_count:    resd 1
first_fail:    resd 1

section .data
align 8
ids_small:      dq 0x101, 0x303, 0x202
ids_duplicate:  dq 5, 5, 7
ids_zero:       dq 5, 0, 7
history_magic:  dq OIDV2_HISTORY_MAGIC

section .text

; rcx=目标，rdx=源，r8d=qword 数。
test_copy_qwords:
    push rdi
    push rsi
    mov rdi, rcx
    mov rsi, rdx
    mov ecx, r8d
    cld
    rep movsq
    pop rsi
    pop rdi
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

; rcx=数组，edx=数量；建立非零且两两不同的顺序语料。
test_make_ids:
    xor r8d, r8d
.loop:
    cmp r8d, edx
    jae .done
    lea rax, [r8 + 1]
    mov r9, 0x1234000000000000
    add rax, r9
    mov [rcx + r8 * 8], rax
    inc r8d
    jmp .loop
.done:
    ret

; rcx=字节，edx=长度，r8=初值；rax=续接 FNV-1a 64。
test_fnv:
    mov rax, r8
    mov r10, OIDV2_FNV_PRIME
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

; rcx=v1/v2 同头布局缓冲；重算前 40 字节及 count 个 ID 的 checksum。
test_rehash_format:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    mov edx, ORDERED_IDS_HEADER_CHECKSUM
    mov r8, OIDV2_FNV_OFFSET
    call test_fnv
    mov r8, rax
    lea rcx, [rbx + ORDERED_IDS_HEADER_SIZE]
    mov edx, [rbx + 32]
    shl edx, 3
    call test_fnv
    mov [rbx + ORDERED_IDS_HEADER_CHECKSUM], rax
    add rsp, 0x20
    pop rbx
    ret

; rcx=v1 缓冲，rdx=ID 数组，r8d=count，r9d=域。
; 按生产 v1 的 48 字节公开布局生成真实迁移语料。
test_build_v1_fixture:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x30
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r9d
    mov [rsp + 0x20], r8d
    mov rax, OIDV2_V1_CUSTOM_MAGIC
    test edi, edi
    jz .store_magic
    mov rax, OIDV2_V1_HISTORY_MAGIC
.store_magic:
    mov [rbx], rax
    mov dword [rbx + 8], ORDERED_IDS_VERSION
    mov dword [rbx + 12], ORDERED_IDS_HEADER_SIZE
    mov qword [rbx + 16], 0x2A
    mov rax, 0x0123456789ABCDEF
    test edi, edi
    jz .store_digest
    mov qword [rbx + 16], 0x2B
    mov rax, 0xFEDCBA9876543210
.store_digest:
    mov [rbx + 24], rax
    mov eax, [rsp + 0x20]
    mov [rbx + 32], eax
    mov dword [rbx + 36], 0
    mov ecx, eax
    test ecx, ecx
    jz .checksum
    lea rdi, [rbx + ORDERED_IDS_HEADER_SIZE]
    rep movsq
.checksum:
    mov rcx, rbx
    call test_rehash_format
    add rsp, 0x30
    pop rdi
    pop rsi
    pop rbx
    ret

; 复制当前三 ID v2 好语料到 v2_work，供单字段破坏。
test_reset_v2_work:
    sub rsp, 0x28
    lea rcx, [rel v2_work]
    lea rdx, [rel v2_serial]
    mov r8d, 9
    call test_copy_qwords
    add rsp, 0x28
    ret

; rcx=有效 v2 状态，edx=count，r8d=域；验证 serialize/deserialize 往返。
test_roundtrip_state:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x30
    mov rbx, rcx
    mov esi, edx
    mov edi, r8d
    mov eax, esi
    shl eax, 3
    add eax, OIDV2_HEADER_SIZE
    mov [rsp + 0x20], eax

    lea rcx, [rel v2_serial]
    mov edx, OIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    mov rcx, rbx
    lea rdx, [rel v2_serial]
    mov r8d, [rsp + 0x20]
    mov r9d, edi
    call ordered_identity_v2_serialize
    CHECK_EAX OIDV2_OK

    lea rcx, [rel v2_restored]
    mov edx, OIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_serial]
    mov r8d, [rsp + 0x20]
    mov r9d, edi
    call ordered_identity_v2_deserialize
    CHECK_EAX OIDV2_OK
    lea rcx, [rel v2_restored]
    mov edx, edi
    call ordered_identity_v2_validate
    CHECK_EAX OIDV2_OK

    lea rcx, [rel v2_serial]
    lea rdx, [rel v2_restored]
    mov r8d, [rsp + 0x20]
    shr r8d, 3
    call test_equal_qwords
    CHECK_EAX 1
    lea rcx, [rbx + OIDV2_HEADER_SIZE]
    lea rdx, [rel v2_restored + OIDV2_HEADER_SIZE]
    mov r8d, esi
    call test_equal_qwords
    CHECK_EAX 1
    add rsp, 0x30
    pop rdi
    pop rsi
    pop rbx
    ret

feat05_ordered_v2_entry:
    sub rsp, 0x28
    mov dword [rel fail_count], 0
    mov dword [rel first_fail], 0
    lea rcx, [rel ids_main]
    mov edx, OIDV2_CAPACITY + 1
    call test_make_ids

    ; 1：空册分别初始化，domain 决定独立 magic；错域读取拒绝。
    lea rcx, [rel v2_state]
    mov edx, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_init
    CHECK_EAX OIDV2_OK
    lea rcx, [rel v2_state]
    mov edx, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_validate
    CHECK_EAX OIDV2_OK
    lea rcx, [rel v2_state]
    mov edx, OIDV2_DOMAIN_HISTORY
    call ordered_identity_v2_validate
    CHECK_EAX OIDV2_CORRUPT
    CHECK_QWORD v2_state+0, OIDV2_CUSTOM_MAGIC
    CHECK_QWORD v2_state+16, 1
    CHECK_QWORD v2_state+24, 0
    CHECK_DWORD v2_state+36, OIDV2_CAPACITY
    lea rcx, [rel v2_state]
    xor edx, edx
    mov r8d, OIDV2_DOMAIN_CUSTOM
    call test_roundtrip_state

    lea rcx, [rel v2_state]
    mov edx, OIDV2_DOMAIN_HISTORY
    call ordered_identity_v2_init
    CHECK_EAX OIDV2_OK
    CHECK_QWORD v2_state+0, OIDV2_HISTORY_MAGIC
    lea rcx, [rel v2_state]
    mov edx, OIDV2_DOMAIN_HISTORY
    call ordered_identity_v2_validate
    CHECK_EAX OIDV2_OK
    lea rcx, [rel v2_state]
    xor edx, edx
    mov r8d, OIDV2_DOMAIN_HISTORY
    call test_roundtrip_state

    lea rcx, [rel v2_work]
    mov edx, OIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_work]
    mov edx, 2
    call ordered_identity_v2_init
    CHECK_EAX OIDV2_INVALID
    lea rcx, [rel v2_work]
    mov edx, OIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1

    ; 2：两个域分别建立 3/300/4096 条 v2，保留输入顺序并完整往返。
    BUILD_V2 v2_state, ids_main, 3, 0x1111, 0xAAAAAAAAAAAAAAAA, OIDV2_DOMAIN_CUSTOM
    CHECK_EAX OIDV2_OK
    lea rcx, [rel v2_state]
    mov edx, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_validate
    CHECK_EAX OIDV2_OK
    CHECK_QWORD v2_state+0, OIDV2_CUSTOM_MAGIC
    CHECK_DWORD v2_state+32, 3
    CHECK_DWORD v2_state+36, OIDV2_CAPACITY
    CHECK_QWORD v2_state+16, 0x1111
    CHECK_QWORD v2_state+24, 0xAAAAAAAAAAAAAAAA
    lea rcx, [rel v2_state + OIDV2_HEADER_SIZE]
    lea rdx, [rel ids_main]
    mov r8d, 3
    call test_equal_qwords
    CHECK_EAX 1
    lea rcx, [rel v2_state]
    mov edx, 3
    mov r8d, OIDV2_DOMAIN_CUSTOM
    call test_roundtrip_state

    BUILD_V2 v2_state, ids_main, 300, 0x2222, 0xBBBBBBBBBBBBBBBB, OIDV2_DOMAIN_HISTORY
    CHECK_EAX OIDV2_OK
    lea rcx, [rel v2_state]
    mov edx, OIDV2_DOMAIN_HISTORY
    call ordered_identity_v2_validate
    CHECK_EAX OIDV2_OK
    CHECK_QWORD v2_state+0, OIDV2_HISTORY_MAGIC
    CHECK_DWORD v2_state+32, 300
    lea rcx, [rel v2_state + OIDV2_HEADER_SIZE]
    lea rdx, [rel ids_main]
    mov r8d, 300
    call test_equal_qwords
    CHECK_EAX 1
    lea rcx, [rel v2_state]
    mov edx, 300
    mov r8d, OIDV2_DOMAIN_HISTORY
    call test_roundtrip_state

    BUILD_V2 v2_state, ids_main, OIDV2_CAPACITY, 0x3333, 0xCCCCCCCCCCCCCCCC, OIDV2_DOMAIN_CUSTOM
    CHECK_EAX OIDV2_OK
    lea rcx, [rel v2_state]
    mov edx, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_validate
    CHECK_EAX OIDV2_OK
    CHECK_DWORD v2_state+32, OIDV2_CAPACITY
    lea rcx, [rel v2_state]
    mov edx, OIDV2_CAPACITY
    mov r8d, OIDV2_DOMAIN_CUSTOM
    call test_roundtrip_state

    BUILD_V2 v2_state, ids_main, OIDV2_CAPACITY, 0x4444, 0xDDDDDDDDDDDDDDDD, OIDV2_DOMAIN_HISTORY
    CHECK_EAX OIDV2_OK
    lea rcx, [rel v2_state]
    mov edx, OIDV2_DOMAIN_HISTORY
    call ordered_identity_v2_validate
    CHECK_EAX OIDV2_OK
    lea rcx, [rel v2_state + OIDV2_HEADER_SIZE]
    lea rdx, [rel ids_main]
    mov r8d, OIDV2_CAPACITY
    call test_equal_qwords
    CHECK_EAX 1
    lea rcx, [rel v2_state]
    mov edx, OIDV2_CAPACITY
    mov r8d, OIDV2_DOMAIN_HISTORY
    call test_roundtrip_state

    lea rcx, [rel v2_guard]
    mov edx, OIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    BUILD_V2 v2_guard, ids_main, OIDV2_CAPACITY + 1, 1, 0, OIDV2_DOMAIN_CUSTOM
    CHECK_EAX OIDV2_OVER_CAPACITY
    lea rcx, [rel v2_guard]
    mov edx, OIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1
    BUILD_V2 v2_guard, ids_zero, 3, 1, 0, OIDV2_DOMAIN_CUSTOM
    CHECK_EAX OIDV2_INVALID
    BUILD_V2 v2_guard, ids_duplicate, 3, 1, 0, OIDV2_DOMAIN_HISTORY
    CHECK_EAX OIDV2_INVALID
    BUILD_V2 v2_guard, ids_small, 3, 0, 0, OIDV2_DOMAIN_CUSTOM
    CHECK_EAX OIDV2_INVALID
    lea rcx, [rel v2_guard]
    mov edx, OIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1

    ; 3：从真实 v1 布局分别迁移两个域，原顺序、旧 DAT 摘要和代次保持。
    lea rcx, [rel v1_buf]
    lea rdx, [rel ids_small]
    mov r8d, 3
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call test_build_v1_fixture
    lea rcx, [rel v1_snapshot]
    lea rdx, [rel v1_buf]
    mov r8d, 9
    call test_copy_qwords
    lea rcx, [rel v2_work]
    mov edx, OIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_work]
    lea rdx, [rel v1_buf]
    mov r8d, 72
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_migrate_from_v1
    CHECK_EAX OIDV2_OK
    lea rcx, [rel v2_work]
    mov edx, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_validate
    CHECK_EAX OIDV2_OK
    CHECK_QWORD v2_work+0, OIDV2_CUSTOM_MAGIC
    CHECK_DWORD v2_work+32, 3
    CHECK_DWORD v2_work+36, OIDV2_CAPACITY
    CHECK_QWORD v2_work+16, 0x2A
    CHECK_QWORD v2_work+24, 0x0123456789ABCDEF
    lea rcx, [rel v2_work + OIDV2_HEADER_SIZE]
    lea rdx, [rel ids_small]
    mov r8d, 3
    call test_equal_qwords
    CHECK_EAX 1
    lea rcx, [rel v2_work]
    mov edx, 3
    mov r8d, OIDV2_DOMAIN_CUSTOM
    call test_roundtrip_state
    CHECK_QWORD v2_serial+0, OIDV2_CUSTOM_MAGIC
    CHECK_QWORD v2_serial+16, 0x2A
    CHECK_QWORD v2_serial+24, 0x0123456789ABCDEF
    lea rcx, [rel v2_work]
    mov edx, OIDV2_DOMAIN_HISTORY
    call ordered_identity_v2_validate
    CHECK_EAX OIDV2_CORRUPT
    lea rcx, [rel v1_snapshot]
    lea rdx, [rel v1_buf]
    mov r8d, 9
    call test_equal_qwords
    CHECK_EAX 1

    lea rcx, [rel v1_buf]
    lea rdx, [rel ids_small]
    mov r8d, 3
    mov r9d, OIDV2_DOMAIN_HISTORY
    call test_build_v1_fixture
    lea rcx, [rel v1_snapshot]
    lea rdx, [rel v1_buf]
    mov r8d, 9
    call test_copy_qwords
    lea rcx, [rel v2_work]
    mov edx, OIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_work]
    lea rdx, [rel v1_buf]
    mov r8d, 72
    mov r9d, OIDV2_DOMAIN_HISTORY
    call ordered_identity_v2_migrate_from_v1
    CHECK_EAX OIDV2_OK
    lea rcx, [rel v2_work]
    mov edx, OIDV2_DOMAIN_HISTORY
    call ordered_identity_v2_validate
    CHECK_EAX OIDV2_OK
    CHECK_QWORD v2_work+0, OIDV2_HISTORY_MAGIC
    CHECK_QWORD v2_work+16, 0x2B
    CHECK_QWORD v2_work+24, 0xFEDCBA9876543210
    lea rcx, [rel v2_work + OIDV2_HEADER_SIZE]
    lea rdx, [rel ids_small]
    mov r8d, 3
    call test_equal_qwords
    CHECK_EAX 1
    lea rcx, [rel v2_work]
    mov edx, 3
    mov r8d, OIDV2_DOMAIN_HISTORY
    call test_roundtrip_state
    CHECK_QWORD v2_serial+0, OIDV2_HISTORY_MAGIC
    CHECK_QWORD v2_serial+16, 0x2B
    CHECK_QWORD v2_serial+24, 0xFEDCBA9876543210
    lea rcx, [rel v2_work]
    mov edx, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_validate
    CHECK_EAX OIDV2_CORRUPT
    lea rcx, [rel v1_snapshot]
    lea rdx, [rel v1_buf]
    mov r8d, 9
    call test_equal_qwords
    CHECK_EAX 1

    ; 错域迁移必须拒绝且不写目标。
    lea rcx, [rel v1_work]
    lea rdx, [rel ids_small]
    mov r8d, 3
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call test_build_v1_fixture
    lea rcx, [rel v2_guard]
    mov edx, OIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_guard]
    lea rdx, [rel v1_work]
    mov r8d, 72
    mov r9d, OIDV2_DOMAIN_HISTORY
    call ordered_identity_v2_migrate_from_v1
    CHECK_EAX OIDV2_CORRUPT
    lea rcx, [rel v2_guard]
    mov edx, OIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1

    ; 4：合法三 ID v2 后逐项破坏；全部拒绝且目标输出原样。
    BUILD_V2 v2_state, ids_small, 3, 0x55, 0x123456789ABCDEF0, OIDV2_DOMAIN_CUSTOM
    CHECK_EAX OIDV2_OK
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_serial]
    mov r8d, 72
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_serialize
    CHECK_EAX OIDV2_OK
    lea rcx, [rel v2_guard]
    mov edx, OIDV2_MAX_FILE_SIZE / 8
    call test_fill_pattern

    call test_reset_v2_work
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, 71
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_deserialize
    CHECK_EAX OIDV2_CORRUPT

    call test_reset_v2_work
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, 73
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_deserialize
    CHECK_EAX OIDV2_CORRUPT

    call test_reset_v2_work
    mov dword [rel v2_work + 8], 3
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, 72
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_deserialize
    CHECK_EAX OIDV2_FUTURE

    call test_reset_v2_work
    mov rax, [rel history_magic]
    mov [rel v2_work], rax
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, 72
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_deserialize
    CHECK_EAX OIDV2_CORRUPT

    call test_reset_v2_work
    mov dword [rel v2_work + 12], 47
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, 72
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_deserialize
    CHECK_EAX OIDV2_CORRUPT

    call test_reset_v2_work
    mov dword [rel v2_work + 32], 2
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, 72
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_deserialize
    CHECK_EAX OIDV2_CORRUPT

    call test_reset_v2_work
    xor qword [rel v2_work + 40], 1
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, 72
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_deserialize
    CHECK_EAX OIDV2_CORRUPT

    call test_reset_v2_work
    mov qword [rel v2_work + 48], 0
    lea rcx, [rel v2_work]
    call test_rehash_format
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, 72
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_deserialize
    CHECK_EAX OIDV2_CORRUPT

    call test_reset_v2_work
    mov rax, [rel v2_work + 48]
    mov [rel v2_work + 56], rax
    lea rcx, [rel v2_work]
    call test_rehash_format
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, 72
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_deserialize
    CHECK_EAX OIDV2_CORRUPT

    lea rcx, [rel v2_guard]
    mov edx, OIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1

    ; 5：坏 v1 迁移与坏输出长度失败均不产生部分输出。
    lea rcx, [rel v1_work]
    lea rdx, [rel ids_small]
    mov r8d, 3
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call test_build_v1_fixture
    mov rax, [rel v1_work + 48]
    mov [rel v1_work + 56], rax
    lea rcx, [rel v2_guard]
    lea rdx, [rel v1_work]
    mov r8d, 72
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_migrate_from_v1
    CHECK_EAX OIDV2_CORRUPT

    lea rcx, [rel v1_work]
    lea rdx, [rel ids_small]
    mov r8d, 3
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call test_build_v1_fixture
    mov qword [rel v1_work + 48], 0
    lea rcx, [rel v1_work]
    call test_rehash_format
    lea rcx, [rel v2_guard]
    lea rdx, [rel v1_work]
    mov r8d, 72
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_migrate_from_v1
    CHECK_EAX OIDV2_CORRUPT

    lea rcx, [rel v1_work]
    lea rdx, [rel ids_small]
    mov r8d, 3
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call test_build_v1_fixture
    mov rax, [rel v1_work + 48]
    mov [rel v1_work + 56], rax
    lea rcx, [rel v1_work]
    call test_rehash_format
    lea rcx, [rel v2_guard]
    lea rdx, [rel v1_work]
    mov r8d, 72
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_migrate_from_v1
    CHECK_EAX OIDV2_CORRUPT

    lea rcx, [rel v1_work]
    lea rdx, [rel ids_small]
    mov r8d, 3
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call test_build_v1_fixture
    mov dword [rel v1_work + 8], 2
    lea rcx, [rel v2_guard]
    lea rdx, [rel v1_work]
    mov r8d, 72
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_migrate_from_v1
    CHECK_EAX OIDV2_FUTURE

    lea rcx, [rel v2_state]
    lea rdx, [rel v2_guard]
    mov r8d, 71
    mov r9d, OIDV2_DOMAIN_CUSTOM
    call ordered_identity_v2_serialize
    CHECK_EAX OIDV2_INVALID
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_guard]
    mov r8d, 72
    mov r9d, OIDV2_DOMAIN_HISTORY
    call ordered_identity_v2_serialize
    CHECK_EAX OIDV2_CORRUPT
    lea rcx, [rel v2_guard]
    mov edx, OIDV2_MAX_FILE_SIZE / 8
    call test_pattern_unchanged
    CHECK_EAX 1

    ; 所有失败结束后，真实好 v1 原始缓冲仍逐字节不变。
    lea rcx, [rel v1_snapshot]
    lea rdx, [rel v1_buf]
    mov r8d, 9
    call test_equal_qwords
    CHECK_EAX 1

    mov ecx, [rel first_fail]
    test ecx, ecx
    jnz .exit
    mov ecx, [rel fail_count]
.exit:
    call [__imp_ExitProcess]
