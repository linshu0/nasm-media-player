; ============================================================
; FEAT05：独立 v2 稳定曲目身份册核心（纯内存，不接生产）
;
; 固定 4096 槽。记录沿用 v1 的 1072 字节布局；v2 只以规范化路径文本
; 与 hash 判定等价，不做 FileId 回退。墓碑仍占槽且不单独计数；满册
; 时回收最低索引墓碑。新分配始终使用 next_id，并保留墓碑复活原 ID。
; 所有 *serialize/deserialize 函数只处理调用者提供的内存缓冲。
; ============================================================

%ifndef TRACK_IDENTITY_V2_INC
%define TRACK_IDENTITY_V2_INC

%include "track_identity_constants.inc"

IDV2_CAPACITY             equ 4096
IDV2_PATH_CHARS           equ 520
IDV2_PATH_BYTES           equ IDV2_PATH_CHARS * 2
IDV2_RECORD_SIZE          equ 1072
IDV2_HEADER_SIZE          equ 48
IDV2_FILE_SIZE            equ IDV2_HEADER_SIZE + IDV2_CAPACITY * IDV2_RECORD_SIZE

; 小端文件字节 MPTRKID2 / version 2。
IDV2_MAGIC                equ 0x3244494B5254504D
IDV2_VERSION              equ 2

IDV2_HDR_MAGIC_GEN        equ 0
IDV2_HDR_VERSION          equ 8
IDV2_HDR_SIZE             equ 12
IDV2_HDR_GENERATION       equ 16
IDV2_HDR_NEXT_ID          equ 24
IDV2_HDR_COUNT            equ 32
IDV2_HDR_CAPACITY         equ 36
IDV2_HDR_CHECKSUM         equ 40

IDV2_REC_ID               equ 0
IDV2_REC_PATH_HASH        equ 8
IDV2_REC_GENERATION       equ 16
IDV2_REC_FLAGS            equ 24
IDV2_REC_PATH_LEN         equ 28
IDV2_REC_PATH             equ 32

IDV2_FLAG_ACTIVE          equ 1
IDV2_FLAG_TOMBSTONE       equ 2

IDV2_OK                   equ 0
IDV2_CREATED              equ 1
IDV2_FOUND                equ 2
IDV2_REVIVED              equ 3
IDV2_NO_MATCH             equ 4
IDV2_FULL                 equ 5
IDV2_CORRUPT              equ 6
IDV2_INVALID              equ 8
IDV2_EXHAUSTED            equ 9

IDV2_FNV_OFFSET           equ 0xCBF29CE484222325
IDV2_FNV_PRIME            equ 0x00000100000001B3
IDV2_MAX_QWORD            equ 0xFFFFFFFFFFFFFFFF

global identity_v2_init, identity_v2_reset, identity_v2_validate
global identity_v2_migrate_from_v1, identity_v2_serialize, identity_v2_deserialize
global identity_v2_register_path, identity_v2_remove_id
global identity_v2_find_path, identity_v2_get_path

section .text

; rcx=路径，rdx=hash 输出，r8=长度输出，r9d=是否要求已规范化。
identity_v2_canonical_hash:
    push rsi
    push rdi
    mov rsi, rdx
    mov rdi, r8
    mov r8d, r9d
    mov rax, IDV2_FNV_OFFSET
    mov r10, IDV2_FNV_PRIME
    xor r11d, r11d
.loop:
    movzx edx, word [rcx]
    test edx, edx
    jz .done
    inc r11d
    cmp r11d, IDV2_PATH_CHARS - 1
    ja .bad
    mov r9d, edx
    cmp edx, 0x5C
    jne .not_slash
    mov r9d, 0x2F
.not_slash:
    cmp edx, 'A'
    jb .mapped
    cmp edx, 'Z'
    ja .mapped
    add r9d, 0x20
.mapped:
    cmp edx, r9d
    je .canonical
    test r8d, r8d
    jnz .bad
