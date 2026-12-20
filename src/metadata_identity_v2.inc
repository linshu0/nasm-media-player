; ============================================================
; FEAT05：metadata 稳定引用侧存 v2 独立核心（纯内存，不接生产）
;
; 文件字节 MPMIDS02 / version 2。48 字节头保存 generation、旧
; metadata.dat 完整字节的 FNV-64 摘要、count、capacity/flags 和
; FNV-1a 64 checksum；随后按旧 DAT 槽位顺序保存 count 个稳定 ID。
; v1 的全局 ACTIVE/INACTIVE 屏障在 v2 capacity/flags 字中保留：
; ACTIVE=4096，INACTIVE=最高位置位 | 4096。v1 没有逐项 tombstone；
; 零 ID、重复 ID 和非零尾槽均是损坏，不能解释为删除。
; 所有接口只处理调用者提供的内存，不分配 ID，不做文件或 GUI 操作。
; ============================================================

%ifndef METADATA_IDENTITY_V2_INC
%define METADATA_IDENTITY_V2_INC

MIDV2_CAPACITY             equ 4096
MIDV2_HEADER_SIZE          equ 48
MIDV2_ITEM_SIZE            equ 8
MIDV2_MAX_FILE_SIZE        equ MIDV2_HEADER_SIZE + MIDV2_CAPACITY * MIDV2_ITEM_SIZE

; 文件字节 MPMIDS02 / version 2；v1 是 MPMIDS01 / version 1。
MIDV2_MAGIC                equ 0x32305344494D504D
MIDV2_VERSION              equ 2

MIDV2_HDR_MAGIC_GEN        equ 0
MIDV2_HDR_VERSION          equ 8
MIDV2_HDR_SIZE             equ 12
MIDV2_HDR_GENERATION       equ 16
MIDV2_HDR_OLD_DAT_DIGEST   equ 24
MIDV2_HDR_COUNT            equ 32
MIDV2_HDR_CAPACITY_FLAGS   equ 36
MIDV2_HDR_CHECKSUM         equ 40

MIDV2_CAPACITY_MASK        equ 0x7FFFFFFF
MIDV2_FLAG_INACTIVE        equ 0x80000000
MIDV2_HDR_INACTIVE         equ MIDV2_FLAG_INACTIVE | MIDV2_CAPACITY

MIDV2_FNV_OFFSET           equ 0xCBF29CE484222325
MIDV2_FNV_PRIME            equ 0x00000100000001B3

; 真实 metadata v1 公开磁盘布局；迁移只读该内存布局。
MIDV2_V1_MAGIC             equ 0x31305344494D504D
MIDV2_V1_VERSION           equ 1
MIDV2_V1_HEADER_SIZE       equ 48
MIDV2_V1_ITEM_SIZE         equ 8
MIDV2_V1_CAPACITY          equ 256
MIDV2_V1_FILE_SIZE         equ MIDV2_V1_HEADER_SIZE + MIDV2_V1_CAPACITY * MIDV2_V1_ITEM_SIZE
MIDV2_V1_HDR_GENERATION    equ 16
MIDV2_V1_HDR_DIGEST        equ 24
MIDV2_V1_HDR_COUNT         equ 32
MIDV2_V1_HDR_FLAGS         equ 36
MIDV2_V1_HDR_CHECKSUM      equ 40
MIDV2_V1_RECORDS           equ MIDV2_V1_HEADER_SIZE
MIDV2_V1_FLAG_INACTIVE     equ 0
MIDV2_V1_FLAG_ACTIVE       equ 1

; 成功为零；所有失败均不修改目标。
MIDV2_OK                   equ 0
MIDV2_INVALID              equ 1
MIDV2_CORRUPT              equ 2
MIDV2_FUTURE               equ 3
MIDV2_OVER_CAPACITY        equ 4

global metadata_identity_v2_init, metadata_identity_v2_validate
global metadata_identity_v2_migrate_from_v1
global metadata_identity_v2_build_from_ids
global metadata_identity_v2_serialize, metadata_identity_v2_deserialize

section .text

; rcx=字节缓冲，edx=长度，r8=初值；rax=续接后的 FNV-1a 64。
midv2_fnv:
    mov rax, r8
    mov r10, MIDV2_FNV_PRIME
    test edx, edx
    jz .done
