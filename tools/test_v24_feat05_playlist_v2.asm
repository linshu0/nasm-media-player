; FEAT05 playlist 侧存 v2 纯内存隔离夹具。
; 不导入文件、路径或 GUI 接口；所有输入均在当前进程内存中构造。
bits 64
default rel

%include "playlist_identity_v2.inc"

extern __imp_ExitProcess
global feat05_playlist_v2_entry

%macro CHECK 2
    cmp eax, %1
    je %%ok
    mov eax, %2
    jmp test_fail
%%ok:
%endmacro

%macro QCHECK 3
    mov rax, %2
    cmp [rel %1], rax
    je %%ok
    mov eax, %3
    jmp test_fail
%%ok:
%endmacro

%macro BUILD 6
    mov rax, %5
    mov [rsp + 0x20], rax
    mov rax, %6
    mov [rsp + 0x28], rax
    lea rcx, [rel %1]
    lea rdx, [rel %2]
    lea r8, [rel %3]
    mov r9d, %4
    call playlist_identity_v2_build_from_ids
%endmacro

section .bss
align 16
v2_state:      resb PIDSV2_MAX_FILE_SIZE
v2_serial:     resb PIDSV2_MAX_FILE_SIZE
v2_restored:   resb PIDSV2_MAX_FILE_SIZE
v2_work:       resb PIDSV2_MAX_FILE_SIZE
v2_guard:      resb PIDSV2_MAX_FILE_SIZE
v1_buf:        resb PIDSV2_V1_MAX_FILE_SIZE
v1_snapshot:   resb PIDSV2_V1_MAX_FILE_SIZE
counts:        resd 8
arrays:        resq 8
ids_a:         resq 4
ids_b:         resq 4
ids_zero:      resq 4
ids_long:      resq 513

section .data
align 8
fnv_empty:     dq 0xCBF29CE484222325
digest_a:      dq 0x1122334455667788
digest_b:      dq 0x8877665544332211

section .text

; rcx=a，rdx=b，r8d=字节数；全等返回 1。
test_equal_bytes:
    test r8d, r8d
    jz .same
.loop:
    mov al, [rcx]
    cmp al, [rdx]
    jne .different
    inc rcx
    inc rdx
    dec r8d
    jnz .loop
.same:
    mov eax, 1
    ret
.different:
    xor eax, eax
    ret

; rcx=目标，rdx=源，r8d=字节数。
test_copy_bytes:
    mov r9, rcx
    mov r10, rdx
    mov ecx, r8d
    mov rdi, r9
    mov rsi, r10
    cld
    rep movsb
    ret

; rcx=目标，dl=字节值，r8d=字节数。
test_fill_bytes:
    mov r9, rcx
    mov al, dl
    mov ecx, r8d
    mov rdi, r9
    cld
    rep stosb
    ret

; rcx=v1 缓冲；按真实 v1 分段校验范围重算 checksum。
test_rehash_v1:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    mov edx, PIDSV2_V1_CHECKSUM_OFFSET
    mov r8, PIDSV2_FNV_OFFSET
    call pidsv2_fnv
    mov r8, rax
    lea rcx, [rbx + PIDSV2_V1_COUNTS_OFFSET]
    mov edx, PIDSV2_COUNTS_SIZE
    mov eax, [rbx + 40]
    shl eax, 3
    add edx, eax
    call pidsv2_fnv
    mov [rbx + PIDSV2_V1_CHECKSUM_OFFSET], rax
    add rsp, 0x20
    pop rbx
    ret

; 清出 v1_buf 的基础头；eax=歌单数，r10d=flags，r11d=total。
test_v1_header:
    push rax
    push r10
    push r11
    lea rdi, [rel v1_buf]
    xor eax, eax
    mov ecx, PIDSV2_V1_MAX_FILE_SIZE / 8
    cld
    rep stosq
    pop r11
    pop r10
    pop rax
    lea rdx, [rel v1_buf]
    mov rax, 0x313053444950504D ; MPPIDS01
    mov qword [rdx], rax
    mov dword [rdx + 8], 1
    mov dword [rdx + 12], PIDSV2_V1_HEADER_SIZE
    mov qword [rdx + 16], 0x55
    mov rax, [rel digest_a]
    mov [rdx + 24], rax
    mov dword [rdx + 36], r10d
    mov dword [rdx + 40], r11d
    ret