.canonical:
    xor rax, r9
    imul rax, r10
    add rcx, 2
    jmp .loop
.done:
    test r11d, r11d
    jz .bad
    mov [rsi], rax
    mov [rdi], r11d
    mov eax, IDV2_OK
    jmp .ret
.bad:
    mov eax, IDV2_INVALID
.ret:
    pop rdi
    pop rsi
    ret

; rcx=输入路径，rdx=已存规范路径，r8d=已存长度；等价返回 1。
identity_v2_path_matches:
    xor r9d, r9d
.loop:
    cmp r9d, r8d
    jae .end
    movzx eax, word [rcx]
    test eax, eax
    jz .no
    cmp eax, 0x5C
    jne .slash
    mov eax, 0x2F
.slash:
    cmp eax, 'A'
    jb .case
    cmp eax, 'Z'
    ja .case
    add eax, 0x20
.case:
    cmp ax, word [rdx]
    jne .no
    add rcx, 2
    add rdx, 2
    inc r9d
    jmp .loop
.end:
    cmp word [rcx], 0
    jne .no
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

; rcx=册；校验覆盖头中 checksum 前的字段与 count 条记录。
; 以 64 位词执行带旋转的 FNV-1a 折叠，所有输入字长均可被 8 整除。
identity_v2_compute_checksum:
    mov r9, rcx
    mov rdx, rcx
    mov rax, IDV2_FNV_OFFSET
    mov r8, IDV2_FNV_PRIME
    mov r10d, 5
.header:
    xor rax, [rdx]
    rol rax, 17
    imul rax, r8
    add rdx, 8
    dec r10d
    jnz .header
    mov r10d, [r9 + IDV2_HDR_COUNT]
    mov r10, r10
    imul r10, r10, IDV2_RECORD_SIZE / 8
    lea rdx, [r9 + IDV2_HEADER_SIZE]
.records:
    test r10, r10
    jz .done
    xor rax, [rdx]
    rol rax, 17
    imul rax, r8
    add rdx, 8
    dec r10
    jmp .records
.done:
    ret

identity_v2_rehash:
    push rbx
    mov rbx, rcx
    call identity_v2_compute_checksum
    mov [rbx + IDV2_HDR_CHECKSUM], rax
    pop rbx
    ret

; rcx=册；仅检查可安全执行扫描的册头。
identity_v2_header_ok:
    test rcx, rcx
    jz .invalid
    mov rax, IDV2_MAGIC
    cmp [rcx + IDV2_HDR_MAGIC_GEN], rax
    jne .corrupt
    cmp dword [rcx + IDV2_HDR_VERSION], IDV2_VERSION
    jne .corrupt
    cmp dword [rcx + IDV2_HDR_SIZE], IDV2_HEADER_SIZE
    jne .corrupt
    cmp dword [rcx + IDV2_HDR_CAPACITY], IDV2_CAPACITY
    jne .corrupt
    cmp dword [rcx + IDV2_HDR_COUNT], IDV2_CAPACITY
    ja .corrupt
    cmp qword [rcx + IDV2_HDR_GENERATION], 0
    je .corrupt
    cmp qword [rcx + IDV2_HDR_NEXT_ID], 0
    je .corrupt
    mov eax, IDV2_OK
    ret
.invalid:
    mov eax, IDV2_INVALID
    ret
.corrupt:
    mov eax, IDV2_CORRUPT
    ret

; rcx=册；完整只读校验。返回 OK 或 CORRUPT。
identity_v2_validate:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x50
    mov rbx, rcx
    call identity_v2_header_ok
    cmp eax, IDV2_OK
    jne .done

    mov rcx, rbx
    call identity_v2_compute_checksum
    cmp rax, [rbx + IDV2_HDR_CHECKSUM]
    jne .corrupt
    mov edi, [rbx + IDV2_HDR_COUNT]
    xor esi, esi
