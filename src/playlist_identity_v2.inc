; ============================================================
; FEAT05：用户歌单稳定成员引用侧存 v2 独立核心（纯内存）
;
; 文件字节 MPPIDS02 / version 2：
;   +0  magic                 +8  version/header_size
;   +16 generation            +24 旧 playlists.dat 完整字节 FNV-64
;   +32 全部 ID 数            +36 歌单数(低 8 位) | incomplete(bit 8)
;   +40 FNV-1a 64             +48 8 个 u32 歌单长度
;   +80 各歌单按原顺序紧排的 u64 ID
;
; 每单容量 512，总量 4096。0 ID 是 incomplete 状态下的旧格式屏障，
; 迁移时原样保留；同一歌单内非零 ID 不重复，跨歌单重复合法。
; 不分配 ID，不连接生产状态、文件或 GUI；失败时目标保持不变。
; ============================================================

%ifndef PLAYLIST_IDENTITY_V2_INC
%define PLAYLIST_IDENTITY_V2_INC

PIDSV2_MAX_PLAYLISTS       equ 8
PIDSV2_PLAYLIST_CAPACITY   equ 512
PIDSV2_TOTAL_CAPACITY      equ 4096
PIDSV2_HEADER_SIZE         equ 48
PIDSV2_COUNTS_SIZE         equ PIDSV2_MAX_PLAYLISTS * 4
PIDSV2_IDS_OFFSET          equ PIDSV2_HEADER_SIZE + PIDSV2_COUNTS_SIZE
PIDSV2_MAX_FILE_SIZE       equ PIDSV2_IDS_OFFSET + PIDSV2_TOTAL_CAPACITY * 8

PIDSV2_MAGIC               equ 0x323053444950504D ; "MPPIDS02"
PIDSV2_V1_MAGIC            equ 0x313053444950504D ; "MPPIDS01"
PIDSV2_VERSION             equ 2

PIDSV2_HDR_MAGIC_GEN       equ 0
PIDSV2_HDR_VERSION         equ 8
PIDSV2_HDR_SIZE            equ 12
PIDSV2_HDR_GENERATION      equ 16
PIDSV2_HDR_OLD_DAT_DIGEST  equ 24
PIDSV2_HDR_TOTAL           equ 32
PIDSV2_HDR_PLAYLISTS_FLAGS equ 36
PIDSV2_HDR_CHECKSUM        equ 40
PIDSV2_HDR_COUNTS          equ 48
PIDSV2_HDR_IDS             equ 80

PIDSV2_PF_COUNT_MASK       equ 0x000000FF
PIDSV2_PF_INCOMPLETE       equ 0x00000100
PIDSV2_PF_RESERVED         equ 0xFFFFFE00

PIDSV2_FNV_OFFSET          equ 0xCBF29CE484222325
PIDSV2_FNV_PRIME           equ 0x00000100000001B3

; 真实 playlist_ids_v1.dat 布局；迁移只读调用者提供的内存。
PIDSV2_V1_VERSION          equ 1
PIDSV2_V1_HEADER_SIZE      equ 88
PIDSV2_V1_COUNTS_OFFSET    equ 56
PIDSV2_V1_IDS_OFFSET       equ 88
PIDSV2_V1_CHECKSUM_OFFSET  equ 48
PIDSV2_V1_MAX_ITEMS        equ PIDSV2_MAX_PLAYLISTS * 64
PIDSV2_V1_MAX_FILE_SIZE    equ PIDSV2_V1_IDS_OFFSET + PIDSV2_V1_MAX_ITEMS * 8
PIDSV2_V1_FLAG_INCOMPLETE  equ 1

; 成功为零；所有失败均不修改目标。
PIDSV2_OK                  equ 0
PIDSV2_INVALID             equ 1
PIDSV2_CORRUPT             equ 2
PIDSV2_FUTURE              equ 3
PIDSV2_OVER_CAPACITY       equ 4

global playlist_identity_v2_init, playlist_identity_v2_validate
global playlist_identity_v2_migrate_from_v1
global playlist_identity_v2_build_from_ids
global playlist_identity_v2_serialize, playlist_identity_v2_deserialize

section .text

; rcx=字节缓冲，edx=长度，r8=初值；rax=续接后的 FNV-1a 64。
pidsv2_fnv:
    mov rax, r8
    mov r10, PIDSV2_FNV_PRIME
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

