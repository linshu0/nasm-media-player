bits 64
default rel

%include "track_identity_v2_store.inc"

extern identity_init, identity_register_path, identity_save, identity_serialize
extern __imp_ExitProcess, __imp_CreateFileW, __imp_WriteFile
extern __imp_FlushFileBuffers, __imp_CloseHandle, __imp_DeleteFileW
extern __imp_GetFileAttributesW

global feat05_identity_v2_store_entry

%macro MUST_EAX 2
    cmp eax, %1
    je %%ok
    mov ecx, %2
    call [__imp_ExitProcess]
%%ok:
%endmacro

%macro MUST_TRUE 2
    test eax, eax
    jnz %%ok
    mov ecx, %2
    call [__imp_ExitProcess]
%%ok:
%endmacro

section .bss
align 16
v2_out:        resb IDV2_FILE_SIZE
v2_work:       resb IDV2_FILE_SIZE
v2_expected:   resb IDV2_FILE_SIZE
v2_saved:      resb IDV2_FILE_SIZE
v1_work:       resb TRACK_IDENTITY_FILE_SIZE
v1_book:       resb TRACK_IDENTITY_FILE_SIZE
v1_saved:      resb TRACK_IDENTITY_FILE_SIZE
v1_bad:        resb TRACK_IDENTITY_FILE_SIZE
id_out:        resq 1
buffers:       resq 3
lock_handle:   resq 1

section .data
path_a: dw 'C',':','\','M','u','s','i','c','\','A','.','f','l','a','c',0
path_b: dw 'c',':','/','m','u','s','i','c','/','b','.','m','p','3',0
path_c: dw 'c',':','/','m','u','s','i','c','/','c','.','w','a','v',0
path_new: dw 'c',':','/','m','u','s','i','c','/','n','e','w','.','o','g','g',0

; “数据”目录验证 Unicode 路径；其余路径隔开各故障场景。
u_v1: dw 0x6570,0x636E,'\','t','r','a','c','k','_','i','d','s','_','v','1','.','d','a','t',0
u_v2: dw 0x6570,0x636E,'\','t','r','a','c','k','_','i','d','s','_','v','2','.','d','a','t',0
u_bak: dw 0x6570,0x636E,'\','t','r','a','c','k','_','i','d','s','_','v','1','.','d','a','t','.','b','a','k',0
c_v1: dw 'c','_','v','1','.','d','a','t',0
c_v2: dw 'c','_','v','2','.','d','a','t',0
c_tmp: dw 'c','_','v','2','.','d','a','t','.','t','m','p',0
f_v1: dw 'f','_','v','1','.','d','a','t',0
f_v2: dw 'f','_','v','2','.','d','a','t',0
f_bak: dw 'f','_','v','1','.','d','a','t','.','b','a','k',0
t_v1: dw 't','_','v','1','.','d','a','t',0
t_v2: dw 't','_','v','2','.','d','a','t',0
t_bak: dw 't','_','v','1','.','d','a','t','.','b','a','k',0
dv1: dw 'd','v','1','.','d','a','t',0
dv2: dw 'd','v','2','.','d','a','t',0
dbak: dw 'd','v','1','.','d','a','t','.','b','a','k',0
fv1: dw 'f','v','1','.','d','a','t',0
fv2: dw 'f','v','2','.','d','a','t',0
fbak: dw 'f','v','1','.','d','a','t','.','b','a','k',0
n_v1: dw 'n','_','v','1','.','d','a','t',0
n_v2: dw 'n','_','v','2','.','d','a','t',0
n_bak: dw 'n','_','v','1','.','d','a','t','.','b','a','k',0
mf_v1: dw 'm','f','_','v','1','.','d','a','t',0
mf_v2: dw 'm','f','_','v','2','.','d','a','t',0
mf_bak: dw 'm','f','_','v','1','.','d','a','t','.','b','a','k',0
s_v2: dw 's','_','v','2','.','d','a','t',0
s_expected: dw 's','e','.','d','a','t',0
s_tmp: dw 's','_','v','2','.','d','a','t','.','t','m','p',0

section .text

; rcx=缓冲，r8d=qword 数；填入哨兵。
test_fill_pattern:
    mov rdi, rcx
    mov ecx, r8d
    mov rax, 0xA5A5A5A5A5A5A5A5
    cld
    rep stosq
    ret

