; ============================================================
; FEAT05：custom/history 顺序稳定引用侧存 v2 独立核心（纯内存）
;
; 48 字节头保持 generation、旧 DAT 的域内 FNV-64 摘要、count、
; capacity=4096 与 FNV-1a 64 checksum。随后按原顺序保存 uint64 ID。
; custom/history 使用独立 magic；v1 只读迁移保留原顺序、摘要和代次。
; 所有接口只处理调用者内存，不分配 ID，不连接生产状态或文件系统。
; ============================================================

%ifndef ORDERED_IDENTITY_V2_INC
%define ORDERED_IDENTITY_V2_INC

OIDV2_CAPACITY             equ 4096
OIDV2_HEADER_SIZE          equ 48
OIDV2_ITEM_SIZE            equ 8
OIDV2_MAX_FILE_SIZE        equ OIDV2_HEADER_SIZE + OIDV2_CAPACITY * OIDV2_ITEM_SIZE

OIDV2_DOMAIN_CUSTOM        equ 0
OIDV2_DOMAIN_HISTORY       equ 1

; 文件字节 MPCIDS02 / MPHIDS02，version=2。
OIDV2_CUSTOM_MAGIC         equ 0x323053444943504D
OIDV2_HISTORY_MAGIC        equ 0x323053444948504D
OIDV2_VERSION              equ 2

OIDV2_HDR_MAGIC_GEN        equ 0
OIDV2_HDR_VERSION          equ 8
OIDV2_HDR_SIZE             equ 12
OIDV2_HDR_GENERATION       equ 16
OIDV2_HDR_OLD_DAT_DIGEST   equ 24
OIDV2_HDR_COUNT            equ 32
OIDV2_HDR_CAPACITY         equ 36
OIDV2_HDR_CHECKSUM         equ 40

OIDV2_FNV_OFFSET           equ 0xCBF29CE484222325
OIDV2_FNV_PRIME            equ 0x00000100000001B3

; 真实 v1 公开布局；旧 DAT 摘要与 generation 从这些字段原样迁移。
OIDV2_V1_CUSTOM_MAGIC      equ 0x313053444943504D
OIDV2_V1_HISTORY_MAGIC     equ 0x313053444948504D
OIDV2_V1_VERSION           equ 1
OIDV2_V1_HEADER_SIZE       equ 48
OIDV2_V1_ITEM_SIZE         equ 8
OIDV2_V1_CUSTOM_CAPACITY   equ 256
OIDV2_V1_HISTORY_CAPACITY  equ 64
OIDV2_V1_HDR_GENERATION    equ 16
OIDV2_V1_HDR_DIGEST        equ 24
OIDV2_V1_HDR_COUNT         equ 32
OIDV2_V1_HDR_RESERVED      equ 36
OIDV2_V1_HDR_CHECKSUM      equ 40

; 成功为零；任何失败均不修改目标。
OIDV2_OK                   equ 0
OIDV2_INVALID              equ 1
OIDV2_CORRUPT              equ 2
OIDV2_FUTURE               equ 3
OIDV2_OVER_CAPACITY        equ 4

global ordered_identity_v2_init, ordered_identity_v2_validate
global ordered_identity_v2_migrate_from_v1
global ordered_identity_v2_build_from_ids
global ordered_identity_v2_serialize, ordered_identity_v2_deserialize

section .text

; rcx=字节，edx=长度，r8=初值；rax=续接后的 FNV-1a 64。
oidv2_fnv:
    mov rax, r8
    mov r10, OIDV2_FNV_PRIME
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

; rcx=已通过头检查的 v2 缓冲；返回头前 40 字节与 count 个 ID 的 checksum。
oidv2_compute_checksum:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    mov edx, OIDV2_HDR_CHECKSUM
    mov r8, OIDV2_FNV_OFFSET
    call oidv2_fnv
    mov r8, rax
    lea rcx, [rbx + OIDV2_HEADER_SIZE]
    mov edx, [rbx + OIDV2_HDR_COUNT]
    shl edx, 3
    call oidv2_fnv
    add rsp, 0x20
    pop rbx
    ret

; rcx=v2 缓冲。
oidv2_rehash:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    call oidv2_compute_checksum
    mov [rbx + OIDV2_HDR_CHECKSUM], rax
    add rsp, 0x20
    pop rbx
    ret