; rcx=v2 缓冲；校验范围是头前 40 字节、8 个长度和全部 ID。
pidsv2_compute_checksum:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    mov edx, PIDSV2_HDR_CHECKSUM
    mov r8, PIDSV2_FNV_OFFSET
    call pidsv2_fnv
    mov r8, rax
    lea rcx, [rbx + PIDSV2_HDR_COUNTS]
    mov edx, PIDSV2_COUNTS_SIZE
    mov eax, [rbx + PIDSV2_HDR_TOTAL]
    shl eax, 3
    add edx, eax
    call pidsv2_fnv
    add rsp, 0x20
    pop rbx
    ret

; rcx=v2 缓冲。
pidsv2_rehash:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    call pidsv2_compute_checksum
    mov [rbx + PIDSV2_HDR_CHECKSUM], rax
    add rsp, 0x20
    pop rbx
    ret

; rcx=v2 缓冲。返回 OK/INVALID/CORRUPT/FUTURE/OVER_CAPACITY。
pidsv2_check_header:
    test rcx, rcx
    jz .invalid
    mov rax, [rcx + PIDSV2_HDR_MAGIC_GEN]
    mov r10, PIDSV2_MAGIC
    cmp rax, r10
    jne .corrupt
    mov eax, [rcx + PIDSV2_HDR_VERSION]
    cmp eax, PIDSV2_VERSION
    ja .future
    jne .corrupt
    cmp dword [rcx + PIDSV2_HDR_SIZE], PIDSV2_HEADER_SIZE
    jne .corrupt
    cmp qword [rcx + PIDSV2_HDR_GENERATION], 0
    je .corrupt

    mov eax, [rcx + PIDSV2_HDR_TOTAL]
    cmp eax, PIDSV2_TOTAL_CAPACITY
    ja .over
    mov r10d, [rcx + PIDSV2_HDR_PLAYLISTS_FLAGS]
    test r10d, PIDSV2_PF_RESERVED
    jnz .corrupt
    mov eax, r10d
    and eax, PIDSV2_PF_COUNT_MASK
    cmp eax, PIDSV2_MAX_PLAYLISTS
    ja .over
    mov eax, PIDSV2_OK
    ret
.invalid:
    mov eax, PIDSV2_INVALID
    ret
.future:
    mov eax, PIDSV2_FUTURE
    ret
.over:
    mov eax, PIDSV2_OVER_CAPACITY
    ret
.corrupt:
    mov eax, PIDSV2_CORRUPT
    ret

; rcx=v2 逻辑状态；校验头、checksum、长度、顺序以及同单重复。
playlist_identity_v2_validate:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    sub rsp, 0x28
    mov rbx, rcx
    call pidsv2_check_header
    test eax, eax
    jnz .done

    mov rcx, rbx
    call pidsv2_compute_checksum
    cmp rax, [rbx + PIDSV2_HDR_CHECKSUM]
    jne .corrupt

    mov r12d, [rbx + PIDSV2_HDR_PLAYLISTS_FLAGS]
    and r12d, PIDSV2_PF_COUNT_MASK
    xor esi, esi                 ; 歌单号
    xor edi, edi                 ; 累计 ID 数
.count_loop:
    cmp esi, PIDSV2_MAX_PLAYLISTS
    jae .counts_done
    mov eax, [rbx + rsi * 4 + PIDSV2_HDR_COUNTS]
    cmp esi, r12d
    jb .used_count
    test eax, eax
    jnz .corrupt
    inc esi
    jmp .count_loop
.used_count:
    cmp eax, PIDSV2_PLAYLIST_CAPACITY
    ja .over
    add edi, eax
    cmp edi, PIDSV2_TOTAL_CAPACITY
    ja .over
    inc esi
    jmp .count_loop
.counts_done:
    cmp edi, [rbx + PIDSV2_HDR_TOTAL]
    jne .corrupt

    xor r13d, r13d               ; 当前歌单
    xor edi, edi                 ; 全册下标
.playlist_loop:
    cmp r13d, r12d
    jae .ok
    mov r14d, [rbx + r13 * 4 + PIDSV2_HDR_COUNTS]
    xor esi, esi                 ; 本单成员
.member_loop:
    cmp esi, r14d
    jae .playlist_next
    mov rax, [rbx + rdi * 8 + PIDSV2_HDR_IDS]
    test rax, rax
    jnz .check_duplicate
    test dword [rbx + PIDSV2_HDR_PLAYLISTS_FLAGS], PIDSV2_PF_INCOMPLETE
    jz .corrupt
    jmp .member_next
