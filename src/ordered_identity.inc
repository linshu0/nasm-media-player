; ============================================================
; 稳定ID侧存 阶段4：自定义顺序与历史的稳定引用侧存。
;
; 侧存 v1 头 48 字节：magic(8)、version(4)、header_size(4)、generation(8)、
; 旧 DAT FNV-64 摘要(8)、count(4)、保留(4)、checksum(8)，其后为 uint64 ID。
; checksum 覆盖前 40 字节及全部 ID。两个域沿用阶段3的验证与回退规则，
; 但各自使用独立文件、魔数、缓冲和状态，旧 DAT 格式不变。
; ============================================================

%include "ordered_identity_constants.inc"

ORDERED_FNV_OFFSET equ 0xCBF29CE484222325
ORDERED_FNV_PRIME  equ 0x00000100000001B3

global ordered_identity_build_buffer, ordered_identity_load
global custom_identity_build_path, history_identity_build_path
global g_custom_identity_path, g_custom_identity_buf, g_custom_identity_candidate
global g_custom_identity_output, g_custom_identity_load_status
global g_custom_identity_save_status, g_custom_identity_save_blocked
global g_history_identity_path, g_history_identity_buf, g_history_identity_candidate
global g_history_identity_output, g_history_identity_load_status
global g_history_identity_save_status, g_history_identity_save_blocked

section .bss
alignb 8
g_custom_identity_path        resb MEDIA_PATH_CAPACITY_CHARS*2
g_custom_identity_buf         resb CUSTOM_IDS_MAX_FILE_SIZE
g_custom_identity_candidate   resd MAX_TRACKS
g_custom_identity_output      resb MAX_TRACKS*4 + 4
g_custom_identity_load_status resd 1
g_custom_identity_save_status resd 1
g_custom_identity_save_blocked resd 1

g_history_identity_path        resb MEDIA_PATH_CAPACITY_CHARS*2
g_history_identity_buf         resb HISTORY_IDS_MAX_FILE_SIZE
g_history_identity_candidate   resd HISTORY_IDS_MAX_ITEMS
g_history_identity_output      resb HISTORY_IDS_MAX_ITEMS*4 + 4
g_history_identity_load_status resd 1
g_history_identity_save_status resd 1
g_history_identity_save_blocked resd 1

section .data
align 8
s_custom_identity_magic:
    db 'MPCIDS01'
s_history_identity_magic:
    db 'MPHIDS01'
s_custom_identity_file:
    dw 'c','u','s','t','o','m','_','i','d','s','_','v','1','.','d','a','t',0
s_history_identity_file:
    dw 'h','i','s','t','o','r','y','_','i','d','s','_','v','1','.','d','a','t',0

align 8
g_custom_identity_descriptor:
    dq s_custom_identity_magic
    dd MAX_TRACKS, 0x5244524F, 16, 2
    dq g_custom_identity_buf, g_custom_identity_candidate, g_custom_identity_output
    dq g_custom_identity_load_status, g_custom_identity_save_status
    dq g_custom_identity_save_blocked

g_history_identity_descriptor:
    dq s_history_identity_magic
    dd HISTORY_IDS_MAX_ITEMS, 0x54534948, 12, 2
    dq g_history_identity_buf, g_history_identity_candidate, g_history_identity_output
    dq g_history_identity_load_status, g_history_identity_save_status
    dq g_history_identity_save_blocked

section .text

custom_identity_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_custom_identity_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_custom_identity_path]
    lea rdx, [rel s_custom_identity_file]
    call path_append
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

history_identity_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_history_identity_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_history_identity_path]
    lea rdx, [rel s_history_identity_file]
    call path_append
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

; rcx=数据，edx=字节数，r8=初值；rax=FNV-1a 64。
ordered_identity_fnv:
    mov rax, r8
    mov r9, ORDERED_FNV_PRIME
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

