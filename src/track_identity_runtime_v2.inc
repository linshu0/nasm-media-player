; ============================================================
; FEAT05 阶段3：独立 4096 槽身份 runtime v2（纯内存）
;
; 本模块只连接 track_identity_v2 内核，不读取或修改生产 v1 runtime 的
; 任何全局量。调用者持有 runtime 状态和 v2 册；槽号与 v2 记录索引一一
; 对应，因此从真实 v1 册迁移来的记录 0..255 保持槽 0..255，新记录从
; 槽 256 开始。满册回收沿用 v2 册选出的最低索引墓碑。
;
; slot_to_id 保存该槽最近一次记录的 qword ID（墓碑也保留原 ID）；
; resolve_id 必须同时证明运行时映射一致且册中记录 ACTIVE。删除只改册
; 中的墓碑标志，故旧槽暂时仍得到旧 ID；槽被新 ID 回收后改为新 ID，旧
; ID 从此无映射且永不重新分配。REVIVED 只恢复尚未被回收的原记录。
;
; 路径由调用者规范化。lookup_path/register_path 接受该规范路径预先算好
; 的 v2 FNV-1a 哈希，只用于运行时快速筛选，不重复做路径规范化或哈希；
; v2 册 API 在修改/权威回退时仍校验并产生唯一权威结果。所有失败均不写
; 输出指针；满册等册 API 失败也不改 runtime。
; ============================================================

%ifndef TRACK_IDENTITY_RUNTIME_V2_INC
%define TRACK_IDENTITY_RUNTIME_V2_INC

%include "track_identity_v2.inc"

RTV2_CAPACITY              equ IDV2_CAPACITY
RTV2_HASH_SLOTS            equ 8192
RTV2_HASH_MASK             equ RTV2_HASH_SLOTS - 1
RTV2_HASH_ENTRY_SIZE       equ 16

RTV2_STATE_MAGIC           equ 0x324356525449444D ; 文件字节 MDITRVC2
RTV2_STATE_OWN_MAGIC       equ 0
RTV2_STATE_BOOK            equ 8
RTV2_STATE_BOOK_CHECKSUM   equ 16
RTV2_STATE_SLOT_TO_ID      equ 24
RTV2_STATE_ID_HASH         equ RTV2_STATE_SLOT_TO_ID + RTV2_CAPACITY * 8
RTV2_STATE_SIZE            equ RTV2_STATE_ID_HASH + RTV2_HASH_SLOTS * RTV2_HASH_ENTRY_SIZE

; 所有函数第一个参数都是调用者提供的 RTV2_STATE_SIZE 字节状态。
global identity_runtime_v2_reset, identity_runtime_v2_load_bridge_from_v1
global identity_runtime_v2_validate
global identity_runtime_v2_resolve_id, identity_runtime_v2_get_slot_id
global identity_runtime_v2_lookup_path, identity_runtime_v2_register_path
global identity_runtime_v2_remove_id, identity_runtime_v2_remove_slot

section .text

; rdx=非零 ID；返回 eax=0..8191 的起始表项。纯算术混合，不触碰状态。
rtv2_id_hash:
    mov rax, rdx
    mov r10, 0x9E3779B97F4A7C15
    imul rax, r10
    mov r11, rax
    shr r11, 33
    xor rax, r11
    imul rax, r10
    shr rax, 17
    and eax, RTV2_HASH_MASK
    ret

; rcx=合法状态，rdx=非零 ID；eax=槽号，未命中为 -1。
rtv2_hash_find:
    mov r8, rcx
    mov rax, rdx
    mov r10, 0x9E3779B97F4A7C15
    imul rax, r10
    mov r11, rax
    shr r11, 33
    xor rax, r11
    imul rax, r10
    shr rax, 17
    and eax, RTV2_HASH_MASK
    xor r9d, r9d
.probe:
    cmp r9d, RTV2_HASH_SLOTS
    jae .missing
    mov r10d, eax
    shl r10, 4
    lea r10, [r8 + r10 + RTV2_STATE_ID_HASH]
    mov r11, [r10]
    test r11, r11
    jz .missing
    cmp r11, rdx
    je .found
    inc eax
    and eax, RTV2_HASH_MASK
    inc r9d
    jmp .probe
.found:
    mov eax, [r10 + 8]
    ret
.missing:
    mov eax, -1
    ret

