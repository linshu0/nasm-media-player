bits 64
default rel

%include "track_identity_constants.inc"

extern identity_init, identity_register_path, identity_remove_id
extern identity_find_path, identity_serialize, identity_deserialize, identity_same_file_w
extern find_track_by_path, g_tracks, g_track_count
extern __imp_ExitProcess
global v24_bug07_test_entry

%macro EXPECT_STATUS 1
    cmp eax, %1
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_EAX 1
    cmp eax, %1
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_QWORD 2
    mov rax, %2
    cmp [rel %1], rax
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_DWORD 2
    mov eax, %2
    cmp dword [rel %1], eax
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

section .bss
align 8
state      resb TRACK_IDENTITY_FILE_SIZE
snapshot   resb TRACK_IDENTITY_FILE_SIZE
exhausted_snapshot resb TRACK_IDENTITY_FILE_SIZE
id_out     resq 1
fail_count resd 1

section .data
path_alias_a: dw 'a','l','i','a','s','_',0x00E9,'.','w','a','v',0
path_alias_b: dw 'A','L','I','A','S','_',0x00C9,'.','W','A','V',0
path_unrelated: dw 'u','n','r','e','l','a','t','e','d','.','w','a','v',0
path_missing_a: dw 'm','i','s','s','i','n','g','_',0x00E9,'.','w','a','v',0
path_missing_b: dw 'M','I','S','S','I','N','G','_',0x00C9,'.','W','A','V',0
path_cs_a: dw 'c','s','\',0x00E9,'.','w','a','v',0
path_cs_b: dw 'c','s','\',0x00C9,'.','w','a','v',0
path_track_a: dw 't','r','a','c','k','_',0x00E9,'.','w','a','v',0
path_track_b: dw 'T','R','A','C','K','_',0x00C9,'.','W','A','V',0
path_track_other: dw 't','r','a','c','k','_','o','t','h','e','r','.','w','a','v',0
empty_path: dw 0

section .text

; rcx=a, rdx=b, r8d=固定字节数；全同返回 1。
bytes_equal:
    xor eax, eax
.loop:
    test r8d, r8d
    jz .yes
    mov r9b, [rcx]
    cmp r9b, [rdx]
    jne .done
    inc rcx
    inc rdx
    dec r8d
    jmp .loop
.yes:
    mov eax, 1
.done:
    ret

; rcx=记录内容已修改的话；重新写入 v1 全记录校验值。
test_rehash:
    mov r10, rcx
    lea rdx, [rcx + TRACK_IDENTITY_HEADER_SIZE]
    mov ecx, TRACK_IDENTITY_RECORD_BYTES
    mov rax, 0xCBF29CE484222325
    mov r11, 0x00000100000001B3
.loop:
    test ecx, ecx
    jz .done
    movzx r9d, byte [rdx]
    xor rax, r9
    imul rax, r11
    inc rdx
    dec ecx
    jmp .loop
.done:
    mov [r10 + TRACK_IDENTITY_HDR_CHECKSUM], rax
    ret