; rcx=v2 缓冲，edx=域。选错域时 magic 必然不匹配。
oidv2_check_header:
    test rcx, rcx
    jz .invalid
    cmp edx, OIDV2_DOMAIN_HISTORY
    ja .invalid
    mov r10, OIDV2_CUSTOM_MAGIC
    test edx, edx
    jz .magic_ready
    mov r10, OIDV2_HISTORY_MAGIC
.magic_ready:
    mov rax, [rcx + OIDV2_HDR_MAGIC_GEN]
    cmp rax, r10
    jne .corrupt
    mov eax, [rcx + OIDV2_HDR_VERSION]
    cmp eax, OIDV2_VERSION
    ja .future
    jne .corrupt
    cmp dword [rcx + OIDV2_HDR_SIZE], OIDV2_HEADER_SIZE
    jne .corrupt
    mov eax, [rcx + OIDV2_HDR_CAPACITY]
    cmp eax, OIDV2_CAPACITY
    jne .corrupt
    mov eax, [rcx + OIDV2_HDR_COUNT]
    cmp eax, OIDV2_CAPACITY
    ja .over
    cmp qword [rcx + OIDV2_HDR_GENERATION], 0
    je .corrupt
    mov eax, OIDV2_OK
    ret
.invalid:
    mov eax, OIDV2_INVALID
    ret
.future:
    mov eax, OIDV2_FUTURE
    ret
.over:
    mov eax, OIDV2_OVER_CAPACITY
    ret
.corrupt:
    mov eax, OIDV2_CORRUPT
    ret

; rcx=v2 逻辑缓冲，edx=期望域；同时验证头、checksum、非零与唯一 ID。
ordered_identity_v2_validate:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov edi, edx
    call oidv2_check_header
    test eax, eax
    jnz .done
    mov rcx, rbx
    call oidv2_compute_checksum
    cmp rax, [rbx + OIDV2_HDR_CHECKSUM]
    jne .corrupt
    mov edi, [rbx + OIDV2_HDR_COUNT]
    xor esi, esi
.outer:
    cmp esi, edi
    jae .ok
    mov rax, rsi
    shl rax, 3
    mov rdx, [rbx + rax + OIDV2_HEADER_SIZE]
    test rdx, rdx
    jz .corrupt
    xor ecx, ecx
.previous:
    cmp ecx, esi
    jae .next
    mov rax, rcx
    shl rax, 3
    cmp rdx, [rbx + rax + OIDV2_HEADER_SIZE]
    je .corrupt
    inc ecx
    jmp .previous
.next:
    inc esi
    jmp .outer
.ok:
    mov eax, OIDV2_OK
    jmp .done
.corrupt:
    mov eax, OIDV2_CORRUPT
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=输入，rdx=精确字节数，r8d=期望域。
; 先检查截断、magic 与未来版本，再完整验证逻辑缓冲。
oidv2_validate_buffer:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    test rbx, rbx
    jz .invalid
    cmp edi, OIDV2_DOMAIN_HISTORY
    ja .invalid
    cmp rsi, 8
    jb .corrupt
    mov r10, OIDV2_CUSTOM_MAGIC
    test edi, edi
    jz .magic_ready
    mov r10, OIDV2_HISTORY_MAGIC
.magic_ready:
    cmp [rbx], r10
    jne .corrupt
    cmp rsi, 12
    jb .corrupt
    mov eax, [rbx + OIDV2_HDR_VERSION]
    cmp eax, OIDV2_VERSION
    ja .future
    jne .corrupt
    cmp rsi, OIDV2_HEADER_SIZE
    jb .corrupt
    mov rcx, rbx
    mov edx, edi
    call oidv2_check_header
    test eax, eax
    jnz .done
    mov eax, [rbx + OIDV2_HDR_COUNT]
    shl rax, 3
    add rax, OIDV2_HEADER_SIZE
    cmp rax, rsi
    jne .corrupt
    mov rcx, rbx
    mov edx, edi
    call ordered_identity_v2_validate
    jmp .done
.future:
    mov eax, OIDV2_FUTURE
    jmp .done
.invalid:
    mov eax, OIDV2_INVALID
    jmp .done
