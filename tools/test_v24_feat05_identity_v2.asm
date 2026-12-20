bits 64
default rel

%include "track_identity_v2.inc"

extern identity_init, identity_register_path, identity_clear_active, identity_remove_id
extern identity_validate, identity_serialize
extern __imp_ExitProcess

global feat05_identity_v2_entry

%macro CHECK_EAX 1
    cmp eax, %1
    je %%ok
    mov dword [rel fail_count], __LINE__
%%ok:
%endmacro

%macro CHECK_QWORD 3
    mov rax, %2
    cmp [rel %1], rax
    je %%ok
    mov dword [rel fail_count], %3
%%ok:
%endmacro

section .bss
align 16
v1_book:       resb TRACK_IDENTITY_FILE_SIZE
v1_snapshot:   resb TRACK_IDENTITY_FILE_SIZE
v2_book:       resb IDV2_FILE_SIZE
v2_snapshot:   resb IDV2_FILE_SIZE
v2_work:       resb IDV2_FILE_SIZE
path_out:      resb IDV2_PATH_BYTES
generated:     resb 32
id_out:        resq 1
fail_count:    resd 1

section .data
path_a: dw 'C',':','\','M','u','s','i','c','\','A','.','f','l','a','c',0
path_b: dw 'c',':','/','m','u','s','i','c','/','b','.','M','P','3',0
path_c: dw 'c',':','/','m','u','s','i','c','/','c','.','w','a','v',0
path_d: dw 'c',':','/','m','u','s','i','c','/','d','.','o','g','g',0

section .text

; rcx=目标，rdx=源，r8d=qword 数。
test_copy:
    mov rdi, rcx
    mov rsi, rdx
    mov ecx, r8d
    cld
    rep movsq
    ret

; rcx=缓冲，r8d=qword 数；填入固定哨兵字节。
test_fill_pattern:
    mov rdi, rcx
    mov ecx, r8d
    mov rax, 0xA5A5A5A5A5A5A5A5
    cld
    rep stosq
    ret

; rcx=缓冲，r8d=qword 数；全部仍为固定哨兵时返回 1。
test_pattern_unchanged:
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
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

; rcx=a，rdx=b；比较整个 v2 固定长度。
test_v2_equal:
    mov r8, rcx
    mov r9, rdx
    mov ecx, IDV2_FILE_SIZE / 8
.loop:
    test ecx, ecx
    jz .yes
    mov rax, [r8]
    cmp rax, [r9]
    jne .no
    add r8, 8
    add r9, 8
    dec ecx
    jmp .loop
.yes:
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

; rcx=缓冲，edx=序号；生成 c:/vXXXX（十六进制）。
test_make_path:
    mov word [rcx + 0], 'c'
    mov word [rcx + 2], ':'
    mov word [rcx + 4], '/'
    mov word [rcx + 6], 'v'
    mov eax, edx
    shr eax, 12
    and eax, 15
    call test_hex_char
    mov word [rcx + 8], ax
    mov eax, edx
    shr eax, 8
    and eax, 15
    call test_hex_char
    mov word [rcx + 10], ax
    mov eax, edx
    shr eax, 4
    and eax, 15
    call test_hex_char
    mov word [rcx + 12], ax
    mov eax, edx
    and eax, 15
    call test_hex_char
    mov word [rcx + 14], ax
    mov word [rcx + 16], 0
    ret
test_hex_char:
    cmp eax, 9
    ja .letter
    add eax, '0'
    ret
.letter:
    add eax, 'a' - 10
    ret

; rcx=a，rdx=b；逐列比较迁移共同字段及每条记录的全部 1072 字节。
test_migration_fields:
    push rbx
    push rsi
    push rdi
    mov r10, rcx
    mov r11, rdx
    mov rax, [r10 + TRACK_IDENTITY_HDR_GENERATION]
    cmp rax, [r11 + IDV2_HDR_GENERATION]
    jne .no
    mov rax, [r10 + TRACK_IDENTITY_HDR_NEXT_ID]
    cmp rax, [r11 + IDV2_HDR_NEXT_ID]
    jne .no
    mov eax, [r10 + TRACK_IDENTITY_HDR_COUNT]
    cmp eax, [r11 + IDV2_HDR_COUNT]
    jne .no
    mov ebx, eax