; rcx=状态；由 slot_to_id 重建 8192 项 ID→槽表。调用前状态映射已检查。
rtv2_hash_rebuild:
    push rbx
    push rsi
    push rdi
    push r12
    sub rsp, 8
    mov rbx, rcx
    lea rdi, [rbx + RTV2_STATE_ID_HASH]
    xor eax, eax
    mov ecx, RTV2_HASH_SLOTS * RTV2_HASH_ENTRY_SIZE / 8
    cld
    rep stosq
    mov rsi, [rbx + RTV2_STATE_BOOK]
    mov r12d, [rsi + IDV2_HDR_COUNT]
    xor edi, edi
.entry:
    cmp edi, r12d
    jae .done
    mov rdx, [rbx + RTV2_STATE_SLOT_TO_ID + rdi*8]
    mov rcx, rbx
    call rtv2_id_hash
    mov r8d, eax
.insert:
    mov r9d, r8d
    shl r9, 4
    lea r10, [rbx + r9 + RTV2_STATE_ID_HASH]
    cmp qword [r10], 0
    je .store
    inc r8d
    and r8d, RTV2_HASH_MASK
    jmp .insert
.store:
    mov [r10], rdx
    mov [r10 + 8], edi
    inc edi
    jmp .entry
.done:
    add rsp, 8
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=状态；校验整个反向表的项数、空槽清零、哈希位置与槽→ID 双向一致。
rtv2_hash_check:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    mov rbx, rcx
    xor r12d, r12d
    xor r13d, r13d
.scan:
    cmp r12d, RTV2_HASH_SLOTS
    jae .count
    mov eax, r12d
    shl rax, 4
    lea rsi, [rbx + rax + RTV2_STATE_ID_HASH]
    mov rdx, [rsi]
    test rdx, rdx
    jnz .occupied
    cmp qword [rsi + 8], 0
    jne .corrupt
    inc r12d
    jmp .scan
.occupied:
    inc r13d
    cmp dword [rsi + 12], 0
    jne .corrupt
    mov edi, [rsi + 8]
    cmp edi, RTV2_CAPACITY
    jae .corrupt
    cmp rdx, [rbx + RTV2_STATE_SLOT_TO_ID + rdi*8]
    jne .corrupt
    mov rcx, rbx
    call rtv2_hash_find
    cmp eax, edi
    jne .corrupt
    inc r12d
    jmp .scan
.count:
    mov rax, [rbx + RTV2_STATE_BOOK]
    mov eax, [rax + IDV2_HDR_COUNT]
    cmp r13d, eax
    jne .corrupt
    mov eax, IDV2_OK
    jmp .done
.corrupt:
    mov eax, IDV2_CORRUPT
.done:
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=状态；常规模块校验（O(4096)）。册头由 v2 只读头检查，映射逐槽与
; 记录 ID/合法 flags 对照，反向表完整核对；不重复做整册路径穷举校验。
rtv2_state_check:
    push rbx
    push rsi
    push rdi
    push r12
    sub rsp, 8
    mov rbx, rcx
    test rbx, rbx
    jz .invalid
    mov rax, RTV2_STATE_MAGIC
    cmp [rbx + RTV2_STATE_OWN_MAGIC], rax
    jne .corrupt
    mov rsi, [rbx + RTV2_STATE_BOOK]
    test rsi, rsi
    jz .corrupt
    mov rcx, rsi
    call identity_v2_header_ok
    test eax, eax
    jnz .done
    mov rax, [rsi + IDV2_HDR_CHECKSUM]
    cmp rax, [rbx + RTV2_STATE_BOOK_CHECKSUM]
    jne .corrupt
    mov r12d, [rsi + IDV2_HDR_COUNT]
    lea rsi, [rsi + IDV2_HEADER_SIZE]
    xor edi, edi
.records:
    cmp edi, r12d
    jae .empty
    mov eax, [rsi + IDV2_REC_FLAGS]
    cmp eax, IDV2_FLAG_ACTIVE
    je .flags_ok
    cmp eax, IDV2_FLAG_TOMBSTONE
    jne .corrupt
.flags_ok:
    mov rax, [rsi + IDV2_REC_ID]
    cmp rax, [rbx + RTV2_STATE_SLOT_TO_ID + rdi*8]
    jne .corrupt
    inc edi
    add rsi, IDV2_RECORD_SIZE
    jmp .records
.empty:
    cmp edi, RTV2_CAPACITY
    jae .hash
    cmp qword [rbx + RTV2_STATE_SLOT_TO_ID + rdi*8], 0
    jne .corrupt
    inc edi
    jmp .empty
.hash:
    mov rcx, rbx
    call rtv2_hash_check
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
    jmp .done
.corrupt:
    mov eax, IDV2_CORRUPT