.loop:
    movzx r11d, byte [rcx]
    xor rax, r11
    imul rax, r10
    inc rcx
    dec edx
    jnz .loop
.done:
    ret

; rcx=带逻辑头的 v2 缓冲；覆盖头前 40 字节与 count 个 ID。
midv2_compute_checksum:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    mov edx, MIDV2_HDR_CHECKSUM
    mov r8, MIDV2_FNV_OFFSET
    call midv2_fnv
    mov r8, rax
    lea rcx, [rbx + MIDV2_HEADER_SIZE]
    mov edx, [rbx + MIDV2_HDR_COUNT]
    shl edx, 3
    call midv2_fnv
    add rsp, 0x20
    pop rbx
    ret

; rcx=v2 缓冲。
midv2_rehash:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    call midv2_compute_checksum
    mov [rbx + MIDV2_HDR_CHECKSUM], rax
    add rsp, 0x20
    pop rbx
    ret

; 只检查不使用输入长度的头字段；扫描上界由固定 capacity 保证。
midv2_check_header:
    test rcx, rcx
    jz .invalid
    mov rax, [rcx + MIDV2_HDR_MAGIC_GEN]
    mov r10, MIDV2_MAGIC
    cmp rax, r10
    jne .corrupt
    mov eax, [rcx + MIDV2_HDR_VERSION]
    cmp eax, MIDV2_VERSION
    ja .future
    jne .corrupt
    cmp dword [rcx + MIDV2_HDR_SIZE], MIDV2_HEADER_SIZE
    jne .corrupt
    cmp qword [rcx + MIDV2_HDR_GENERATION], 0
    je .corrupt

    mov r10d, [rcx + MIDV2_HDR_CAPACITY_FLAGS]
    cmp r10d, MIDV2_CAPACITY
    je .active
    cmp r10d, MIDV2_HDR_INACTIVE
    jne .corrupt
    cmp dword [rcx + MIDV2_HDR_COUNT], 0
    jne .corrupt
    mov eax, MIDV2_OK
    ret
.active:
    mov eax, [rcx + MIDV2_HDR_COUNT]
    cmp eax, MIDV2_CAPACITY
    ja .over
    mov eax, MIDV2_OK
    ret
.invalid:
    mov eax, MIDV2_INVALID
    ret
.future:
    mov eax, MIDV2_FUTURE
    ret
.over:
    mov eax, MIDV2_OVER_CAPACITY
    ret
.corrupt:
    mov eax, MIDV2_CORRUPT
    ret

; rcx=v2 逻辑状态；校验头、checksum 与全部 ID。
metadata_identity_v2_validate:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    call midv2_check_header
    test eax, eax
    jnz .done

    mov rcx, rbx
    call midv2_compute_checksum
    cmp rax, [rbx + MIDV2_HDR_CHECKSUM]
    jne .corrupt

    mov edi, [rbx + MIDV2_HDR_COUNT]
    xor esi, esi
.outer:
    cmp esi, edi
    jae .ok
    mov rax, rsi
    mov rdx, [rbx + rax * 8 + MIDV2_HEADER_SIZE]
    test rdx, rdx
    jz .corrupt
    xor ecx, ecx
.previous:
    cmp ecx, esi
    jae .next
    mov rax, rcx
    cmp rdx, [rbx + rax * 8 + MIDV2_HEADER_SIZE]
    je .corrupt
    inc ecx
    jmp .previous
.next:
    inc esi
    jmp .outer
.ok:
    mov eax, MIDV2_OK
    jmp .done
.corrupt:
    mov eax, MIDV2_CORRUPT
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=输入，rdx=精确长度；先检查截断、cross-domain magic 与未来版本。
midv2_validate_buffer:
    push rbx
    push rsi
    sub rsp, 0x28
    mov rbx, rcx
    mov rsi, rdx
    test rbx, rbx
    jz .invalid
    cmp rsi, 8
    jb .corrupt
    mov rax, [rbx]
    mov r10, MIDV2_MAGIC
    cmp rax, r10
    jne .corrupt
    cmp rsi, 12
    jb .corrupt
    mov eax, [rbx + MIDV2_HDR_VERSION]
    cmp eax, MIDV2_VERSION
    ja .future
    jne .corrupt
    cmp rsi, MIDV2_HEADER_SIZE
    jb .corrupt
    mov rcx, rbx
    call midv2_check_header
    test eax, eax
    jnz .done
    mov eax, [rbx + MIDV2_HDR_COUNT]
    shl rax, 3
    add rax, MIDV2_HEADER_SIZE
    cmp rax, rsi
    jne .corrupt
    mov rcx, rbx
    call metadata_identity_v2_validate
    jmp .done