.check_duplicate:
    xor ecx, ecx
.previous:
    cmp ecx, esi
    jae .member_next
    mov rdx, rdi
    sub rdx, rsi
    add rdx, rcx
    cmp rax, [rbx + rdx * 8 + PIDSV2_HDR_IDS]
    je .corrupt
    inc ecx
    jmp .previous
.member_next:
    inc esi
    inc edi
    jmp .member_loop
.playlist_next:
    inc r13d
    jmp .playlist_loop
.ok:
    mov eax, PIDSV2_OK
    jmp .done
.over:
    mov eax, PIDSV2_OVER_CAPACITY
    jmp .done
.corrupt:
    mov eax, PIDSV2_CORRUPT
.done:
    add rsp, 0x28
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=至少 PIDSV2_MAX_FILE_SIZE 字节的册；建立 generation=1 的空册。
playlist_identity_v2_init:
    push rbx
    push rdi
    sub rsp, 0x28
    test rcx, rcx
    jz .invalid
    mov rbx, rcx
    mov rdi, rbx
    xor eax, eax
    mov ecx, PIDSV2_MAX_FILE_SIZE / 8
    cld
    rep stosq
    mov rax, PIDSV2_MAGIC
    mov [rbx + PIDSV2_HDR_MAGIC_GEN], rax
    mov dword [rbx + PIDSV2_HDR_VERSION], PIDSV2_VERSION
    mov dword [rbx + PIDSV2_HDR_SIZE], PIDSV2_HEADER_SIZE
    mov qword [rbx + PIDSV2_HDR_GENERATION], 1
    mov rcx, rbx
    call pidsv2_rehash
    mov eax, PIDSV2_OK
    jmp .done
.invalid:
    mov eax, PIDSV2_INVALID
.done:
    add rsp, 0x28
    pop rdi
    pop rbx
    ret

; rcx=目标，rdx=counts[8]，r8d=数组指针[8]，r9d=歌单数；
; 栈参数 [rsp+40]=generation，[rsp+48]=旧 DAT 摘要。
; 每个数组是 u64 ID 指针；count=0 时允许空指针。0 槽形成 incomplete 屏障。
playlist_identity_v2_build_from_ids:
    mov r10, [rsp + 40]
    mov r11, [rsp + 48]
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x50
    mov r12, rcx                 ; 目标
    mov r13, rdx                 ; counts
    mov r14, r8                  ; 数组指针
    mov r15d, r9d                ; 歌单数
    mov rbx, r10                 ; generation
    mov [rsp + 0x30], r11        ; 旧 DAT 摘要
    mov qword [rsp + 0x38], 0    ; total
    mov dword [rsp + 0x40], 0    ; incomplete
    test r12, r12
    jz .invalid
    test rbx, rbx
    jz .invalid
    cmp r15d, PIDSV2_MAX_PLAYLISTS
    ja .over
    test r15d, r15d
    jz .inputs_ok
    test r13, r13
    jz .invalid
    test r14, r14
    jz .invalid
    ; 目标会被完整清零，输入范围不得落入其中。
    lea r11, [r12 + PIDSV2_MAX_FILE_SIZE]
    lea r10, [r13 + r15 * 4]
    cmp r13, r12
    jb .counts_before
    cmp r13, r11
    jb .invalid
    jmp .counts_ptr_ok
.counts_before:
    cmp r10, r12
    ja .invalid
.counts_ptr_ok:
    lea r10, [r14 + r15 * 8]
    cmp r14, r12
    jb .arrays_before
    cmp r14, r11
    jb .invalid
    jmp .arrays_ptr_ok
.arrays_before:
    cmp r10, r12
    ja .invalid
.arrays_ptr_ok:
.inputs_ok:
    xor esi, esi                 ; 歌单号
.scan_counts:
    cmp esi, r15d
    jae .counts_scanned
    mov eax, [r13 + rsi * 4]
    cmp eax, PIDSV2_PLAYLIST_CAPACITY
    ja .over
    mov rdi, [r14 + rsi * 8]
    test eax, eax
    jz .count_ok
    test rdi, rdi
    jz .invalid
    ; 每个非空数组也不得与目标重叠。
    mov edx, eax
    shl rdx, 3
    lea r10, [rdi + rdx]
    lea r11, [r12 + PIDSV2_MAX_FILE_SIZE]
    cmp rdi, r12
    jb .ids_before
    cmp rdi, r11
    jb .invalid
    jmp .ids_ptr_ok
