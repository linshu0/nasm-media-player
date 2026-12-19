bits 64
default rel

%include "track_identity_constants.inc"

extern identity_init, identity_reset, identity_register_path
extern identity_remove_id, identity_find_path, identity_get_path
extern identity_validate, identity_serialize, identity_deserialize
extern identity_save, identity_load
extern __imp_ExitProcess
global f11_test_entry

%macro EXPECT_STATUS 1
    cmp eax, %1
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_EQ64 3
    mov rax, %3
    lea rdx, [rel %1]
    cmp [rdx + %2], rax
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_EQ32 3
    mov eax, %3
    lea rdx, [rel %1]
    cmp dword [rdx + %2], eax
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

section .bss
state             resb TRACK_IDENTITY_FILE_SIZE
state2            resb TRACK_IDENTITY_FILE_SIZE
snapshot          resb TRACK_IDENTITY_FILE_SIZE
temp              resb TRACK_IDENTITY_FILE_SIZE
path_out          resb 1040
generated         resb 32
id_out            resq 1
fail_count        resd 1

section .data
path_a: dw 'C',':','\','M','u','s','i','c','\','S','o','n','g','.','f','l','a','c',0
path_b: dw 'c',':','/','m','u','s','i','c','/','s','o','n','g','.','F','L','A','C',0
path_new: dw 'c',':','/','m','u','s','i','c','/','n','e','w','.','m','p','3',0
path_full: dw 'c',':','/','m','u','s','i','c','/','f','u','l','l','.','o','g','g',0
path_roundtrip: dw 'i','d','e','n','t','i','t','y','_','r','o','u','n','d','t','r','i','p','_','v','1','.','d','a','t',0
path_bad: dw 'm','i','s','s','i','n','g','\','f','1','1','_','b','l','o','c','k','e','d','.','d','a','t',0

section .text

; 测试内部：复制一个固定尺寸册，rcx=目标，rdx=源。
test_copy:
    mov rdi, rcx
    mov rsi, rdx
    mov ecx, TRACK_IDENTITY_FILE_SIZE / 8
    cld
    rep movsq
    ret

; 测试内部：rcx=册，重新计算并返回全记录槽 FNV-1a 64。
test_checksum:
    lea rdx, [rcx + TRACK_IDENTITY_HEADER_SIZE]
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
    ret

; 测试内部：rcx=缓冲，edx=序号；生成唯一的 c:/xNNNN。
make_generated_path:
    mov word [rcx + 0], 'c'
    mov word [rcx + 2], ':'
    mov word [rcx + 4], '/'
    mov word [rcx + 6], 'x'
    mov eax, edx
    shr eax, 12
    and eax, 15
    call hex_char
    mov word [rcx + 8], ax
    mov eax, edx
    shr eax, 8
    and eax, 15
    call hex_char
    mov word [rcx + 10], ax
    mov eax, edx
    shr eax, 4
    and eax, 15
    call hex_char
    mov word [rcx + 12], ax
    mov eax, edx
    and eax, 15
    call hex_char
    mov word [rcx + 14], ax
    mov word [rcx + 16], 0
    ret
hex_char:
    cmp eax, 9
    ja .letter
    add eax, '0'
    ret
.letter:
    add eax, 'a' - 10
    ret

; 测试内部：rcx=a，rdx=b；逐 qword 比较固定尺寸，相等返回 1。
buffers_equal:
    mov r8, rcx
    mov r9, rdx
    mov ecx, TRACK_IDENTITY_FILE_SIZE / 8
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

; 测试路径输出是否等于期望 c:/music/new.mp3。
path_out_matches:
    lea rcx, [rel path_out]
    lea rdx, [rel path_new]
.loop:
    mov ax, [rcx]
    cmp ax, [rdx]
    jne .no
    test ax, ax
    jz .yes
    add rcx, 2
    add rdx, 2
    jmp .loop
.yes:
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

f11_test_entry:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov dword [rel fail_count], 0

    ; 1-4：空册 ID 1/2、规范化命中、数量字段。
    lea rcx, [rel state]
    call identity_init
    EXPECT_STATUS TRACK_IDENTITY_OK
    EXPECT_EQ64 state, TRACK_IDENTITY_HDR_NEXT_ID, 1

    lea rcx, [rel state]
    lea rdx, [rel path_a]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_CREATED
    EXPECT_EQ64 id_out, 0, 1

    lea rcx, [rel state]
    lea rdx, [rel path_new]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_CREATED
    EXPECT_EQ64 id_out, 0, 2

    lea rcx, [rel state]
    lea rdx, [rel path_b]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_FOUND
    EXPECT_EQ64 id_out, 0, 1
    EXPECT_EQ32 state, TRACK_IDENTITY_HDR_COUNT, 2

    ; 5：墓碑期间 find 不命中，同路径复活原 ID 并提高记录代次。
    lea rcx, [rel state]
    mov edx, 1
    call identity_remove_id
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state]
    lea rdx, [rel path_b]
    lea r8, [rel id_out]
    call identity_find_path
    EXPECT_STATUS TRACK_IDENTITY_NO_MATCH
    lea rcx, [rel state]
    lea rdx, [rel path_b]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_REVIVED
    EXPECT_EQ64 id_out, 0, 1
    lea rdx, [rel state]
    add rdx, TRACK_IDENTITY_HEADER_SIZE
    cmp qword [rdx + TRACK_IDENTITY_REC_GENERATION], 3
    je .revived_generation_ok
    inc dword [rel fail_count]