.record_loop:
    cmp esi, edi
    jae .unused
    mov eax, esi
    imul rax, rax, IDV2_RECORD_SIZE
    lea r8, [rbx + rax + IDV2_HEADER_SIZE]
    mov [rsp + 0x20], r8
    cmp qword [r8 + IDV2_REC_ID], 0
    je .corrupt
    mov rax, [rbx + IDV2_HDR_NEXT_ID]
    cmp [r8 + IDV2_REC_ID], rax
    jae .corrupt
    cmp dword [r8 + IDV2_REC_FLAGS], IDV2_FLAG_ACTIVE
    jb .corrupt
    cmp dword [r8 + IDV2_REC_FLAGS], IDV2_FLAG_TOMBSTONE
    ja .corrupt
    cmp qword [r8 + IDV2_REC_GENERATION], 0
    je .corrupt
    mov eax, [r8 + IDV2_REC_PATH_LEN]
    test eax, eax
    jz .corrupt
    cmp eax, IDV2_PATH_CHARS - 1
    ja .corrupt
    lea rcx, [r8 + IDV2_REC_PATH]
    lea rdx, [rsp + 0x28]
    lea r8, [rsp + 0x30]
    mov r9d, 1
    call identity_v2_canonical_hash
    test eax, eax
    jnz .corrupt
    mov r8, [rsp + 0x20]
    mov eax, [rsp + 0x30]
    cmp eax, [r8 + IDV2_REC_PATH_LEN]
    jne .corrupt
    mov rax, [rsp + 0x28]
    cmp rax, [r8 + IDV2_REC_PATH_HASH]
    jne .corrupt
    mov ecx, [r8 + IDV2_REC_PATH_LEN]
    cmp word [r8 + rcx*2 + IDV2_REC_PATH], 0
    jne .corrupt
    lea rdx, [r8 + rcx*2 + IDV2_REC_PATH + 2]
    mov ecx, IDV2_PATH_CHARS - 1
    sub ecx, [r8 + IDV2_REC_PATH_LEN]
.tail:
    test ecx, ecx
    jz .unique
    cmp word [rdx], 0
    jne .corrupt
    add rdx, 2
    dec ecx
    jmp .tail
.unique:
    mov dword [rsp + 0x38], 0
.previous:
    mov edx, [rsp + 0x38]
    cmp edx, esi
    jae .next_record
    mov eax, edx
    imul rax, rax, IDV2_RECORD_SIZE
    lea r9, [rbx + rax + IDV2_HEADER_SIZE]
    mov r8, [rsp + 0x20]
    mov rax, [r8 + IDV2_REC_ID]
    cmp rax, [r9 + IDV2_REC_ID]
    je .corrupt
    mov rax, [r8 + IDV2_REC_PATH_HASH]
    cmp rax, [r9 + IDV2_REC_PATH_HASH]
    jne .previous_next
    lea rcx, [r8 + IDV2_REC_PATH]
    lea rdx, [r9 + IDV2_REC_PATH]
    mov r8d, [r8 + IDV2_REC_PATH_LEN]
    call identity_v2_path_matches
    test eax, eax
    jnz .corrupt
.previous_next:
    inc dword [rsp + 0x38]
    jmp .previous
.next_record:
    inc esi
    jmp .record_loop

.unused:
    cmp esi, IDV2_CAPACITY
    jae .valid
    mov eax, esi
    imul rax, rax, IDV2_RECORD_SIZE
    lea rdx, [rbx + rax + IDV2_HEADER_SIZE]
    mov ecx, IDV2_RECORD_SIZE / 8
.unused_loop:
    test ecx, ecx
    jz .unused_next
    cmp qword [rdx], 0
    jne .corrupt
    add rdx, 8
    dec ecx
    jmp .unused_loop
.unused_next:
    inc esi
    jmp .unused
.valid:
    mov eax, IDV2_OK
    jmp .done
.corrupt:
    mov eax, IDV2_CORRUPT