test_fail:
    mov ecx, eax
    call [__imp_ExitProcess]
    int3

feat05_playlist_v2_entry:
    sub rsp, 0x28

    ; 1. init：清除全册、generation=1、空 serialized 80 字节。
    lea rcx, [rel v2_state]
    mov dl, 0xA5
    mov r8d, PIDSV2_MAX_FILE_SIZE
    call test_fill_bytes
    lea rcx, [rel v2_state]
    call playlist_identity_v2_init
    CHECK PIDSV2_OK, 1
    lea rcx, [rel v2_state]
    call playlist_identity_v2_validate
    CHECK PIDSV2_OK, 2
    QCHECK v2_state + PIDSV2_HDR_GENERATION, 1, 3
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_IDS_OFFSET
    call playlist_identity_v2_serialize
    CHECK PIDSV2_OK, 4
    QCHECK v2_serial, PIDSV2_MAGIC, 5
    lea rcx, [rel v2_restored]
    mov dl, 0x5A
    mov r8d, PIDSV2_MAX_FILE_SIZE
    call test_fill_bytes
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_IDS_OFFSET
    call playlist_identity_v2_deserialize
    CHECK PIDSV2_OK, 6
    lea rcx, [rel v2_restored]
    call playlist_identity_v2_validate
    CHECK PIDSV2_OK, 7

    ; 2. build：跨歌单重复合法，空歌单和顺序原样保留。
    lea rdi, [rel counts]
    xor eax, eax
    mov ecx, 8
    cld
    rep stosd
    mov dword [rel counts], 2
    mov dword [rel counts + 4], 2
    mov dword [rel counts + 8], 0
    lea rax, [rel ids_a]
    mov [rel arrays], rax
    lea rax, [rel ids_b]
    mov [rel arrays + 8], rax
    mov qword [rel arrays + 16], 0
    mov qword [rel ids_a], 11
    mov qword [rel ids_a + 8], 22
    mov qword [rel ids_b], 33
    mov qword [rel ids_b + 8], 22
    BUILD v2_state, counts, arrays, 3, 7, [rel digest_a]
    CHECK PIDSV2_OK, 8
    lea rcx, [rel v2_state]
    call playlist_identity_v2_validate
    CHECK PIDSV2_OK, 9
    QCHECK v2_state + PIDSV2_HDR_OLD_DAT_DIGEST, [rel digest_a], 10
    cmp dword [rel v2_state + PIDSV2_HDR_TOTAL], 4
    je .cross_ok
    mov eax, 11
    jmp test_fail
.cross_ok:
    cmp dword [rel v2_state + PIDSV2_HDR_PLAYLISTS_FLAGS], 3
    je .order_ok
    mov eax, 12
    jmp test_fail
.order_ok:
    QCHECK v2_state + PIDSV2_HDR_IDS + 8, 22, 13
    QCHECK v2_state + PIDSV2_HDR_IDS + 16, 33, 14
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_IDS_OFFSET + 4 * 8
    call playlist_identity_v2_serialize
    CHECK PIDSV2_OK, 15

    ; 3. 0 槽作为 incomplete 屏障：保持位置，不以删除处理。
    mov qword [rel ids_zero], 0x101
    mov qword [rel ids_zero + 8], 0
    mov qword [rel ids_zero + 16], 0x202
    mov dword [rel counts], 3
    lea rax, [rel ids_zero]
    mov [rel arrays], rax
    BUILD v2_state, counts, arrays, 1, 9, [rel digest_b]
    CHECK PIDSV2_OK, 16
    lea rcx, [rel v2_state]
    call playlist_identity_v2_validate
    CHECK PIDSV2_OK, 17
    cmp dword [rel v2_state + PIDSV2_HDR_PLAYLISTS_FLAGS], PIDSV2_PF_INCOMPLETE | 1
    je .zero_ok
    mov eax, 18
    jmp test_fail
.zero_ok:
    QCHECK v2_state + PIDSV2_HDR_IDS + 8, 0, 19
    QCHECK v2_state + PIDSV2_HDR_IDS + 16, 0x202, 20

    ; 4. 单歌单 300 与总量 4096 的明确容量边界。
    xor ecx, ecx