.revived_generation_ok:

    ; 6：填入至 256 条，随后新路径必须返回 FULL 且册字节不变。
    mov ebx, 3
.fill_loop:
    cmp ebx, TRACK_IDENTITY_CAPACITY
    ja .fill_done
    lea rcx, [rel generated]
    mov edx, ebx
    call make_generated_path
    lea rcx, [rel state]
    lea rdx, [rel generated]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_CREATED
    mov rax, [rel id_out]
    cmp rax, rbx
    je .fill_id_ok
    inc dword [rel fail_count]
.fill_id_ok:
    inc ebx
    jmp .fill_loop
.fill_done:
    EXPECT_EQ32 state, TRACK_IDENTITY_HDR_COUNT, 256
    lea rcx, [rel state]
    lea rdx, [rel snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_serialize
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state]
    lea rdx, [rel path_full]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_FULL
    lea rcx, [rel snapshot]
    lea rdx, [rel state]
    call buffers_equal
    test eax, eax
    jnz .full_unchanged
    inc dword [rel fail_count]
.full_unchanged:

    ; 7：清库 generation+1、next_id 不倒退；再次导入获更大的 257。
    lea rcx, [rel state]
    call identity_reset
    EXPECT_STATUS TRACK_IDENTITY_OK
    EXPECT_EQ64 state, TRACK_IDENTITY_HDR_GENERATION, 2
    EXPECT_EQ64 state, TRACK_IDENTITY_HDR_NEXT_ID, 257
    EXPECT_EQ32 state, TRACK_IDENTITY_HDR_COUNT, 0
    lea rcx, [rel state]
    lea rdx, [rel path_new]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_CREATED
    EXPECT_EQ64 id_out, 0, 257

    ; 8：序列化 -> 反序列化，并验证活动 ID 路径解析。
    lea rcx, [rel state]
    lea rdx, [rel snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_serialize
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state2]
    lea rdx, [rel snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel snapshot]
    lea rdx, [rel state2]
    call buffers_equal
    test eax, eax
    jnz .roundtrip_equal
    inc dword [rel fail_count]
.roundtrip_equal:
    lea rcx, [rel state2]
    mov edx, 257
    lea r8, [rel path_out]
    mov r9d, 520
    call identity_get_path
    EXPECT_STATUS TRACK_IDENTITY_OK
    call path_out_matches
    test eax, eax
    jnz .get_path_ok
    inc dword [rel fail_count]
.get_path_ok:

    ; 9：bad magic/version/count/checksum 均拒绝且目标 state2 字节不变。
    lea rcx, [rel temp]
    lea rdx, [rel snapshot]
    call test_copy
    lea rdx, [rel temp]
    mov qword [rdx + TRACK_IDENTITY_HDR_MAGIC_GEN], 0
    lea rcx, [rel state2]
    lea rdx, [rel temp]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    EXPECT_STATUS TRACK_IDENTITY_CORRUPT
    lea rcx, [rel snapshot]
    lea rdx, [rel state2]
    call buffers_equal
    test eax, eax
    jnz .magic_unchanged
    inc dword [rel fail_count]
.magic_unchanged:

    lea rcx, [rel temp]
    lea rdx, [rel snapshot]
    call test_copy
    lea rdx, [rel temp]
    mov dword [rdx + TRACK_IDENTITY_HDR_VERSION], 2
    lea rcx, [rel state2]
    lea rdx, [rel temp]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    EXPECT_STATUS TRACK_IDENTITY_CORRUPT
    lea rcx, [rel snapshot]
    lea rdx, [rel state2]
    call buffers_equal
    test eax, eax
    jnz .version_unchanged
    inc dword [rel fail_count]