.future:
    mov eax, MIDV2_FUTURE
    jmp .done
.invalid:
    mov eax, MIDV2_INVALID
    jmp .done
.corrupt:
    mov eax, MIDV2_CORRUPT
.done:
    add rsp, 0x28
    pop rsi
    pop rbx
    ret

; rcx=至少 MIDV2_MAX_FILE_SIZE 字节的册；建立 generation=1 的活动空册。
metadata_identity_v2_init:
    push rbx
    push rdi
    sub rsp, 0x28
    test rcx, rcx
    jz .invalid
    mov rbx, rcx
    mov rdi, rbx
    xor eax, eax
    mov ecx, MIDV2_MAX_FILE_SIZE / 8
    cld
    rep stosq
    mov rax, MIDV2_MAGIC
    mov [rbx + MIDV2_HDR_MAGIC_GEN], rax
    mov dword [rbx + MIDV2_HDR_VERSION], MIDV2_VERSION
    mov dword [rbx + MIDV2_HDR_SIZE], MIDV2_HEADER_SIZE
    mov qword [rbx + MIDV2_HDR_GENERATION], 1
    mov qword [rbx + MIDV2_HDR_OLD_DAT_DIGEST], 0
    mov dword [rbx + MIDV2_HDR_CAPACITY_FLAGS], MIDV2_CAPACITY
    mov rcx, rbx
    call midv2_rehash
    mov eax, MIDV2_OK
    jmp .done
.invalid:
    mov eax, MIDV2_INVALID
.done:
    add rsp, 0x28
    pop rdi
    pop rbx
    ret

; Win64：rcx=目标，rdx=ID 数组，r8d=count，r9=generation，
; 第五参数 [rsp+40]=旧 metadata.dat 摘要。count=0 时 ID 指针可为空。
metadata_identity_v2_build_from_ids:
    mov r10, rcx
    mov r11, [rsp + 40]
    push rbx
    push rsi
    push rdi
    sub rsp, 0x40
    mov rbx, r10
    mov rsi, rdx
    mov [rsp + 0x20], r11
    mov [rsp + 0x28], r8d
    mov [rsp + 0x30], r9
    mov [rsp + 0x38], rsi
    test rbx, rbx
    jz .invalid
    test r9, r9
    jz .invalid
    cmp r8d, MIDV2_CAPACITY
    ja .over
    test r8d, r8d
    jz .ids_ok
    test rsi, rsi
    jz .invalid

    mov eax, r8d
    shl rax, 3
    lea rdx, [rsi + rax]
    cmp rbx, rsi
    jb .dest_before
    cmp rbx, rdx
    jb .invalid
    jmp .ids_start
.dest_before:
    lea rcx, [rbx + MIDV2_MAX_FILE_SIZE]
    cmp rcx, rsi
    ja .invalid
.ids_start:
    xor ecx, ecx
.outer:
    cmp ecx, [rsp + 0x28]
    jae .ids_ok
    mov rax, [rsi + rcx * 8]
    test rax, rax
    jz .invalid
    xor edx, edx
.previous:
    cmp edx, ecx
    jae .next
    cmp rax, [rsi + rdx * 8]
    je .invalid
    inc edx
    jmp .previous
.next:
    inc ecx
    jmp .outer

.ids_ok:
    mov rdi, rbx
    xor eax, eax
    mov ecx, MIDV2_MAX_FILE_SIZE / 8
    cld
    rep stosq
    mov rax, MIDV2_MAGIC
    mov [rbx + MIDV2_HDR_MAGIC_GEN], rax
    mov dword [rbx + MIDV2_HDR_VERSION], MIDV2_VERSION
    mov dword [rbx + MIDV2_HDR_SIZE], MIDV2_HEADER_SIZE
    mov rax, [rsp + 0x30]
    mov [rbx + MIDV2_HDR_GENERATION], rax
    mov rax, [rsp + 0x20]
    mov [rbx + MIDV2_HDR_OLD_DAT_DIGEST], rax
    mov eax, [rsp + 0x28]
    mov [rbx + MIDV2_HDR_COUNT], eax
    mov dword [rbx + MIDV2_HDR_CAPACITY_FLAGS], MIDV2_CAPACITY
    mov ecx, eax
    test ecx, ecx
    jz .checksum
    lea rdi, [rbx + MIDV2_HEADER_SIZE]
    mov rsi, [rsp + 0x38]
    cld
    rep movsq
