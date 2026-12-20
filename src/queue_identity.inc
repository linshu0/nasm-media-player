; ============================================================
; 稳定ID侧存 阶段3：队列稳定引用侧存（queue_ids_v1.dat）
;
; v1 头 48 字节：magic(8)、version(4)、header_size(4)、generation(8)、
; 旧 queue.dat FNV-64 摘要(8)、count(4)、保留(4)、checksum(8)。其后是
; count 个 uint64 身份 ID。checksum 为前 40 字节与全部 item 的 FNV-1a 64。
; 摘要把侧存与同一次提交的旧队列绑定，加载时由旧队列字节重新计算。
; 本模块不修改旧 queue.dat 格式，也不在加载失败时改写侧存。
; ============================================================

%include "queue_identity_constants.inc"

QUEUE_IDS_FNV_OFFSET equ 0xCBF29CE484222325
QUEUE_IDS_FNV_PRIME  equ 0x00000100000001B3

global queue_identity_build_path, queue_identity_save_to_file, queue_identity_load
global g_queue_identity_path, g_queue_identity_load_status
global g_queue_identity_save_status, g_queue_identity_output, g_queue_identity_buf
global g_queue_identity_save_blocked

section .bss
alignb 8
g_queue_identity_path        resb MEDIA_PATH_CAPACITY_CHARS*2
g_queue_identity_buf         resb QUEUE_IDS_MAX_FILE_SIZE
g_queue_identity_output      resb MAX_TRACKS*4 + 4
g_queue_identity_candidate   resd MAX_TRACKS
g_queue_identity_load_status resd 1
g_queue_identity_save_status resd 1
g_queue_identity_save_blocked resd 1

section .data
s_queue_identity_magic:
    db 'MPQIDS01'
s_queue_identity_file:
    dw 'q','u','e','u','e','_','i','d','s','_','v','1','.','d','a','t',0

section .text

; 返回 1 表示已由应用目录构成侧存完整路径。
queue_identity_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_queue_identity_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_queue_identity_path]
    lea rdx, [rel s_queue_identity_file]
    call path_append
    test eax, eax
    jz .fail
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

; rcx=数据，edx=字节数，r8=初值；rax=续接后的 FNV-1a 64。
queue_identity_fnv:
    mov rax, r8
    mov r9, QUEUE_IDS_FNV_PRIME
    test edx, edx
    jz .done
.loop:
    movzx r10d, byte [rcx]
    xor rax, r10
    imul rax, r9
    inc rcx
    dec edx
    jnz .loop
.done:
    ret

; rcx=按 queue_save_file 约定组好的 v3 旧队列缓冲，edx=精确字节数。
; 返回侧存总字节数；任一槽无稳定 ID、重复 ID 或旧缓冲异常时返回 0。
queue_identity_build_buffer:
    sub rsp, 0x48
    mov [rsp+0x20], rcx
    mov [rsp+0x40], edx
    test rcx, rcx
    jz .fail
    cmp dword [rcx], 0x55455551
    jne .fail
    cmp dword [rcx+4], 3
    jne .fail
    mov eax, [rcx+8]
    cmp eax, MAX_TRACKS
    ja .fail
    mov r8d, eax
    shl r8d, 2
    add r8d, 16
    cmp r8d, edx
    jne .fail
    mov [rsp+0x28], eax

    call identity_runtime_get_generation
    test rax, rax
    jz .fail
    mov [rsp+0x30], rax

    ; 复制整个头，随后只覆盖版本化布局中的字段。
    lea rdi, [rel g_queue_identity_buf]
    xor eax, eax
    mov ecx, QUEUE_IDS_HEADER_SIZE / 8
    cld
    rep stosq
    lea rdi, [rel g_queue_identity_buf]
    mov rax, [rel s_queue_identity_magic]
    mov [rdi], rax
    mov dword [rdi+8], QUEUE_IDS_VERSION
    mov dword [rdi+12], QUEUE_IDS_HEADER_SIZE
    mov rax, [rsp+0x30]
    mov [rdi+16], rax
    mov ecx, [rsp+0x28]
    mov [rdi+32], ecx

    ; 配对摘要覆盖将来要落盘的旧 queue.dat 全部字节。
    mov rcx, [rsp+0x20]
    mov edx, [rsp+0x40]
    mov r8, QUEUE_IDS_FNV_OFFSET
    call queue_identity_fnv
    lea rdi, [rel g_queue_identity_buf]
    mov [rdi+24], rax

    mov dword [rsp+0x2c], 0
.item_loop:
    mov r8d, [rsp+0x2c]
    cmp r8d, [rsp+0x28]
    jge .checksum
    mov r9, [rsp+0x20]
    mov ecx, [r9+r8*4+16]
    lea rdx, [rsp+0x38]
    call identity_runtime_get_track_id
    test eax, eax
    jnz .fail
    mov rax, [rsp+0x38]
    test rax, rax
    jz .fail
    mov r8d, [rsp+0x2c]

    ; 侧存与旧槽号加载一样保持集合语义，拒绝重复稳定 ID。
    xor r9d, r9d
    lea r10, [rel g_queue_identity_buf + QUEUE_IDS_HEADER_SIZE]