.ids_before:
    cmp r10, r12
    ja .invalid
.ids_ptr_ok:
    xor ecx, ecx
.scan_ids:
    cmp ecx, eax
    jae .array_safe
    mov rdx, [rdi + rcx * 8]
    test rdx, rdx
    jnz .nonzero
    mov dword [rsp + 0x40], 1
    jmp .id_next
.nonzero:
    xor r10d, r10d
.scan_previous:
    cmp r10d, ecx
    jae .id_next
    cmp rdx, [rdi + r10 * 8]
    je .invalid
    inc r10d
    jmp .scan_previous
.id_next:
    inc ecx
    jmp .scan_ids
.array_safe:
    add [rsp + 0x38], rax
    cmp qword [rsp + 0x38], PIDSV2_TOTAL_CAPACITY
    ja .over
.count_ok:
    inc esi
    jmp .scan_counts
.counts_scanned:

    ; 全部输入验证后才清除并构造目标。
    mov rdi, r12
    xor eax, eax
    mov ecx, PIDSV2_MAX_FILE_SIZE / 8
    cld
    rep stosq
    mov rax, PIDSV2_MAGIC
    mov [r12 + PIDSV2_HDR_MAGIC_GEN], rax
    mov dword [r12 + PIDSV2_HDR_VERSION], PIDSV2_VERSION
    mov dword [r12 + PIDSV2_HDR_SIZE], PIDSV2_HEADER_SIZE
    mov [r12 + PIDSV2_HDR_GENERATION], rbx
    mov rax, [rsp + 0x30]
    mov [r12 + PIDSV2_HDR_OLD_DAT_DIGEST], rax
    mov rax, [rsp + 0x38]
    mov [r12 + PIDSV2_HDR_TOTAL], eax
    mov eax, r15d
    test dword [rsp + 0x40], 1
    jz .set_playlist_flags
    or eax, PIDSV2_PF_INCOMPLETE
.set_playlist_flags:
    mov [r12 + PIDSV2_HDR_PLAYLISTS_FLAGS], eax

    xor esi, esi                 ; 歌单号
    xor edi, edi                 ; 目标 ID 下标
.copy_counts:
    cmp esi, r15d
    jae .build_checksum
    mov eax, [r13 + rsi * 4]
    mov [r12 + rsi * 4 + PIDSV2_HDR_COUNTS], eax
    test eax, eax
    jz .copy_count_next
    mov r10, [r14 + rsi * 8]
    xor ecx, ecx
.copy_ids:
    cmp ecx, eax
    jae .copy_count_next
    mov rdx, [r10 + rcx * 8]
    mov [r12 + rdi * 8 + PIDSV2_HDR_IDS], rdx
    inc ecx
    inc edi
    jmp .copy_ids
.copy_count_next:
    inc esi
    jmp .copy_counts
.build_checksum:
    mov rcx, r12
    call pidsv2_rehash
    mov eax, PIDSV2_OK
    jmp .done
.over:
    mov eax, PIDSV2_OVER_CAPACITY
    jmp .done
.invalid:
    mov eax, PIDSV2_INVALID
.done:
    add rsp, 0x50
    pop r15
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=真实 v1 缓冲，rdx=精确长度；只读验证。
pidsv2_validate_v1_buffer:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    sub rsp, 0x28
    mov rbx, rcx
    mov rsi, rdx
    test rbx, rbx
    jz .invalid
    cmp rsi, 8
    jb .corrupt
    mov rax, [rbx]
    mov r10, PIDSV2_V1_MAGIC
    cmp rax, r10                 ; MPPIDS01
    jne .corrupt
    cmp rsi, 12
    jb .corrupt
    mov eax, [rbx + PIDSV2_HDR_VERSION]
    cmp eax, PIDSV2_V1_VERSION
    ja .future
    jne .corrupt
    cmp rsi, PIDSV2_V1_HEADER_SIZE
    jb .corrupt
    cmp dword [rbx + PIDSV2_HDR_SIZE], PIDSV2_V1_HEADER_SIZE
    jne .corrupt
    cmp qword [rbx + PIDSV2_HDR_GENERATION], 0
    je .corrupt
    mov r12d, [rbx + 32]         ; 歌单数
    cmp r12d, PIDSV2_MAX_PLAYLISTS
    ja .over
    mov r13d, [rbx + 36]         ; flags
    test r13d, ~PIDSV2_V1_FLAG_INCOMPLETE
    jnz .corrupt
    cmp dword [rbx + 44], 0
    jne .corrupt
    mov r14d, [rbx + 40]         ; total
    cmp r14d, PIDSV2_V1_MAX_ITEMS
    ja .over
    mov eax, r14d
    shl rax, 3
    add rax, PIDSV2_V1_HEADER_SIZE
    cmp rax, rsi
    jne .corrupt

    ; v1 checksum 跳过 +48 checksum，其余头、长度及 ID 全部覆盖。
    mov rcx, rbx
    mov edx, PIDSV2_V1_CHECKSUM_OFFSET
    mov r8, PIDSV2_FNV_OFFSET
    call pidsv2_fnv
    mov r8, rax
    lea rcx, [rbx + PIDSV2_V1_COUNTS_OFFSET]
    mov edx, PIDSV2_COUNTS_SIZE
    mov eax, r14d
    shl eax, 3
    add edx, eax
    call pidsv2_fnv
    cmp rax, [rbx + PIDSV2_V1_CHECKSUM_OFFSET]
    jne .corrupt

    xor esi, esi                 ; 歌单
    xor edi, edi                 ; ID 全册下标
    xor ecx, ecx                 ; 长度合计
