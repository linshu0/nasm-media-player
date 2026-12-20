; ============================================================
; FEAT05 v2：独立身份册文件 IO（不接生产）
;
; load_or_migrate(rcx=v1_path, rdx=v2_path, r8=buffers)：
;   buffers[0] = IDV2_FILE_SIZE 输出册
;   buffers[1] = IDV2_FILE_SIZE 工作缓冲
;   buffers[2] = TRACK_IDENTITY_FILE_SIZE v1 工作缓冲
; 成功读取 v2 返回 OK；首次迁移成功返回 MIGRATED；两者都不存在时只在
; 输出缓冲建立空 v2 并返回 ABSENT。错误不覆盖 v2、v1 或输出册。
;
; 首次迁移把完整 v1 原子写到 v1_path + ".bak"，已有备份必须先通过真实
; v1 校验并与当前 v1 逐字节相等；随后以不替换目标的方式原子创建 v2。
; save(rcx=v2 册, rdx=v2_path) 复用 write_file_atomic，失败保留旧 v2。
; ============================================================

%ifndef TRACK_IDENTITY_V2_STORE_INC
%define TRACK_IDENTITY_V2_STORE_INC

%include "track_identity_v2.inc"

default rel

IDV2_STORE_OK             equ 0
IDV2_STORE_MIGRATED       equ 1
IDV2_STORE_ABSENT         equ 2
IDV2_STORE_CORRUPT        equ 3
IDV2_STORE_FUTURE         equ 4
IDV2_STORE_IO             equ 5
IDV2_STORE_INVALID        equ 6

; 备份名由调用者路径派生；这里只规定路径缓冲容量。
IDV2_STORE_PATH_CHARS     equ 1040

global identity_v2_store_load_or_migrate, identity_v2_store_save

extern identity_validate
extern write_file_atomic
extern __imp_CreateFileW, __imp_GetFileSizeEx, __imp_ReadFile
extern __imp_WriteFile, __imp_FlushFileBuffers, __imp_CloseHandle
extern __imp_MoveFileExW, __imp_DeleteFileW, __imp_GetLastError

section .data

idv2s_bak_suffix: db '.', 'b', 'a', 'k', 0
idv2s_tmp_suffix: db '.', 't', 'm', 'p', 0

section .text

; rcx=输出，rdx=基路径，r8=ASCII 后缀，r9d=输出容量（含终止符）。
; 成功返回 eax=字符数；溢出或空参数返回 -1。
idv2s_build_leaf:
    push rsi
    push rdi
    test rcx, rcx
    jz .bad
    test rdx, rdx
    jz .bad
    test r8, r8
    jz .bad
    cmp r9d, 2
    jb .bad
    mov rdi, rcx
    mov rsi, rdx
    xor eax, eax
.copy:
    movzx r10d, word [rsi]
    test r10d, r10d
    jz .suffix
    mov edx, r9d
    dec edx
    cmp eax, edx
    jae .bad
    mov word [rdi], r10w
    add rsi, 2
    add rdi, 2
    inc eax
    jmp .copy
.suffix:
    mov r11, r8
.suffix_loop:
    movzx r10d, byte [r11]
    test r10d, r10d
    jz .done
    mov edx, r9d
    dec edx
    cmp eax, edx
    jae .bad
    mov word [rdi], r10w
    add rdi, 2
    inc r11
    inc eax
    jmp .suffix_loop
.done:
    mov word [rdi], 0
    pop rdi
    pop rsi
    ret
.bad:
    mov eax, -1
    pop rdi
    pop rsi
    ret