.dup_loop:
    cmp r9d, r8d
    jge .store_id
    cmp [r10+r9*8], rax
    je .fail
    inc r9d
    jmp .dup_loop
.store_id:
    mov [r10+r8*8], rax
    inc dword [rsp+0x2c]
    jmp .item_loop

.checksum:
    lea rcx, [rel g_queue_identity_buf]
    mov edx, QUEUE_IDS_HEADER_CHECKSUM
    mov r8, QUEUE_IDS_FNV_OFFSET
    call queue_identity_fnv
    mov [rsp+0x30], rax
    lea rcx, [rel g_queue_identity_buf + QUEUE_IDS_HEADER_SIZE]
    mov edx, [rsp+0x28]
    shl edx, 3
    mov r8, [rsp+0x30]
    call queue_identity_fnv
    lea rdi, [rel g_queue_identity_buf]
    mov [rdi+QUEUE_IDS_HEADER_CHECKSUM], rax
    mov eax, [rsp+0x28]
    shl eax, 3
    add eax, QUEUE_IDS_HEADER_SIZE
    jmp .done
.fail:
    xor eax, eax
.done:
    add rsp, 0x48
    ret

; rcx=侧存路径，rdx=旧队列缓冲，r8d=旧队列精确字节数。成功 eax=1。
; 只写侧存，不触碰旧队列；调用方负责随后的旧队列原子写与 dirty 提交。
queue_identity_save_to_file:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    mov dword [rel g_queue_identity_save_status], 0
    mov rcx, rdx
    mov edx, r8d
    call queue_identity_build_buffer
    test eax, eax
    jz .fail
    mov rcx, [rsp+0x20]
    lea rdx, [rel g_queue_identity_buf]
    mov r8d, eax
    call write_file_atomic
    test eax, eax
    jz .fail
    mov dword [rel g_queue_identity_save_status], 1
    mov eax, 1
    jmp .done
.fail:
    xor eax, eax
.done:
    add rsp, 0x38
    ret

; rcx=侧存路径，rdx=旧队列缓冲，r8d=旧队列精确字节数，r9=输出结构。
; 输出结构为 MAX_TRACKS 个槽号，末尾 DWORD 为数量；仅完整成功才提交。
; 返回 1 表示已按稳定 ID 叠加；0 表示调用方保留旧格式结果。
queue_identity_load:
    sub rsp, 0xa8
    mov [rsp+0x78], rcx
    mov [rsp+0x80], rdx
    mov [rsp+0x88], r8d
    mov [rsp+0x90], r9
    mov dword [rel g_queue_identity_load_status], QUEUE_IDS_STATUS_UNUSED
    mov dword [rel g_queue_identity_save_blocked], 0
    test rcx, rcx
    jz .path_fail
    test rdx, rdx
    jz .corrupt
    test r9, r9
    jz .corrupt

    mov edx, 0x80000000
    mov r8d, 7
    xor r9d, r9d
    mov rcx, [rsp+0x78]
    mov qword [rsp+0x20], 3
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .open_failed
    mov [rsp+0x40], rax

    mov rcx, rax
    lea rdx, [rsp+0x58]
    call [__imp_GetFileSize]
    cmp eax, -1
    je .io_close
    cmp dword [rsp+0x58], 0
    jne .size_bad_close
    mov [rsp+0x50], rax
    ; 缺陷修复/容量告警：超过最大合法结构长度直接拒绝，绝不截短后解析部分内容。
    cmp rax, QUEUE_IDS_MAX_FILE_SIZE
    ja .size_bad_close
    mov r8d, eax
    test r8d, r8d
    jz .size_bad_close
    mov rcx, [rsp+0x40]
    lea rdx, [rel g_queue_identity_buf]
    lea r9, [rsp+0x60]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .io_close
    ; ReadFile 返回 TRUE 仍可能是短读：实际字节数必须等于 GetFileSize 的原始长度。
    ; 不完整缓冲区禁止进入magic/校验/ID解析，关闭句柄后按损坏回退。
    mov eax, [rsp+0x60]
    cmp rax, [rsp+0x50]
    jne .size_bad_close
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    mov qword [rsp+0x40], 0

    cmp dword [rsp+0x60], 12
    jb .corrupt
    lea rdx, [rel g_queue_identity_buf]
    mov rax, [rel s_queue_identity_magic]
    cmp [rdx], rax
    jne .corrupt
    mov eax, [rdx+8]
    cmp eax, QUEUE_IDS_VERSION
    je .version_ok
    ja .future
    jmp .corrupt