.done:
    add rsp, 8
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=状态；完整只读校验。先做真实 v2 册全套校验，再核对 runtime 不变量。
identity_runtime_v2_validate:
    push rbx
    mov rbx, rcx
    test rbx, rbx
    jz .invalid
    mov rax, RTV2_STATE_MAGIC
    cmp [rbx + RTV2_STATE_OWN_MAGIC], rax
    jne .corrupt
    mov rcx, [rbx + RTV2_STATE_BOOK]
    test rcx, rcx
    jz .corrupt
    call identity_v2_validate
    test eax, eax
    jnz .done
    mov rcx, rbx
    call rtv2_state_check
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
    jmp .done
.corrupt:
    mov eax, IDV2_CORRUPT
.done:
    pop rbx
    ret

; rcx=状态，rdx=仅头部有效的 v2 册；完整验册后清空状态并建立槽=记录索引。
; 成功返回 OK。失败不修改 state；不修改 book。
identity_runtime_v2_reset:
    push rbx
    push rsi
    push r12
    mov rbx, rcx
    mov rsi, rdx
    test rbx, rbx
    jz .invalid
    test rsi, rsi
    jz .invalid
    mov rcx, rsi
    call identity_v2_validate
    test eax, eax
    jnz .done
    mov rdi, rbx
    xor eax, eax
    mov ecx, RTV2_STATE_SIZE / 8
    cld
    rep stosq
    mov rax, RTV2_STATE_MAGIC
    mov [rbx + RTV2_STATE_OWN_MAGIC], rax
    mov [rbx + RTV2_STATE_BOOK], rsi
    mov rax, [rsi + IDV2_HDR_CHECKSUM]
    mov [rbx + RTV2_STATE_BOOK_CHECKSUM], rax
    mov r12d, [rsi + IDV2_HDR_COUNT]
    lea rsi, [rsi + IDV2_HEADER_SIZE]
    xor r8d, r8d
.map:
    cmp r8d, r12d
    jae .rehash
    mov rax, [rsi + IDV2_REC_ID]
    mov [rbx + RTV2_STATE_SLOT_TO_ID + r8*8], rax
    inc r8d
    add rsi, IDV2_RECORD_SIZE
    jmp .map
.rehash:
    mov rcx, rbx
    call rtv2_hash_rebuild
    mov eax, IDV2_OK
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
.done:
    pop r12
    pop rsi
    pop rbx
    ret

; rcx=状态，rdx=真实 v1 册，r8=v2 目标册。只读迁移并建立旧槽桥。
; v1 不合格时 v2 目标与旧 runtime 状态均不改。
identity_runtime_v2_load_bridge_from_v1:
    push rbx
    push rsi
    push r12
    mov rbx, rcx
    mov rsi, rdx
    mov r12, r8
    test rbx, rbx
    jz .invalid
    test rsi, rsi
    jz .invalid
    test r12, r12
    jz .invalid
    mov rcx, r12
    mov rdx, rsi
    call identity_v2_migrate_from_v1
    test eax, eax
    jnz .done
    mov rcx, rbx
    mov rdx, r12
    call identity_runtime_v2_reset
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
.done:
    pop r12
    pop rsi
    pop rbx
    ret

; rcx=调用者规范路径，rdx=记录内规范路径，r8d=已存长度；完全相等返回 1。
; 不做大小写或分隔符转换，转换责任在调用入口。
rtv2_exact_path:
    xor r9d, r9d
.loop:
    cmp r9d, r8d
    jae .end
    movzx eax, word [rcx]
    test eax, eax
    jz .no
    cmp ax, [rdx]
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

; rcx=册，rdx=ID；eax=记录索引，未命中 -1。
rtv2_find_id_index:
    mov r8d, [rcx + IDV2_HDR_COUNT]
    xor eax, eax
    lea r9, [rcx + IDV2_HEADER_SIZE]
.loop:
    cmp eax, r8d
    jae .missing
    cmp [r9 + IDV2_REC_ID], rdx
    je .found
    inc eax
    add r9, IDV2_RECORD_SIZE
    jmp .loop
.missing:
    mov eax, -1
.found:
    ret

; rcx=状态，rdx=ID，r8=槽输出；仅活动且映射一致时成功。
identity_runtime_v2_resolve_id:
    push rbx
    push rsi
    push r12
    mov rbx, rcx
    mov rsi, rdx
    mov r12, r8
    test rsi, rsi
    jz .invalid
    test r12, r12
    jz .invalid
    mov rcx, rbx
    call rtv2_state_check
    test eax, eax
    jnz .done
    mov rcx, rbx
    mov rdx, rsi
    call rtv2_hash_find
    cmp eax, -1
    je .no_match
    mov edx, eax
    mov rsi, [rbx + RTV2_STATE_BOOK]
    test edx, edx
    jz .invalid_index
    cmp edx, [rsi + IDV2_HDR_COUNT]
    jae .corrupt