; rcx=缓冲，r8d=qword 数；仍全是哨兵返回 1。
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

; rcx=目标，rdx=源，r8d=qword 数。
test_copy:
    mov rdi, rcx
    mov rsi, rdx
    mov ecx, r8d
    cld
    rep movsq
    ret

; rcx=a，rdx=b，r8d=qword 数；相同返回 1。
test_equal:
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

; rcx=路径，rdx=字节，r8d=长度；测试直接写夹具（同步写满并关闭）。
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

; rcx=路径；文件/目录存在返回 1。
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

; 读取固定 v2 文件并与指定快照比较。rcx=路径，rdx=快照。
test_v2_file_equals:
    push rbx
    sub rsp, 0x20
    mov rbx, rdx
    mov rdx, v2_work
    mov r8d, IDV2_FILE_SIZE
    call idv2s_read_exact
    cmp eax, IDV2_STORE_OK
    jne .no
    mov rcx, v2_work
    mov rdx, rbx
    mov r8d, IDV2_FILE_SIZE / 8
    call test_equal
    add rsp, 0x20
    pop rbx
    ret
.no:
    add rsp, 0x20
    xor eax, eax
    pop rbx
    ret

; 读取固定 v1 文件并与默认 v1 快照比较。rcx=路径。
test_v1_file_equals_saved:
    push rbx
    sub rsp, 0x20
    lea rbx, [rel v1_saved]
    mov rdx, v1_work
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call idv2s_read_exact
    cmp eax, IDV2_STORE_OK
    jne .no
    mov rcx, v1_work
    mov rdx, rbx
    mov r8d, TRACK_IDENTITY_FILE_SIZE / 8
    call test_equal
    add rsp, 0x20
    pop rbx
    ret
.no:
    add rsp, 0x20
    pop rbx
    xor eax, eax
    ret