; rcx=域描述符，rdx=按现有旧格式组好的缓冲，r8d=精确字节数。
; 返回侧存字节数；任何旧格式异常、缺稳定 ID、重复 ID 或代次不可用均返回 0。
ordered_identity_build_buffer:
    sub rsp, 0x58
    mov [rsp+0x50], rdi
    mov [rsp+0x20], rcx
    mov [rsp+0x28], rdx
    mov dword [rsp+0x30], r8d
    test rcx, rcx
    jz .fail
    test rdx, rdx
    jz .fail

    mov eax, [rcx+ORDERED_DESC_LEGACY_MAGIC]
    cmp dword [rdx], eax
    jne .fail
    mov eax, [rcx+ORDERED_DESC_LEGACY_VERSION]
    cmp dword [rdx+4], eax
    jne .fail
    mov eax, [rdx+8]
    cmp eax, [rcx+ORDERED_DESC_MAX_ITEMS]
    ja .fail
    mov [rsp+0x34], eax
    mov ecx, [rcx+ORDERED_DESC_LEGACY_OFFSET]
    mov edx, eax
    shl edx, 2
    add edx, ecx
    cmp edx, [rsp+0x30]
    jne .fail

    call identity_runtime_get_generation
    test rax, rax
    jz .fail
    mov [rsp+0x38], rax

    mov r10, [rsp+0x20]
    mov r10, [r10+ORDERED_DESC_BUFFER]
    mov rdi, r10
    xor eax, eax
    mov ecx, ORDERED_IDS_HEADER_SIZE / 8
    cld
    rep stosq
    mov r11, [rsp+0x20]
    mov rax, [r11+ORDERED_DESC_MAGIC_PTR]
    mov rax, [rax]
    mov [r10], rax
    mov dword [r10+8], ORDERED_IDS_VERSION
    mov dword [r10+12], ORDERED_IDS_HEADER_SIZE
    mov rax, [rsp+0x38]
    mov [r10+16], rax
    mov ecx, [rsp+0x34]
    mov [r10+32], ecx

    mov rcx, [rsp+0x28]
    mov edx, [rsp+0x30]
    mov r8, ORDERED_FNV_OFFSET
    call ordered_identity_fnv
    mov r10, [rsp+0x20]
    mov r10, [r10+ORDERED_DESC_BUFFER]
    mov [r10+24], rax

    mov dword [rsp+0x3c], 0
.item_loop:
    mov ecx, [rsp+0x3c]
    cmp ecx, [rsp+0x34]
    jge .checksum
    mov r11, [rsp+0x20]
    mov edx, [r11+ORDERED_DESC_LEGACY_OFFSET]
    lea eax, [rdx+rcx*4]
    mov r10, [rsp+0x28]
    mov ecx, [r10+rax]
    lea rdx, [rsp+0x48]
    call identity_runtime_get_track_id
    test eax, eax
    jnz .fail
    mov rax, [rsp+0x48]
    test rax, rax
    jz .fail
    mov r11, [rsp+0x20]
    mov r10, [r11+ORDERED_DESC_BUFFER]
    mov ecx, [rsp+0x3c]
    xor edx, edx
.dup_loop:
    cmp edx, ecx
    jge .store_id
    cmp [r10+rdx*8+ORDERED_IDS_HEADER_SIZE], rax
    je .fail
    inc edx
    jmp .dup_loop
.store_id:
    mov [r10+rcx*8+ORDERED_IDS_HEADER_SIZE], rax
    inc dword [rsp+0x3c]
    jmp .item_loop

.checksum:
    mov r10, [rsp+0x20]
    mov rcx, [r10+ORDERED_DESC_BUFFER]
    mov edx, ORDERED_IDS_HEADER_CHECKSUM
    mov r8, ORDERED_FNV_OFFSET
    call ordered_identity_fnv
    mov [rsp+0x38], rax
    mov r11, [rsp+0x20]
    mov rcx, [r11+ORDERED_DESC_BUFFER]
    add rcx, ORDERED_IDS_HEADER_SIZE
    mov edx, [rsp+0x34]
    shl edx, 3
    mov r8, [rsp+0x38]
    call ordered_identity_fnv
    mov r10, [rsp+0x20]
    mov r10, [r10+ORDERED_DESC_BUFFER]
    mov [r10+ORDERED_IDS_HEADER_CHECKSUM], rax
    mov eax, [rsp+0x34]
    shl eax, 3
    add eax, ORDERED_IDS_HEADER_SIZE
    jmp .done
.fail:
    xor eax, eax
.done:
    mov rdi, [rsp+0x50]
    add rsp, 0x58
    ret