.corrupt:
    mov eax, OIDV2_CORRUPT
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=至少 OIDV2_MAX_FILE_SIZE 字节的状态，edx=0 custom / 1 history。
; 建立 generation=1、空摘要、空 ID 的顺序册。域无效时不写缓冲。
ordered_identity_v2_init:
    push rbx
    push rdi
    sub rsp, 0x28
    mov rbx, rcx
    mov [rsp + 0x20], edx
    test rcx, rcx
    jz .invalid
    cmp edx, OIDV2_DOMAIN_HISTORY
    ja .invalid
    mov rdi, rbx
    xor eax, eax
    mov ecx, OIDV2_MAX_FILE_SIZE / 8
    cld
    rep stosq
    mov rax, OIDV2_CUSTOM_MAGIC
    cmp dword [rsp + 0x20], OIDV2_DOMAIN_CUSTOM
    je .store_magic
    mov rax, OIDV2_HISTORY_MAGIC
.store_magic:
    mov [rbx + OIDV2_HDR_MAGIC_GEN], rax
    mov dword [rbx + OIDV2_HDR_VERSION], OIDV2_VERSION
    mov dword [rbx + OIDV2_HDR_SIZE], OIDV2_HEADER_SIZE
    mov qword [rbx + OIDV2_HDR_GENERATION], 1
    mov qword [rbx + OIDV2_HDR_OLD_DAT_DIGEST], 0
    mov dword [rbx + OIDV2_HDR_CAPACITY], OIDV2_CAPACITY
    mov rcx, rbx
    call oidv2_rehash
    mov eax, OIDV2_OK
    jmp .done
.invalid:
    mov eax, OIDV2_INVALID
.done:
    add rsp, 0x28
    pop rdi
    pop rbx
    ret

; Win64：rcx=目标，rdx=顺序 ID 数组，r8d=count，r9=generation，
; [rsp+40]=旧 DAT 的域内摘要，[rsp+48]=域。count=0 时数组可为空。
; 全部验证完成后才写目标；摘要字段不参与域算法，按该域旧 DAT 原值保存。
ordered_identity_v2_build_from_ids:
    mov r10, rcx
    mov r11, [rsp + 40]
    mov eax, [rsp + 48]
    push rbx
    push rsi
    push rdi
    sub rsp, 0x40
    mov rbx, r10
    mov rsi, rdx
    mov [rsp + 0x20], r11
    mov [rsp + 0x28], r8d
    mov dword [rsp + 0x30], eax
    mov [rsp + 0x38], r9
    test rbx, rbx
    jz .invalid
    cmp dword [rsp + 0x30], OIDV2_DOMAIN_HISTORY
    ja .invalid
    cmp r9, 0
    je .invalid
    cmp r8d, OIDV2_CAPACITY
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
    jmp .scan_start
.dest_before:
    lea rcx, [rbx + OIDV2_MAX_FILE_SIZE]
    cmp rcx, rsi
    ja .invalid

.scan_start:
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
    mov ecx, OIDV2_MAX_FILE_SIZE / 8
    cld
    rep stosq
    mov rax, OIDV2_CUSTOM_MAGIC
    cmp dword [rsp + 0x30], OIDV2_DOMAIN_CUSTOM
    je .store_magic
    mov rax, OIDV2_HISTORY_MAGIC
.store_magic:
    mov [rbx + OIDV2_HDR_MAGIC_GEN], rax
    mov dword [rbx + OIDV2_HDR_VERSION], OIDV2_VERSION
    mov dword [rbx + OIDV2_HDR_SIZE], OIDV2_HEADER_SIZE
    mov rax, [rsp + 0x38]
    mov [rbx + OIDV2_HDR_GENERATION], rax
    mov rax, [rsp + 0x20]
    mov [rbx + OIDV2_HDR_OLD_DAT_DIGEST], rax
    mov eax, [rsp + 0x28]
    mov [rbx + OIDV2_HDR_COUNT], eax
    mov dword [rbx + OIDV2_HDR_CAPACITY], OIDV2_CAPACITY
    mov ecx, eax
    test ecx, ecx
    jz .checksum
    lea rdi, [rbx + OIDV2_HEADER_SIZE]
    rep movsq
