bits 64
default rel

; track_identity.inc 保留真实 v1 API；测试只调用其纯内存入口，下面的导入
; 仅用于满足同对象中未执行的文件辅助函数链接。
extern __imp_CreateFileW, __imp_GetModuleHandleW, __imp_GetProcAddress
extern __imp_CloseHandle, __imp_GetFileSize, __imp_VirtualAlloc, __imp_ReadFile
extern __imp_VirtualFree
%include "track_identity.inc"
%include "track_identity_runtime_v2.inc"

extern __imp_ExitProcess
global test_v24_feat05_runtime_v2_entry
global write_file_atomic

%macro EXPECT_EQ_REG 3
    cmp %2, %3
    je %%ok
    mov r11d, %1
    call test_fail
%%ok:
%endmacro

%macro EXPECT_EAX 2
    mov r10d, %2
    EXPECT_EQ_REG %1, eax, r10d
%endmacro

%macro EXPECT_QWORD 2
    mov r10, %2
    EXPECT_EQ_REG %1, rax, r10
%endmacro

%macro EXPECT_IMM 3
    mov r10, %3
    EXPECT_EQ_REG %1, %2, r10
%endmacro

%macro EXPECT_IMM32 3
    mov r10d, %3
    EXPECT_EQ_REG %1, %2, r10d
%endmacro

section .bss
alignb 16
v1_book              resb TRACK_IDENTITY_FILE_SIZE
v2_book              resb IDV2_FILE_SIZE
v2_snapshot          resb IDV2_FILE_SIZE
runtime_state        resb RTV2_STATE_SIZE
runtime_snapshot     resb RTV2_STATE_SIZE
path_work            resb IDV2_PATH_BYTES
id_out               resq 1
slot_out             resd 1
first_fail           resd 1
fail_count           resd 1
saved_qword          resq 1
saved_qword2         resq 1
saved_dword          resd 1

section .text

; track_identity.inc 的保存入口引用该既有写盘 helper；本夹具永不调用 save，
; 只提供链接占位，测试运行路径仍完全为内存操作。
write_file_atomic:
    mov eax, TRACK_IDENTITY_IO_ERROR
    ret

; r11d=首个失败项编号；保留 eax 供后续检查继续使用。
test_fail:
    cmp dword [rel first_fail], 0
    jne .recorded
    mov [rel first_fail], r11d
.recorded:
    inc dword [rel fail_count]
    ret

; rcx=目标，rdx=源，r8d=字节数（8 的倍数）。
test_copy_bytes:
    mov rdi, rcx
    mov rsi, rdx
    mov ecx, r8d
    shr ecx, 3
    cmp rdi, rsi
    je .done
    ja .reverse
.loop:
    test ecx, ecx
    jz .done
    mov rax, [rsi]
    mov [rdi], rax
    add rsi, 8
    add rdi, 8
    dec ecx
    jmp .loop
.reverse:
    mov rax, rcx
    shl rax, 3
    lea rdi, [rdi + rax - 8]
    lea rsi, [rsi + rax - 8]
.reverse_loop:
    mov rax, [rsi]
    mov [rdi], rax
    sub rsi, 8
    sub rdi, 8
    dec ecx
    jnz .reverse_loop
.done:
    ret

; rcx=a，rdx=b，r8d=字节数（8 的倍数）；完全相等返回 eax=1。
test_buffers_equal:
    mov r9, rcx
    mov r10, rdx
    mov ecx, r8d
    shr ecx, 3
.loop:
    test ecx, ecx
    jz .equal
    mov rax, [r9]
    cmp rax, [r10]
    jne .different
    add r9, 8
    add r10, 8
    dec ecx
    jmp .loop
.equal:
    mov eax, 1
    ret
.different:
    xor eax, eax
    ret