.record:
    test ebx, ebx
    jz .yes
    dec ebx
    mov eax, ebx
    imul rax, rax, IDV2_RECORD_SIZE
    lea rsi, [r10 + rax + TRACK_IDENTITY_HEADER_SIZE]
    lea rdi, [r11 + rax + IDV2_HEADER_SIZE]
    mov r8, [rsi + IDV2_REC_ID]
    cmp r8, [rdi + IDV2_REC_ID]
    jne .no
    mov r8, [rsi + IDV2_REC_PATH_HASH]
    cmp r8, [rdi + IDV2_REC_PATH_HASH]
    jne .no
    mov r8, [rsi + IDV2_REC_GENERATION]
    cmp r8, [rdi + IDV2_REC_GENERATION]
    jne .no
    mov r8d, [rsi + IDV2_REC_FLAGS]
    cmp r8d, [rdi + IDV2_REC_FLAGS]
    jne .no
    mov r8d, [rsi + IDV2_REC_PATH_LEN]
    cmp r8d, [rdi + IDV2_REC_PATH_LEN]
    jne .no
    mov ecx, IDV2_RECORD_SIZE / 8
.words:
    mov r8, [rsi]
    cmp r8, [rdi]
    jne .no
    add rsi, 8
    add rdi, 8
    dec ecx
    jnz .words
    ; 上面的完整比较已经覆盖 path；继续下一条。
    jmp .record
.yes:
    mov eax, 1
    jmp .done
.no:
    xor eax, eax
.done:
    pop rdi
    pop rsi
    pop rbx
    ret

; 内部：验证 v1 快照头中版本改变后的 checksum 也有效。
test_v1_rehash:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    lea rdx, [rbx + TRACK_IDENTITY_HEADER_SIZE]
    mov ecx, TRACK_IDENTITY_RECORD_BYTES
    mov rax, 0xCBF29CE484222325
    mov r8, 0x00000100000001B3
.loop:
    test ecx, ecx
    jz .done
    movzx r9d, byte [rdx]
    xor rax, r9
    imul rax, r8
    inc rdx
    dec ecx
    jmp .loop
.done:
    mov [rbx + TRACK_IDENTITY_HDR_CHECKSUM], rax
    add rsp, 0x20
    pop rbx
    ret