v24_bug07_test_entry:
    sub rsp, 0x28
    mov dword [rel fail_count], 0

    ; 安全边界：NULL/空路径与缺失文件均返回 0。
    xor ecx, ecx
    xor edx, edx
    call identity_same_file_w
    EXPECT_EAX 0
    lea rcx, [rel empty_path]
    lea rdx, [rel path_alias_a]
    call identity_same_file_w
    EXPECT_EAX 0
    lea rcx, [rel path_missing_a]
    lea rdx, [rel path_missing_b]
    call identity_same_file_w
    EXPECT_EAX 0

    ; 真实 Windows 文件 ID：不同文件不合并，同一文件的 Unicode 别名合并。
    lea rcx, [rel path_alias_a]
    lea rdx, [rel path_unrelated]
    call identity_same_file_w
    EXPECT_EAX 0
    lea rcx, [rel path_cs_a]
    lea rdx, [rel path_cs_b]
    call identity_same_file_w
    EXPECT_EAX 0
    lea rcx, [rel path_alias_a]
    lea rdx, [rel path_alias_b]
    call identity_same_file_w
    EXPECT_EAX 1

    ; 首次创建后，别名查找/注册都复用原 ID，且整本字节不变。
    lea rcx, [rel state]
    call identity_init
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state]
    lea rdx, [rel path_alias_a]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_CREATED
    EXPECT_QWORD id_out, 1
    EXPECT_DWORD state + TRACK_IDENTITY_HDR_COUNT, 1
    EXPECT_QWORD state + TRACK_IDENTITY_HDR_NEXT_ID, 2
    lea rcx, [rel state]
    lea rdx, [rel snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_serialize
    EXPECT_STATUS TRACK_IDENTITY_OK

    lea rcx, [rel state]
    lea rdx, [rel path_alias_b]
    lea r8, [rel id_out]
    call identity_find_path
    EXPECT_STATUS TRACK_IDENTITY_FOUND
    EXPECT_QWORD id_out, 1
    lea rcx, [rel state]
    lea rdx, [rel path_alias_b]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_FOUND
    EXPECT_QWORD id_out, 1
    lea rcx, [rel state]
    lea rdx, [rel snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call bytes_equal
    EXPECT_EAX 1

    ; 墓碑期间 find 不命中；别名 register 恢复原 ID，不新增记录或 ID。
    lea rcx, [rel state]
    mov edx, 1
    call identity_remove_id
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state]
    lea rdx, [rel path_alias_b]
    lea r8, [rel id_out]
    call identity_find_path
    EXPECT_STATUS TRACK_IDENTITY_NO_MATCH

    ; FileId 回退也必须保留墓碑 generation 耗尽边界且不改写账本。
    mov qword [rel state + TRACK_IDENTITY_HEADER_SIZE + TRACK_IDENTITY_REC_GENERATION], -1
    lea rcx, [rel state]
    call test_rehash
    lea rcx, [rel state]
    lea rdx, [rel exhausted_snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_serialize
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state]
    lea rdx, [rel path_alias_b]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_EXHAUSTED
    lea rcx, [rel state]
    lea rdx, [rel exhausted_snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call bytes_equal
    EXPECT_EAX 1

    ; 恢原刚创建的合法活动账本，再走正常的墓碑别名复活。
    lea rcx, [rel state]
    lea rdx, [rel snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state]
    mov edx, 1
    call identity_remove_id
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state]
    lea rdx, [rel path_alias_b]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_REVIVED
    EXPECT_QWORD id_out, 1
    EXPECT_DWORD state + TRACK_IDENTITY_HDR_COUNT, 1
    EXPECT_QWORD state + TRACK_IDENTITY_HDR_NEXT_ID, 2

    ; 复活只改 flags/generation/checksum；原记录 ID、路径哈希和字符串区完全不变。
    mov rax, [rel snapshot + TRACK_IDENTITY_HEADER_SIZE + TRACK_IDENTITY_REC_ID]
    cmp [rel state + TRACK_IDENTITY_HEADER_SIZE + TRACK_IDENTITY_REC_ID], rax
    je .revive_id_ok
    inc dword [rel fail_count]
.revive_id_ok:
    mov rax, [rel snapshot + TRACK_IDENTITY_HEADER_SIZE + TRACK_IDENTITY_REC_PATH_HASH]
    cmp [rel state + TRACK_IDENTITY_HEADER_SIZE + TRACK_IDENTITY_REC_PATH_HASH], rax
    je .revive_hash_ok
    inc dword [rel fail_count]
.revive_hash_ok:
    lea rcx, [rel snapshot + TRACK_IDENTITY_HEADER_SIZE + TRACK_IDENTITY_REC_PATH]
    lea rdx, [rel state + TRACK_IDENTITY_HEADER_SIZE + TRACK_IDENTITY_REC_PATH]
    mov r8d, TRACK_IDENTITY_PATH_BYTES
    call bytes_equal
    EXPECT_EAX 1

    ; 无关文件不合并；离线旧记录保守不匹配，不能仅凭 Unicode 字符串合并。
    lea rcx, [rel state]
    lea rdx, [rel path_unrelated]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_CREATED
    EXPECT_QWORD id_out, 2
    lea rcx, [rel state]
    lea rdx, [rel path_missing_a]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_CREATED
    EXPECT_QWORD id_out, 3
    lea rcx, [rel state]
    lea rdx, [rel path_missing_b]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_CREATED
    EXPECT_QWORD id_out, 4
    EXPECT_DWORD state + TRACK_IDENTITY_HDR_COUNT, 4
    EXPECT_QWORD state + TRACK_IDENTITY_HDR_NEXT_ID, 5

    ; 旧曲库查批名归回原槽位，且不增 g_track_count。
    lea rax, [rel path_track_a]
    mov [rel g_tracks + 64], rax
    mov dword [rel g_track_count], 1
    lea rcx, [rel path_track_b]
    call find_track_by_path
    EXPECT_EAX 0
    EXPECT_DWORD g_track_count, 1
    lea rcx, [rel path_track_other]
    call find_track_by_path
    EXPECT_EAX -1
    EXPECT_DWORD g_track_count, 1

    mov ecx, [rel fail_count]
    call [__imp_ExitProcess]
    add rsp, 0x28
    ret