.v1_count_loop:
    cmp esi, PIDSV2_MAX_PLAYLISTS
    jae .v1_counts_done
    mov eax, [rbx + rsi * 4 + PIDSV2_V1_COUNTS_OFFSET]
    cmp esi, r12d
    jb .v1_used
    test eax, eax
    jnz .corrupt
    inc esi
    jmp .v1_count_loop
.v1_used:
    cmp eax, 64
    ja .over
    add ecx, eax
    cmp ecx, PIDSV2_V1_MAX_ITEMS
    ja .over
    inc esi
    jmp .v1_count_loop
.v1_counts_done:
    cmp ecx, r14d
    jne .corrupt

    xor ecx, ecx                 ; 全册 ID 下标
    xor esi, esi                 ; 歌单
.v1_playlists:
    cmp esi, r12d
    jae .ok
    mov r10d, [rbx + rsi * 4 + PIDSV2_V1_COUNTS_OFFSET]
    xor edi, edi                 ; 本单成员
.v1_members:
    cmp edi, r10d
    jae .v1_next
    mov rax, [rbx + rcx * 8 + PIDSV2_V1_IDS_OFFSET]
    test rax, rax
    jnz .v1_duplicate
    test r13d, PIDSV2_V1_FLAG_INCOMPLETE
    jz .corrupt
    jmp .v1_member_next
.v1_duplicate:
    xor edx, edx
.v1_previous:
    cmp edx, edi
    jae .v1_member_next
    mov r8, rcx
    sub r8, rdi
    add r8, rdx
    cmp rax, [rbx + r8 * 8 + PIDSV2_V1_IDS_OFFSET]
    je .corrupt
    inc edx
    jmp .v1_previous
.v1_member_next:
    inc edi
    inc rcx
    jmp .v1_members
.v1_next:
    inc esi
    jmp .v1_playlists
.ok:
    mov eax, PIDSV2_OK
    jmp .done
.over:
    mov eax, PIDSV2_OVER_CAPACITY
    jmp .done
.future:
    mov eax, PIDSV2_FUTURE
    jmp .done
.invalid:
    mov eax, PIDSV2_INVALID
    jmp .done
.corrupt:
    mov eax, PIDSV2_CORRUPT
.done:
    add rsp, 0x28
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=v2 目标，rdx=真实 v1 缓冲，r8d=v1 精确长度。
playlist_identity_v2_migrate_from_v1:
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
    call pidsv2_validate_v1_buffer
    test eax, eax
    jnz .done
    test rsi, rsi
    jz .invalid
    lea r10, [rsi + rdi]
    lea r11, [rbx + PIDSV2_MAX_FILE_SIZE]
    cmp rbx, rsi
    jb .dest_before
    cmp rbx, r10
    jb .invalid
    jmp .copy
.dest_before:
    cmp r11, rsi
    ja .invalid