feat05_identity_v2_entry:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x40
    mov dword [rel fail_count], 0

    ; 用真实 v1 核心建立含活动/tomb、复活代次和目录 generation 的夹具。
    lea rcx, [rel v1_book]
    call identity_init
    CHECK_EAX TRACK_IDENTITY_OK
    lea rcx, [rel v1_book]
    lea rdx, [rel path_a]
    lea r8, [rel id_out]
    call identity_register_path
    CHECK_EAX TRACK_IDENTITY_CREATED
    lea rcx, [rel v1_book]
    lea rdx, [rel path_b]
    lea r8, [rel id_out]
    call identity_register_path
    CHECK_EAX TRACK_IDENTITY_CREATED
    lea rcx, [rel v1_book]
    call identity_clear_active
    CHECK_EAX TRACK_IDENTITY_OK
    lea rcx, [rel v1_book]
    lea rdx, [rel path_b]
    lea r8, [rel id_out]
    call identity_register_path
    CHECK_EAX TRACK_IDENTITY_REVIVED
    lea rcx, [rel v1_book]
    lea rdx, [rel path_c]
    lea r8, [rel id_out]
    call identity_register_path
    CHECK_EAX TRACK_IDENTITY_CREATED
    lea rcx, [rel v1_book]
    lea rdx, [rel path_d]
    lea r8, [rel id_out]
    call identity_register_path
    CHECK_EAX TRACK_IDENTITY_CREATED
    lea rcx, [rel v1_book]
    mov rdx, 4
    call identity_remove_id
    CHECK_EAX TRACK_IDENTITY_OK
    lea rcx, [rel v1_book]
    lea rdx, [rel v1_snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_serialize
    CHECK_EAX TRACK_IDENTITY_OK

    ; 真实 v1 序列化快照迁移到 v2，并确认原 v1 内存逐字节未变。
    lea rcx, [rel v2_book]
    lea rdx, [rel v1_book]
    call identity_v2_migrate_from_v1
    CHECK_EAX IDV2_OK
    lea rcx, [rel v1_book]
    lea rdx, [rel v1_snapshot]
    ; 用 qword 比较器内联检查 v1 原册未变。
    mov rsi, rcx
    mov rdi, rdx
    mov ecx, TRACK_IDENTITY_FILE_SIZE / 8
.v1_unchanged:
    mov rax, [rsi]
    cmp rax, [rdi]
    jne .v1_changed
    add rsi, 8
    add rdi, 8
    dec ecx
    jnz .v1_unchanged
    jmp .v1_checked
.v1_changed:
    mov dword [rel fail_count], 1
.v1_checked:

    lea rcx, [rel v2_book]
    call identity_v2_validate
    CHECK_EAX IDV2_OK
    lea rcx, [rel v1_snapshot]
    lea rdx, [rel v2_book]
    call test_migration_fields
    cmp eax, 1
    je .fields_ok
    mov dword [rel fail_count], 2
.fields_ok:

    ; v2 序列化/反序列化往返，以及按 ID/路径读取与墓碑复活。
    lea rcx, [rel v2_book]
    lea rdx, [rel v2_snapshot]
    mov r8d, IDV2_FILE_SIZE
    call identity_v2_serialize
    CHECK_EAX IDV2_OK
    lea rcx, [rel v2_work]
    lea rdx, [rel v2_snapshot]
    mov r8d, IDV2_FILE_SIZE
    call identity_v2_deserialize
    CHECK_EAX IDV2_OK
    lea rcx, [rel v2_work]
    lea rdx, [rel v2_snapshot]
    call test_v2_equal
    cmp eax, 1
    je .roundtrip_ok
    mov dword [rel fail_count], 3
.roundtrip_ok:
    lea rcx, [rel v2_book]
    lea rdx, [rel path_b]
    lea r8, [rel id_out]
    call identity_v2_find_path
    CHECK_EAX IDV2_FOUND
    CHECK_QWORD id_out, 2, 11
    lea rcx, [rel v2_book]
    mov rdx, 3
    lea r8, [rel path_out]
    mov r9d, IDV2_PATH_CHARS
    call identity_v2_get_path
    CHECK_EAX IDV2_OK
    lea rcx, [rel v2_book]
    lea rdx, [rel path_a]
    lea r8, [rel id_out]
    call identity_v2_register_path
    CHECK_EAX IDV2_REVIVED
    CHECK_QWORD id_out, 1, 12

    ; 从迁移册旧 next_id=5 继续登记 300 条，逐条证明 ID 不复用且单调。
    xor ebx, ebx
.post_migration_growth:
    cmp ebx, 300
    jae .post_migration_grown
    lea rcx, [rel generated]
    mov edx, ebx
    call test_make_path
    lea rcx, [rel v2_book]
    lea rdx, [rel generated]
    lea r8, [rel id_out]
    call identity_v2_register_path
    CHECK_EAX IDV2_CREATED
    mov eax, ebx
    add eax, 5
    cmp [rel id_out], rax
    je .post_migration_id_ok
    mov dword [rel fail_count], 24
.post_migration_id_ok:
    inc ebx
    jmp .post_migration_growth
.post_migration_grown:
    lea rcx, [rel v2_book]
    call identity_v2_validate
    CHECK_EAX IDV2_OK
    cmp qword [rel v2_book + IDV2_HDR_NEXT_ID], 305
    je .post_migration_next_ok
    mov dword [rel fail_count], 25
.post_migration_next_ok:

    ; 独立空册先验证 300 个连续 ID，再填满 4096 槽。
    lea rcx, [rel v2_book]
    call identity_v2_init
    CHECK_EAX IDV2_OK
    lea rcx, [rel v2_book]
    call identity_v2_validate
    CHECK_EAX IDV2_OK
    xor ebx, ebx
.fill:
    cmp ebx, IDV2_CAPACITY
    jae .filled
    lea rcx, [rel generated]
    mov edx, ebx
    call test_make_path
    lea rcx, [rel v2_book]
    lea rdx, [rel generated]
    lea r8, [rel id_out]
    call identity_v2_register_path
    CHECK_EAX IDV2_CREATED
    cmp ebx, 300
    jae .fill_next
    mov eax, ebx
    inc eax
    cmp [rel id_out], rax
    je .fill_next
    mov dword [rel fail_count], 4
.fill_next:
    inc ebx
    jmp .fill
.filled:
    lea rcx, [rel v2_book]
    call identity_v2_validate
    CHECK_EAX IDV2_OK
    cmp dword [rel v2_book + IDV2_HDR_COUNT], IDV2_CAPACITY
    je .count_full_ok
    mov dword [rel fail_count], 5
.count_full_ok:
    cmp qword [rel v2_book + IDV2_HDR_NEXT_ID], IDV2_CAPACITY + 1
    je .next_full_ok
    mov dword [rel fail_count], 6
.next_full_ok:

    ; 全满时完整快照保持不变；删除后只回收最低索引墓碑，分配 ID 继续单调。
    lea rcx, [rel v2_book]
    lea rdx, [rel v2_snapshot]
    mov r8d, IDV2_FILE_SIZE
    call identity_v2_serialize
    CHECK_EAX IDV2_OK
    mov rax, 0x1122334455667788
    mov [rel id_out], rax
    lea rcx, [rel generated]
    mov edx, IDV2_CAPACITY
    call test_make_path
    lea rcx, [rel v2_book]
    lea rdx, [rel generated]
    lea r8, [rel id_out]
    call identity_v2_register_path
    CHECK_EAX IDV2_FULL
    CHECK_QWORD id_out, 0x1122334455667788, 13
    lea rcx, [rel v2_book]
    lea rdx, [rel v2_work]
    mov r8d, IDV2_FILE_SIZE
    call identity_v2_serialize
    CHECK_EAX IDV2_OK
    lea rcx, [rel v2_snapshot]
    lea rdx, [rel v2_work]
    call test_v2_equal
    cmp eax, 1
    je .full_unchanged
    mov dword [rel fail_count], 7
.full_unchanged:
    lea rcx, [rel v2_book]
    mov rdx, 1
    call identity_v2_remove_id
    CHECK_EAX IDV2_OK
    lea rcx, [rel v2_book]
    mov rdx, 2
    call identity_v2_remove_id
    CHECK_EAX IDV2_OK
    lea rcx, [rel generated]
    mov edx, IDV2_CAPACITY
    call test_make_path
    lea rcx, [rel v2_book]
    lea rdx, [rel generated]
    lea r8, [rel id_out]
    call identity_v2_register_path
    CHECK_EAX IDV2_CREATED
    CHECK_QWORD id_out, IDV2_CAPACITY + 1, 14
    lea rcx, [rel generated]
    xor edx, edx
    call test_make_path
    lea rcx, [rel v2_book]
    lea rdx, [rel generated]
    lea r8, [rel id_out]
    call identity_v2_register_path
    CHECK_EAX IDV2_CREATED
    CHECK_QWORD id_out, IDV2_CAPACITY + 2, 15
    ; 重复登记上述已活动路径只命中，不推进 next_id。
    lea rcx, [rel v2_book]
    lea rdx, [rel generated]
    lea r8, [rel id_out]
    call identity_v2_register_path
    CHECK_EAX IDV2_FOUND
    CHECK_QWORD id_out, IDV2_CAPACITY + 2, 16
    cmp qword [rel v2_book + IDV2_HDR_NEXT_ID], IDV2_CAPACITY + 3
    je .repeat_ok
    mov dword [rel fail_count], 8
.repeat_ok:

    ; reset 清空路径但保留 next_id；恢复后继续递增，不回到 1。
    lea rcx, [rel v2_book]
    call identity_v2_reset
    CHECK_EAX IDV2_OK
    cmp dword [rel v2_book + IDV2_HDR_COUNT], 0
    je .reset_count_ok
    mov dword [rel fail_count], 9
.reset_count_ok:
    lea rcx, [rel generated]
    mov edx, 12
    call test_make_path
    lea rcx, [rel v2_book]
    lea rdx, [rel generated]
    lea r8, [rel id_out]
    call identity_v2_register_path
    CHECK_EAX IDV2_CREATED
    CHECK_QWORD id_out, IDV2_CAPACITY + 3, 17

    ; 反序列化负例均不得部分覆盖哨兵目标。源来自前面的有效快照。
    ; 目标册填哨兵后逐项拒绝；先测长度。
    lea rcx, [rel v2_book]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel v2_book]
    lea rdx, [rel v2_snapshot]
    mov r8d, IDV2_FILE_SIZE - 1
    call identity_v2_deserialize
    CHECK_EAX IDV2_CORRUPT
    lea rcx, [rel v2_book]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_pattern_unchanged
    cmp eax, 1
    je .bad_len_unchanged
    mov dword [rel fail_count], 18