.checksum:
    mov rcx, rbx
    call midv2_rehash
    mov eax, MIDV2_OK
    jmp .done
.over:
    mov eax, MIDV2_OVER_CAPACITY
    jmp .done
.invalid:
    mov eax, MIDV2_INVALID
.done:
    add rsp, 0x40
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=真实 v1 缓冲，rdx=该文件固定精确长度；只读验证。
midv2_validate_v1_buffer:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov rsi, rdx
    test rbx, rbx
    jz .invalid
    cmp rsi, 8
    jb .corrupt
    mov rax, [rbx]
    mov r10, MIDV2_V1_MAGIC
    cmp rax, r10
    jne .corrupt
    cmp rsi, 12
    jb .corrupt
    mov eax, [rbx + MIDV2_HDR_VERSION]
    cmp eax, MIDV2_V1_VERSION
    ja .future
    jne .corrupt
    cmp rsi, MIDV2_V1_FILE_SIZE
    jne .corrupt
    cmp dword [rbx + MIDV2_HDR_SIZE], MIDV2_V1_HEADER_SIZE
    jne .corrupt
    cmp qword [rbx + MIDV2_V1_HDR_GENERATION], 0
    je .corrupt

    mov eax, [rbx + MIDV2_V1_HDR_FLAGS]
    cmp eax, MIDV2_V1_FLAG_ACTIVE
    je .active
    cmp eax, MIDV2_V1_FLAG_INACTIVE
    jne .corrupt
    cmp dword [rbx + MIDV2_V1_HDR_COUNT], 0
    jne .corrupt
    jmp .checksum
.active:
    mov eax, [rbx + MIDV2_V1_HDR_COUNT]
    cmp eax, MIDV2_V1_CAPACITY
    ja .over
.checksum:
    mov rcx, rbx
    mov edx, MIDV2_V1_HDR_CHECKSUM
    mov r8, MIDV2_FNV_OFFSET
    call midv2_fnv
    mov r8, rax
    lea rcx, [rbx + MIDV2_V1_RECORDS]
    mov edx, MIDV2_V1_FILE_SIZE - MIDV2_V1_RECORDS
    call midv2_fnv
    cmp rax, [rbx + MIDV2_V1_HDR_CHECKSUM]
    jne .corrupt

    ; ACTIVE 时前 count 项须非零且唯一，其余槽必须为零；
    ; INACTIVE 是 count=0 的显式屏障，全部 256 槽必须为零。
    xor edi, edi
.record_loop:
    cmp edi, MIDV2_V1_CAPACITY
    jae .ok
    mov rax, [rbx + rdi * 8 + MIDV2_V1_RECORDS]
    cmp dword [rbx + MIDV2_V1_HDR_FLAGS], MIDV2_V1_FLAG_ACTIVE
    jne .must_be_zero
    cmp edi, [rbx + MIDV2_V1_HDR_COUNT]
    jae .must_be_zero
    test rax, rax
    jz .corrupt
    xor esi, esi
.previous:
    cmp esi, edi
    jae .next
    cmp rax, [rbx + rsi * 8 + MIDV2_V1_RECORDS]
    je .corrupt
    inc esi
    jmp .previous
.must_be_zero:
    test rax, rax
    jnz .corrupt
.next:
    inc edi
    jmp .record_loop
.ok:
    mov eax, MIDV2_OK
    jmp .done
.future:
    mov eax, MIDV2_FUTURE
    jmp .done
.over:
    mov eax, MIDV2_OVER_CAPACITY
    jmp .done
.invalid:
    mov eax, MIDV2_INVALID
    jmp .done