.version_ok:
    cmp dword [rdx+12], QUEUE_IDS_HEADER_SIZE
    jne .corrupt
    mov ecx, [rdx+32]
    cmp ecx, MAX_TRACKS
    ja .corrupt
    cmp dword [rdx+36], 0
    jne .corrupt
    cmp qword [rdx+16], 0
    je .corrupt
    mov eax, ecx
    shl eax, 3
    add eax, QUEUE_IDS_HEADER_SIZE
    cmp rax, [rsp+0x50]
    jne .corrupt
    mov [rsp+0x68], ecx

    mov rcx, rdx
    mov edx, QUEUE_IDS_HEADER_CHECKSUM
    mov r8, QUEUE_IDS_FNV_OFFSET
    call queue_identity_fnv
    mov [rsp+0x70], rax
    lea rcx, [rel g_queue_identity_buf + QUEUE_IDS_HEADER_SIZE]
    mov edx, [rsp+0x68]
    shl edx, 3
    mov r8, [rsp+0x70]
    call queue_identity_fnv
    lea rdx, [rel g_queue_identity_buf]
    cmp rax, [rdx+QUEUE_IDS_HEADER_CHECKSUM]
    jne .corrupt

    ; 同代是侧存可被解释的前提；清库递增代次后旧轴直接失效。
    call identity_runtime_get_generation
    lea rdx, [rel g_queue_identity_buf]
    cmp rax, [rdx+16]
    jne .generation_mismatch

    ; 旧队列明确保留 v3 字节形态；摘要不符说明两次写之间只完成了一段。
    mov rcx, [rsp+0x80]
    mov edx, [rsp+0x88]
    mov r8, QUEUE_IDS_FNV_OFFSET
    call queue_identity_fnv
    lea rdx, [rel g_queue_identity_buf]
    cmp rax, [rdx+24]
    jne .digest_mismatch

    ; 先解析到候选槽号；重复 ID/槽号或任一 ID 缺失都整体回退。
    mov dword [rsp+0x54], 0
.resolve_loop:
    mov r8d, [rsp+0x54]
    cmp r8d, [rsp+0x68]
    jge .resolved
    lea r9, [rel g_queue_identity_buf + QUEUE_IDS_HEADER_SIZE]
    mov rcx, [r9+r8*8]
    lea rdx, [rsp+0x5c]
    call identity_runtime_resolve_id
    test eax, eax
    jnz .unresolved
    mov r8d, [rsp+0x54]
    mov eax, [rsp+0x5c]
    cmp eax, MAX_TRACKS
    jae .unresolved
    cmp eax, [rel g_track_count]
    jae .unresolved
    xor r9d, r9d
    lea r10, [rel g_queue_identity_candidate]
.dup_slot:
    cmp r9d, r8d
    jge .store_slot
    cmp [r10+r9*4], eax
    je .unresolved
    inc r9d
    jmp .dup_slot
.store_slot:
    mov [r10+r8*4], eax
    inc dword [rsp+0x54]
    jmp .resolve_loop

.resolved:
    mov r9, [rsp+0x90]
    lea r10, [rel g_queue_identity_candidate]
    xor ecx, ecx
.copy_loop:
    cmp ecx, [rsp+0x68]
    jge .copy_done
    mov eax, [r10+rcx*4]
    mov [r9+rcx*4], eax
    inc ecx
    jmp .copy_loop
.copy_done:
    mov eax, [rsp+0x68]
    mov [r9+MAX_TRACKS*4], eax
    mov dword [rel g_queue_identity_load_status], QUEUE_IDS_STATUS_APPLIED
    mov eax, 1
    jmp .done

.open_failed:
    call [__imp_GetLastError]
    cmp eax, 2
    je .absent
    cmp eax, 3
    je .absent
    mov dword [rel g_queue_identity_load_status], QUEUE_IDS_STATUS_IO
    jmp .fallback
.absent:
    mov dword [rel g_queue_identity_load_status], QUEUE_IDS_STATUS_ABSENT
    jmp .fallback
.io_close:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    mov dword [rel g_queue_identity_load_status], QUEUE_IDS_STATUS_IO
    jmp .fallback
.size_bad_close:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
.corrupt:
    mov dword [rel g_queue_identity_load_status], QUEUE_IDS_STATUS_CORRUPT
    mov dword [rel g_queue_identity_save_blocked], 1
    jmp .fallback
.future:
    mov dword [rel g_queue_identity_load_status], QUEUE_IDS_STATUS_FUTURE
    mov dword [rel g_queue_identity_save_blocked], 1
    jmp .fallback
.generation_mismatch:
    mov dword [rel g_queue_identity_load_status], QUEUE_IDS_STATUS_GENERATION
    jmp .fallback
.digest_mismatch:
    mov dword [rel g_queue_identity_load_status], QUEUE_IDS_STATUS_DIGEST_MISMATCH
    jmp .fallback
.unresolved:
    mov dword [rel g_queue_identity_load_status], QUEUE_IDS_STATUS_UNRESOLVED
    jmp .fallback
.path_fail:
    mov dword [rel g_queue_identity_load_status], QUEUE_IDS_STATUS_PATH
.fallback:
    xor eax, eax
.done:
    add rsp, 0xa8
    ret