.done:
    add rsp, 0x50
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=册；清零后建立 generation=1、next_id=1 的空册。
identity_v2_init:
    push rbx
    push rdi
    sub rsp, 0x28
    test rcx, rcx
    jz .invalid
    mov rbx, rcx
    mov rdi, rcx
    xor eax, eax
    mov ecx, IDV2_FILE_SIZE / 8
    cld
    rep stosq
    mov rax, IDV2_MAGIC
    mov [rbx + IDV2_HDR_MAGIC_GEN], rax
    mov dword [rbx + IDV2_HDR_VERSION], IDV2_VERSION
    mov dword [rbx + IDV2_HDR_SIZE], IDV2_HEADER_SIZE
    mov qword [rbx + IDV2_HDR_GENERATION], 1
    mov qword [rbx + IDV2_HDR_NEXT_ID], 1
    mov dword [rbx + IDV2_HDR_CAPACITY], IDV2_CAPACITY
    mov rcx, rbx
    call identity_v2_rehash
    mov eax, IDV2_OK
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
.done:
    add rsp, 0x28
    pop rdi
    pop rbx
    ret

; rcx=册；清空全部历史映射，保留 next_id，目录 generation 加一。
identity_v2_reset:
    push rbx
    push rdi
    sub rsp, 0x28
    mov rbx, rcx
    call identity_v2_validate
    test eax, eax
    jnz .done
    mov rax, IDV2_MAX_QWORD
    cmp [rbx + IDV2_HDR_GENERATION], rax
    je .exhausted
    lea rdi, [rbx + IDV2_HEADER_SIZE]
    xor eax, eax
    mov ecx, IDV2_CAPACITY * IDV2_RECORD_SIZE / 8
    cld
    rep stosq
    inc qword [rbx + IDV2_HDR_GENERATION]
    mov dword [rbx + IDV2_HDR_COUNT], 0
    mov rcx, rbx
    call identity_v2_rehash
    mov eax, IDV2_OK
    jmp .done
.exhausted:
    mov eax, IDV2_EXHAUSTED
.done:
    add rsp, 0x28
    pop rdi
    pop rbx
    ret

; rcx=v2 目标，rdx=v1 源；源只读。源册先由真实 v1 validate 完整校验。
identity_v2_migrate_from_v1:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x40
    mov rbx, rcx
    mov rsi, rdx
    test rbx, rbx
    jz .invalid
    test rsi, rsi
    jz .invalid
    ; 不相交是“原 buffer 绝不修改”的硬前提。
    lea rax, [rsi + TRACK_IDENTITY_FILE_SIZE]
    cmp rbx, rsi
    jb .check_dest_before
    cmp rbx, rax
    jb .invalid
    jmp .check_done
.check_dest_before:
    lea rax, [rbx + IDV2_FILE_SIZE]
    cmp rsi, rax
    jb .invalid
.check_done:
    mov rcx, rsi
    call identity_validate
    test eax, eax
    jnz .done

    mov rdi, rbx
    xor eax, eax
    mov ecx, IDV2_FILE_SIZE / 8
    cld
    rep stosq
    mov rax, IDV2_MAGIC
    mov [rbx + IDV2_HDR_MAGIC_GEN], rax
    mov dword [rbx + IDV2_HDR_VERSION], IDV2_VERSION
    mov dword [rbx + IDV2_HDR_SIZE], IDV2_HEADER_SIZE
    mov rax, [rsi + TRACK_IDENTITY_HDR_GENERATION]
    mov [rbx + IDV2_HDR_GENERATION], rax
    mov rax, [rsi + TRACK_IDENTITY_HDR_NEXT_ID]
    mov [rbx + IDV2_HDR_NEXT_ID], rax
    mov eax, [rsi + TRACK_IDENTITY_HDR_COUNT]
    mov [rbx + IDV2_HDR_COUNT], eax
    mov dword [rbx + IDV2_HDR_CAPACITY], IDV2_CAPACITY
    imul rax, rax, IDV2_RECORD_SIZE / 8
    mov ecx, eax
    lea rsi, [rsi + TRACK_IDENTITY_HEADER_SIZE]
    lea rdi, [rbx + IDV2_HEADER_SIZE]
    rep movsq
    mov rcx, rbx
    call identity_v2_rehash
    mov rcx, rbx
    call identity_v2_validate
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
.done:
    add rsp, 0x40
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=册，rdx=输出，r8d=输出长度。
identity_v2_serialize:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    call identity_v2_validate
    test eax, eax
    jnz .done
    test rsi, rsi
    jz .invalid
    cmp edi, IDV2_FILE_SIZE
    jne .invalid
    mov rdi, rsi
    mov rsi, rbx
    mov ecx, IDV2_FILE_SIZE / 8
    cld
    rep movsq
    mov eax, IDV2_OK
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=目标册，rdx=固定长度输入，r8d=长度。输入全验过后才覆盖目标。
identity_v2_deserialize:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    test rbx, rbx
    jz .invalid
    test rsi, rsi
    jz .invalid
    cmp edi, IDV2_FILE_SIZE
    jne .corrupt
    ; 别名会使已通过的输入在校验前像复制时改变；明确拒绝。
    lea rax, [rsi + IDV2_FILE_SIZE]
    cmp rbx, rsi
    jb .target_before
    cmp rbx, rax
    jb .invalid
    jmp .copy