.version_unchanged:

    lea rcx, [rel temp]
    lea rdx, [rel snapshot]
    call test_copy
    lea rdx, [rel temp]
    mov dword [rdx + TRACK_IDENTITY_HDR_COUNT], 257
    lea rcx, [rel state2]
    lea rdx, [rel temp]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    EXPECT_STATUS TRACK_IDENTITY_CORRUPT
    lea rcx, [rel snapshot]
    lea rdx, [rel state2]
    call buffers_equal
    test eax, eax
    jnz .count_unchanged
    inc dword [rel fail_count]
.count_unchanged:

    lea rcx, [rel temp]
    lea rdx, [rel snapshot]
    call test_copy
    xor eax, eax
    lea rdx, [rel temp]
    mov [rdx + TRACK_IDENTITY_HDR_CHECKSUM], rax
    lea rcx, [rel state2]
    lea rdx, [rel temp]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    EXPECT_STATUS TRACK_IDENTITY_CORRUPT
    lea rcx, [rel snapshot]
    lea rdx, [rel state2]
    call buffers_equal
    test eax, eax
    jnz .checksum_unchanged
    inc dword [rel fail_count]
.checksum_unchanged:

    ; 10：重新计算 checksum 后仍拒绝重复 ID 与重复活动路径。
    lea rcx, [rel temp]
    lea rdx, [rel snapshot]
    call test_copy
    lea rdi, [rel temp]
    add rdi, TRACK_IDENTITY_HEADER_SIZE + TRACK_IDENTITY_RECORD_SIZE
    lea rsi, [rel temp]
    add rsi, TRACK_IDENTITY_HEADER_SIZE
    mov ecx, TRACK_IDENTITY_RECORD_SIZE / 8
    cld
    rep movsq
    lea rdx, [rel temp]
    mov dword [rdx + TRACK_IDENTITY_HDR_COUNT], 2
    lea rcx, [rel temp]
    call test_checksum
    lea rdx, [rel temp]
    mov [rdx + TRACK_IDENTITY_HDR_CHECKSUM], rax
    lea rcx, [rel state2]
    lea rdx, [rel temp]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    EXPECT_STATUS TRACK_IDENTITY_CORRUPT
    lea rcx, [rel snapshot]
    lea rdx, [rel state2]
    call buffers_equal
    test eax, eax
    jnz .duplicate_id_unchanged
    inc dword [rel fail_count]
.duplicate_id_unchanged:

    lea rcx, [rel temp]
    lea rdx, [rel snapshot]
    call test_copy
    lea rdi, [rel temp]
    add rdi, TRACK_IDENTITY_HEADER_SIZE + TRACK_IDENTITY_RECORD_SIZE
    lea rsi, [rel temp]
    add rsi, TRACK_IDENTITY_HEADER_SIZE
    mov ecx, TRACK_IDENTITY_RECORD_SIZE / 8
    cld
    rep movsq
    lea rdx, [rel temp]
    mov qword [rdx + TRACK_IDENTITY_HEADER_SIZE + TRACK_IDENTITY_RECORD_SIZE + TRACK_IDENTITY_REC_ID], 258
    mov qword [rdx + TRACK_IDENTITY_HDR_NEXT_ID], 259
    mov dword [rdx + TRACK_IDENTITY_HDR_COUNT], 2
    lea rcx, [rel temp]
    call test_checksum
    lea rdx, [rel temp]
    mov [rdx + TRACK_IDENTITY_HDR_CHECKSUM], rax
    lea rcx, [rel state2]
    lea rdx, [rel temp]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    EXPECT_STATUS TRACK_IDENTITY_CORRUPT
    lea rcx, [rel snapshot]
    lea rdx, [rel state2]
    call buffers_equal
    test eax, eax
    jnz .duplicate_path_unchanged
    inc dword [rel fail_count]
.duplicate_path_unchanged:

    ; 11：实际原子保存/加载往返。相对路径位于脚本创建的隔离工作目录。
    lea rcx, [rel state]
    lea rdx, [rel path_roundtrip]
    call identity_save
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state2]
    call identity_init
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state2]
    lea rdx, [rel path_roundtrip]
    call identity_load
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel snapshot]
    lea rdx, [rel state2]
    call buffers_equal
    test eax, eax
    jnz .file_roundtrip_equal
    inc dword [rel fail_count]
.file_roundtrip_equal:

    ; 12：保存失败返回 IO_ERROR，内存册逐字节不变。
    lea rcx, [rel state]
    lea rdx, [rel snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_serialize
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state]
    lea rdx, [rel path_bad]
    call identity_save
    EXPECT_STATUS TRACK_IDENTITY_IO_ERROR
    lea rcx, [rel snapshot]
    lea rdx, [rel state]
    call buffers_equal
    test eax, eax
    jnz .save_fail_unchanged
    inc dword [rel fail_count]
.save_fail_unchanged:

    mov ecx, [rel fail_count]
    call [rel __imp_ExitProcess]
    int3