; 主流程；错误码是测试步骤号，Python 只报告一次。
feat05_identity_v2_store_entry:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x40
    lea rax, [rel v2_out]
    mov [rel buffers], rax
    lea rax, [rel v2_work]
    mov [rel buffers + 8], rax
    lea rax, [rel v1_work]
    mov [rel buffers + 16], rax

    ; 真实 v1 内存册 -> v1 文件与迁移期望字节。
    lea rcx, [rel v1_book]
    call identity_init
    MUST_EAX TRACK_IDENTITY_OK, 1
    lea rcx, [rel v1_book]
    lea rdx, [rel path_a]
    lea r8, [rel id_out]
    call identity_register_path
    MUST_EAX TRACK_IDENTITY_CREATED, 2
    lea rcx, [rel v1_book]
    lea rdx, [rel path_b]
    lea r8, [rel id_out]
    call identity_register_path
    MUST_EAX TRACK_IDENTITY_CREATED, 3
    lea rcx, [rel v1_book]
    lea rdx, [rel path_c]
    lea r8, [rel id_out]
    call identity_register_path
    MUST_EAX TRACK_IDENTITY_CREATED, 4
    lea rcx, [rel v1_book]
    lea rdx, [rel v1_saved]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_serialize
    MUST_EAX TRACK_IDENTITY_OK, 5
    lea rcx, [rel v2_expected]
    lea rdx, [rel v1_saved]
    call identity_v2_migrate_from_v1
    MUST_EAX IDV2_OK, 6

    ; Unicode 路径首次迁移：完整 v2、v1 不变、备份完全相同。
    lea rcx, [rel v1_book]
    lea rdx, [rel u_v1]
    call identity_save
    MUST_EAX TRACK_IDENTITY_OK, 7
    lea rcx, [rel u_v1]
    lea rdx, [rel u_v2]
    lea r8, [rel buffers]
    call identity_v2_store_load_or_migrate
    MUST_EAX IDV2_STORE_MIGRATED, 8
    lea rcx, [rel u_v2]
    lea rdx, [rel v2_expected]
    call test_v2_file_equals
    MUST_TRUE eax, 9
    lea rcx, [rel v2_out]
    lea rdx, [rel v2_expected]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_equal
    MUST_TRUE eax, 10
    lea rcx, [rel u_v1]
    call test_v1_file_equals_saved
    MUST_TRUE eax, 11
    lea rcx, [rel u_bak]
    call test_v1_file_equals_saved
    MUST_TRUE eax, 12

    ; 已有 v2 只加载；v1 不改。随后保存一个修改册，再加载仍不重迁移。
    lea rcx, [rel u_v1]
    lea rdx, [rel u_v2]
    lea r8, [rel buffers]
    call identity_v2_store_load_or_migrate
    MUST_EAX IDV2_STORE_OK, 13
    lea rcx, [rel u_v1]
    lea rdx, [rel u_v2]
    lea r8, [rel buffers]
    call identity_v2_store_load_or_migrate
    MUST_EAX IDV2_STORE_OK, 14
    lea rcx, [rel v2_out]
    lea rdx, [rel path_new]
    lea r8, [rel id_out]
    call identity_v2_register_path
    MUST_EAX IDV2_CREATED, 15
    lea rcx, [rel v2_out]
    lea rdx, [rel v2_saved]
    mov r8d, IDV2_FILE_SIZE
    call identity_v2_serialize
    MUST_EAX IDV2_OK, 16
    lea rcx, [rel v2_out]
    lea rdx, [rel u_v2]
    call identity_v2_store_save
    MUST_EAX IDV2_STORE_OK, 17
    lea rcx, [rel u_v1]
    lea rdx, [rel u_v2]
    lea r8, [rel buffers]
    call identity_v2_store_load_or_migrate
    MUST_EAX IDV2_STORE_OK, 18
    lea rcx, [rel v2_out]
    lea rdx, [rel v2_saved]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_equal
    MUST_TRUE eax, 19
    lea rcx, [rel u_v1]
    call test_v1_file_equals_saved
    MUST_TRUE eax, 20

    ; 回滚由删除 v2 完成；v1 和备份不动，可再次迁移且备份校验通过。
    lea rcx, [rel u_v2]
    call [__imp_DeleteFileW]
    MUST_TRUE eax, 21
    lea rcx, [rel u_v1]
    lea rdx, [rel u_v2]
    lea r8, [rel buffers]
    call identity_v2_store_load_or_migrate
    MUST_EAX IDV2_STORE_MIGRATED, 22
    lea rcx, [rel u_v2]
    lea rdx, [rel v2_expected]
    call test_v2_file_equals
    MUST_TRUE eax, 23
    lea rcx, [rel u_v1]
    call test_v1_file_equals_saved
    MUST_TRUE eax, 24
    lea rcx, [rel u_bak]
    call test_v1_file_equals_saved
    MUST_TRUE eax, 25

    ; 当前 magic 损坏：拒绝、目标保持哨兵、原文件不覆盖。
    lea rcx, [rel v1_book]
    lea rdx, [rel c_v1]
    call identity_save
    MUST_EAX TRACK_IDENTITY_OK, 26
    lea rcx, [rel v2_saved]
    lea rdx, [rel v2_expected]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_copy
    xor byte [rel v2_saved], 1
    lea rcx, [rel c_v2]
    lea rdx, [rel v2_saved]
    mov r8d, IDV2_FILE_SIZE
    call test_write_any
    MUST_TRUE eax, 27
    lea rcx, [rel v2_out]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel c_v1]
    lea rdx, [rel c_v2]
    lea r8, [rel buffers]
    call identity_v2_store_load_or_migrate
    MUST_EAX IDV2_STORE_CORRUPT, 28
    lea rcx, [rel c_v2]
    lea rdx, [rel v2_saved]
    call test_v2_file_equals
    MUST_TRUE eax, 29
    lea rcx, [rel v2_out]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_pattern_unchanged
    MUST_TRUE eax, 30
    lea rcx, [rel c_tmp]
    call test_exists
    test eax, eax
    jnz .fail_31

    ; 当前 magic + 未来 version：独立 FUTURE，仍不写目标或任何备份。
    lea rcx, [rel v1_book]
    lea rdx, [rel f_v1]
    call identity_save
    MUST_EAX TRACK_IDENTITY_OK, 32
    lea rcx, [rel v2_saved]
    lea rdx, [rel v2_expected]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_copy
    mov dword [rel v2_saved + IDV2_HDR_VERSION], IDV2_VERSION + 1
    lea rcx, [rel f_v2]
    lea rdx, [rel v2_saved]
    mov r8d, IDV2_FILE_SIZE
    call test_write_any
    MUST_TRUE eax, 33
    lea rcx, [rel v2_out]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel f_v1]
    lea rdx, [rel f_v2]
    lea r8, [rel buffers]
    call identity_v2_store_load_or_migrate
    MUST_EAX IDV2_STORE_FUTURE, 34
    lea rcx, [rel f_v2]
    lea rdx, [rel v2_saved]
    call test_v2_file_equals
    MUST_TRUE eax, 35
    lea rcx, [rel v2_out]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_pattern_unchanged
    MUST_TRUE eax, 36
    lea rcx, [rel f_bak]
    call test_exists
    test eax, eax
    jnz .fail_37

    ; 截断 v2：size 校验拒绝，不回落迁移。
    lea rcx, [rel v1_book]
    lea rdx, [rel t_v1]
    call identity_save
    MUST_EAX TRACK_IDENTITY_OK, 38
    lea rcx, [rel t_v2]
    lea rdx, [rel v2_expected]
    mov r8d, 10
    call test_write_any
    MUST_TRUE eax, 39
    lea rcx, [rel v2_out]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel t_v1]
    lea rdx, [rel t_v2]
    lea r8, [rel buffers]
    call identity_v2_store_load_or_migrate
    MUST_EAX IDV2_STORE_CORRUPT, 40
    lea rcx, [rel v2_out]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_pattern_unchanged
    MUST_TRUE eax, 41
    lea rcx, [rel t_bak]
    call test_exists
    test eax, eax
    jnz .fail_42

    ; v1 坏 magic 且 v2 缺失：拒绝且不创建 v2/备份，也不覆盖 v1。
    lea rcx, [rel v1_bad]
    lea rdx, [rel v1_saved]
    mov r8d, TRACK_IDENTITY_FILE_SIZE / 8
    call test_copy
    xor byte [rel v1_bad], 1
    lea rcx, [rel dv1]
    lea rdx, [rel v1_bad]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call test_write_any
    MUST_TRUE eax, 43
    lea rcx, [rel v2_out]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel dv1]
    lea rdx, [rel dv2]
    lea r8, [rel buffers]
    call identity_v2_store_load_or_migrate
    MUST_EAX IDV2_STORE_CORRUPT, 44
    lea rcx, [rel dv1]
    lea rdx, [rel v1_work]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call idv2s_read_exact
    MUST_EAX IDV2_STORE_OK, 45
    lea rcx, [rel v1_work]
    lea rdx, [rel v1_bad]
    mov r8d, TRACK_IDENTITY_FILE_SIZE / 8
    call test_equal
    MUST_TRUE eax, 46
    lea rcx, [rel dv2]
    call test_exists
    test eax, eax
    jnz .fail_47
    lea rcx, [rel dbak]
    call test_exists
    test eax, eax
    jnz .fail_48

    ; v1 未来版本同样不自动覆盖或迁移。
    lea rcx, [rel v1_bad]
    lea rdx, [rel v1_saved]
    mov r8d, TRACK_IDENTITY_FILE_SIZE / 8
    call test_copy
    mov dword [rel v1_bad + TRACK_IDENTITY_HDR_VERSION], TRACK_IDENTITY_VERSION + 1
    lea rcx, [rel fv1]
    lea rdx, [rel v1_bad]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call test_write_any
    MUST_TRUE eax, 49
    lea rcx, [rel fv1]
    lea rdx, [rel fv2]
    lea r8, [rel buffers]
    call identity_v2_store_load_or_migrate
    MUST_EAX IDV2_STORE_FUTURE, 50
    lea rcx, [rel fv2]
    call test_exists
    test eax, eax
    jnz .fail_51
    lea rcx, [rel fbak]
    call test_exists
    test eax, eax
    jnz .fail_52

    ; 两文件都缺失：输出初始化空 v2、返回 ABSENT、不写盘；新册保存无需备份。
    lea rcx, [rel v2_out]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel n_v1]
    lea rdx, [rel n_v2]
    lea r8, [rel buffers]
    call identity_v2_store_load_or_migrate
    MUST_EAX IDV2_STORE_ABSENT, 53
    lea rcx, [rel v2_out]
    call identity_v2_validate
    MUST_EAX IDV2_OK, 54
    lea rcx, [rel n_v2]
    call test_exists
    test eax, eax
    jnz .fail_55
    lea rcx, [rel v2_out]
    lea rdx, [rel n_v2]
    call identity_v2_store_save
    MUST_EAX IDV2_STORE_OK, 56
    lea rcx, [rel n_bak]
    call test_exists
    test eax, eax
    jnz .fail_57

    ; 迁移最终发布失败：用预先存在的 .tmp 目录迫使 CREATE_NEW 失败。
    ; 备份可在重试时复用；v2 不存在，输出册和 v1 不变，无半写文件。
    lea rcx, [rel v1_book]
    lea rdx, [rel mf_v1]
    call identity_save
    MUST_EAX TRACK_IDENTITY_OK, 58
    lea rcx, [rel v2_out]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_fill_pattern
    lea rcx, [rel mf_v1]
    lea rdx, [rel mf_v2]
    lea r8, [rel buffers]
    call identity_v2_store_load_or_migrate
    MUST_EAX IDV2_STORE_IO, 59
    lea rcx, [rel v2_out]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_pattern_unchanged
    MUST_TRUE eax, 60
    lea rcx, [rel mf_v1]
    call test_v1_file_equals_saved
    MUST_TRUE eax, 61
    lea rcx, [rel mf_bak]
    call test_v1_file_equals_saved
    MUST_TRUE eax, 62
    lea rcx, [rel mf_v2]
    call test_exists
    test eax, eax
    jnz .fail_63

    ; 保存失败：只读共享锁阻止原子替换；旧 v2 完整、临时文件已清理。
    lea rcx, [rel s_expected]
    lea rdx, [rel v2_expected]
    mov r8d, IDV2_FILE_SIZE
    call test_write_any
    MUST_TRUE eax, 64
    lea rcx, [rel v2_expected]
    lea rdx, [rel s_v2]
    call identity_v2_store_save
    MUST_EAX IDV2_STORE_OK, 65
    lea rcx, [rel v2_out]
    lea rdx, [rel v2_expected]
    mov r8d, IDV2_FILE_SIZE / 8
    call test_copy
    lea rcx, [rel v2_out]
    lea rdx, [rel path_new]
    lea r8, [rel id_out]
    call identity_v2_register_path
    MUST_EAX IDV2_CREATED, 66
    lea rcx, [rel s_v2]
    mov edx, 0x80000000
    mov r8d, 1
    xor r9d, r9d
    mov qword [rsp + 0x20], 3
    mov qword [rsp + 0x28], 0x80
    mov qword [rsp + 0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .fail_67
    mov [rel lock_handle], rax
    lea rcx, [rel v2_out]
    lea rdx, [rel s_v2]
    call identity_v2_store_save
    MUST_EAX IDV2_STORE_IO, 68
    mov rcx, [rel lock_handle]
    call [__imp_CloseHandle]
    MUST_TRUE eax, 69
    lea rcx, [rel s_v2]
    lea rdx, [rel v2_expected]
    call test_v2_file_equals
    MUST_TRUE eax, 70
    lea rcx, [rel s_tmp]
    call test_exists
    test eax, eax
    jnz .fail_71

    xor ecx, ecx
    call [__imp_ExitProcess]

.fail_31: mov ecx, 31
    call [__imp_ExitProcess]
.fail_37: mov ecx, 37
    call [__imp_ExitProcess]
.fail_42: mov ecx, 42
    call [__imp_ExitProcess]
.fail_47: mov ecx, 47
    call [__imp_ExitProcess]
.fail_48: mov ecx, 48
    call [__imp_ExitProcess]
.fail_51: mov ecx, 51
    call [__imp_ExitProcess]
.fail_52: mov ecx, 52
    call [__imp_ExitProcess]
.fail_55: mov ecx, 55
    call [__imp_ExitProcess]
.fail_57: mov ecx, 57
    call [__imp_ExitProcess]
.fail_63: mov ecx, 63
    call [__imp_ExitProcess]
.fail_67: mov ecx, 67
    call [__imp_ExitProcess]
.fail_71: mov ecx, 71
    call [__imp_ExitProcess]