.fill_long:
    cmp ecx, 512
    jae .long_ready
    mov rax, rcx
    add rax, 0x10000
    lea r8, [rel ids_long]
    mov [r8 + rcx * 8], rax
    inc ecx
    jmp .fill_long
.long_ready:
    lea rdi, [rel counts]
    xor eax, eax
    mov ecx, 8
    cld
    rep stosd
    mov dword [rel counts], 300
    lea rax, [rel ids_long]
    mov [rel arrays], rax
    BUILD v2_state, counts, arrays, 1, 10, [rel digest_a]
    CHECK PIDSV2_OK, 21
    lea rcx, [rel v2_state]
    call playlist_identity_v2_validate
    CHECK PIDSV2_OK, 22

    mov ecx, 8
.full_counts:
    dec ecx
    lea r8, [rel counts]
    mov dword [r8 + rcx * 4], 512
    lea rax, [rel ids_long]
    lea r9, [rel arrays]
    mov [r9 + rcx * 8], rax
    test ecx, ecx
    jnz .full_counts
    BUILD v2_state, counts, arrays, 8, 11, [rel digest_a]
    CHECK PIDSV2_OK, 23
    lea rcx, [rel v2_state]
    call playlist_identity_v2_validate
    CHECK PIDSV2_OK, 24
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_MAX_FILE_SIZE
    call playlist_identity_v2_serialize
    CHECK PIDSV2_OK, 25
    lea rcx, [rel v2_restored]
    mov dl, 0x8E
    mov r8d, PIDSV2_MAX_FILE_SIZE
    call test_fill_bytes
    lea rcx, [rel v2_restored]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_MAX_FILE_SIZE
    call playlist_identity_v2_deserialize
    CHECK PIDSV2_OK, 75
    lea rcx, [rel v2_restored]
    call playlist_identity_v2_validate
    CHECK PIDSV2_OK, 76
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_restored]
    mov r8d, PIDSV2_MAX_FILE_SIZE
    call test_equal_bytes
    cmp eax, 1
    je .max_roundtrip_ok
    mov eax, 77
    jmp test_fail
.max_roundtrip_ok:

    ; 超单量或歌单数时 OVER_CAPACITY，目标整册不变。
    lea rcx, [rel v2_guard]
    mov dl, 0xC3
    mov r8d, PIDSV2_MAX_FILE_SIZE
    call test_fill_bytes
    mov dword [rel counts], 513
    BUILD v2_guard, counts, arrays, 1, 12, [rel digest_a]
    CHECK PIDSV2_OVER_CAPACITY, 26
    lea rcx, [rel v2_guard]
    movzx eax, byte [rcx]
    cmp eax, 0xC3
    je .over_single_guard
    mov eax, 27
    jmp test_fail
.over_single_guard:
    BUILD v2_guard, counts, arrays, 9, 12, [rel digest_a]
    CHECK PIDSV2_OVER_CAPACITY, 28
    lea rcx, [rel v2_guard]
    movzx eax, byte [rcx + PIDSV2_MAX_FILE_SIZE - 1]
    cmp eax, 0xC3
    je .over_count_guard
    mov eax, 29
    jmp test_fail
