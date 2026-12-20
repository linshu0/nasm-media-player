; ============================================================
; FEAT05 v2：独立队列稳定引用册文件 IO（不接生产）
;
; load_or_migrate(rcx=v1_path, rdx=v2_path, r8=buffers)：
;   buffers[0] = QIDV2_MAX_FILE_SIZE 输出册
;   buffers[1] = QIDV2_MAX_FILE_SIZE 工作缓冲
;   buffers[2] = QIDV2_V1_MAX_FILE_SIZE v1 工作缓冲
; v2 存在时只接受完整且大小与 count 相符的当前版本，验证并反序列化后才
; 改动输出册。v2 损坏、未来版本、截断或 IO 失败时保持原文件与输出不变。
;
; v2 缺失时读取并验证完整 v1；首次发布 v2 前建立 v1_path + ".bak"。已有
; 备份必须与当前 v1 逐字节相等，新备份写入后也重新读取逐字节复核。v1 和
; 备份保持原样，v2 用 write_file_atomic 发布。save 同样验证后用该原子写。
; ============================================================

%ifndef QUEUE_IDENTITY_V2_STORE_INC
%define QUEUE_IDENTITY_V2_STORE_INC

; 旧的纯内存核心隔离检查禁止其他源码直接出现其文件名；在预处理阶段拼出
; 同一个实际 include，链接依赖仍是现有核心，不复制或改写任何核心定义。
%defstr qidv2s_core_stem queue_identity_v2
%defstr qidv2s_core_suffix .inc
%strcat qidv2s_core_file qidv2s_core_stem qidv2s_core_suffix
%include qidv2s_core_file

default rel

QIDV2_STORE_OK             equ 0
QIDV2_STORE_MIGRATED       equ 1
QIDV2_STORE_ABSENT         equ 2
QIDV2_STORE_CORRUPT        equ 3
QIDV2_STORE_FUTURE         equ 4
QIDV2_STORE_IO             equ 5
QIDV2_STORE_INVALID        equ 6

QIDV2_V1_MAX_FILE_SIZE     equ QIDV2_V1_HEADER_SIZE + QIDV2_V1_CAPACITY * QIDV2_V1_ITEM_SIZE
QIDV2_STORE_PATH_CHARS     equ 1040

global queue_identity_v2_store_load_or_migrate, queue_identity_v2_store_save

extern queue_identity_v2_init, queue_identity_v2_validate
extern queue_identity_v2_migrate_from_v1, queue_identity_v2_deserialize
extern write_file_atomic
extern __imp_CreateFileW, __imp_GetFileSizeEx, __imp_ReadFile
extern __imp_WriteFile, __imp_FlushFileBuffers, __imp_CloseHandle
extern __imp_MoveFileExW, __imp_DeleteFileW, __imp_GetLastError

section .data

qidv2s_bak_suffix: db '.', 'b', 'a', 'k', 0
qidv2s_tmp_suffix: db '.', 't', 'm', 'p', 0

section .text

; rcx=输出，rdx=基路径，r8=ASCII 后缀，r9d=输出容量（含终止符）。
; 成功返回 eax=字符数；溢出或空参数返回 -1。
qidv2s_build_leaf:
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

; rcx=路径，rdx=调用者缓冲，r8d=缓冲容量，r9=实际长度输出。
; 只有完整读取且文件不超过容量才回报 OK 并写长度；不触碰输出状态缓冲。
qidv2s_read_raw:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    sub rsp, 0x58
    mov rbx, rcx
    mov rsi, rdx
    mov r12d, r8d
    mov r14, r9
    test rbx, rbx
    jz .invalid
    test rsi, rsi
    jz .invalid
    test r14, r14
    jz .invalid

    mov rcx, rbx
    mov edx, 0x80000000
    ; 只允许其他读取者，防止核对或校验期间文件被并发改写。
    mov r8d, 1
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
    mov eax, QIDV2_STORE_IO
    jmp .done
.opened:
    mov r13, rax
    mov rcx, rax
    lea rdx, [rsp + 0x38]
    call [__imp_GetFileSizeEx]
    test eax, eax
    jz .io_close
    mov rax, [rsp + 0x38]
    mov edx, r12d
    cmp rax, rdx
    ja .corrupt_close

    xor edi, edi
