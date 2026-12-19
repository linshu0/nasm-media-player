; F-11 阶段2隔离集成夹具：只操作测试目录内的身份册/哨兵文件。
bits 64
default rel

extern identity_runtime_init, identity_runtime_tidy
extern identity_runtime_assign, identity_runtime_flush
extern identity_runtime_prepare_clear, identity_runtime_clear_slots
extern identity_runtime_get_track_id
extern identity_runtime_get_generation, identity_runtime_get_next_id
extern g_identity_runtime_state, g_identity_runtime_pending_save
extern g_identity_runtime_last_status, g_identity_runtime_load_status
extern g_identity_runtime_new_book, g_identity_runtime_save_blocked
extern g_identity_runtime_save_attempts
extern g_identity_runtime_save_successes, g_identity_runtime_save_failures
extern __imp_GetCommandLineW, __imp_CommandLineToArgvW, __imp_LocalFree
extern __imp_DeleteFileW, __imp_CreateDirectoryW, __imp_ExitProcess

TRACK_IDENTITY_OK        equ 0
TRACK_IDENTITY_CREATED   equ 1
TRACK_IDENTITY_FOUND     equ 2
TRACK_IDENTITY_REVIVED   equ 3
TRACK_IDENTITY_NO_MATCH  equ 4
TRACK_IDENTITY_CORRUPT   equ 6
TRACK_IDENTITY_IO_ERROR  equ 7
TRACK_IDENTITY_INVALID   equ 8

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
fail_count resd 1
first_fail resd 1
argv_ptr   resq 1
argv_count resd 1
id_out     resq 1
main_path  resq 1
bad_path   resq 1
fail_path  resq 1

section .data
path_a: dw 'C', ':', '\', 'M', 'u', 's', 'i', 'c', '\', 'P', 'a', 't', 'h', 'A', '.', 'm', 'p', '3', 0
path_a_equivalent: dw 'c', ':', '/', 'M', 'U', 'S', 'I', 'C', '/', 'p', 'a', 't', 'h', 'a', '.', 'M', 'P', '3', 0
path_b: dw 'D', ':', '\', 'M', 'u', 's', 'i', 'c', '\', 'P', 'a', 't', 'h', 'B', '.', 'f', 'l', 'a', 'c', 0
path_c: dw 'E', ':', '\', 'N', 'e', 'w', '\', 'P', 'a', 't', 'h', 'C', '.', 'w', 'a', 'v', 0

section .text
global f11_lifecycle_test_entry