.over_count_guard:

    ; 5. 活动 v1：同一 ID 跨歌单重复、顺序/摘要/generation 保留。
    mov eax, 2
    xor r10d, r10d
    mov r11d, 3
    call test_v1_header
    lea r10, [rel v1_buf]
    mov rax, [rel digest_a]
    mov [r10 + 24], rax
    mov qword [r10 + 16], 0x55
    mov dword [r10 + 32], 2
    mov dword [r10 + 36], 0
    mov dword [r10 + 40], 3
    mov dword [r10 + PIDSV2_V1_COUNTS_OFFSET], 2
    mov dword [r10 + PIDSV2_V1_COUNTS_OFFSET + 4], 1
    mov qword [r10 + PIDSV2_V1_IDS_OFFSET], 0xAA
    mov qword [r10 + PIDSV2_V1_IDS_OFFSET + 8], 0xBB
    mov qword [r10 + PIDSV2_V1_IDS_OFFSET + 16], 0xAA
    mov rcx, r10
    call test_rehash_v1
    mov rdx, rcx
    lea rcx, [rel v1_snapshot]
    lea rdx, [rel v1_buf]
    mov r8d, PIDSV2_V1_HEADER_SIZE + 3 * 8
    call test_copy_bytes
    lea rcx, [rel v2_state]
    mov dl, 0x6D
    mov r8d, PIDSV2_MAX_FILE_SIZE
    call test_fill_bytes
    lea rcx, [rel v2_state]
    lea rdx, [rel v1_buf]
    mov r8d, PIDSV2_V1_HEADER_SIZE + 3 * 8
    call playlist_identity_v2_migrate_from_v1
    CHECK PIDSV2_OK, 30
    lea rcx, [rel v2_state]
    call playlist_identity_v2_validate
    CHECK PIDSV2_OK, 31
    QCHECK v2_state + PIDSV2_HDR_GENERATION, 0x55, 32
    QCHECK v2_state + PIDSV2_HDR_OLD_DAT_DIGEST, [rel digest_a], 33
    QCHECK v2_state + PIDSV2_HDR_IDS, 0xAA, 34
    QCHECK v2_state + PIDSV2_HDR_IDS + 8, 0xBB, 35
    QCHECK v2_state + PIDSV2_HDR_IDS + 16, 0xAA, 36
    lea rcx, [rel v1_snapshot]
    lea rdx, [rel v1_buf]
    mov r8d, PIDSV2_V1_HEADER_SIZE + 3 * 8
    call test_equal_bytes
    cmp eax, 1
    je .v1_source_same
    mov eax, 37
    jmp test_fail
.v1_source_same:

    ; 6. v1 空歌单（两单均空）与 incomplete 屏障迁移。
    mov eax, 2
    xor r10d, r10d
    xor r11d, r11d
    call test_v1_header
    lea r10, [rel v1_buf]
    mov dword [r10 + 32], 2
    mov rcx, r10
    call test_rehash_v1
    lea rcx, [rel v2_state]
    lea rdx, [rel v1_buf]
    mov r8d, PIDSV2_V1_HEADER_SIZE
    call playlist_identity_v2_migrate_from_v1
    CHECK PIDSV2_OK, 38
    lea rcx, [rel v2_state]
    call playlist_identity_v2_validate
    CHECK PIDSV2_OK, 39
    cmp dword [rel v2_state + PIDSV2_HDR_PLAYLISTS_FLAGS], 2
    je .empty_v1_ok
    mov eax, 40
    jmp test_fail
.empty_v1_ok:

    mov eax, 2
    mov r10d, 1
    mov r11d, 3
    call test_v1_header
    lea r10, [rel v1_buf]
    mov dword [r10 + 32], 2
    mov dword [r10 + 36], 1
    mov dword [r10 + 40], 3
    mov dword [r10 + PIDSV2_V1_COUNTS_OFFSET], 2
    mov dword [r10 + PIDSV2_V1_COUNTS_OFFSET + 4], 1
    mov qword [r10 + PIDSV2_V1_IDS_OFFSET], 0x11
    mov qword [r10 + PIDSV2_V1_IDS_OFFSET + 8], 0
    mov qword [r10 + PIDSV2_V1_IDS_OFFSET + 16], 0x22
    mov rcx, r10
    call test_rehash_v1
    lea rcx, [rel v2_state]
    lea rdx, [rel v1_buf]
    mov r8d, PIDSV2_V1_HEADER_SIZE + 3 * 8
    call playlist_identity_v2_migrate_from_v1
    CHECK PIDSV2_OK, 41
    lea rcx, [rel v2_state]
    call playlist_identity_v2_validate
    CHECK PIDSV2_OK, 42
    cmp dword [rel v2_state + PIDSV2_HDR_PLAYLISTS_FLAGS], PIDSV2_PF_INCOMPLETE | 2
    je .v1_incomplete_flags
    mov eax, 43
    jmp test_fail