.target_before:
    lea rax, [rbx + IDV2_FILE_SIZE]
    cmp rsi, rax
    jb .invalid
.copy:
    mov rcx, rsi
    call identity_v2_validate
    test eax, eax
    jnz .done
    mov rdi, rbx
    mov ecx, IDV2_FILE_SIZE / 8
    cld
    rep movsq
    mov eax, IDV2_OK
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
    jmp .done
.corrupt:
    mov eax, IDV2_CORRUPT
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=册，rdx=路径，r8=可选 ID 输出。
identity_v2_register_path:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x70
    mov rbx, rcx
    mov [rsp + 0x28], rdx
    mov [rsp + 0x30], r8
    mov dword [rsp + 0x68], 0
    mov rcx, rbx
    call identity_v2_header_ok
    test eax, eax
    jnz .done
    mov rcx, [rsp + 0x28]
    test rcx, rcx
    jz .invalid
    lea rdx, [rsp + 0x38]
    lea r8, [rsp + 0x40]
    xor r9d, r9d
    call identity_v2_canonical_hash
    test eax, eax
    jnz .invalid
    mov edi, [rbx + IDV2_HDR_COUNT]
    xor esi, esi
.scan:
    cmp esi, edi
    jae .allocate
    mov eax, esi
    imul rax, rax, IDV2_RECORD_SIZE
    lea r8, [rbx + rax + IDV2_HEADER_SIZE]
    mov [rsp + 0x48], r8
    mov rax, [rsp + 0x38]
    cmp rax, [r8 + IDV2_REC_PATH_HASH]
    jne .scan_next
    mov rcx, [rsp + 0x28]
    lea rdx, [r8 + IDV2_REC_PATH]
    mov r8d, [r8 + IDV2_REC_PATH_LEN]
    call identity_v2_path_matches
    test eax, eax
    jz .scan_next
    mov r8, [rsp + 0x48]
    cmp dword [r8 + IDV2_REC_FLAGS], IDV2_FLAG_ACTIVE
    je .found
    cmp qword [r8 + IDV2_REC_GENERATION], IDV2_MAX_QWORD
    je .exhausted
    mov dword [r8 + IDV2_REC_FLAGS], IDV2_FLAG_ACTIVE
    inc qword [r8 + IDV2_REC_GENERATION]
    mov rcx, rbx
    call identity_v2_rehash
    mov r8, [rsp + 0x48]
    mov rax, [r8 + IDV2_REC_ID]
    mov rcx, [rsp + 0x30]
    test rcx, rcx
    jz .revived
    mov [rcx], rax
.revived:
    mov eax, IDV2_REVIVED
    jmp .done
.found:
    mov rax, [r8 + IDV2_REC_ID]
    mov rcx, [rsp + 0x30]
    test rcx, rcx
    jz .found_done
    mov [rcx], rax