f11_lifecycle_test_entry:
    sub rsp, 0x38
    call [__imp_GetCommandLineW]
    mov rcx, rax
    lea rdx, [rsp+0x20]
    call [__imp_CommandLineToArgvW]
    test rax, rax
    jz .no_argv
    mov [rel argv_ptr], rax
    mov eax, [rsp+0x20]
    mov [rel argv_count], eax
    cmp eax, 4
    jl .free_bad
    mov rax, [rel argv_ptr]
    mov rdx, [rax+8]
    mov [rel main_path], rdx
    mov rdx, [rax+16]
    mov [rel bad_path], rdx
    mov rdx, [rax+24]
    mov [rel fail_path], rdx

    ; 1：无册启动为新册；重复初始化不清空状态或增加写入。
    mov rcx, [rel main_path]
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_DWORD g_identity_runtime_state, 1
    EXPECT_DWORD g_identity_runtime_load_status, 0
    EXPECT_DWORD g_identity_runtime_new_book, 1
    EXPECT_DWORD g_identity_runtime_pending_save, 1
    EXPECT_QWORD id_out, 0
    call identity_runtime_get_generation
    EXPECT_EAX 1
    call identity_runtime_get_next_id
    EXPECT_EAX 1
    xor ecx, ecx
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_DWORD g_identity_runtime_new_book, 1
    EXPECT_DWORD g_identity_runtime_save_attempts, 0

    ; 2：批量 A/B 分配 1/2，批尾只写一次；槽位可直接查询。
    xor ecx, ecx
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_CREATED
    mov ecx, 0
    lea rdx, [rel id_out]
    call identity_runtime_get_track_id
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_QWORD id_out, 1
    mov ecx, 1
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_CREATED
    mov ecx, 1
    lea rdx, [rel id_out]
    call identity_runtime_get_track_id
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_QWORD id_out, 2
    EXPECT_DWORD g_identity_runtime_save_attempts, 0
    call identity_runtime_flush
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_DWORD g_identity_runtime_save_attempts, 1
    EXPECT_DWORD g_identity_runtime_save_successes, 1
    EXPECT_DWORD g_identity_runtime_pending_save, 0

    ; 3：slash/ASCII 大小写规范化等价复用原 ID，且不触发第二次保存。
    mov ecx, 2
    lea rdx, [rel path_a_equivalent]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 2
    lea rdx, [rel id_out]
    call identity_runtime_get_track_id
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_QWORD id_out, 1
    call identity_runtime_flush
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_DWORD g_identity_runtime_save_attempts, 1
    EXPECT_DWORD g_identity_runtime_pending_save, 0

    ; 4：清库先墓碑化并保存，generation+1、next_id 保留；旧 ID 不复用给新路径。
    call identity_runtime_prepare_clear
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_DWORD g_identity_runtime_save_attempts, 2
    call identity_runtime_get_generation
    EXPECT_EAX 2
    call identity_runtime_get_next_id
    EXPECT_EAX 3
    call identity_runtime_clear_slots
    xor ecx, ecx
    lea rdx, [rel id_out]
    call identity_runtime_get_track_id
    EXPECT_EAX TRACK_IDENTITY_NO_MATCH
    mov ecx, 0
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_CREATED
    xor ecx, ecx
    lea rdx, [rel id_out]
    call identity_runtime_get_track_id
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_QWORD id_out, 3
    mov ecx, 1
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_REVIVED
    mov ecx, 1
    lea rdx, [rel id_out]
    call identity_runtime_get_track_id
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_QWORD id_out, 1

    ; 5：退出 tidy 写一次；重复 tidy 不再写。
    call identity_runtime_tidy
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_DWORD g_identity_runtime_state, 0
    EXPECT_DWORD g_identity_runtime_save_attempts, 3
    EXPECT_DWORD g_identity_runtime_pending_save, 0
    call identity_runtime_tidy
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_DWORD g_identity_runtime_save_attempts, 3

    ; 6：重启完整加载；同路径与规范化等价路径都复用持久化 ID。
    mov rcx, [rel main_path]
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_DWORD g_identity_runtime_state, 1
    EXPECT_DWORD g_identity_runtime_load_status, 1
    EXPECT_DWORD g_identity_runtime_new_book, 0
    EXPECT_DWORD g_identity_runtime_pending_save, 0
    call identity_runtime_get_generation
    EXPECT_EAX 2
    call identity_runtime_get_next_id
    EXPECT_EAX 4
    xor ecx, ecx
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    xor ecx, ecx
    lea rdx, [rel id_out]
    call identity_runtime_get_track_id
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_QWORD id_out, 3
    mov ecx, 1
    lea rdx, [rel path_a_equivalent]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 1
    lea rdx, [rel id_out]
    call identity_runtime_get_track_id
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_QWORD id_out, 1
    call identity_runtime_flush
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_DWORD g_identity_runtime_save_attempts, 0
    call identity_runtime_tidy

    ; 7：损坏的既有册只诊断，不创建覆盖它的新册。
    mov rcx, [rel bad_path]
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_CORRUPT
    EXPECT_DWORD g_identity_runtime_state, 2
    EXPECT_DWORD g_identity_runtime_load_status, TRACK_IDENTITY_CORRUPT
    EXPECT_DWORD g_identity_runtime_save_blocked, 1
    xor ecx, ecx
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_INVALID
    call identity_runtime_flush
    EXPECT_EAX TRACK_IDENTITY_INVALID
    EXPECT_DWORD g_identity_runtime_save_attempts, 0
    call identity_runtime_tidy
    EXPECT_EAX TRACK_IDENTITY_OK

    ; 8：先建立有效册，再用同名目录迫使后续原子保存失败。
    mov rcx, [rel fail_path]
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_OK
    call identity_runtime_flush
    EXPECT_EAX TRACK_IDENTITY_OK
    mov rcx, [rel fail_path]
    call [__imp_DeleteFileW]
    test eax, eax
    jnz .failure_path_cleared
    inc dword [rel fail_count]
.failure_path_cleared:
    mov rcx, [rel fail_path]
    xor edx, edx
    call [__imp_CreateDirectoryW]
    test eax, eax
    jnz .failure_dir_ready
    inc dword [rel fail_count]
.failure_dir_ready:

    xor ecx, ecx
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_CREATED
    call identity_runtime_flush
    EXPECT_EAX TRACK_IDENTITY_IO_ERROR
    EXPECT_DWORD g_identity_runtime_pending_save, 1
    EXPECT_DWORD g_identity_runtime_save_failures, 1
    EXPECT_DWORD g_identity_runtime_last_status, TRACK_IDENTITY_IO_ERROR
    xor ecx, ecx
    lea rdx, [rel id_out]
    call identity_runtime_get_track_id
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_QWORD id_out, 1

    ; 9：清库写失败时恢复前像，不墓碑化内存映射；旧哨兵文件全程不归本模块修改。
    call identity_runtime_prepare_clear
    EXPECT_EAX TRACK_IDENTITY_IO_ERROR
    call identity_runtime_get_generation
    EXPECT_EAX 1
    call identity_runtime_get_next_id
    EXPECT_EAX 2
    xor ecx, ecx
    lea rdx, [rel id_out]
    call identity_runtime_get_track_id
    EXPECT_EAX TRACK_IDENTITY_OK
    EXPECT_QWORD id_out, 1
    mov ecx, 0
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    EXPECT_DWORD g_identity_runtime_pending_save, 1
    EXPECT_DWORD g_identity_runtime_last_status, TRACK_IDENTITY_FOUND

    call identity_runtime_tidy
    EXPECT_EAX TRACK_IDENTITY_IO_ERROR
    mov eax, [rel g_identity_runtime_save_attempts]
    mov [rel id_out], rax
    call identity_runtime_tidy
    EXPECT_EAX TRACK_IDENTITY_OK
    mov eax, [rel g_identity_runtime_save_attempts]
    cmp eax, [rel id_out]
    je .repeat_tidy_idempotent
    inc dword [rel fail_count]
.repeat_tidy_idempotent:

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
