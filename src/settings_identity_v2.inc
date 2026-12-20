; ============================================================
; FEAT05：settings 稳定引用侧存 v2 独立核心（纯内存，不接生产）
;
; 独立文件字节 MPSIDS02 / version 2。48 字节头保存 generation、旧
; settings.dat 完整字节的 FNV-64 摘要、记录数、capacity=4096 和 FNV-1a
; 64 checksum；随后按原顺序保存记录 ID。v1 唯一的上次播放 ID 迁为
; 一项记录，不活动记录迁为 0 项，因此不再另存冗余 flags。
; 所有接口只处理调用者提供的内存，不分配 ID，不做文件、路径或 GUI 操作。
; ============================================================

%ifndef SETTINGS_IDENTITY_V2_INC
%define SETTINGS_IDENTITY_V2_INC

SIDV2_CAPACITY             equ 4096
SIDV2_HEADER_SIZE          equ 48
SIDV2_ITEM_SIZE            equ 8
SIDV2_MAX_FILE_SIZE        equ SIDV2_HEADER_SIZE + SIDV2_CAPACITY * SIDV2_ITEM_SIZE

; 文件字节 MPSIDS02 / version=2；v1 是 MPSIDS01 / version=1。
SIDV2_MAGIC                equ 0x323053444953504D
SIDV2_VERSION              equ 2

SIDV2_HDR_MAGIC_GEN        equ 0
SIDV2_HDR_VERSION          equ 8
SIDV2_HDR_SIZE             equ 12
SIDV2_HDR_GENERATION       equ 16
SIDV2_HDR_OLD_DAT_DIGEST   equ 24
SIDV2_HDR_COUNT            equ 32
SIDV2_HDR_CAPACITY         equ 36
SIDV2_HDR_CHECKSUM         equ 40

SIDV2_FNV_OFFSET           equ 0xCBF29CE484222325
SIDV2_FNV_PRIME            equ 0x00000100000001B3

; 真实 v1 公开磁盘布局；只读迁移，不连接 v1 的生产状态或文件操作。
SIDV2_V1_MAGIC             equ 0x313053444953504D
SIDV2_V1_VERSION           equ 1
SIDV2_V1_HEADER_SIZE       equ 56
SIDV2_V1_HDR_GENERATION    equ 16
SIDV2_V1_HDR_DIGEST        equ 24
SIDV2_V1_HDR_TRACK_ID      equ 32
SIDV2_V1_HDR_FLAGS         equ 40
SIDV2_V1_HDR_RESERVED      equ 44
SIDV2_V1_HDR_CHECKSUM      equ 48
SIDV2_V1_FLAG_ACTIVE       equ 1

; 成功为零；所有失败均不修改目标。
SIDV2_OK                   equ 0
SIDV2_INVALID              equ 1
SIDV2_CORRUPT              equ 2
SIDV2_FUTURE               equ 3
SIDV2_OVER_CAPACITY        equ 4

global settings_identity_v2_init, settings_identity_v2_validate
global settings_identity_v2_migrate_from_v1
global settings_identity_v2_build_from_ids
global settings_identity_v2_serialize, settings_identity_v2_deserialize

section .text

; rcx=字节缓冲，edx=长度，r8=初值；rax=续接后的 FNV-1a 64。
sidv2_fnv:
    mov rax, r8
    mov r10, SIDV2_FNV_PRIME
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

; rcx=带合法头的 v2 缓冲；返回头前 40 字节与全部 ID 的 checksum。
sidv2_compute_checksum:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    mov edx, SIDV2_HDR_CHECKSUM
    mov r8, SIDV2_FNV_OFFSET
    call sidv2_fnv
    mov r8, rax
    lea rcx, [rbx + SIDV2_HEADER_SIZE]
    mov edx, [rbx + SIDV2_HDR_COUNT]
    shl edx, 3
    call sidv2_fnv
    add rsp, 0x20
    pop rbx
    ret