; rcx=侧存路径，rdx=正在配对的旧 DAT 缓冲，r8d=其精确字节数，r9=域描述符。
; 仅完整验证、同代、摘要匹配、ID 全可解析且槽号无重复时整体提交到输出。
ordered_identity_load:
    sub rsp, 0xa8
    mov [rsp+0x78], rcx
    mov [rsp+0x80], rdx
    mov dword [rsp+0x88], r8d
    mov [rsp+0x90], r9
    test r9, r9
    jz .bad_desc
    mov rax, [r9+ORDERED_DESC_LOAD_STATUS]
    mov dword [rax], ORDERED_IDS_STATUS_UNUSED
    mov rax, [r9+ORDERED_DESC_SAVE_BLOCKED]
    mov dword [rax], 0
    cmp qword [rsp+0x78], 0
    jz .path_fail
    cmp qword [rsp+0x80], 0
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
    mov r11, [rsp+0x90]
    mov ecx, [r11+ORDERED_DESC_MAX_ITEMS]
    shl ecx, 3
    add ecx, ORDERED_IDS_HEADER_SIZE
    cmp rax, rcx
    ja .size_bad_close
    test eax, eax
    jz .size_bad_close
    mov r11, [rsp+0x90]
    mov rdx, [r11+ORDERED_DESC_BUFFER]
    mov r8d, eax
    mov rcx, [rsp+0x40]
    lea r9, [rsp+0x60]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .io_close
    mov eax, [rsp+0x60]
    cmp qword [rsp+0x50], rax
    jne .io_close
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    mov qword [rsp+0x40], 0

    mov r11, [rsp+0x90]
    mov rdx, [r11+ORDERED_DESC_BUFFER]
    cmp qword [rsp+0x50], 12
    jb .corrupt
    mov rax, [r11+ORDERED_DESC_MAGIC_PTR]
    mov rax, [rax]
    cmp [rdx], rax
    jne .corrupt
    mov eax, [rdx+8]
    cmp eax, ORDERED_IDS_VERSION
    je .version_ok
    ja .future
    jmp .corrupt
.version_ok:
    cmp dword [rdx+12], ORDERED_IDS_HEADER_SIZE
    jne .corrupt
    mov ecx, [rdx+32]
    cmp ecx, [r11+ORDERED_DESC_MAX_ITEMS]
    ja .corrupt
    cmp dword [rdx+36], 0
    jne .corrupt
    cmp qword [rdx+16], 0
    je .corrupt
    mov [rsp+0x68], ecx
    shl ecx, 3
    add ecx, ORDERED_IDS_HEADER_SIZE
    cmp qword [rsp+0x50], rcx
    jne .corrupt

    mov rcx, rdx
    mov edx, ORDERED_IDS_HEADER_CHECKSUM
    mov r8, ORDERED_FNV_OFFSET
    call ordered_identity_fnv
    mov [rsp+0x70], rax
    mov r11, [rsp+0x90]
    mov rcx, [r11+ORDERED_DESC_BUFFER]
    add rcx, ORDERED_IDS_HEADER_SIZE
    mov edx, [rsp+0x68]
    shl edx, 3
    mov r8, [rsp+0x70]
    call ordered_identity_fnv
    mov r11, [rsp+0x90]
    mov rdx, [r11+ORDERED_DESC_BUFFER]
    cmp rax, [rdx+ORDERED_IDS_HEADER_CHECKSUM]
    jne .corrupt

    call identity_runtime_get_generation
    mov r11, [rsp+0x90]
    mov rdx, [r11+ORDERED_DESC_BUFFER]
    cmp rax, [rdx+16]
    jne .generation_mismatch

    mov rcx, [rsp+0x80]
    mov edx, [rsp+0x88]
    mov r8, ORDERED_FNV_OFFSET
    call ordered_identity_fnv
    mov r11, [rsp+0x90]
    mov rdx, [r11+ORDERED_DESC_BUFFER]
    cmp rax, [rdx+24]
    jne .digest_mismatch

    mov dword [rsp+0x54], 0