.bad_len_unchanged:

    lea rcx, [rel v2_work]
    lea rdx, [rel v2_snapshot]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_copy
    xor byte [rel v2_work + IDV2_HEADER_SIZE + IDV2_REC_PATH], 1
    lea rcx, [rel v2_book]
    lea rdx, [rel v2_work]
    mov r8d, IDV2_FILE_SIZE
    call identity_v2_deserialize
    CHECK_EAX IDV2_CORRUPT
    lea rcx, [rel v2_book]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_pattern_unchanged
    cmp eax, 1
    je .bad_record_unchanged
    mov dword [rel fail_count], 19
.bad_record_unchanged:

    lea rcx, [rel v2_work]
    lea rdx, [rel v2_snapshot]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_copy
    mov dword [rel v2_work + IDV2_HDR_VERSION], IDV2_VERSION + 1
    lea rcx, [rel v2_work]
    call identity_v2_rehash
    lea rcx, [rel v2_book]
    lea rdx, [rel v2_work]
    mov r8d, IDV2_FILE_SIZE
    call identity_v2_deserialize
    CHECK_EAX IDV2_CORRUPT
    lea rcx, [rel v2_book]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_pattern_unchanged
    cmp eax, 1
    je .future_unchanged
    mov dword [rel fail_count], 20