; rcx=v2 缓冲。
sidv2_rehash:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    call sidv2_compute_checksum
    mov [rbx + SIDV2_HDR_CHECKSUM], rax
    add rsp, 0x20
    pop rbx
    ret

; rcx=v2 缓冲；只检查不使用输入长度的头字段，同时保证扫描安全。
sidv2_check_header:
    test rcx, rcx
    jz .invalid
    mov rax, [rcx + SIDV2_HDR_MAGIC_GEN]
    mov r10, SIDV2_MAGIC
    cmp rax, r10
    jne .corrupt
    mov eax, [rcx + SIDV2_HDR_VERSION]
    cmp eax, SIDV2_VERSION
    ja .future
    jne .corrupt
    cmp dword [rcx + SIDV2_HDR_SIZE], SIDV2_HEADER_SIZE
    jne .corrupt
    mov eax, [rcx + SIDV2_HDR_CAPACITY]
    cmp eax, SIDV2_CAPACITY
    jne .corrupt
    mov eax, [rcx + SIDV2_HDR_COUNT]
    cmp eax, SIDV2_CAPACITY
    ja .over
    cmp qword [rcx + SIDV2_HDR_GENERATION], 0
    je .corrupt
    mov eax, SIDV2_OK
    ret
.invalid:
    mov eax, SIDV2_INVALID
    ret
.future:
    mov eax, SIDV2_FUTURE
    ret
.over:
    mov eax, SIDV2_OVER_CAPACITY
    ret
.corrupt:
    mov eax, SIDV2_CORRUPT
    ret

; rcx=v2 逻辑缓冲；校验头、checksum、非零 ID 与重复 ID。
settings_identity_v2_validate:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    call sidv2_check_header
    test eax, eax
    jnz .done

    mov rcx, rbx
    call sidv2_compute_checksum
    cmp rax, [rbx + SIDV2_HDR_CHECKSUM]
    jne .corrupt

    mov edi, [rbx + SIDV2_HDR_COUNT]
    xor esi, esi
.outer:
    cmp esi, edi
    jae .ok
    mov rax, rsi
    shl rax, 3
    mov rdx, [rbx + rax + SIDV2_HEADER_SIZE]
    test rdx, rdx
    jz .corrupt
    xor ecx, ecx
.previous:
    cmp ecx, esi
    jae .next
    mov rax, rcx
    shl rax, 3
    cmp rdx, [rbx + rax + SIDV2_HEADER_SIZE]
    je .corrupt
    inc ecx
    jmp .previous
.next:
    inc esi
    jmp .outer
.ok:
    mov eax, SIDV2_OK
    jmp .done
.corrupt:
    mov eax, SIDV2_CORRUPT
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=输入，rdx=精确长度；在读取整个结构前先检查截断、magic 与未来版本。
sidv2_validate_buffer:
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
    mov r10, SIDV2_MAGIC
    cmp rax, r10
    jne .corrupt
    cmp rsi, 12
    jb .corrupt
    mov eax, [rbx + SIDV2_HDR_VERSION]
    cmp eax, SIDV2_VERSION
    ja .future
    jne .corrupt
    cmp rsi, SIDV2_HEADER_SIZE
    jb .corrupt
    mov rcx, rbx
    call sidv2_check_header
    test eax, eax
    jnz .done
    mov eax, [rbx + SIDV2_HDR_COUNT]
    shl rax, 3
    add rax, SIDV2_HEADER_SIZE
    cmp rax, rsi
    jne .corrupt
    mov rcx, rbx
    call settings_identity_v2_validate
    jmp .done
.future:
    mov eax, SIDV2_FUTURE
    jmp .done
.invalid:
    mov eax, SIDV2_INVALID
    jmp .done