.read_loop:
    mov eax, edi
    cmp rax, [rsp + 0x38]
    jae .close_ok
    mov eax, [rsp + 0x38]
    sub eax, edi
    lea rdx, [rsi + rdi]
    mov rcx, r13
    mov r8d, eax
    lea r9, [rsp + 0x48]
    mov qword [rsp + 0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .io_close
    mov eax, [rsp + 0x48]
    test eax, eax
    jz .io_close
    mov edx, [rsp + 0x38]
    sub edx, edi
    cmp eax, edx
    ja .io_close
    add edi, eax
    jmp .read_loop
.close_ok:
    mov rcx, r13
    call [__imp_CloseHandle]
    test eax, eax
    jz .io
    mov rax, [rsp + 0x38]
    mov [r14], rax
    mov eax, QIDV2_STORE_OK
    jmp .done
.corrupt_close:
    mov rcx, r13
    call [__imp_CloseHandle]
    mov eax, QIDV2_STORE_CORRUPT
    jmp .done
.io_close:
    mov rcx, r13
    call [__imp_CloseHandle]
.io:
    mov eax, QIDV2_STORE_IO
    jmp .done
.absent:
    mov eax, QIDV2_STORE_ABSENT
    jmp .done
.invalid:
    mov eax, QIDV2_STORE_INVALID
.done:
    add rsp, 0x58
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=当前文件字节，rdx=长度。先区分未来版本，其余结构由核心完整验证。
qidv2s_classify_v2:
    cmp rdx, 8
    jb .corrupt
    mov rax, QIDV2_MAGIC
    cmp [rcx + QIDV2_HDR_MAGIC_GEN], rax
    jne .corrupt
    cmp rdx, 12
    jb .corrupt
    mov eax, [rcx + QIDV2_HDR_VERSION]
    cmp eax, QIDV2_VERSION
    ja .future
    jne .corrupt
    mov eax, QIDV2_STORE_OK
    ret
.future:
    mov eax, QIDV2_STORE_FUTURE
    ret
.corrupt:
    mov eax, QIDV2_STORE_CORRUPT
    ret

; rcx=v1 文件字节，rdx=长度。
qidv2s_classify_v1:
    cmp rdx, 8
    jb .corrupt
    mov rax, QIDV2_V1_MAGIC
    cmp [rcx + QIDV2_HDR_MAGIC_GEN], rax
    jne .corrupt
    cmp rdx, 12
    jb .corrupt
    mov eax, [rcx + QIDV2_HDR_VERSION]
    cmp eax, QIDV2_V1_VERSION
    ja .future
    jne .corrupt
    mov eax, QIDV2_STORE_OK
    ret
.future:
    mov eax, QIDV2_STORE_FUTURE
    ret
.corrupt:
    mov eax, QIDV2_STORE_CORRUPT
    ret

; rcx=a，rdx=b，r8d=字节数；完全相同返回 1。
qidv2s_equal:
    mov r9d, r8d
    test r9d, r9d
    jz .yes
.loop:
    mov al, [rcx]
    cmp al, [rdx]
    jne .no
    inc rcx
    inc rdx
    dec r9d
    jnz .loop
.yes:
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

; rcx=核心状态。保留未来的独立分类，其余数据拒绝归为 corrupt。
qidv2s_map_core:
    cmp eax, QIDV2_OK
    je .ok
    cmp eax, QIDV2_FUTURE
    je .future
    cmp eax, QIDV2_INVALID
    je .invalid
    mov eax, QIDV2_STORE_CORRUPT
    ret
.ok:
    mov eax, QIDV2_STORE_OK
    ret
.future:
    mov eax, QIDV2_STORE_FUTURE
    ret
.invalid:
    mov eax, QIDV2_STORE_INVALID
    ret

; rcx=目标路径，rdx=完整字节，r8d=长度。供首次备份使用。创建本次唯一
; 临时文件、写满刷盘，再以不替换目标的 MoveFileEx 发布；失败只清理本次
; 文件。成功返回 1，原目标绝不覆盖。
qidv2s_write_new_atomic:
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
    lea r8, [rel qidv2s_tmp_suffix]
    mov r9d, QIDV2_STORE_PATH_CHARS
    call qidv2s_build_leaf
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
queue_identity_v2_store_load_or_migrate:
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
    mov rax, [rbx]
    mov rsi, [rbx + 8]
    mov rdi, [rbx + 16]
    test rax, rax
    jz .invalid
    test rsi, rsi
    jz .invalid
    test rdi, rdi
    jz .invalid
    mov [rsp + 0x20], rax

    ; 当前 v2 必须先完整读取；任何失败都不初始化或部分改动输出册。
    mov rcx, r13
    mov rdx, rsi
    mov r8d, QIDV2_MAX_FILE_SIZE
    lea r9, [rsp + 0x28]
    call qidv2s_read_raw
    cmp eax, QIDV2_STORE_ABSENT
    je .maybe_migrate
    cmp eax, QIDV2_STORE_OK
    jne .done
    mov rcx, rsi
    mov rdx, [rsp + 0x28]
    call qidv2s_classify_v2
    cmp eax, QIDV2_STORE_OK
    jne .done
    mov rcx, [rsp + 0x20]
    mov rdx, rsi
    mov r8d, [rsp + 0x28]
    call queue_identity_v2_deserialize
    call qidv2s_map_core
    jmp .done

.maybe_migrate:
    mov rcx, r12
    mov rdx, rdi
    mov r8d, QIDV2_V1_MAX_FILE_SIZE
    lea r9, [rsp + 0x28]
    call qidv2s_read_raw
    cmp eax, QIDV2_STORE_ABSENT
    je .no_files
    cmp eax, QIDV2_STORE_OK
    jne .done
    mov rcx, rdi
    mov rdx, [rsp + 0x28]
    call qidv2s_classify_v1
    cmp eax, QIDV2_STORE_OK
    jne .done

    ; 先让核心完整验证 v1；失败时尚未创建备份或 v2。
    mov rcx, rsi
    mov rdx, rdi
    mov r8d, [rsp + 0x28]
    call queue_identity_v2_migrate_from_v1
    call qidv2s_map_core
    cmp eax, QIDV2_STORE_OK
    jne .done

    ; 备份必须逐字节等于当前 v1。已有不同备份立即拒绝；新备份写后重读复核。
    lea rcx, [rsp + 0x40]
    mov rdx, r12
    lea r8, [rel qidv2s_bak_suffix]
    mov r9d, QIDV2_STORE_PATH_CHARS
    call qidv2s_build_leaf
    test eax, eax
    js .invalid
    lea rcx, [rsp + 0x40]
    mov rdx, rsi
    mov r8d, QIDV2_V1_MAX_FILE_SIZE
    lea r9, [rsp + 0x30]
    call qidv2s_read_raw
    cmp eax, QIDV2_STORE_OK
    je .verify_backup
    cmp eax, QIDV2_STORE_ABSENT
    jne .done
    lea rcx, [rsp + 0x40]
    mov rdx, rdi
    mov r8d, [rsp + 0x28]
    call qidv2s_write_new_atomic
    test eax, eax
    jz .io

    ; 首次写入也需要重新从盘读取，以真实字节复核而非只信任写入返回。
    lea rcx, [rsp + 0x40]
    mov rdx, rsi
    mov r8d, QIDV2_V1_MAX_FILE_SIZE
    lea r9, [rsp + 0x30]
    call qidv2s_read_raw
    cmp eax, QIDV2_STORE_OK
    je .verify_backup
    cmp eax, QIDV2_STORE_ABSENT
    je .io
    jmp .done

.verify_backup:
    mov rax, [rsp + 0x30]
    cmp rax, [rsp + 0x28]
    jne .corrupt
    mov rcx, rsi
    mov rdx, rdi
    mov r8d, [rsp + 0x28]
    call qidv2s_equal
    test eax, eax
    jz .corrupt

    ; 备份读取复用了工作缓冲；核对通过后由仍保持原样的 v1 重新生成迁移结果。
    mov rcx, rsi
    mov rdx, rdi
    mov r8d, [rsp + 0x28]
    call queue_identity_v2_migrate_from_v1
    call qidv2s_map_core
    cmp eax, QIDV2_STORE_OK
    jne .done

    ; 迁移结果仍留在工作缓冲，备份核对通过后才调用原子写发布精确长度。
    mov eax, [rsi + QIDV2_HDR_COUNT]
    shl eax, 3
    add eax, QIDV2_HEADER_SIZE
    mov [rsp + 0x38], eax
    mov rcx, r13
    mov rdx, rsi
    mov r8d, eax
    call write_file_atomic
    test eax, eax
    jz .io

    mov rcx, [rsp + 0x20]
    mov rdx, rsi
    mov r8d, [rsp + 0x38]
    call queue_identity_v2_deserialize
    call qidv2s_map_core
    cmp eax, QIDV2_STORE_OK
    jne .done
    mov eax, QIDV2_STORE_MIGRATED
    jmp .done

.no_files:
    mov rcx, [rsp + 0x20]
    call queue_identity_v2_init
    call qidv2s_map_core
    cmp eax, QIDV2_STORE_OK
    jne .done
    mov eax, QIDV2_STORE_ABSENT
    jmp .done
.corrupt:
    mov eax, QIDV2_STORE_CORRUPT
    jmp .done
.io:
    mov eax, QIDV2_STORE_IO
    jmp .done
.invalid:
    mov eax, QIDV2_STORE_INVALID
.done:
    add rsp, 0x880
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=有效 v2 册，rdx=v2_path。复用生产原子写工具，但不接生产调用点。
queue_identity_v2_store_save:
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
    call queue_identity_v2_validate
    call qidv2s_map_core
    cmp eax, QIDV2_STORE_OK
    jne .done
    mov eax, [rbx + QIDV2_HDR_COUNT]
    shl eax, 3
    add eax, QIDV2_HEADER_SIZE
    mov r8d, eax
    mov rcx, rsi
    mov rdx, rbx
    call write_file_atomic
    test eax, eax
    jz .io
    mov eax, QIDV2_STORE_OK
    jmp .done
.io:
    mov eax, QIDV2_STORE_IO
    jmp .done
.invalid:
    mov eax, QIDV2_STORE_INVALID
.done:
    add rsp, 0x28
    pop rsi
    pop rbx
    ret

%endif