.future_unchanged:

    lea rcx, [rel v2_work]
    lea rdx, [rel v2_snapshot]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_copy
    mov dword [rel v2_work + IDV2_HDR_COUNT], IDV2_CAPACITY + 1
    lea rcx, [rel v2_work]
    call identity_v2_rehash
    lea rcx, [rel v2_book]
    lea rdx, [rel v2_work]
    mov r8d, IDV2_FILE_SIZE
    call identity_v2_deserialize
    CHECK_EAX IDV2_CORRUPT
    lea rcx, [rel v2_book]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_pattern_unchanged
    cmp eax, 1
    je .bad_count_unchanged
    mov dword [rel fail_count], 21
.bad_count_unchanged:

    lea rcx, [rel v2_work]
    lea rdx, [rel v2_snapshot]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_copy
    mov dword [rel v2_work + IDV2_HEADER_SIZE + IDV2_REC_PATH_LEN], 0
    lea rcx, [rel v2_work]
    call identity_v2_rehash
    lea rcx, [rel v2_book]
    lea rdx, [rel v2_work]
    mov r8d, IDV2_FILE_SIZE
    call identity_v2_deserialize
    CHECK_EAX IDV2_CORRUPT
    lea rcx, [rel v2_book]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_pattern_unchanged
    cmp eax, 1
    je .bad_pathlen_unchanged
    mov dword [rel fail_count], 22
.bad_pathlen_unchanged:

    ; v1 未来版本即使 checksum 重算有效，也必须在迁移前拒绝且不改目标。
    mov dword [rel v1_snapshot + TRACK_IDENTITY_HDR_VERSION], TRACK_IDENTITY_VERSION + 1
    lea rcx, [rel v1_snapshot]
    call test_v1_rehash
    lea rcx, [rel v2_book]
    lea rdx, [rel v1_snapshot]
    call identity_v2_migrate_from_v1
    CHECK_EAX IDV2_CORRUPT
    lea rcx, [rel v2_book]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_pattern_unchanged
    cmp eax, 1
    je .bad_v1_unchanged
    mov dword [rel fail_count], 23
.bad_v1_unchanged:

    mov ecx, [rel fail_count]
    call [__imp_ExitProcess]
    add rsp, 0x40
    pop rdi
    pop rsi
    pop rbx
    ret