.corrupt:
    mov eax, MIDV2_CORRUPT
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=v2 目标，rdx=真实 v1 缓冲，r8d=v1 文件精确长度。
; 输入及不相交检查全部通过后才写目标；ID 顺序、旧 DAT 摘要、
; generation 与活动/不活动屏障均保留，输入缓冲从不写入。
metadata_identity_v2_migrate_from_v1:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    test rbx, rbx
    jz .invalid
    mov rcx, rsi
    mov rdx, rdi
    call midv2_validate_v1_buffer
    test eax, eax
    jnz .done
    test rsi, rsi
    jz .invalid

    lea rdx, [rsi + MIDV2_V1_FILE_SIZE]
    cmp rbx, rsi
    jb .dest_before
    cmp rbx, rdx
    jb .invalid
    jmp .migrate
.dest_before:
    lea rcx, [rbx + MIDV2_MAX_FILE_SIZE]
    cmp rcx, rsi
    ja .invalid
.migrate:
    mov rdi, rbx
    xor eax, eax
    mov ecx, MIDV2_MAX_FILE_SIZE / 8
    cld
    rep stosq
    mov rax, MIDV2_MAGIC
    mov [rbx + MIDV2_HDR_MAGIC_GEN], rax
    mov dword [rbx + MIDV2_HDR_VERSION], MIDV2_VERSION
    mov dword [rbx + MIDV2_HDR_SIZE], MIDV2_HEADER_SIZE
    mov rax, [rsi + MIDV2_V1_HDR_GENERATION]
    mov [rbx + MIDV2_HDR_GENERATION], rax
    mov rax, [rsi + MIDV2_V1_HDR_DIGEST]
    mov [rbx + MIDV2_HDR_OLD_DAT_DIGEST], rax
    mov dword [rbx + MIDV2_HDR_CAPACITY_FLAGS], MIDV2_HDR_INACTIVE
    cmp dword [rsi + MIDV2_V1_HDR_FLAGS], MIDV2_V1_FLAG_ACTIVE
    jne .checksum
    mov dword [rbx + MIDV2_HDR_CAPACITY_FLAGS], MIDV2_CAPACITY
    mov eax, [rsi + MIDV2_V1_HDR_COUNT]
    mov [rbx + MIDV2_HDR_COUNT], eax
    mov ecx, eax
    test ecx, ecx
    jz .checksum
    lea rdi, [rbx + MIDV2_HEADER_SIZE]
    lea rsi, [rsi + MIDV2_V1_RECORDS]
    cld
    rep movsq
.checksum:
    mov rcx, rbx
    call midv2_rehash
    mov eax, MIDV2_OK
    jmp .done
.invalid:
    mov eax, MIDV2_INVALID
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=v2 状态，rdx=输出，r8d=精确逻辑输出长度（48+count*8）。
metadata_identity_v2_serialize:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    call metadata_identity_v2_validate
    test eax, eax
    jnz .done
    test rsi, rsi
    jz .invalid
    mov eax, [rbx + MIDV2_HDR_COUNT]
    shl rax, 3
    add rax, MIDV2_HEADER_SIZE
    cmp rax, rdi
    jne .invalid
    lea rdx, [rbx + rax]
    cmp rsi, rbx
    jb .out_before
    cmp rsi, rdx
    jb .invalid
    jmp .copy
.out_before:
    lea rcx, [rsi + rax]
    cmp rcx, rbx
    ja .invalid
.copy:
    mov ecx, edi
    shr ecx, 3
    mov rdi, rsi
    mov rsi, rbx
    cld
    rep movsq
    mov eax, MIDV2_OK
    jmp .done
.invalid:
    mov eax, MIDV2_INVALID
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=至少 MIDV2_MAX_FILE_SIZE 字节目标，rdx=输入，r8d=精确长度。
metadata_identity_v2_deserialize:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    test rbx, rbx
    jz .invalid
    mov rcx, rsi
    mov rdx, rdi
    call midv2_validate_buffer
    test eax, eax
    jnz .done
    test rsi, rsi
    jz .invalid

    lea rdx, [rsi + rdi]
    cmp rbx, rsi
    jb .dest_before
    cmp rbx, rdx
    jb .invalid
    jmp .copy
.dest_before:
    lea rcx, [rbx + MIDV2_MAX_FILE_SIZE]
    cmp rcx, rsi
    ja .invalid
.copy:
    mov ecx, edi
    shr ecx, 3
    mov rdi, rbx
    mov rsi, rsi
    cld
    rep movsq
    mov eax, MIDV2_OK
    jmp .done
.invalid:
    mov eax, MIDV2_INVALID
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

%endif