.v1_incomplete_flags:
    QCHECK v2_state + PIDSV2_HDR_IDS + 8, 0, 44

    ; 7. v1 同单非零重复由真实写入器消除；手造重复须拒绝且目标不变。
    mov eax, 1
    xor r10d, r10d
    mov r11d, 2
    call test_v1_header
    lea r10, [rel v1_buf]
    mov dword [r10 + 32], 1
    mov dword [r10 + 40], 2
    mov dword [r10 + PIDSV2_V1_COUNTS_OFFSET], 2
    mov qword [r10 + PIDSV2_V1_IDS_OFFSET], 9
    mov qword [r10 + PIDSV2_V1_IDS_OFFSET + 8], 9
    mov rcx, r10
    call test_rehash_v1
    lea rcx, [rel v2_guard]
    mov dl, 0x77
    mov r8d, PIDSV2_MAX_FILE_SIZE
    call test_fill_bytes
    lea rcx, [rel v2_guard]
    lea rdx, [rel v1_buf]
    mov r8d, PIDSV2_V1_HEADER_SIZE + 16
    call playlist_identity_v2_migrate_from_v1
    CHECK PIDSV2_CORRUPT, 45
    lea rcx, [rel v2_guard]
    movzx eax, byte [rcx + PIDSV2_MAX_FILE_SIZE / 2]
    cmp eax, 0x77
    je .dup_guard
    mov eax, 46
    jmp test_fail
.dup_guard:

    ; 8. 恢复为合法 v2 serial 后测试坏帧和逐项拒绝，目标均不变。
    lea rcx, [rel v2_state]
    call playlist_identity_v2_init
    CHECK PIDSV2_OK, 47
    mov dword [rel counts], 2
    lea rax, [rel ids_a]
    mov [rel arrays], rax
    mov qword [rel ids_a], 0x111
    mov qword [rel ids_a + 8], 0x222
    BUILD v2_state, counts, arrays, 1, 19, [rel digest_b]
    CHECK PIDSV2_OK, 48
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call playlist_identity_v2_serialize
    CHECK PIDSV2_OK, 49

    ; bad magic
    lea rcx, [rel v2_work]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call test_copy_bytes
    mov byte [rel v2_work], 'X'
    lea rcx, [rel v2_guard]
    mov dl, 0xE1
    mov r8d, PIDSV2_MAX_FILE_SIZE
    call test_fill_bytes
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call playlist_identity_v2_deserialize
    CHECK PIDSV2_CORRUPT, 50
    lea rcx, [rel v2_guard]
    movzx eax, byte [rcx + PIDSV2_MAX_FILE_SIZE - 1]
    cmp eax, 0xE1
    je .atomic_magic
    mov eax, 51
    jmp test_fail
.atomic_magic:

    ; future version 先于其余内容拒绝。
    lea rcx, [rel v2_work]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call test_copy_bytes
    mov dword [rel v2_work + 8], 3
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call playlist_identity_v2_deserialize
    CHECK PIDSV2_FUTURE, 52
    lea rcx, [rel v2_guard]
    movzx eax, byte [rcx]
    cmp eax, 0xE1
    je .atomic_future
    mov eax, 53
    jmp test_fail
.atomic_future:

    ; 截断与错长。
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_IDS_OFFSET + 15
    call playlist_identity_v2_deserialize
    CHECK PIDSV2_CORRUPT, 54
    lea rcx, [rel v2_guard]
    movzx eax, byte [rcx]
    cmp eax, 0xE1
    je .atomic_trunc
    mov eax, 55
    jmp test_fail
.atomic_trunc:

    ; checksum 损坏。
    lea rcx, [rel v2_work]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call test_copy_bytes
    xor byte [rel v2_work + PIDSV2_HDR_CHECKSUM], 1
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call playlist_identity_v2_deserialize
    CHECK PIDSV2_CORRUPT, 56
    lea rcx, [rel v2_guard]
    movzx eax, byte [rcx]
    cmp eax, 0xE1
    je .atomic_checksum
    mov eax, 57
    jmp test_fail