.resolve_loop:
    mov ecx, [rsp+0x54]
    cmp ecx, [rsp+0x68]
    jge .resolved
    mov r11, [rsp+0x90]
    mov r10, [r11+ORDERED_DESC_BUFFER]
    mov rcx, [r10+rcx*8+ORDERED_IDS_HEADER_SIZE]
    test rcx, rcx
    jz .unresolved
    lea rdx, [rsp+0x5c]
    call identity_runtime_resolve_id
    test eax, eax
    jnz .unresolved
    mov eax, [rsp+0x5c]
    cmp eax, MAX_TRACKS
    jae .unresolved
    cmp eax, [rel g_track_count]
    jae .unresolved
    mov ecx, [rsp+0x54]
    mov r11, [rsp+0x90]
    mov r10, [r11+ORDERED_DESC_CANDIDATE]
    xor edx, edx
.dup_slot:
    cmp edx, ecx
    jge .store_slot
    cmp [r10+rdx*4], eax
    je .unresolved
    inc edx
    jmp .dup_slot
.store_slot:
    mov [r10+rcx*4], eax
    inc dword [rsp+0x54]
    jmp .resolve_loop

.resolved:
    mov r11, [rsp+0x90]
    mov r9, [r11+ORDERED_DESC_OUTPUT]
    mov r10, [r11+ORDERED_DESC_CANDIDATE]
    xor ecx, ecx
.copy_loop:
    cmp ecx, [rsp+0x68]
    jge .copy_done
    mov eax, [r10+rcx*4]
    mov [r9+rcx*4], eax
    inc ecx
    jmp .copy_loop
.copy_done:
    mov eax, [r11+ORDERED_DESC_MAX_ITEMS]
    mov ecx, [rsp+0x68]
    mov [r9+rax*4], ecx
    mov rax, [r11+ORDERED_DESC_LOAD_STATUS]
    mov dword [rax], ORDERED_IDS_STATUS_APPLIED
    mov eax, 1
    jmp .done

.open_failed:
    call [__imp_GetLastError]
    cmp eax, 2
    je .absent
    cmp eax, 3
    je .absent
    mov r11, [rsp+0x90]
    mov rax, [r11+ORDERED_DESC_LOAD_STATUS]
    mov dword [rax], ORDERED_IDS_STATUS_IO
    jmp .fallback
.absent:
    mov r11, [rsp+0x90]
    mov rax, [r11+ORDERED_DESC_LOAD_STATUS]
    mov dword [rax], ORDERED_IDS_STATUS_ABSENT
    jmp .fallback
.io_close:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    mov r11, [rsp+0x90]
    mov rax, [r11+ORDERED_DESC_LOAD_STATUS]
    mov dword [rax], ORDERED_IDS_STATUS_IO
    jmp .fallback
.size_bad_close:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
.corrupt:
    mov r11, [rsp+0x90]
    mov rax, [r11+ORDERED_DESC_LOAD_STATUS]
    mov dword [rax], ORDERED_IDS_STATUS_CORRUPT
    mov rax, [r11+ORDERED_DESC_SAVE_BLOCKED]
    mov dword [rax], 1
    jmp .fallback
.future:
    mov r11, [rsp+0x90]
    mov rax, [r11+ORDERED_DESC_LOAD_STATUS]
    mov dword [rax], ORDERED_IDS_STATUS_FUTURE
    mov rax, [r11+ORDERED_DESC_SAVE_BLOCKED]
    mov dword [rax], 1
    jmp .fallback
.generation_mismatch:
    mov r11, [rsp+0x90]
    mov rax, [r11+ORDERED_DESC_LOAD_STATUS]
    mov dword [rax], ORDERED_IDS_STATUS_GENERATION
    jmp .fallback
.digest_mismatch:
    mov r11, [rsp+0x90]
    mov rax, [r11+ORDERED_DESC_LOAD_STATUS]
    mov dword [rax], ORDERED_IDS_STATUS_DIGEST_MISMATCH
    jmp .fallback
.unresolved:
    mov r11, [rsp+0x90]
    mov rax, [r11+ORDERED_DESC_LOAD_STATUS]
    mov dword [rax], ORDERED_IDS_STATUS_UNRESOLVED
    jmp .fallback
.path_fail:
    mov r11, [rsp+0x90]
    mov rax, [r11+ORDERED_DESC_LOAD_STATUS]
    mov dword [rax], ORDERED_IDS_STATUS_PATH
.fallback:
    xor eax, eax
    jmp .done
.bad_desc:
    xor eax, eax
.done:
    add rsp, 0xa8
    ret