.invalid_index:
    mov rax, rdx
    imul rax, rax, IDV2_RECORD_SIZE
    lea rsi, [rsi + rax + IDV2_HEADER_SIZE]
    mov rax, [rbx + RTV2_STATE_SLOT_TO_ID + rdx*8]
    cmp rax, [rsi + IDV2_REC_ID]
    jne .corrupt
    cmp dword [rsi + IDV2_REC_FLAGS], IDV2_FLAG_ACTIVE
    jne .no_match
    mov [r12], edx
    mov eax, IDV2_OK
    jmp .done
.no_match:
    mov eax, IDV2_NO_MATCH
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
    jmp .done
.corrupt:
    mov eax, IDV2_CORRUPT
.done:
    pop r12
    pop rsi
    pop rbx
    ret

; rcx=状态，edx=槽，r8=ID 输出；返回该槽最近的原始 ID（墓碑也返回），
; 空槽 NO_MATCH。活动性判断由 resolve_id 完成。
identity_runtime_v2_get_slot_id:
    push rbx
    push rsi
    push r12
    mov rbx, rcx
    mov esi, edx
    mov r12, r8
    cmp esi, RTV2_CAPACITY
    jae .invalid
    test r12, r12
    jz .invalid
    mov rcx, rbx
    call rtv2_state_check
    test eax, eax
    jnz .done
    mov rax, [rbx + RTV2_STATE_SLOT_TO_ID + rsi*8]
    test rax, rax
    jz .no_match
    mov [r12], rax
    mov eax, IDV2_OK
    jmp .done
.no_match:
    mov eax, IDV2_NO_MATCH
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
.done:
    pop r12
    pop rsi
    pop rbx
    ret

; rcx=状态，rdx=调用者规范路径，r8=该路径 v2 FNV-1a，r9=ID 输出，
; 第五参数 [入口 rsp+40]=可选槽输出。返回 FOUND/NO_MATCH 或错误。
identity_runtime_v2_lookup_path:
    mov rax, [rsp + 40]
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x20
    mov rbx, rcx
    mov r12, rdx
    mov r13, r8
    mov r14, r9
    mov r15, rax
    test r12, r12
    jz .invalid
    test r14, r14
    jz .invalid
    mov rcx, rbx
    call rtv2_state_check
    test eax, eax
    jnz .done
    mov rsi, [rbx + RTV2_STATE_BOOK]
    mov edi, [rsi + IDV2_HDR_COUNT]
    add rsi, IDV2_HEADER_SIZE
    xor r10d, r10d
.scan:
    cmp r10d, edi
    jae .no_match
    cmp r13, [rsi + IDV2_REC_PATH_HASH]
    jne .next
    cmp dword [rsi + IDV2_REC_FLAGS], IDV2_FLAG_ACTIVE
    jne .next
    mov rcx, r12
    mov rdx, rsi
    add rdx, IDV2_REC_PATH
    mov r8d, [rsi + IDV2_REC_PATH_LEN]
    call rtv2_exact_path
    test eax, eax
    jz .next
    mov rax, [rsi + IDV2_REC_ID]
    mov [r14], rax
    test r15, r15
    jz .found
    mov [r15], r10d
.found:
    mov eax, IDV2_FOUND
    jmp .done
.next:
    inc r10d
    add rsi, IDV2_RECORD_SIZE
    jmp .scan
.no_match:
    mov eax, IDV2_NO_MATCH
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
.done:
    add rsp, 0x20
    pop r15
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=状态，rdx=调用者规范路径，r8=该路径 v2 FNV-1a，r9=可选 ID 输出，
; 第五参数 [入口 rsp+40]=可选槽输出。返回 CREATED/FOUND/REVIVED 或错误。
; 哈希只加速活动项筛选，失配也由 v2 册权威 API 纠正。
identity_runtime_v2_register_path:
    mov rax, [rsp + 40]
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x40
    mov rbx, rcx
    mov r12, rdx
    mov r13, r8
    mov r14, r9
    mov r15, rax
    test r12, r12
    jz .invalid
    mov rcx, rbx
    call rtv2_state_check
    test eax, eax
    jnz .done

    ; 活动项常见路径不进入修改 API；墓碑必须进入册 API 才能正确复活。
    mov rsi, [rbx + RTV2_STATE_BOOK]
    mov edi, [rsi + IDV2_HDR_COUNT]
    add rsi, IDV2_HEADER_SIZE
    xor r10d, r10d