.checksum:
    mov rcx, rbx
    call oidv2_rehash
    mov eax, OIDV2_OK
    jmp .done
.over:
    mov eax, OIDV2_OVER_CAPACITY
    jmp .done
.invalid:
    mov eax, OIDV2_INVALID
.done:
    add rsp, 0x40
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=v1 缓冲，edx=精确长度，r8d=域。只验证，不修改输入。
; custom/history 分别遵守原 v1 的 256/64 容量与各自 magic。
oidv2_validate_v1_buffer:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    test rbx, rbx
    jz .invalid
    cmp edi, OIDV2_DOMAIN_HISTORY
    ja .invalid
    cmp rsi, 8
    jb .corrupt
    mov r10, OIDV2_V1_CUSTOM_MAGIC
    test edi, edi
    jz .magic_ready
    mov r10, OIDV2_V1_HISTORY_MAGIC
.magic_ready:
    cmp [rbx], r10
    jne .corrupt
    cmp rsi, 12
    jb .corrupt
    mov eax, [rbx + OIDV2_HDR_VERSION]
    cmp eax, OIDV2_V1_VERSION
    ja .future
    jne .corrupt
    cmp rsi, OIDV2_V1_HEADER_SIZE
    jb .corrupt
    cmp dword [rbx + OIDV2_HDR_SIZE], OIDV2_V1_HEADER_SIZE
    jne .corrupt
    mov eax, [rbx + OIDV2_V1_HDR_COUNT]
    mov ecx, OIDV2_V1_CUSTOM_CAPACITY
    cmp edi, OIDV2_DOMAIN_CUSTOM
    je .capacity_ready
    mov ecx, OIDV2_V1_HISTORY_CAPACITY
.capacity_ready:
    cmp eax, ecx
    ja .over
    cmp dword [rbx + OIDV2_V1_HDR_RESERVED], 0
    jne .corrupt
    cmp qword [rbx + OIDV2_V1_HDR_GENERATION], 0
    je .corrupt
    mov eax, [rbx + OIDV2_V1_HDR_COUNT]
    shl rax, 3
    add rax, OIDV2_V1_HEADER_SIZE
    cmp rax, rsi
    jne .corrupt

    mov rcx, rbx
    mov edx, OIDV2_V1_HDR_CHECKSUM
    mov r8, OIDV2_FNV_OFFSET
    call oidv2_fnv
    mov r8, rax
    lea rcx, [rbx + OIDV2_V1_HEADER_SIZE]
    mov edx, [rbx + OIDV2_V1_HDR_COUNT]
    shl edx, 3
    call oidv2_fnv
    cmp rax, [rbx + OIDV2_V1_HDR_CHECKSUM]
    jne .corrupt

    mov edi, [rbx + OIDV2_V1_HDR_COUNT]
    xor esi, esi
.outer:
    cmp esi, edi
    jae .ok
    mov rax, rsi
    shl rax, 3
    mov rdx, [rbx + rax + OIDV2_V1_HEADER_SIZE]
    test rdx, rdx
    jz .corrupt
    xor ecx, ecx
.previous:
    cmp ecx, esi
    jae .next
    mov rax, rcx
    shl rax, 3
    cmp rdx, [rbx + rax + OIDV2_V1_HEADER_SIZE]
    je .corrupt
    inc ecx
    jmp .previous
.next:
    inc esi
    jmp .outer
.ok:
    mov eax, OIDV2_OK
    jmp .done
.future:
    mov eax, OIDV2_FUTURE
    jmp .done
.over:
    mov eax, OIDV2_OVER_CAPACITY
    jmp .done
.invalid:
    mov eax, OIDV2_INVALID
    jmp .done
.corrupt:
    mov eax, OIDV2_CORRUPT
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=v2 目标，rdx=真实 v1 缓冲，r8d=v1 精确长度，r9d=域。
; 完整验证且确认两区间分离后才写目标，保留顺序、旧 DAT 摘要与 generation。
ordered_identity_v2_migrate_from_v1:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x30
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    mov [rsp + 0x20], r9d
    test rbx, rbx
    jz .invalid
    test rsi, rsi
    jz .invalid
    mov rcx, rsi
    mov edx, edi
    mov r8d, [rsp + 0x20]
    call oidv2_validate_v1_buffer
    test eax, eax
    jnz .done

    mov eax, edi
    lea rdx, [rsi + rax]
    cmp rbx, rsi
    jb .dest_before
    cmp rbx, rdx
    jb .invalid
    jmp .migrate