.corrupt:
    mov eax, SIDV2_CORRUPT
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=至少 SIDV2_MAX_FILE_SIZE 字节的册；清零后建立 generation=1 的空册。
settings_identity_v2_init:
    push rbx
    push rdi
    sub rsp, 0x28
    test rcx, rcx
    jz .invalid
    mov rbx, rcx
    mov rdi, rcx
    xor eax, eax
    mov ecx, SIDV2_MAX_FILE_SIZE / 8
    cld
    rep stosq
    mov rax, SIDV2_MAGIC
    mov [rbx + SIDV2_HDR_MAGIC_GEN], rax
    mov dword [rbx + SIDV2_HDR_VERSION], SIDV2_VERSION
    mov dword [rbx + SIDV2_HDR_SIZE], SIDV2_HEADER_SIZE
    mov qword [rbx + SIDV2_HDR_GENERATION], 1
    mov qword [rbx + SIDV2_HDR_OLD_DAT_DIGEST], 0
    mov dword [rbx + SIDV2_HDR_CAPACITY], SIDV2_CAPACITY
    mov rcx, rbx
    call sidv2_rehash
    mov eax, SIDV2_OK
    jmp .done
.invalid:
    mov eax, SIDV2_INVALID
.done:
    add rsp, 0x28
    pop rdi
    pop rbx
    ret

; Win64：rcx=目标，rdx=ID 数组，r8d=count，r9=generation，
; 第五参数 [rsp+40]=旧 settings.dat 摘要。count=0 时 ID 指针可为空。
; 逐项确认非零、唯一且 count<=4096 后才写目标；失败不产生部分输出。
settings_identity_v2_build_from_ids:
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
    cmp r8d, SIDV2_CAPACITY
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
    lea rcx, [rbx + SIDV2_MAX_FILE_SIZE]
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
    mov ecx, SIDV2_MAX_FILE_SIZE / 8
    cld
    rep stosq
    mov rax, SIDV2_MAGIC
    mov [rbx + SIDV2_HDR_MAGIC_GEN], rax
    mov dword [rbx + SIDV2_HDR_VERSION], SIDV2_VERSION
    mov dword [rbx + SIDV2_HDR_SIZE], SIDV2_HEADER_SIZE
    mov rax, [rsp + 0x30]
    mov [rbx + SIDV2_HDR_GENERATION], rax
    mov rax, [rsp + 0x20]
    mov [rbx + SIDV2_HDR_OLD_DAT_DIGEST], rax
    mov eax, [rsp + 0x28]
    mov [rbx + SIDV2_HDR_COUNT], eax
    mov dword [rbx + SIDV2_HDR_CAPACITY], SIDV2_CAPACITY
    mov ecx, eax
    test ecx, ecx
    jz .checksum
    lea rdi, [rbx + SIDV2_HEADER_SIZE]
    mov rsi, [rsp + 0x38]
    rep movsq
.checksum:
    mov rcx, rbx
    call sidv2_rehash
    mov eax, SIDV2_OK
    jmp .done
.over:
    mov eax, SIDV2_OVER_CAPACITY
    jmp .done
.invalid:
    mov eax, SIDV2_INVALID
.done:
    add rsp, 0x40
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=v1 缓冲，rdx=精确长度；仅验证，不改动输入。
sidv2_validate_v1_buffer:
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
    mov r10, SIDV2_V1_MAGIC
    cmp rax, r10
    jne .corrupt
    cmp rsi, 12
    jb .corrupt
    mov eax, [rbx + SIDV2_HDR_VERSION]
    cmp eax, SIDV2_V1_VERSION
    ja .future
    jne .corrupt
    cmp rsi, SIDV2_V1_HEADER_SIZE
    jne .corrupt
    cmp dword [rbx + SIDV2_HDR_SIZE], SIDV2_V1_HEADER_SIZE
    jne .corrupt
    cmp dword [rbx + SIDV2_V1_HDR_RESERVED], 0
    jne .corrupt
    cmp qword [rbx + SIDV2_V1_HDR_GENERATION], 0
    je .corrupt

    mov ecx, [rbx + SIDV2_V1_HDR_FLAGS]
    cmp ecx, 0
    je .inactive
    cmp ecx, SIDV2_V1_FLAG_ACTIVE
    jne .corrupt
    cmp qword [rbx + SIDV2_V1_HDR_TRACK_ID], 0
    je .corrupt
    jmp .checksum