.found_done:
    mov eax, IDV2_FOUND
    jmp .done
.scan_next:
    inc esi
    jmp .scan

.allocate:
    cmp edi, IDV2_CAPACITY
    jb .have_slot
    xor esi, esi
.reclaim_scan:
    cmp esi, edi
    jae .full
    mov eax, esi
    imul rax, rax, IDV2_RECORD_SIZE
    lea r8, [rbx + rax + IDV2_HEADER_SIZE]
    cmp dword [r8 + IDV2_REC_FLAGS], IDV2_FLAG_TOMBSTONE
    je .reclaim_found
    inc esi
    jmp .reclaim_scan
.reclaim_found:
    mov dword [rsp + 0x68], 1
.have_slot:
    mov rax, [rbx + IDV2_HDR_NEXT_ID]
    cmp rax, IDV2_MAX_QWORD
    je .exhausted
    mov [rsp + 0x50], rax
    mov [rsp + 0x60], esi
    mov eax, esi
    imul rax, rax, IDV2_RECORD_SIZE
    lea rdi, [rbx + rax + IDV2_HEADER_SIZE]
    mov [rsp + 0x48], rdi
    xor eax, eax
    mov ecx, IDV2_RECORD_SIZE / 8
    cld
    rep stosq
    mov r8, [rsp + 0x48]
    mov rax, [rsp + 0x50]
    mov [r8 + IDV2_REC_ID], rax
    mov rax, [rsp + 0x38]
    mov [r8 + IDV2_REC_PATH_HASH], rax
    mov qword [r8 + IDV2_REC_GENERATION], 1
    mov dword [r8 + IDV2_REC_FLAGS], IDV2_FLAG_ACTIVE
    mov eax, [rsp + 0x40]
    mov [r8 + IDV2_REC_PATH_LEN], eax
    mov rcx, [rsp + 0x28]
    lea rdi, [r8 + IDV2_REC_PATH]
.copy:
    movzx edx, word [rcx]
    test edx, edx
    jz .copied
    cmp edx, 0x5C
    jne .copy_slash
    mov edx, 0x2F
.copy_slash:
    cmp edx, 'A'
    jb .copy_case
    cmp edx, 'Z'
    ja .copy_case
    add edx, 0x20
.copy_case:
    mov word [rdi], dx
    add rcx, 2
    add rdi, 2
    jmp .copy
.copied:
    mov word [rdi], 0
    inc qword [rbx + IDV2_HDR_NEXT_ID]
    cmp dword [rsp + 0x68], 0
    jne .count_done
    inc dword [rbx + IDV2_HDR_COUNT]
.count_done:
    mov rcx, rbx
    call identity_v2_rehash
    mov rax, [rsp + 0x50]
    mov rcx, [rsp + 0x30]
    test rcx, rcx
    jz .created
    mov [rcx], rax
.created:
    mov eax, IDV2_CREATED
    jmp .done
.full:
    mov eax, IDV2_FULL
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
    jmp .done
.exhausted:
    mov eax, IDV2_EXHAUSTED
.done:
    add rsp, 0x70
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=册，rdx=ID；活动项转墓碑，保留路径和原 ID。
identity_v2_remove_id:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x30
    mov rbx, rcx
    mov rsi, rdx
    call identity_v2_header_ok
    test eax, eax
    jnz .done
    test rsi, rsi
    jz .no_match
    mov edi, [rbx + IDV2_HDR_COUNT]
.scan:
    test edi, edi
    jz .no_match
    dec edi
    mov eax, edi
    imul rax, rax, IDV2_RECORD_SIZE
    lea r8, [rbx + rax + IDV2_HEADER_SIZE]
    cmp [r8 + IDV2_REC_ID], rsi
    jne .scan
    cmp dword [r8 + IDV2_REC_FLAGS], IDV2_FLAG_ACTIVE
    jne .no_match
    cmp qword [r8 + IDV2_REC_GENERATION], IDV2_MAX_QWORD
    je .exhausted
    mov dword [r8 + IDV2_REC_FLAGS], IDV2_FLAG_TOMBSTONE
    inc qword [r8 + IDV2_REC_GENERATION]
    mov rcx, rbx
    call identity_v2_rehash
    mov eax, IDV2_OK
    jmp .done