; rcx=路径，rdx=调用者缓冲，r8d=精确期望长度。
; 返回 STORE_OK/ABSENT/CORRUPT/IO。只有完整读取且长度正确才改动缓冲。
idv2s_read_exact:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    sub rsp, 0x50
    mov rbx, rcx
    mov rsi, rdx
    mov r12d, r8d
    test rbx, rbx
    jz .invalid
    test rsi, rsi
    jz .invalid

    mov rcx, rbx
    mov edx, 0x80000000
    mov r8d, 7
    xor r9d, r9d
    mov qword [rsp + 0x20], 3
    mov qword [rsp + 0x28], 0x80
    mov qword [rsp + 0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    jne .opened
    call [__imp_GetLastError]
    cmp eax, 2
    je .absent
    cmp eax, 3
    je .absent
    mov eax, IDV2_STORE_IO
    jmp .done
.opened:
    mov r13, rax
    mov rcx, rax
    lea rdx, [rsp + 0x38]
    call [__imp_GetFileSizeEx]
    test eax, eax
    jz .close_io
    mov eax, r12d
    cmp [rsp + 0x38], rax
    jne .close_corrupt

    xor r12d, r12d
.read_loop:
    mov rdx, rsi
    ; 精确长度已经与调用者期望值比较；低 DWORD 足够容纳两个固定布局。
    mov r8d, [rsp + 0x38]
    cmp r12d, r8d
    jae .close_ok
    sub r8d, r12d
    mov eax, r12d
    add rdx, rax
    mov rcx, r13
    lea r9, [rsp + 0x48]
    mov qword [rsp + 0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .close_io
    mov eax, [rsp + 0x48]
    test eax, eax
    jz .close_io
    mov edx, [rsp + 0x38]
    sub edx, r12d
    cmp eax, edx
    ja .close_io
    add r12d, eax
    jmp .read_loop
.close_ok:
    mov rcx, r13
    call [__imp_CloseHandle]
    test eax, eax
    jz .io
    mov eax, IDV2_STORE_OK
    jmp .done
.close_corrupt:
    mov rcx, r13
    call [__imp_CloseHandle]
    mov eax, IDV2_STORE_CORRUPT
    jmp .done
.close_io:
    mov rcx, r13
    call [__imp_CloseHandle]
.io:
    mov eax, IDV2_STORE_IO
    jmp .done
.absent:
    mov eax, IDV2_STORE_ABSENT
    jmp .done
.invalid:
    mov eax, IDV2_STORE_INVALID
.done:
    add rsp, 0x50
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=固定长度文件字节。先区分未来版本与损坏，不信任其余册头。
idv2s_classify_v2:
    mov rax, IDV2_MAGIC
    cmp [rcx + IDV2_HDR_MAGIC_GEN], rax
    jne .corrupt
    mov eax, [rcx + IDV2_HDR_VERSION]
    cmp eax, IDV2_VERSION
    ja .future
    jne .corrupt
    mov eax, IDV2_STORE_OK
    ret
.future:
    mov eax, IDV2_STORE_FUTURE
    ret
.corrupt:
    mov eax, IDV2_STORE_CORRUPT
    ret

; rcx=固定长度 v1 文件字节。
idv2s_classify_v1:
    mov rax, TRACK_IDENTITY_MAGIC
    cmp [rcx + TRACK_IDENTITY_HDR_MAGIC_GEN], rax
    jne .corrupt
    mov eax, [rcx + TRACK_IDENTITY_HDR_VERSION]
    cmp eax, TRACK_IDENTITY_VERSION
    ja .future
    jne .corrupt
    mov eax, IDV2_STORE_OK
    ret
.future:
    mov eax, IDV2_STORE_FUTURE
    ret
.corrupt:
    mov eax, IDV2_STORE_CORRUPT
    ret

; rcx=a，rdx=b，r8d=qword 数；相等返回 1。
idv2s_equal:
    test r8d, r8d
    jz .yes
.loop:
    mov rax, [rcx]
    cmp rax, [rdx]
    jne .no
    add rcx, 8
    add rdx, 8
    dec r8d
    jnz .loop
.yes:
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

; rcx=目标路径，rdx=完整字节，r8d=长度。创建唯一本次临时文件，写满并
; 刷盘，再以不替换目标的 MoveFileEx 发布。只清理本次成功创建的临时文件。
; 成功返回 1；任何失败保留原目标并清理本次临时文件。
idv2s_write_new_atomic:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x8B0
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    mov qword [rsp + 0x40], -1
    mov dword [rsp + 0x48], 0

    lea rcx, [rsp + 0x90]
    mov rdx, rbx
    lea r8, [rel idv2s_tmp_suffix]
    mov r9d, IDV2_STORE_PATH_CHARS
    call idv2s_build_leaf
    test eax, eax
    js .fail

    lea rcx, [rsp + 0x90]
    mov edx, 0x40000000
    xor r8d, r8d
    xor r9d, r9d
    mov qword [rsp + 0x20], 1
    mov qword [rsp + 0x28], 0x80
    mov qword [rsp + 0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .fail
    mov [rsp + 0x40], rax
    mov dword [rsp + 0x48], 1

    mov rcx, rax
    mov rdx, rsi
    mov r8d, edi
    lea r9, [rsp + 0x50]
    mov qword [rsp + 0x20], 0
    call [__imp_WriteFile]
    test eax, eax
    jz .fail_close
    cmp [rsp + 0x50], edi
    jne .fail_close
    mov rcx, [rsp + 0x40]
    call [__imp_FlushFileBuffers]
    test eax, eax
    jz .fail_close
    mov rcx, [rsp + 0x40]
    call [__imp_CloseHandle]
    mov qword [rsp + 0x40], -1
    test eax, eax
    jz .fail_cleanup

    lea rcx, [rsp + 0x90]
    mov rdx, rbx
    mov r8d, 8
    call [__imp_MoveFileExW]
    test eax, eax
    jz .fail_cleanup
    mov eax, 1
    add rsp, 0x8B0
    pop rdi
    pop rsi
    pop rbx
    ret
.fail_close:
    mov rcx, [rsp + 0x40]
    call [__imp_CloseHandle]
    mov qword [rsp + 0x40], -1
.fail_cleanup:
    cmp dword [rsp + 0x48], 0
    je .fail
    lea rcx, [rsp + 0x90]
    call [__imp_DeleteFileW]
.fail:
    xor eax, eax
    add rsp, 0x8B0
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=v1_path，rdx=v2_path，r8=buffers。详见文件头。
identity_v2_store_load_or_migrate:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    sub rsp, 0x880
    mov r12, rcx
    mov r13, rdx
    mov rbx, r8
    test r12, r12
    jz .invalid
    test r13, r13
    jz .invalid
    test rbx, rbx
    jz .invalid
    mov rdi, [rbx + 16]
    mov rsi, [rbx + 8]
    mov rax, [rbx]
    test rax, rax
    jz .invalid
    test rsi, rsi
    jz .invalid
    test rdi, rdi
    jz .invalid
    mov [rsp + 0x20], rax

    mov rcx, r13
    mov rdx, rsi
    mov r8d, IDV2_FILE_SIZE
    call idv2s_read_exact
    cmp eax, IDV2_STORE_ABSENT
    je .maybe_migrate
    cmp eax, IDV2_STORE_OK
    jne .done
    mov rcx, rsi
    call idv2s_classify_v2
    cmp eax, IDV2_STORE_OK
    jne .done
    mov rcx, [rsp + 0x20]
    mov rdx, rsi
    mov r8d, IDV2_FILE_SIZE
    call identity_v2_deserialize
    test eax, eax
    jz .ok
    mov eax, IDV2_STORE_CORRUPT
    jmp .done
.ok:
    mov eax, IDV2_STORE_OK
    jmp .done

.maybe_migrate:
    mov rcx, r12
    mov rdx, rdi
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call idv2s_read_exact
    cmp eax, IDV2_STORE_ABSENT
    je .no_files
    cmp eax, IDV2_STORE_OK
    jne .done
    mov rcx, rdi
    call idv2s_classify_v1
    cmp eax, IDV2_STORE_OK
    jne .done
    ; 固定长度文件字节就是 v1 册布局；真实 v1 validate 全验通过后才允许迁移。
    mov rcx, rdi
    call identity_validate
    test eax, eax
    jz .v1_valid
    mov eax, IDV2_STORE_CORRUPT
    jmp .done

.v1_valid:
    ; v1_path + ".bak" 必须先存在且与当前 v1 完全相同；无备份则先写备份。
    lea rcx, [rsp + 0x40]
    mov rdx, r12
    lea r8, [rel idv2s_bak_suffix]
    mov r9d, IDV2_STORE_PATH_CHARS
    call idv2s_build_leaf
    test eax, eax
    js .invalid
    lea rcx, [rsp + 0x40]
    mov rdx, rsi
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call idv2s_read_exact
    cmp eax, IDV2_STORE_OK
    je .verify_backup
    cmp eax, IDV2_STORE_ABSENT
    jne .done
    lea rcx, [rsp + 0x40]
    mov rdx, rdi
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call idv2s_write_new_atomic
    test eax, eax
    jz .io
    jmp .backup_ready

.verify_backup:
    mov rcx, rsi
    mov rdx, rdi
    mov r8d, TRACK_IDENTITY_FILE_SIZE / 8
    call idv2s_equal
    test eax, eax
    jz .corrupt
    mov rcx, rsi
    call identity_validate
    test eax, eax
    jnz .corrupt

.backup_ready:
    mov rcx, rsi
    mov rdx, rdi
    call identity_v2_migrate_from_v1
    test eax, eax
    jnz .corrupt
    mov rcx, rsi
    call identity_v2_validate
    test eax, eax
    jnz .corrupt
    mov rcx, r13
    mov rdx, rsi
    mov r8d, IDV2_FILE_SIZE
    call idv2s_write_new_atomic
    test eax, eax
    jz .io
    mov rax, [rsp + 0x20]
    mov rcx, rax
    mov rdx, rsi
    mov r8d, IDV2_FILE_SIZE
    call identity_v2_deserialize
    test eax, eax
    jnz .corrupt
    mov eax, IDV2_STORE_MIGRATED
    jmp .done

.no_files:
    mov rcx, [rsp + 0x20]
    call identity_v2_init
    test eax, eax
    jnz .invalid
    mov eax, IDV2_STORE_ABSENT
    jmp .done
.corrupt:
    mov eax, IDV2_STORE_CORRUPT
    jmp .done
.io:
    mov eax, IDV2_STORE_IO
    jmp .done
.invalid:
    mov eax, IDV2_STORE_INVALID
.done:
    add rsp, 0x880
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=有效 v2 册，rdx=v2_path。复用生产原子写工具，但不接生产调用点。
identity_v2_store_save:
    push rbx
    push rsi
    sub rsp, 0x28
    mov rbx, rcx
    mov rsi, rdx
    test rbx, rbx
    jz .invalid
    test rsi, rsi
    jz .invalid
    mov rcx, rbx
    call identity_v2_validate
    test eax, eax
    jnz .corrupt
    mov rcx, rsi
    mov rdx, rbx
    mov r8d, IDV2_FILE_SIZE
    call write_file_atomic
    test eax, eax
    jz .io
    mov eax, IDV2_STORE_OK
    jmp .done
.corrupt:
    mov eax, IDV2_STORE_CORRUPT
    jmp .done
.io:
    mov eax, IDV2_STORE_IO
    jmp .done
.invalid:
    mov eax, IDV2_STORE_INVALID
.done:
    add rsp, 0x28
    pop rsi
    pop rbx
    ret

%endif