.inactive:
    cmp qword [rbx + SIDV2_V1_HDR_TRACK_ID], 0
    jne .corrupt
.checksum:
    mov rcx, rbx
    mov edx, SIDV2_V1_HDR_CHECKSUM
    mov r8, SIDV2_FNV_OFFSET
    call sidv2_fnv
    cmp rax, [rbx + SIDV2_V1_HDR_CHECKSUM]
    jne .corrupt
    mov eax, SIDV2_OK
    jmp .done
.future:
    mov eax, SIDV2_FUTURE
    jmp .done
.invalid:
    mov eax, SIDV2_INVALID
    jmp .done
.corrupt:
    mov eax, SIDV2_CORRUPT
.done:
    add rsp, 0x28
    pop rsi
    pop rbx
    ret

; rcx=v2 目标，rdx=真实 v1 缓冲，r8d=v1 的精确长度。
; 输入完整验证且确认不相交后才写目标；活动 ID、摘要和 generation 原样保留。
settings_identity_v2_migrate_from_v1:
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
    mov rcx, rsi
    mov edx, edi
    call sidv2_validate_v1_buffer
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
    lea rcx, [rbx + SIDV2_MAX_FILE_SIZE]
    cmp rcx, rsi
    ja .invalid

.migrate:
    mov rdi, rbx
    xor eax, eax
    mov ecx, SIDV2_MAX_FILE_SIZE / 8
    cld
    rep stosq
    mov rax, SIDV2_MAGIC
    mov [rbx + SIDV2_HDR_MAGIC_GEN], rax
    mov dword [rbx + SIDV2_HDR_VERSION], SIDV2_VERSION
    mov dword [rbx + SIDV2_HDR_SIZE], SIDV2_HEADER_SIZE
    mov rax, [rsi + SIDV2_V1_HDR_GENERATION]
    mov [rbx + SIDV2_HDR_GENERATION], rax
    mov rax, [rsi + SIDV2_V1_HDR_DIGEST]
    mov [rbx + SIDV2_HDR_OLD_DAT_DIGEST], rax
    mov dword [rbx + SIDV2_HDR_CAPACITY], SIDV2_CAPACITY
    cmp dword [rsi + SIDV2_V1_HDR_FLAGS], SIDV2_V1_FLAG_ACTIVE
    jne .checksum
    mov dword [rbx + SIDV2_HDR_COUNT], 1
    mov rax, [rsi + SIDV2_V1_HDR_TRACK_ID]
    mov [rbx + SIDV2_HEADER_SIZE], rax
.checksum:
    mov rcx, rbx
    call sidv2_rehash
    mov eax, SIDV2_OK
    jmp .done
.invalid:
    mov eax, SIDV2_INVALID
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=v2 状态，rdx=输出，r8d=精确输出长度。
; 成功后输出头加 count 个 ID；任何失败都保持输出原样。
settings_identity_v2_serialize:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    call settings_identity_v2_validate
    test eax, eax
    jnz .done
    test rsi, rsi
    jz .invalid
    mov eax, [rbx + SIDV2_HDR_COUNT]
    shl rax, 3
    add rax, SIDV2_HEADER_SIZE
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
    mov eax, SIDV2_OK
    jmp .done
.invalid:
    mov eax, SIDV2_INVALID
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=至少 SIDV2_MAX_FILE_SIZE 字节的目标状态，rdx=输入，r8d=输入精确长度。
; 输入完整通过 magic/版本/长度/count/checksum/ID 检查后才写入目标。
settings_identity_v2_deserialize:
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
    mov rcx, rsi
    mov edx, edi
    call sidv2_validate_buffer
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
    lea rcx, [rbx + SIDV2_MAX_FILE_SIZE]
    cmp rcx, rsi
    ja .invalid
.copy:
    mov ecx, edi
    shr ecx, 3
    mov rdi, rbx
    cld
    rep movsq
    mov eax, SIDV2_OK
    jmp .done
.invalid:
    mov eax, SIDV2_INVALID
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

%endif