.no_match:
    mov eax, IDV2_NO_MATCH
    jmp .done
.exhausted:
    mov eax, IDV2_EXHAUSTED
.done:
    add rsp, 0x30
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=册，rdx=路径，r8=可选活动 ID 输出。
identity_v2_find_path:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x40
    mov rbx, rcx
    mov [rsp + 0x28], rdx
    mov [rsp + 0x30], r8
    call identity_v2_header_ok
    test eax, eax
    jnz .done
    mov rcx, [rsp + 0x28]
    test rcx, rcx
    jz .invalid
    lea rdx, [rsp + 0x20]
    lea r8, [rsp + 0x38]
    xor r9d, r9d
    call identity_v2_canonical_hash
    test eax, eax
    jnz .invalid
    xor esi, esi
    mov edi, [rbx + IDV2_HDR_COUNT]
.scan:
    cmp esi, edi
    jae .no_match
    mov eax, esi
    imul rax, rax, IDV2_RECORD_SIZE
    lea r8, [rbx + rax + IDV2_HEADER_SIZE]
    mov rax, [rsp + 0x20]
    cmp rax, [r8 + IDV2_REC_PATH_HASH]
    jne .next
    cmp dword [r8 + IDV2_REC_FLAGS], IDV2_FLAG_ACTIVE
    jne .next
    mov rcx, [rsp + 0x28]
    lea rdx, [r8 + IDV2_REC_PATH]
    mov r8d, [r8 + IDV2_REC_PATH_LEN]
    call identity_v2_path_matches
    test eax, eax
    jz .next
    mov eax, esi
    imul rax, rax, IDV2_RECORD_SIZE
    lea r8, [rbx + rax + IDV2_HEADER_SIZE]
    mov rax, [r8 + IDV2_REC_ID]
    mov rcx, [rsp + 0x30]
    test rcx, rcx
    jz .found
    mov [rcx], rax
.found:
    mov eax, IDV2_FOUND
    jmp .done
.next:
    inc esi
    jmp .scan
.no_match:
    mov eax, IDV2_NO_MATCH
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
.done:
    add rsp, 0x40
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=册，rdx=活动 ID，r8=UTF-16 输出，r9d=含终止符的输出容量。
identity_v2_get_path:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x40
    mov rbx, rcx
    mov rsi, rdx
    mov [rsp + 0x30], r8
    mov [rsp + 0x38], r9d
    call identity_v2_header_ok
    test eax, eax
    jnz .done
    cmp qword [rsp + 0x30], 0
    je .invalid
    test rsi, rsi
    jz .no_match
    mov edi, [rbx + IDV2_HDR_COUNT]
.scan:
    test edi, edi
    jz .no_match
    dec edi
    mov eax, edi
    imul rax, rax, IDV2_RECORD_SIZE
    lea r8, [rbx + rax + IDV2_HEADER_SIZE]
    cmp [r8 + IDV2_REC_ID], rsi
    jne .scan
    cmp dword [r8 + IDV2_REC_FLAGS], IDV2_FLAG_ACTIVE
    jne .no_match
    mov ecx, [r8 + IDV2_REC_PATH_LEN]
    cmp [rsp + 0x38], ecx
    jbe .invalid
    inc ecx
    lea rsi, [r8 + IDV2_REC_PATH]
    mov rdi, [rsp + 0x30]
    cld
    rep movsw
    mov eax, IDV2_OK
    jmp .done
.no_match:
    mov eax, IDV2_NO_MATCH
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
.done:
    add rsp, 0x40
    pop rdi
    pop rsi
    pop rbx
    ret

%endif