.dest_before:
    lea rcx, [rbx + OIDV2_MAX_FILE_SIZE]
    cmp rcx, rsi
    ja .invalid

.migrate:
    mov rdi, rbx
    xor eax, eax
    mov ecx, OIDV2_MAX_FILE_SIZE / 8
    cld
    rep stosq
    mov rax, OIDV2_CUSTOM_MAGIC
    cmp dword [rsp + 0x20], OIDV2_DOMAIN_CUSTOM
    je .store_magic
    mov rax, OIDV2_HISTORY_MAGIC
.store_magic:
    mov [rbx + OIDV2_HDR_MAGIC_GEN], rax
    mov dword [rbx + OIDV2_HDR_VERSION], OIDV2_VERSION
    mov dword [rbx + OIDV2_HDR_SIZE], OIDV2_HEADER_SIZE
    mov rax, [rsi + OIDV2_V1_HDR_GENERATION]
    mov [rbx + OIDV2_HDR_GENERATION], rax
    mov rax, [rsi + OIDV2_V1_HDR_DIGEST]
    mov [rbx + OIDV2_HDR_OLD_DAT_DIGEST], rax
    mov eax, [rsi + OIDV2_V1_HDR_COUNT]
    mov [rbx + OIDV2_HDR_COUNT], eax
    mov dword [rbx + OIDV2_HDR_CAPACITY], OIDV2_CAPACITY
    mov ecx, eax
    test ecx, ecx
    jz .checksum
    lea rdi, [rbx + OIDV2_HEADER_SIZE]
    lea rsi, [rsi + OIDV2_V1_HEADER_SIZE]
    rep movsq
.checksum:
    mov rcx, rbx
    call oidv2_rehash
    mov eax, OIDV2_OK
    jmp .done
.invalid:
    mov eax, OIDV2_INVALID
.done:
    add rsp, 0x30
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=v2 状态，rdx=输出，r8d=精确输出长度，r9d=期望域。
; 成功只输出 48 字节头与 count 个 ID；任何失败都保持输出原样。
ordered_identity_v2_serialize:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x30
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    mov [rsp + 0x20], r9d
    mov edx, r9d
    call ordered_identity_v2_validate
    test eax, eax
    jnz .done
    test rsi, rsi
    jz .invalid
    mov eax, [rbx + OIDV2_HDR_COUNT]
    shl rax, 3
    add rax, OIDV2_HEADER_SIZE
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
    mov ecx, eax
    shr ecx, 3
    mov rdi, rsi
    mov rsi, rbx
    cld
    rep movsq
    mov eax, OIDV2_OK
    jmp .done
.invalid:
    mov eax, OIDV2_INVALID
.done:
    add rsp, 0x30
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=至少 OIDV2_MAX_FILE_SIZE 字节的目标，rdx=输入，r8d=输入精确长度，
; r9d=期望域。输入全部通过后才写目标，失败不产生部分输出。
ordered_identity_v2_deserialize:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x30
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    mov [rsp + 0x20], r9d
    test rbx, rbx
    jz .invalid
    test rsi, rsi
    jz .invalid
    mov rcx, rsi
    mov edx, edi
    mov r8d, [rsp + 0x20]
    call oidv2_validate_buffer
    test eax, eax
    jnz .done

    mov eax, edi
    lea rdx, [rsi + rax]
    cmp rbx, rsi
    jb .dest_before
    cmp rbx, rdx
    jb .invalid
    jmp .copy
.dest_before:
    lea rcx, [rbx + OIDV2_MAX_FILE_SIZE]
    cmp rcx, rsi
    ja .invalid
.copy:
    mov ecx, edi
    shr ecx, 3
    mov rdi, rbx
    cld
    rep movsq
    mov eax, OIDV2_OK
    jmp .done
.invalid:
    mov eax, OIDV2_INVALID
.done:
    add rsp, 0x30
    pop rdi
    pop rsi
    pop rbx
    ret

%endif