.active_scan:
    cmp r10d, edi
    jae .authoritative
    cmp r13, [rsi + IDV2_REC_PATH_HASH]
    jne .active_next
    cmp dword [rsi + IDV2_REC_FLAGS], IDV2_FLAG_ACTIVE
    jne .active_next
    mov rcx, r12
    mov rdx, rsi
    add rdx, IDV2_REC_PATH
    mov r8d, [rsi + IDV2_REC_PATH_LEN]
    call rtv2_exact_path
    test eax, eax
    jz .active_next
    mov rdx, [rsi + IDV2_REC_ID]
    mov rcx, rbx
    call rtv2_hash_find
    cmp eax, -1
    je .corrupt
    test r14, r14
    jz .active_slot
    mov [r14], rdx
.active_slot:
    test r15, r15
    jz .active_done
    mov [r15], eax
.active_done:
    mov eax, IDV2_FOUND
    jmp .done
.active_next:
    inc r10d
    add rsi, IDV2_RECORD_SIZE
    jmp .active_scan

.authoritative:
    mov rcx, [rbx + RTV2_STATE_BOOK]
    mov rdx, r12
    lea r8, [rsp + 0x20]
    call identity_v2_register_path
    mov [rsp + 0x28], eax
    cmp eax, IDV2_CREATED
    je .sync
    cmp eax, IDV2_FOUND
    je .sync
    cmp eax, IDV2_REVIVED
    je .sync
    jmp .done
.sync:
    mov rcx, [rbx + RTV2_STATE_BOOK]
    mov rdx, [rsp + 0x20]
    call rtv2_find_id_index
    cmp eax, -1
    je .corrupt
    mov edx, eax
    mov [rsp + 0x30], edx
    mov rcx, [rsp + 0x20]
    mov [rbx + RTV2_STATE_SLOT_TO_ID + rdx*8], rcx
    mov rcx, rbx
    call rtv2_hash_rebuild
    mov rcx, [rbx + RTV2_STATE_BOOK]
    mov rax, [rcx + IDV2_HDR_CHECKSUM]
    mov [rbx + RTV2_STATE_BOOK_CHECKSUM], rax
    test r14, r14
    jz .no_id_out
    mov rcx, [rsp + 0x20]
    mov [r14], rcx
.no_id_out:
    test r15, r15
    jz .success_status
    mov edx, [rsp + 0x30]
    mov [r15], edx
.success_status:
    mov eax, [rsp + 0x28]
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
    jmp .done
.corrupt:
    mov eax, IDV2_CORRUPT
.done:
    add rsp, 0x40
    pop r15
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=状态，rdx=ID；活动记录转墓碑，槽→旧 ID 保留，供旧侧存回退识别。
identity_runtime_v2_remove_id:
    push rbx
    push rsi
    push r12
    mov rbx, rcx
    mov rsi, rdx
    test rsi, rsi
    jz .invalid
    mov rcx, rbx
    call rtv2_state_check
    test eax, eax
    jnz .done
    mov rcx, [rbx + RTV2_STATE_BOOK]
    mov rdx, rsi
    call identity_v2_remove_id
    test eax, eax
    jnz .done
    mov rcx, [rbx + RTV2_STATE_BOOK]
    mov rdx, [rcx + IDV2_HDR_CHECKSUM]
    mov [rbx + RTV2_STATE_BOOK_CHECKSUM], rdx
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
.done:
    pop r12
    pop rsi
    pop rbx
    ret

; rcx=状态，edx=槽；删除该槽当前 ID。成功或 NO_MATCH 均不改槽→ID。
identity_runtime_v2_remove_slot:
    push rbx
    push rsi
    push r12
    mov rbx, rcx
    mov esi, edx
    cmp esi, RTV2_CAPACITY
    jae .invalid
    mov rcx, rbx
    call rtv2_state_check
    test eax, eax
    jnz .done
    mov rdx, [rbx + RTV2_STATE_SLOT_TO_ID + rsi*8]
    test rdx, rdx
    jz .no_match
    mov rcx, [rbx + RTV2_STATE_BOOK]
    call identity_v2_remove_id
    test eax, eax
    jnz .done
    mov rcx, [rbx + RTV2_STATE_BOOK]
    mov rdx, [rcx + IDV2_HDR_CHECKSUM]
    mov [rbx + RTV2_STATE_BOOK_CHECKSUM], rdx
    jmp .done
.no_match:
    mov eax, IDV2_NO_MATCH
    jmp .done
.invalid:
    mov eax, IDV2_INVALID
.done:
    pop r12
    pop rsi
    pop rbx
    ret

%endif