; rcx=输出，edx=序号，r8d=单字符前缀；生成 c:/x/00000000。
test_make_path:
    push rbx
    mov word [rcx + 0], 'c'
    mov word [rcx + 2], ':'
    mov word [rcx + 4], '/'
    mov word [rcx + 6], r8w
    mov word [rcx + 8], '/'
    lea rbx, [rcx + 10]
    mov r10d, edx
    mov r11d, 28
.digits:
    mov eax, r10d
    mov ecx, r11d
    shr eax, cl
    and eax, 15
    cmp eax, 9
    ja .letter
    add eax, '0'
    jmp .store
.letter:
    add eax, 'a' - 10
.store:
    mov word [rbx], ax
    add rbx, 2
    sub r11d, 4
    jns .digits
    mov word [rbx], 0
    pop rbx
    ret

; rcx=已规范 UTF-16 路径；返回 v2 FNV-1a 64。
test_canonical_hash:
    mov rax, IDV2_FNV_OFFSET
    mov r10, IDV2_FNV_PRIME
.loop:
    movzx edx, word [rcx]
    test edx, edx
    jz .done
    xor rax, rdx
    imul rax, r10
    add rcx, 2
    jmp .loop
.done:
    ret

; rcx=256 条 v1 册内存。通过真实 v1 init/rehash 建立无文件 I/O 的旧册夹具。
test_build_v1_fixture:
    push rbx
    push rsi
    push r12
    push r13
    push r14
    mov rbx, rcx
    call identity_init
    EXPECT_EAX 900, TRACK_IDENTITY_OK
    xor r12d, r12d
    lea r13, [rbx + TRACK_IDENTITY_HEADER_SIZE]