.copy:
    mov rdi, rbx
    xor eax, eax
    mov ecx, PIDSV2_MAX_FILE_SIZE / 8
    cld
    rep stosq
    mov rax, PIDSV2_MAGIC
    mov [rbx + PIDSV2_HDR_MAGIC_GEN], rax
    mov dword [rbx + PIDSV2_HDR_VERSION], PIDSV2_VERSION
    mov dword [rbx + PIDSV2_HDR_SIZE], PIDSV2_HEADER_SIZE
    mov rax, [rsi + PIDSV2_HDR_GENERATION]
    mov [rbx + PIDSV2_HDR_GENERATION], rax
    mov rax, [rsi + PIDSV2_HDR_OLD_DAT_DIGEST]
    mov [rbx + PIDSV2_HDR_OLD_DAT_DIGEST], rax
    mov eax, [rsi + 40]
    mov [rbx + PIDSV2_HDR_TOTAL], eax
    mov eax, [rsi + 32]
    test dword [rsi + 36], PIDSV2_V1_FLAG_INCOMPLETE
    jz .header_fields
    or eax, PIDSV2_PF_INCOMPLETE
.header_fields:
    mov [rbx + PIDSV2_HDR_PLAYLISTS_FLAGS], eax
    xor ecx, ecx
.migrate_counts:
    cmp ecx, PIDSV2_MAX_PLAYLISTS
    jae .migrate_ids
    mov eax, [rsi + rcx * 4 + PIDSV2_V1_COUNTS_OFFSET]
    mov [rbx + rcx * 4 + PIDSV2_HDR_COUNTS], eax
    inc ecx
    jmp .migrate_counts
.migrate_ids:
    mov ecx, [rsi + 40]
    test ecx, ecx
    jz .migrate_checksum
    lea rdi, [rbx + PIDSV2_HDR_IDS]
    lea rsi, [rsi + PIDSV2_V1_IDS_OFFSET]
    cld
    rep movsq
.migrate_checksum:
    mov rcx, rbx
    call pidsv2_rehash
    mov eax, PIDSV2_OK
    jmp .done
.invalid:
    mov eax, PIDSV2_INVALID
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=v2 状态，rdx=输出，r8d=精确逻辑长度（80+total*8）。
playlist_identity_v2_serialize:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    call playlist_identity_v2_validate
    test eax, eax
    jnz .done
    test rsi, rsi
    jz .invalid
    mov eax, [rbx + PIDSV2_HDR_TOTAL]
    shl rax, 3
    add rax, PIDSV2_IDS_OFFSET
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
    mov eax, PIDSV2_OK
    jmp .done
.invalid:
    mov eax, PIDSV2_INVALID
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=输入，rdx=精确长度；先限制长度，再完整校验且不越界读取。
pidsv2_validate_buffer:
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
    mov r10, PIDSV2_MAGIC
    cmp rax, r10
    jne .corrupt
    cmp rsi, 12
    jb .corrupt
    mov eax, [rbx + PIDSV2_HDR_VERSION]
    cmp eax, PIDSV2_VERSION
    ja .future
    jne .corrupt
    cmp rsi, PIDSV2_HEADER_SIZE
    jb .corrupt
    mov rcx, rbx
    call pidsv2_check_header
    test eax, eax
    jnz .done
    mov eax, [rbx + PIDSV2_HDR_TOTAL]
    shl rax, 3
    add rax, PIDSV2_IDS_OFFSET
    cmp rax, rsi
    jne .corrupt
    mov rcx, rbx
    call playlist_identity_v2_validate
    jmp .done
.future:
    mov eax, PIDSV2_FUTURE
    jmp .done
.invalid:
    mov eax, PIDSV2_INVALID
    jmp .done
.corrupt:
    mov eax, PIDSV2_CORRUPT
.done:
    add rsp, 0x28
    pop rsi
    pop rbx
    ret

; rcx=至少 PIDSV2_MAX_FILE_SIZE 字节目标，rdx=输入，r8d=精确长度。
playlist_identity_v2_deserialize:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x30
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    mov [rsp + 0x20], edi
    test rbx, rbx
    jz .invalid
    mov rcx, rsi
    mov rdx, rdi
    call pidsv2_validate_buffer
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
    lea rcx, [rbx + PIDSV2_MAX_FILE_SIZE]
    cmp rcx, rsi
    ja .invalid
.copy:
    mov rdi, rbx
    xor eax, eax
    mov ecx, PIDSV2_MAX_FILE_SIZE / 8
    cld
    rep stosq
    mov ecx, [rsp + 0x20]
    shr ecx, 3
    mov rdi, rbx
    mov rsi, rsi
    cld
    rep movsq
    mov eax, PIDSV2_OK
    jmp .done
.invalid:
    mov eax, PIDSV2_INVALID
.done:
    add rsp, 0x30
    pop rdi
    pop rsi
    pop rbx
    ret

%endif