.atomic_checksum:

    ; 错歌单长度/总长也拒绝。
    lea rcx, [rel v2_work]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call test_copy_bytes
    mov dword [rel v2_work + PIDSV2_HDR_COUNTS], 1
    lea rcx, [rel v2_work]
    call pidsv2_rehash
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call playlist_identity_v2_deserialize
    CHECK PIDSV2_CORRUPT, 58

    ; 同单重复即使重算 checksum 也拒绝；跨单重复已在第 2 组通过。
    lea rcx, [rel v2_work]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call test_copy_bytes
    mov rax, [rel v2_work + PIDSV2_HDR_IDS]
    mov [rel v2_work + PIDSV2_HDR_IDS + 8], rax
    lea rcx, [rel v2_work]
    call pidsv2_rehash
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call playlist_identity_v2_deserialize
    CHECK PIDSV2_CORRUPT, 59

    ; 无 incomplete 标志的 0 不是合法新语义。
    lea rcx, [rel v2_work]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call test_copy_bytes
    mov qword [rel v2_work + PIDSV2_HDR_IDS + 8], 0
    lea rcx, [rel v2_work]
    call pidsv2_rehash
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call playlist_identity_v2_deserialize
    CHECK PIDSV2_CORRUPT, 60

    ; 9. v1 坏 magic、未来版本、截断同样原子拒绝，原 v1 不变。
    mov eax, 1
    xor r10d, r10d
    xor r11d, r11d
    call test_v1_header
    mov dword [rel v1_buf + 32], 1
    lea rcx, [rel v1_buf]
    call test_rehash_v1

    mov dword [rel v1_buf + 8], 2
    lea rcx, [rel v2_guard]
    lea rdx, [rel v1_buf]
    mov r8d, PIDSV2_V1_HEADER_SIZE
    call playlist_identity_v2_migrate_from_v1
    CHECK PIDSV2_FUTURE, 61
    lea rcx, [rel v2_guard]
    movzx eax, byte [rcx + PIDSV2_MAX_FILE_SIZE / 2]
    cmp eax, 0xE1
    je .v1_future_atomic
    mov eax, 62
    jmp test_fail
.v1_future_atomic:

    mov dword [rel v1_buf + 8], 1
    mov byte [rel v1_buf], 'X'
    lea rcx, [rel v2_guard]
    lea rdx, [rel v1_buf]
    mov r8d, PIDSV2_V1_HEADER_SIZE
    call playlist_identity_v2_migrate_from_v1
    CHECK PIDSV2_CORRUPT, 63
    lea rcx, [rel v2_guard]
    movzx eax, byte [rcx + PIDSV2_MAX_FILE_SIZE / 2]
    cmp eax, 0xE1
    je .v1_magic_atomic
    mov eax, 64
    jmp test_fail
.v1_magic_atomic:

    mov byte [rel v1_buf], 'M'
    lea rcx, [rel v1_buf]
    call test_rehash_v1
    lea rcx, [rel v2_guard]
    lea rdx, [rel v1_buf]
    mov r8d, PIDSV2_V1_HEADER_SIZE - 1
    call playlist_identity_v2_migrate_from_v1
    CHECK PIDSV2_CORRUPT, 65

    ; 版本 0、头长和超总量分别拒绝；guard 保持此前失败时的哨兵值。
    lea rcx, [rel v2_work]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call test_copy_bytes
    mov dword [rel v2_work + PIDSV2_HDR_VERSION], 0
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call playlist_identity_v2_deserialize
    CHECK PIDSV2_CORRUPT, 68

    lea rcx, [rel v2_work]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call test_copy_bytes
    mov dword [rel v2_work + PIDSV2_HDR_SIZE], PIDSV2_HEADER_SIZE - 1
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call playlist_identity_v2_deserialize
    CHECK PIDSV2_CORRUPT, 69

    lea rcx, [rel v2_work]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call test_copy_bytes
    mov dword [rel v2_work + PIDSV2_HDR_TOTAL], PIDSV2_TOTAL_CAPACITY + 1
    lea rcx, [rel v2_guard]
    lea rdx, [rel v2_work]
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call playlist_identity_v2_deserialize
    CHECK PIDSV2_OVER_CAPACITY, 70
    lea rcx, [rel v2_guard]
    movzx eax, byte [rcx + PIDSV2_MAX_FILE_SIZE - 1]
    cmp eax, 0xE1
    je .extra_atomic
    mov eax, 71
    jmp test_fail
.extra_atomic:

    ; 合法序列化/反序列化长度错误不改输出。
    lea rcx, [rel v2_serial]
    mov dl, 0x3C
    mov r8d, PIDSV2_IDS_OFFSET + 16
    call test_fill_bytes
    lea rcx, [rel v2_state]
    lea rdx, [rel v2_serial]
    mov r8d, PIDSV2_IDS_OFFSET + 15
    call playlist_identity_v2_serialize
    CHECK PIDSV2_INVALID, 66
    lea rcx, [rel v2_serial]
    movzx eax, byte [rcx]
    cmp eax, 0x3C
    je .serialize_guard
    mov eax, 67
    jmp test_fail
.serialize_guard:

    xor ecx, ecx
    call [__imp_ExitProcess]
    int3