.records:
    cmp r12d, TRACK_IDENTITY_CAPACITY
    jae .header
    lea rcx, [rel path_work]
    mov edx, r12d
    mov r8d, 'v'
    call test_make_path
    lea rcx, [rel path_work]
    call test_canonical_hash
    mov r14, rax
    mov rax, r12
    inc rax
    mov [r13 + TRACK_IDENTITY_REC_ID], rax
    mov [r13 + TRACK_IDENTITY_REC_PATH_HASH], r14
    mov qword [r13 + TRACK_IDENTITY_REC_GENERATION], 1
    mov dword [r13 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_ACTIVE
    mov dword [r13 + TRACK_IDENTITY_REC_PATH_LEN], 13
    lea rsi, [rel path_work]
    lea rdi, [r13 + TRACK_IDENTITY_REC_PATH]
    mov ecx, 14
    cld
    rep movsw
    inc r12d
    add r13, TRACK_IDENTITY_RECORD_SIZE
    jmp .records
.header:
    mov qword [rbx + TRACK_IDENTITY_HDR_NEXT_ID], 257
    mov dword [rbx + TRACK_IDENTITY_HDR_COUNT], 256
    mov rcx, rbx
    call identity_rehash
    pop r14
    pop r13
    pop r12
    pop rsi
    pop rbx
    ret

test_v24_feat05_runtime_v2_entry:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x40
    mov dword [rel first_fail], 0
    mov dword [rel fail_count], 0

    ; 1：真实 v1 init/rehash 生成的完整 v1 册，迁移并建立旧槽桥。
    lea rcx, [rel v1_book]
    call test_build_v1_fixture
    lea rcx, [rel v1_book]
    call identity_validate
    EXPECT_EAX 1, TRACK_IDENTITY_OK
    lea rcx, [rel v2_book]
    call identity_v2_init
    EXPECT_EAX 5, IDV2_OK
    lea rcx, [rel runtime_state]
    lea rdx, [rel v2_book]
    call identity_runtime_v2_reset
    EXPECT_EAX 6, IDV2_OK
    lea rcx, [rel runtime_state]
    call identity_runtime_v2_validate
    EXPECT_EAX 7, IDV2_OK
    lea rcx, [rel runtime_state]
    lea rdx, [rel v1_book]
    lea r8, [rel v2_book]
    call identity_runtime_v2_load_bridge_from_v1
    EXPECT_EAX 2, IDV2_OK
    lea rcx, [rel runtime_state]
    call identity_runtime_v2_validate
    EXPECT_EAX 3, IDV2_OK
    lea rcx, [rel v2_book]
    call identity_v2_validate
    EXPECT_EAX 4, IDV2_OK

    ; 2：旧 ID 1..256 固定解析到槽 0..255，路径和槽→ID 也保持旧桥。
    xor ebx, ebx
.old_loop:
    cmp ebx, 256
    jae .old_done
    lea rcx, [rel runtime_state]
    mov edx, ebx
    lea r8, [rel id_out]
    call identity_runtime_v2_get_slot_id
    EXPECT_EAX 10, IDV2_OK
    mov r10d, ebx
    inc r10d
    EXPECT_EQ_REG 11, [rel id_out], r10
    lea rcx, [rel runtime_state]
    mov edx, ebx
    inc edx
    lea r8, [rel slot_out]
    call identity_runtime_v2_resolve_id
    EXPECT_EAX 12, IDV2_OK
    EXPECT_EQ_REG 13, dword [rel slot_out], ebx
    lea rcx, [rel path_work]
    mov edx, ebx
    mov r8d, 'v'
    call test_make_path
    lea rcx, [rel path_work]
    call test_canonical_hash
    mov r13, rax
    sub rsp, 0x30
    lea rax, [rel slot_out]
    mov [rsp + 0x20], rax
    lea rcx, [rel runtime_state]
    lea rdx, [rel path_work]
    mov r8, r13
    lea r9, [rel id_out]
    call identity_runtime_v2_lookup_path
    add rsp, 0x30
    EXPECT_EAX 14, IDV2_FOUND
    mov r10d, ebx
    inc r10d
    EXPECT_EQ_REG 15, [rel id_out], r10
    EXPECT_EQ_REG 16, dword [rel slot_out], ebx
    inc ebx
    jmp .old_loop
.old_done:

    ; 活动同路径重登记返回原 ID；调用者哈希只加速筛选，不产生新记录。
    lea rcx, [rel path_work]
    mov edx, 127
    mov r8d, 'v'
    call test_make_path
    lea rcx, [rel path_work]
    call test_canonical_hash
    mov r13, rax
    sub rsp, 0x30
    lea rax, [rel slot_out]
    mov [rsp + 0x20], rax
    lea rcx, [rel runtime_state]
    lea rdx, [rel path_work]
    mov r8, r13
    lea r9, [rel id_out]
    call identity_runtime_v2_register_path
    add rsp, 0x30
    EXPECT_EAX 17, IDV2_FOUND
    EXPECT_IMM 18, qword [rel id_out], 128
    EXPECT_IMM32 19, dword [rel slot_out], 127

    ; 3：新路径从槽 256/ID 257 连续分配，到 ID 300/槽 299。
    xor ebx, ebx
.new_loop:
    cmp ebx, 44
    jae .new_done
    lea rcx, [rel path_work]
    mov edx, ebx
    mov r8d, 'n'
    call test_make_path
    lea rcx, [rel path_work]
    call test_canonical_hash
    mov r13, rax
    sub rsp, 0x30
    lea rax, [rel slot_out]
    mov [rsp + 0x20], rax
    lea rcx, [rel runtime_state]
    lea rdx, [rel path_work]
    mov r8, r13
    lea r9, [rel id_out]
    call identity_runtime_v2_register_path
    add rsp, 0x30
    EXPECT_EAX 20, IDV2_CREATED
    lea r10, [rbx + 257]
    EXPECT_EQ_REG 21, [rel id_out], r10
    lea r10, [rbx + 256]
    EXPECT_EQ_REG 22, dword [rel slot_out], r10d
    inc ebx
    jmp .new_loop
.new_done:
    lea rcx, [rel runtime_state]
    mov edx, 299
    lea r8, [rel id_out]
    call identity_runtime_v2_get_slot_id
    EXPECT_EAX 23, IDV2_OK
    EXPECT_IMM 24, [rel id_out], 300
    lea rcx, [rel runtime_state]
    mov edx, 300
    lea r8, [rel slot_out]
    call identity_runtime_v2_resolve_id
    EXPECT_EAX 25, IDV2_OK
    EXPECT_IMM32 26, dword [rel slot_out], 299

    ; 4：删除活动 ID 后旧 ID 不再解析，槽仍报告墓碑 ID；同路径复活原 ID。
    lea rcx, [rel runtime_state]
    mov edx, 127
    call identity_runtime_v2_remove_slot
    EXPECT_EAX 30, IDV2_OK
    mov dword [rel slot_out], -1
    lea rcx, [rel runtime_state]
    mov edx, 128
    lea r8, [rel slot_out]
    call identity_runtime_v2_resolve_id
    EXPECT_EAX 31, IDV2_NO_MATCH
    EXPECT_IMM32 32, dword [rel slot_out], -1
    lea rcx, [rel runtime_state]
    mov edx, 127
    lea r8, [rel id_out]
    call identity_runtime_v2_get_slot_id
    EXPECT_EAX 33, IDV2_OK
    EXPECT_IMM 34, [rel id_out], 128
    lea rcx, [rel path_work]
    mov edx, 127
    mov r8d, 'v'
    call test_make_path
    lea rcx, [rel path_work]
    call test_canonical_hash
    mov r13, rax
    sub rsp, 0x30
    mov qword [rsp + 0x20], 0
    lea rcx, [rel runtime_state]
    lea rdx, [rel path_work]
    mov r8, r13
    lea r9, [rel id_out]
    call identity_runtime_v2_lookup_path
    add rsp, 0x30
    EXPECT_EAX 35, IDV2_NO_MATCH
    lea rcx, [rel runtime_state]
    mov edx, 128
    call identity_runtime_v2_remove_id
    EXPECT_EAX 36, IDV2_NO_MATCH
    sub rsp, 0x30
    lea rax, [rel slot_out]
    mov [rsp + 0x20], rax
    lea rcx, [rel runtime_state]
    lea rdx, [rel path_work]
    mov r8, r13
    lea r9, [rel id_out]
    call identity_runtime_v2_register_path
    add rsp, 0x30
    EXPECT_EAX 37, IDV2_REVIVED
    EXPECT_IMM 38, [rel id_out], 128
    EXPECT_IMM32 39, dword [rel slot_out], 127
    lea rcx, [rel runtime_state]
    mov edx, 128
    lea r8, [rel slot_out]
    call identity_runtime_v2_resolve_id
    EXPECT_EAX 40, IDV2_OK
    EXPECT_IMM32 41, dword [rel slot_out], 127

    ; 5：填满真实 4096 条；全活动时新路径 FULL，册与 runtime 逐字节不变。
    mov ebx, 44
.fill_loop:
    cmp ebx, 3840
    jae .fill_done
    lea rcx, [rel path_work]
    mov edx, ebx
    mov r8d, 'n'
    call test_make_path
    lea rcx, [rel path_work]
    call test_canonical_hash
    mov r13, rax
    sub rsp, 0x30
    lea rax, [rel slot_out]
    mov [rsp + 0x20], rax
    lea rcx, [rel runtime_state]
    lea rdx, [rel path_work]
    mov r8, r13
    lea r9, [rel id_out]
    call identity_runtime_v2_register_path
    add rsp, 0x30
    EXPECT_EAX 50, IDV2_CREATED
    lea r10, [rbx + 257]
    EXPECT_EQ_REG 51, [rel id_out], r10
    lea r10, [rbx + 256]
    EXPECT_EQ_REG 52, dword [rel slot_out], r10d
    inc ebx
    jmp .fill_loop
.fill_done:
    lea rcx, [rel runtime_state]
    call identity_runtime_v2_validate
    EXPECT_EAX 53, IDV2_OK
    lea rcx, [rel v2_snapshot]
    lea rdx, [rel v2_book]
    mov r8d, IDV2_FILE_SIZE
    call test_copy_bytes
    lea rcx, [rel v2_snapshot]
    call identity_v2_validate
    EXPECT_EAX 691, IDV2_OK
    lea rcx, [rel runtime_snapshot]
    lea rdx, [rel runtime_state]
    mov r8d, RTV2_STATE_SIZE
    call test_copy_bytes
    lea rcx, [rel path_work]
    xor edx, edx
    mov r8d, 'q'
    call test_make_path
    lea rcx, [rel path_work]
    call test_canonical_hash
    mov r13, rax
    mov r10, 0x1122334455667788
    mov [rel id_out], r10
    mov dword [rel slot_out], -1
    sub rsp, 0x30
    lea rax, [rel slot_out]
    mov [rsp + 0x20], rax
    lea rcx, [rel runtime_state]
    lea rdx, [rel path_work]
    mov r8, r13
    lea r9, [rel id_out]
    call identity_runtime_v2_register_path
    add rsp, 0x30
    EXPECT_EAX 54, IDV2_FULL
    EXPECT_IMM 55, qword [rel id_out], 0x1122334455667788
    EXPECT_IMM32 56, dword [rel slot_out], 0xFFFFFFFF
    lea rcx, [rel v2_snapshot]
    lea rdx, [rel v2_book]
    mov r8d, IDV2_FILE_SIZE
    call test_buffers_equal
    EXPECT_EAX 57, 1
    lea rcx, [rel runtime_snapshot]
    lea rdx, [rel runtime_state]
    mov r8d, RTV2_STATE_SIZE
    call test_buffers_equal
    EXPECT_EAX 58, 1

    ; 6：满册墓碑按最低索引 6、7 回收；新 ID 继续 4097、4098，旧 ID 永不解析。
    lea rcx, [rel runtime_state]
    mov edx, 7
    call identity_runtime_v2_remove_slot
    EXPECT_EAX 60, IDV2_OK
    lea rcx, [rel runtime_state]
    mov edx, 7
    call identity_runtime_v2_remove_id
    EXPECT_EAX 61, IDV2_OK
    lea rcx, [rel runtime_state]
    mov edx, 6
    lea r8, [rel id_out]
    call identity_runtime_v2_get_slot_id
    EXPECT_EAX 62, IDV2_OK
    EXPECT_IMM 620, qword [rel id_out], 7
    lea rcx, [rel path_work]
    xor edx, edx
    mov r8d, 'r'
    call test_make_path
    lea rcx, [rel path_work]
    call test_canonical_hash
    mov r13, rax
    sub rsp, 0x30
    lea rax, [rel slot_out]
    mov [rsp + 0x20], rax
    lea rcx, [rel runtime_state]
    lea rdx, [rel path_work]
    mov r8, r13
    lea r9, [rel id_out]
    call identity_runtime_v2_register_path
    add rsp, 0x30
    EXPECT_EAX 63, IDV2_CREATED
    EXPECT_IMM 64, qword [rel id_out], 4097
    EXPECT_IMM32 65, dword [rel slot_out], 6
    mov dword [rel slot_out], -1
    lea rcx, [rel runtime_state]
    mov edx, 7
    lea r8, [rel slot_out]
    call identity_runtime_v2_resolve_id
    EXPECT_EAX 66, IDV2_NO_MATCH
    EXPECT_IMM32 67, dword [rel slot_out], -1
    lea rcx, [rel runtime_state]
    mov edx, 6
    lea r8, [rel id_out]
    call identity_runtime_v2_get_slot_id
    EXPECT_EAX 68, IDV2_OK
    EXPECT_IMM 69, qword [rel id_out], 4097

    lea rcx, [rel path_work]
    mov edx, 1
    mov r8d, 'r'
    call test_make_path
    lea rcx, [rel path_work]
    call test_canonical_hash
    mov r13, rax
    sub rsp, 0x30
    lea rax, [rel slot_out]
    mov [rsp + 0x20], rax
    lea rcx, [rel runtime_state]
    lea rdx, [rel path_work]
    mov r8, r13
    lea r9, [rel id_out]
    call identity_runtime_v2_register_path
    add rsp, 0x30
    EXPECT_EAX 70, IDV2_CREATED
    EXPECT_IMM 71, qword [rel id_out], 4098
    EXPECT_IMM32 72, dword [rel slot_out], 7
    lea rcx, [rel runtime_state]
    mov edx, 8
    lea r8, [rel slot_out]
    call identity_runtime_v2_resolve_id
    EXPECT_EAX 73, IDV2_NO_MATCH
    lea rcx, [rel runtime_state]
    call identity_runtime_v2_validate
    EXPECT_EAX 74, IDV2_OK
    ; 7：逐项注入坏映射、坏反向表、坏记录/校验并原位撤销；每种都必须拒绝。
    mov rax, [rel runtime_state + RTV2_STATE_SLOT_TO_ID + 42*8]
    xor rax, 1
    mov [rel runtime_state + RTV2_STATE_SLOT_TO_ID + 42*8], rax
    lea rcx, [rel runtime_state]
    mov edx, 43
    lea r8, [rel slot_out]
    call identity_runtime_v2_resolve_id
    EXPECT_EAX 80, IDV2_CORRUPT
    lea rcx, [rel runtime_state]
    call identity_runtime_v2_validate
    EXPECT_EAX 81, IDV2_CORRUPT
    xor qword [rel runtime_state + RTV2_STATE_SLOT_TO_ID + 42*8], 1

    mov rax, [rel runtime_state + RTV2_STATE_ID_HASH]
    mov [rel saved_qword], rax
    mov rax, [rel runtime_state + RTV2_STATE_ID_HASH + 8]
    mov [rel saved_qword2], rax
    mov r10, 0x123456789
    mov [rel runtime_state + RTV2_STATE_ID_HASH], r10
    lea rcx, [rel runtime_state]
    xor edx, edx
    lea r8, [rel id_out]
    call identity_runtime_v2_get_slot_id
    EXPECT_EAX 82, IDV2_CORRUPT
    mov rax, [rel saved_qword]
    mov [rel runtime_state + RTV2_STATE_ID_HASH], rax
    mov rax, [rel saved_qword2]
    mov [rel runtime_state + RTV2_STATE_ID_HASH + 8], rax

    mov eax, [rel v2_book + IDV2_HEADER_SIZE + 42*IDV2_RECORD_SIZE + IDV2_REC_FLAGS]
    mov [rel saved_dword], eax
    mov dword [rel v2_book + IDV2_HEADER_SIZE + 42*IDV2_RECORD_SIZE + IDV2_REC_FLAGS], 3
    lea rcx, [rel runtime_state]
    mov edx, 43
    lea r8, [rel slot_out]
    call identity_runtime_v2_resolve_id
    EXPECT_EAX 83, IDV2_CORRUPT
    mov eax, [rel saved_dword]
    mov [rel v2_book + IDV2_HEADER_SIZE + 42*IDV2_RECORD_SIZE + IDV2_REC_FLAGS], eax

    xor byte [rel v2_book + IDV2_HDR_CHECKSUM], 1
    lea rcx, [rel runtime_state]
    mov edx, 43
    lea r8, [rel slot_out]
    call identity_runtime_v2_resolve_id
    EXPECT_EAX 84, IDV2_CORRUPT
    lea rcx, [rel runtime_state]
    call identity_runtime_v2_validate
    EXPECT_EAX 85, IDV2_CORRUPT
    xor byte [rel v2_book + IDV2_HDR_CHECKSUM], 1

    lea rcx, [rel runtime_state]
    call identity_runtime_v2_validate
    EXPECT_EAX 86, IDV2_OK

    mov ecx, [rel first_fail]
    call [rel __imp_ExitProcess]
    int3

    add rsp, 0x40
    pop r15
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret
