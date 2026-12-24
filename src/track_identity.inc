; ============================================================
;  阶段 1：独立稳定曲目身份册核心（v1；阶段2增补活动清库接口）
;
; 本模块不接管 g_tracks、队列/历史/歌单/元数据/歌词或现有 DAT。
; 调用者提供 TRACK_IDENTITY_FILE_SIZE 字节的可写册内存；内存布局与
; track_ids_v1.dat 完全相同，因此原子保存无需额外复制或分配。
;
; v1 落盘规范仍仅折叠 ASCII A-Z，/ 与 \ 等价，其它 Unicode
; 字符按原值保存；格式、哈希与旧记录均不改。在线文件的路径查
; 重与墓碑复活可额外以 FileId 证明同一文件，仅复用原记录。
; v1 固定提供 256 个活动／历史记录槽；满册时只回收一条墓碑，因此历史
; 条目不会在格式容量内造成映射寿命耗尽。只有 count 已满且存在墓碑时，
; 才按最低记录索引回收一槽，并始终以单调 next_id 分配新 ID。旧 ID 绝不复用。
; 回收只缩短旧路径映射的寿命：被回收路径以后重新登记会得到新 ID，旧 ID
; 永不指向该新路径，仍引用旧 ID 的侧存应按 UNRESOLVED 回退旧槽。回收策略
; 不保证已回收路径复活原 ID；未被回收的墓碑仍以原 ID 执行 REVIVED。
; 生产清库用 identity_clear_active 把活动项转墓碑，保留 next_id 并增加
; generation。identity_reset 保留为阶段1的显式全量重置接口，不从曲库
; 生命周期调用。
; ============================================================

%include "track_identity_constants.inc"

global identity_init, identity_reset, identity_clear_active, identity_register_path
global identity_rebind_path
global identity_remove_id, identity_find_path, identity_get_path
global identity_validate, identity_serialize, identity_deserialize
global identity_save, identity_load
global identity_same_file_w

section .data
s_fileid_kernel32: dw 'k','e','r','n','e','l','3','2','.','d','l','l',0
s_fileid_api:      db 'GetFileInformationByHandle',0

section .text

; 内部：FNV-1a 64 状态初值与质数。记录 checksum 覆盖全部 256 条记录槽。
%define TID_FNV_OFFSET 0xCBF29CE484222325
%define TID_FNV_PRIME  0x00000100000001B3
%define TID_MAX_QWORD  0xFFFFFFFFFFFFFFFF

; rcx=path1, rdx=path2。只读文件元数据；两个可用句柄同时
; 成功打开且 volsn+index High/Low 三项全同才返回 1。缺失、不可访问、
; NULL/空路径或任一元数据接口失败返回 0。每个已打开句柄必经
; CloseHandle；该函数不修改路径或文件。
identity_same_file_w:
    push rbx
    push rsi
    push rdi
    sub rsp, 0xC0
    mov dword [rsp+0xBC], 0
    test rcx, rcx
    jz .done
    test rdx, rdx
    jz .done
    cmp word [rcx], 0
    je .done
    cmp word [rdx], 0
    je .done
    mov rsi, rcx
    mov rdi, rdx
    ; dwDesiredAccess=0 只读元数据；尽量兼容已打开的读/写/删除句柄。
    mov rcx, rsi
    xor edx, edx
    mov r8d, 7                          ; FILE_SHARE_READ|WRITE|DELETE
    xor r9d, r9d
    mov qword [rsp+0x20], 3             ; OPEN_EXISTING
    mov qword [rsp+0x28], 0x80          ; FILE_ATTRIBUTE_NORMAL
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    cmp rax, -1
    je .done
    mov rbx, rax

    mov rcx, rdi
    xor edx, edx
    mov r8d, 7
    xor r9d, r9d
    mov qword [rsp+0x20], 3
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    cmp rax, -1
    je .close_first
    mov [rsp+0x38], rax

    ; mediaplayer.asm 未静态导入此 API；其 GetProcAddress 已存在，
    ; 运行时从已加载的 kernel32 解析，无需改产品导入表。
    lea rcx, [rel s_fileid_kernel32]
    call [__imp_GetModuleHandleW]
    test rax, rax
    jz .close_pair
    mov rcx, rax
    lea rdx, [rel s_fileid_api]
    call [__imp_GetProcAddress]
    test rax, rax
    jz .close_pair
    mov [rsp+0xB0], rax

    mov rcx, rbx
    lea rdx, [rsp+0x40]
    call qword [rsp+0xB0]
    test eax, eax
    jz .close_pair
    mov rcx, [rsp+0x38]
    lea rdx, [rsp+0x78]
    call qword [rsp+0xB0]
    test eax, eax
    jz .close_pair

    mov eax, [rsp+0x40 + 28]
    cmp eax, [rsp+0x78 + 28]
    jne .close_pair
    mov eax, [rsp+0x40 + 44]
    cmp eax, [rsp+0x78 + 44]
    jne .close_pair
    mov eax, [rsp+0x40 + 48]
    cmp eax, [rsp+0x78 + 48]
    jne .close_pair
    mov dword [rsp+0xBC], 1

.close_pair:
    mov rcx, rbx
    call [__imp_CloseHandle]
    mov rcx, [rsp+0x38]
    call [__imp_CloseHandle]
    jmp .done
.close_first:
    mov rcx, rbx
    call [__imp_CloseHandle]
.done:
    mov eax, [rsp+0xBC]
    add rsp, 0xC0
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=输入 UT 路径，rdx=hash 输出，r8d=长度输出，r9d=要求已是规范形式
; 返回 OK；空、超 519 字符或非规范形式返回 INVALID。
identity_canonical_hash:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    sub rsp, 0x30
    mov rbx, rcx
    mov rsi, rdx
    mov rdi, r8
    mov [rsp+0x20], r9d
    test rdx, rdx
    jz .bad
    test r8, r8
    jz .bad
    mov edx, MEDIA_PATH_MAX_CONTENT_CHARS
    lea r8, [rsp+0x24]
    call media_utf16_measure_bounded
    cmp eax, MEDIA_TEXT_OK
    jne .bad
    mov r12d, [rsp+0x24]
    mov r13, MEDIA_PATH_FNV64_OFFSET
.loop:
    test r12d, r12d
    jz .done
    movzx edx, word [rbx]
    mov ecx, edx
    call media_path_project_unit
    cmp eax, edx
    je .canonical
    cmp dword [rsp+0x20], 0
    jnz .bad
.canonical:
    mov rcx, r13
    call media_path_hash_fnv1a64_unit
    mov r13, rax
    add rbx, 2
    dec r12d
    jmp .loop
.done:
    mov [rsi], r13
    mov eax, [rsp+0x24]
    mov [rdi], eax
    mov eax, TRACK_IDENTITY_OK
    jmp .ret
.bad:
    mov eax, TRACK_IDENTITY_INVALID
.ret:
    add rsp, 0x30
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; 内部：rcx=输入路径，rdx=已规范保存的路径；等价返回 1。
identity_path_matches_stored:
    mov r8d, MEDIA_PATH_MAX_CONTENT_CHARS
    jmp media_path_compare_bounded

; 内部：返回全部 256 条记录槽的 FNV-1a 64 校验值。
identity_compute_checksum:
    lea rdx, [rcx + TRACK_IDENTITY_HEADER_SIZE]
    mov ecx, TRACK_IDENTITY_RECORD_BYTES
    mov rax, TID_FNV_OFFSET
    mov r8, TID_FNV_PRIME
.loop:
    test ecx, ecx
    jz .done
    movzx r9d, byte [rdx]
    xor rax, r9
    imul rax, r8
    inc rdx
    dec ecx
    jmp .loop
.done:
    ret

; 内部：把当前记录槽校验值写回册头。
identity_rehash:
    push rbx
    sub rsp, 0x20
    mov rbx, rcx
    call identity_compute_checksum
    mov [rbx + TRACK_IDENTITY_HDR_CHECKSUM], rax
    add rsp, 0x20
    pop rbx
    ret

; rcx=册；验证 magic/版本/固定尺寸/checksum、字段边界、规范路径、
; ID/路径唯一性、记录代次、未用槽清零。只读，成功返回 OK。
identity_validate:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x50
    test rcx, rcx
    jz .invalid
    mov rbx, rcx
    mov rax, TRACK_IDENTITY_MAGIC
    cmp [rbx + TRACK_IDENTITY_HDR_MAGIC_GEN], rax
    jne .corrupt
    cmp dword [rbx + TRACK_IDENTITY_HDR_VERSION], TRACK_IDENTITY_VERSION
    jne .corrupt
    cmp dword [rbx + TRACK_IDENTITY_HDR_SIZE], TRACK_IDENTITY_HEADER_SIZE
    jne .corrupt
    cmp dword [rbx + TRACK_IDENTITY_HDR_CAPACITY], TRACK_IDENTITY_CAPACITY
    jne .corrupt
    cmp qword [rbx + TRACK_IDENTITY_HDR_GENERATION], 0
    je .corrupt
    cmp qword [rbx + TRACK_IDENTITY_HDR_NEXT_ID], 0
    je .corrupt
    mov edi, [rbx + TRACK_IDENTITY_HDR_COUNT]
    cmp edi, TRACK_IDENTITY_CAPACITY
    ja .corrupt

    mov rcx, rbx
    call identity_compute_checksum
    cmp rax, [rbx + TRACK_IDENTITY_HDR_CHECKSUM]
    jne .corrupt

    xor esi, esi
.record_loop:
    cmp esi, edi
    jae .unused_records
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    mov [rsp + 0x30], r8
    cmp qword [r8 + TRACK_IDENTITY_REC_ID], 0
    je .corrupt
    mov rax, [rbx + TRACK_IDENTITY_HDR_NEXT_ID]
    cmp [r8 + TRACK_IDENTITY_REC_ID], rax
    jae .corrupt
    cmp dword [r8 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_ACTIVE
    jb .corrupt
    cmp dword [r8 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_TOMBSTONE
    ja .corrupt
    cmp qword [r8 + TRACK_IDENTITY_REC_GENERATION], 0
    je .corrupt
    mov eax, [r8 + TRACK_IDENTITY_REC_PATH_LEN]
    test eax, eax
    jz .corrupt
    cmp eax, TRACK_IDENTITY_PATH_CHARS - 1
    ja .corrupt

    lea rcx, [r8 + TRACK_IDENTITY_REC_PATH]
    lea rdx, [rsp + 0x20]
    lea r8, [rsp + 0x28]
    mov r9d, 1
    call identity_canonical_hash
    test eax, eax
    jnz .corrupt
    mov r8, [rsp + 0x30]
    mov eax, [rsp + 0x28]
    cmp eax, [r8 + TRACK_IDENTITY_REC_PATH_LEN]
    jne .corrupt
    mov rdx, [rsp + 0x20]
    cmp rdx, [r8 + TRACK_IDENTITY_REC_PATH_HASH]
    jne .corrupt

    mov eax, [r8 + TRACK_IDENTITY_REC_PATH_LEN]
    cmp word [r8 + rax*2 + TRACK_IDENTITY_REC_PATH], 0
    jne .corrupt
    lea rdx, [r8 + rax*2 + TRACK_IDENTITY_REC_PATH + 2]
    mov ecx, TRACK_IDENTITY_PATH_CHARS - 1
    sub ecx, eax
.tail_loop:
    test ecx, ecx
    jz .tail_ok
    cmp word [rdx], 0
    jne .corrupt
    add rdx, 2
    dec ecx
    jmp .tail_loop
.tail_ok:
    ; 与所有较早记录比较 ID 和规范化路径，同时覆盖活动项与墓碑。
    mov dword [rsp + 0x38], 0
.previous_loop:
    mov edx, [rsp + 0x38]
    cmp edx, esi
    jae .record_valid
    mov eax, edx
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r9, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    mov r8, [rsp + 0x30]
    mov rax, [r8 + TRACK_IDENTITY_REC_ID]
    cmp rax, [r9 + TRACK_IDENTITY_REC_ID]
    je .corrupt
    mov rax, [r8 + TRACK_IDENTITY_REC_PATH_HASH]
    cmp rax, [r9 + TRACK_IDENTITY_REC_PATH_HASH]
    jne .next_previous
    lea rcx, [r8 + TRACK_IDENTITY_REC_PATH]
    lea rdx, [r9 + TRACK_IDENTITY_REC_PATH]
    call identity_path_matches_stored
    test eax, eax
    jnz .corrupt
.next_previous:
    inc dword [rsp + 0x38]
    jmp .previous_loop
.record_valid:
    inc esi
    jmp .record_loop

.unused_records:
    cmp esi, TRACK_IDENTITY_CAPACITY
    jae .valid
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea rdx, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    mov ecx, TRACK_IDENTITY_RECORD_SIZE / 8
.unused_zero_loop:
    test ecx, ecx
    jz .unused_next
    cmp qword [rdx], 0
    jne .corrupt
    add rdx, 8
    dec ecx
    jmp .unused_zero_loop
.unused_next:
    inc esi
    jmp .unused_records

.valid:
    mov eax, TRACK_IDENTITY_OK
    jmp .return
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
    jmp .return
.corrupt:
    mov eax, TRACK_IDENTITY_CORRUPT
.return:
    add rsp, 0x50
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=新册内存；清零并写入空册（generation=1、next_id=1）。
identity_init:
    push rbx
    push rdi
    sub rsp, 0x28
    test rcx, rcx
    jz .invalid
    mov rbx, rcx
    mov rdi, rcx
    xor eax, eax
    mov ecx, TRACK_IDENTITY_FILE_SIZE / 8
    cld
    rep stosq
    mov rax, TRACK_IDENTITY_MAGIC
    mov [rbx + TRACK_IDENTITY_HDR_MAGIC_GEN], rax
    mov dword [rbx + TRACK_IDENTITY_HDR_VERSION], TRACK_IDENTITY_VERSION
    mov dword [rbx + TRACK_IDENTITY_HDR_SIZE], TRACK_IDENTITY_HEADER_SIZE
    mov qword [rbx + TRACK_IDENTITY_HDR_GENERATION], 1
    mov qword [rbx + TRACK_IDENTITY_HDR_NEXT_ID], 1
    mov dword [rbx + TRACK_IDENTITY_HDR_CAPACITY], TRACK_IDENTITY_CAPACITY
    mov rcx, rbx
    call identity_rehash
    mov eax, TRACK_IDENTITY_OK
    jmp .done
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
.done:
    add rsp, 0x28
    pop rdi
    pop rbx
    ret

; rcx=册；清空路径映射，保留 next_id，目录 generation 加一。
identity_reset:
    push rbx
    push rdi
    sub rsp, 0x28
    mov rbx, rcx
    call identity_validate
    test eax, eax
    jnz .done
    mov rax, TID_MAX_QWORD
    cmp [rbx + TRACK_IDENTITY_HDR_GENERATION], rax
    je .exhausted
    lea rdi, [rbx + TRACK_IDENTITY_HEADER_SIZE]
    xor eax, eax
    mov ecx, TRACK_IDENTITY_RECORD_BYTES / 8
    cld
    rep stosq
    inc qword [rbx + TRACK_IDENTITY_HDR_GENERATION]
    mov dword [rbx + TRACK_IDENTITY_HDR_COUNT], 0
    mov rcx, rbx
    call identity_rehash
    mov eax, TRACK_IDENTITY_OK
    jmp .done
.exhausted:
    mov eax, TRACK_IDENTITY_EXHAUSTED
.done:
    add rsp, 0x28
    pop rdi
    pop rbx
    ret

; rcx=册；把现有活动映射全部转为墓碑，目录 generation 加一。
; 记录数与 next_id 保留，因此历史路径仍占用原记录，旧 ID 不会被新路径复用。
; 清库前先检查所有可能失败的边界，失败时不留下半更新状态。
identity_clear_active:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x30
    mov rbx, rcx
    call identity_validate
    test eax, eax
    jnz .done
    mov rax, TID_MAX_QWORD
    cmp [rbx + TRACK_IDENTITY_HDR_GENERATION], rax
    je .exhausted
    mov edi, [rbx + TRACK_IDENTITY_HDR_COUNT]
    xor esi, esi
.preflight:
    cmp esi, edi
    jae .apply
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    cmp dword [r8 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_ACTIVE
    jne .preflight_next
    mov rax, TID_MAX_QWORD
    cmp [r8 + TRACK_IDENTITY_REC_GENERATION], rax
    je .exhausted
.preflight_next:
    inc esi
    jmp .preflight
.apply:
    inc qword [rbx + TRACK_IDENTITY_HDR_GENERATION]
    xor esi, esi
.apply_loop:
    cmp esi, edi
    jae .changed
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    cmp dword [r8 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_ACTIVE
    jne .apply_next
    mov dword [r8 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_TOMBSTONE
    inc qword [r8 + TRACK_IDENTITY_REC_GENERATION]
.apply_next:
    inc esi
    jmp .apply_loop
.changed:
    mov rcx, rbx
    call identity_rehash
    mov eax, TRACK_IDENTITY_OK
    jmp .done
.exhausted:
    mov eax, TRACK_IDENTITY_EXHAUSTED
.done:
    add rsp, 0x30
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=册，rdx=ID；活动项转墓碑。成功返回 OK，未命中/已墓碑返回 NO_MATCH。
identity_remove_id:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x30
    mov rbx, rcx
    mov rsi, rdx
    call identity_validate
    test eax, eax
    jnz .done
    test rsi, rsi
    jz .no_match
    mov edi, [rbx + TRACK_IDENTITY_HDR_COUNT]
.loop:
    test edi, edi
    jz .no_match
    mov eax, edi
    dec eax
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea rcx, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    cmp [rcx + TRACK_IDENTITY_REC_ID], rsi
    jne .next
    cmp dword [rcx + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_ACTIVE
    jne .no_match
    cmp qword [rcx + TRACK_IDENTITY_REC_GENERATION], TID_MAX_QWORD
    je .exhausted
    mov dword [rcx + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_TOMBSTONE
    inc qword [rcx + TRACK_IDENTITY_REC_GENERATION]
    mov rcx, rbx
    call identity_rehash
    mov eax, TRACK_IDENTITY_OK
    jmp .done
.next:
    dec edi
    jmp .loop
.no_match:
    mov eax, TRACK_IDENTITY_NO_MATCH
    jmp .done
.exhausted:
    mov eax, TRACK_IDENTITY_EXHAUSTED
.done:
    add rsp, 0x30
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=册，rdx=路径，r8=可选 ID 输出；返回 CREATED/FOUND/REVIVED 或错误。
identity_register_path:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x60
    mov rbx, rcx
    mov [rsp + 0x28], rdx
    mov [rsp + 0x30], r8
    ; 非零表示本次从满册墓碑槽回收；count 必须继续保留容量值。
    mov dword [rsp + 0x58], 0
    call identity_validate
    test eax, eax
    jnz .done
    mov rcx, [rsp + 0x28]
    test rcx, rcx
    jz .invalid
    lea rdx, [rsp + 0x38]
    lea r8, [rsp + 0x40]
    xor r9d, r9d
    call identity_canonical_hash
    test eax, eax
    jnz .invalid

    xor esi, esi
    mov edi, [rbx + TRACK_IDENTITY_HDR_COUNT]
.scan:
    cmp esi, edi
    jae .fileid_active
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    mov [rsp + 0x48], r8
    mov rax, [rsp + 0x38]
    cmp rax, [r8 + TRACK_IDENTITY_REC_PATH_HASH]
    jne .next
    mov rcx, [rsp + 0x28]
    lea rdx, [r8 + TRACK_IDENTITY_REC_PATH]
    call identity_path_matches_stored
    test eax, eax
    jz .next
    mov r8, [rsp + 0x48]
    cmp dword [r8 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_ACTIVE
    je .found
    cmp qword [r8 + TRACK_IDENTITY_REC_GENERATION], TID_MAX_QWORD
    je .exhausted
.revive:
    mov dword [r8 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_ACTIVE
    inc qword [r8 + TRACK_IDENTITY_REC_GENERATION]
    mov rcx, rbx
    call identity_rehash
    mov rax, [rsp + 0x48]
    mov rax, [rax + TRACK_IDENTITY_REC_ID]
    mov rcx, [rsp + 0x30]
    test rcx, rcx
    jz .revived
    mov [rcx], rax
.revived:
    mov eax, TRACK_IDENTITY_REVIVED
    jmp .done
.found:
    mov rax, [r8 + TRACK_IDENTITY_REC_ID]
    mov rcx, [rsp + 0x30]
    test rcx, rcx
    jz .found_status
    mov [rcx], rax
.found_status:
    mov eax, TRACK_IDENTITY_FOUND
    jmp .done
.next:
    inc esi
    jmp .scan

.fileid_active:
    ; 哈希/文本未命中后仅对在线记录做 FileId 回退。先找活动项，
    ; 避免旧库已有多个别名项时误复活另一条墓碑。
    xor esi, esi
    mov edi, [rbx + TRACK_IDENTITY_HDR_COUNT]
.fileid_active_loop:
    cmp esi, edi
    jae .fileid_tombstone
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    cmp dword [r8 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_ACTIVE
    jne .fileid_active_next
    mov rcx, [rsp + 0x28]
    lea rdx, [r8 + TRACK_IDENTITY_REC_PATH]
    call identity_same_file_w
    test eax, eax
    jnz .fileid_found_active
.fileid_active_next:
    inc esi
    jmp .fileid_active_loop
.fileid_found_active:
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    mov [rsp + 0x48], r8
    jmp .found

.fileid_tombstone:
    xor esi, esi
    mov edi, [rbx + TRACK_IDENTITY_HDR_COUNT]
.fileid_tombstone_loop:
    cmp esi, edi
    jae .allocate
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    cmp dword [r8 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_TOMBSTONE
    jne .fileid_tombstone_next
    mov rcx, [rsp + 0x28]
    lea rdx, [r8 + TRACK_IDENTITY_REC_PATH]
    call identity_same_file_w
    test eax, eax
    jnz .fileid_found_tombstone
.fileid_tombstone_next:
    inc esi
    jmp .fileid_tombstone_loop
.fileid_found_tombstone:
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    mov [rsp + 0x48], r8
    cmp qword [r8 + TRACK_IDENTITY_REC_GENERATION], TID_MAX_QWORD
    je .exhausted
    jmp .revive

.allocate:
    cmp edi, TRACK_IDENTITY_CAPACITY
    jb .allocate_slot
    ; 满册时只挑最低记录索引的墓碑。identity_validate 已确认整册及
    ; 该记录原本是受摘要保护的 TOMBSTONE；全部活动则维持 FULL。
    xor esi, esi
.find_reclaimable:
    cmp esi, edi
    jae .full
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    cmp dword [r8 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_TOMBSTONE
    je .reclaim_found
    inc esi
    jmp .find_reclaimable
.reclaim_found:
    mov edi, esi
    mov dword [rsp + 0x58], 1
    ; 先完成原有 next_id 边界检查；耗尽时不得改动已校验墓碑。
.allocate_slot:
    mov rax, [rbx + TRACK_IDENTITY_HDR_NEXT_ID]
    test rax, rax
    jz .exhausted
    mov rdx, TID_MAX_QWORD
    cmp rax, rdx
    je .exhausted
    mov [rsp + 0x50], rax
    mov [rsp + 0x44], edi
    mov eax, edi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea rdi, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    mov [rsp + 0x48], rdi
    xor eax, eax
    mov ecx, TRACK_IDENTITY_RECORD_SIZE / 8
    cld
    rep stosq
    mov r8, [rsp + 0x48]
    mov rax, [rsp + 0x50]
    mov [r8 + TRACK_IDENTITY_REC_ID], rax
    mov rax, [rsp + 0x38]
    mov [r8 + TRACK_IDENTITY_REC_PATH_HASH], rax
    mov qword [r8 + TRACK_IDENTITY_REC_GENERATION], 1
    mov dword [r8 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_ACTIVE
    mov eax, [rsp + 0x40]
    mov [r8 + TRACK_IDENTITY_REC_PATH_LEN], eax

    mov rcx, [rsp + 0x28]
    lea rdi, [r8 + TRACK_IDENTITY_REC_PATH]
.copy_path:
    movzx edx, word [rcx]
    test edx, edx
    jz .path_copied
    cmp edx, 0x5C
    jne .copy_slash_done
    mov edx, 0x2F
.copy_slash_done:
    cmp edx, 'A'
    jb .copy_case_done
    cmp edx, 'Z'
    ja .copy_case_done
    add edx, 0x20
.copy_case_done:
    mov word [rdi], dx
    add rcx, 2
    add rdi, 2
    jmp .copy_path
.path_copied:
    mov word [rdi], 0
    inc qword [rbx + TRACK_IDENTITY_HDR_NEXT_ID]
    mov eax, [rsp + 0x44]
    inc eax
    cmp dword [rsp + 0x58], 0
    jne .count_kept
    mov [rbx + TRACK_IDENTITY_HDR_COUNT], eax
.count_kept:
    mov rcx, rbx
    call identity_rehash
    mov rax, [rsp + 0x50]
    mov rcx, [rsp + 0x30]
    test rcx, rcx
    jz .created_status
    mov [rcx], rax
.created_status:
    mov eax, TRACK_IDENTITY_CREATED
    jmp .done
.full:
    mov eax, TRACK_IDENTITY_FULL
    jmp .done
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
    jmp .done
.exhausted:
    mov eax, TRACK_IDENTITY_EXHAUSTED
.done:
    add rsp, 0x60
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=有效册，rdx=已有活动 ID，r8=新的实际路径。本函数仅在身份册内部按
; ASCII/斜杠规范化后计算哈希并保存，不改写调用者的实际路径。只改该 ID 记录的
; 路径/哈希/长度并重算整册 checksum；ID、generation、flags、next_id、
; count 与格式版本保持不变。另一 ID（含墓碑）占同文本或同 FileId 时拒绝。
identity_rebind_path:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x60
    mov rbx, rcx
    mov [rsp+0x28], rdx
    mov [rsp+0x30], r8
    call identity_validate
    test eax, eax
    jnz .done
    cmp qword [rsp+0x28], 0
    jz .invalid
    mov rcx, [rsp+0x30]
    test rcx, rcx
    jz .invalid
    lea rdx, [rsp+0x38]
    lea r8, [rsp+0x40]
    xor r9d, r9d
    call identity_canonical_hash
    test eax, eax
    jnz .invalid

    ; 先把所有别的 ID（活动项与墓碑）都查完，再动目标记录。
    xor esi, esi
    mov edi, [rbx + TRACK_IDENTITY_HDR_COUNT]
.conflict_loop:
    cmp esi, edi
    jae .find_target
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + TRACK_IDENTITY_HEADER_SIZE]
    add r8, rax
    mov rax, [rsp+0x28]
    cmp [r8 + TRACK_IDENTITY_REC_ID], rax
    je .conflict_next
    mov rax, [rsp+0x38]
    cmp rax, [r8 + TRACK_IDENTITY_REC_PATH_HASH]
    jne .check_fileid
    mov rcx, [rsp+0x30]
    lea rdx, [r8 + TRACK_IDENTITY_REC_PATH]
    call identity_path_matches_stored
    test eax, eax
    jnz .conflict
.check_fileid:
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + TRACK_IDENTITY_HEADER_SIZE]
    add r8, rax
    mov rcx, [rsp+0x30]
    lea rdx, [r8 + TRACK_IDENTITY_REC_PATH]
    call identity_same_file_w
    test eax, eax
    jnz .conflict
.conflict_next:
    inc esi
    jmp .conflict_loop

.find_target:
    xor esi, esi
    mov edi, [rbx + TRACK_IDENTITY_HDR_COUNT]
.target_loop:
    cmp esi, edi
    jae .no_match
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + TRACK_IDENTITY_HEADER_SIZE]
    add r8, rax
    mov rax, [rsp+0x28]
    cmp [r8 + TRACK_IDENTITY_REC_ID], rax
    je .target_found
    inc esi
    jmp .target_loop
.target_found:
    cmp dword [r8 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_ACTIVE
    jne .no_match
    mov [rsp+0x48], r8
    lea rdi, [r8 + TRACK_IDENTITY_REC_PATH]
    xor eax, eax
    mov ecx, TRACK_IDENTITY_PATH_BYTES / 8
    cld
    rep stosq
    mov r8, [rsp+0x48]
    mov rax, [rsp+0x38]
    mov [r8 + TRACK_IDENTITY_REC_PATH_HASH], rax
    mov eax, [rsp+0x40]
    mov [r8 + TRACK_IDENTITY_REC_PATH_LEN], eax
    mov rsi, [rsp+0x30]
    lea rdi, [r8 + TRACK_IDENTITY_REC_PATH]
.copy_path:
    movzx eax, word [rsi]
    test eax, eax
    jz .copied
    cmp eax, 0x5C
    jne .copy_slash_done
    mov eax, 0x2F
.copy_slash_done:
    cmp eax, 'A'
    jb .copy_case_done
    cmp eax, 'Z'
    ja .copy_case_done
    add eax, 0x20
.copy_case_done:
    mov [rdi], ax
    add rsi, 2
    add rdi, 2
    jmp .copy_path
.copied:
    mov word [rdi], 0
    mov rcx, rbx
    call identity_rehash
    mov rcx, rbx
    call identity_validate
    jmp .done
.conflict:
    mov eax, TRACK_IDENTITY_CONFLICT
    jmp .done
.no_match:
    mov eax, TRACK_IDENTITY_NO_MATCH
    jmp .done
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
.done:
    add rsp, 0x60
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=册，rdx=路径，r8=可选活动 ID 输出；墓碑不算命中。
identity_find_path:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x40
    mov rbx, rcx
    mov [rsp + 0x38], rdx
    mov [rsp + 0x30], r8
    call identity_validate
    test eax, eax
    jnz .done
    mov rcx, [rsp + 0x38]
    test rcx, rcx
    jz .invalid
    lea rdx, [rsp + 0x20]
    lea r8, [rsp + 0x28]
    xor r9d, r9d
    call identity_canonical_hash
    test eax, eax
    jnz .invalid
    xor esi, esi
    mov edi, [rbx + TRACK_IDENTITY_HDR_COUNT]
.scan:
    cmp esi, edi
    jae .fileid_scan
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    mov rax, [rsp + 0x20]
    cmp rax, [r8 + TRACK_IDENTITY_REC_PATH_HASH]
    jne .next
    cmp dword [r8 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_ACTIVE
    jne .next
    mov rcx, [rsp + 0x38]
    lea rdx, [r8 + TRACK_IDENTITY_REC_PATH]
    call identity_path_matches_stored
    test eax, eax
    jz .next
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
.emit_found:
    mov rax, [r8 + TRACK_IDENTITY_REC_ID]
    mov rcx, [rsp + 0x30]
    test rcx, rcx
    jz .found
    mov [rcx], rax
.found:
    mov eax, TRACK_IDENTITY_FOUND
    jmp .done
.next:
    inc esi
    jmp .scan
.fileid_scan:
    ; 查询只接受活动记录；文件或旧路径缺失时返回 NO_MATCH。
    xor esi, esi
    mov edi, [rbx + TRACK_IDENTITY_HDR_COUNT]
.fileid_loop:
    cmp esi, edi
    jae .no_match
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    cmp dword [r8 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_ACTIVE
    jne .fileid_next
    mov rcx, [rsp + 0x38]
    lea rdx, [r8 + TRACK_IDENTITY_REC_PATH]
    call identity_same_file_w
    test eax, eax
    jnz .fileid_found
.fileid_next:
    inc esi
    jmp .fileid_loop
.fileid_found:
    mov eax, esi
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    jmp .emit_found
.no_match:
    mov eax, TRACK_IDENTITY_NO_MATCH
    jmp .done
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
.done:
    add rsp, 0x40
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=册，rdx=ID，r8=输出 UT 路径，r9d=输出容量（含终止符）。
identity_get_path:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x40
    mov rbx, rcx
    mov rsi, rdx
    mov [rsp + 0x38], r8
    mov [rsp + 0x30], r9d
    call identity_validate
    test eax, eax
    jnz .done
    cmp qword [rsp + 0x38], 0
    je .invalid
    test rsi, rsi
    jz .no_match
    mov edi, [rbx + TRACK_IDENTITY_HDR_COUNT]
.scan:
    test edi, edi
    jz .no_match
    mov eax, edi
    dec eax
    imul rax, rax, TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rbx + rax + TRACK_IDENTITY_HEADER_SIZE]
    cmp [r8 + TRACK_IDENTITY_REC_ID], rsi
    jne .next
    cmp dword [r8 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_ACTIVE
    jne .no_match
    mov ecx, [r8 + TRACK_IDENTITY_REC_PATH_LEN]
    cmp [rsp + 0x30], ecx
    jbe .invalid
    mov eax, ecx
    inc eax
    mov ecx, eax
    lea rsi, [r8 + TRACK_IDENTITY_REC_PATH]
    mov rdi, [rsp + 0x38]
    cld
    rep movsw
    mov eax, TRACK_IDENTITY_OK
    jmp .done
.next:
    dec edi
    jmp .scan
.no_match:
    mov eax, TRACK_IDENTITY_NO_MATCH
    jmp .done
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
.done:
    add rsp, 0x40
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=有效册，rdx=TRACK_IDENTITY_FILE_SIZE 字节输出，r8d=该长度。
; 验证失败或尺寸不符不写输出。成功复制与文件完全同构的快照。
identity_serialize:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov rsi, rdx
    mov edi, r8d
    call identity_validate
    test eax, eax
    jnz .done
    test rsi, rsi
    jz .invalid
    cmp edi, TRACK_IDENTITY_FILE_SIZE
    jne .invalid
    mov rdi, rsi
    mov rsi, rbx
    mov ecx, TRACK_IDENTITY_FILE_SIZE / 8
    cld
    rep movsq
    mov eax, TRACK_IDENTITY_OK
    jmp .done
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=目标册，rdx=固定尺寸输入，r8d=该长度；输入整个通过验证后才覆盖。
identity_deserialize:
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
    cmp edi, TRACK_IDENTITY_FILE_SIZE
    jne .corrupt
    mov rcx, rsi
    call identity_validate
    test eax, eax
    jnz .done
    mov rdi, rbx
    mov ecx, TRACK_IDENTITY_FILE_SIZE / 8
    cld
    rep movsq
    mov eax, TRACK_IDENTITY_OK
    jmp .done
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
    jmp .done
.corrupt:
    mov eax, TRACK_IDENTITY_CORRUPT
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=有效册，rdx=track_ids_v1.dat 路径。复用现有 write_file_atomic。
; 验证或写盘失败均由调用者按非 OK 处理；本函数不修改内存册。
identity_save:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x20
    mov rbx, rcx
    mov rsi, rdx
    call identity_validate
    test eax, eax
    jnz .done
    test rsi, rsi
    jz .invalid
    mov rcx, rsi
    mov rdx, rbx
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call write_file_atomic
    test eax, eax
    jz .io
    mov eax, TRACK_IDENTITY_OK
    jmp .done
.io:
    mov eax, TRACK_IDENTITY_IO_ERROR
    jmp .done
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
.done:
    add rsp, 0x20
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=目标册，rdx=文件路径。仅在同尺寸完整读入且验证通过后覆盖目标册。
identity_load:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x80
    mov rbx, rcx
    mov rsi, rdx
    test rbx, rbx
    jz .invalid
    test rsi, rsi
    jz .invalid

    mov rcx, rsi
    mov edx, 0x80000000
    mov r8d, 1
    xor r9d, r9d
    mov qword [rsp + 0x20], 3
    mov qword [rsp + 0x28], 0x80
    mov qword [rsp + 0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .io
    mov [rsp + 0x38], rax
    mov rcx, rax
    xor edx, edx
    call [__imp_GetFileSize]
    cmp eax, TRACK_IDENTITY_FILE_SIZE
    jne .bad_size

    xor ecx, ecx
    mov edx, TRACK_IDENTITY_FILE_SIZE
    mov r8d, 0x3000
    mov r9d, 4
    call [__imp_VirtualAlloc]
    test rax, rax
    jz .alloc_failed
    mov [rsp + 0x40], rax
    mov rcx, [rsp + 0x38]
    mov rdx, rax
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    lea r9, [rsp + 0x48]
    mov qword [rsp + 0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .read_failed
    cmp dword [rsp + 0x48], TRACK_IDENTITY_FILE_SIZE
    jne .read_failed

    mov rcx, [rsp + 0x38]
    call [__imp_CloseHandle]
    test eax, eax
    jz .close_failed
    mov rcx, rbx
    mov rdx, [rsp + 0x40]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_deserialize
    mov [rsp + 0x50], eax
    mov rcx, [rsp + 0x40]
    xor edx, edx
    mov r8d, 0x8000
    call [__imp_VirtualFree]
    test eax, eax
    jz .free_failed
    mov eax, [rsp + 0x50]
    jmp .done

.bad_size:
    mov rcx, [rsp + 0x38]
    call [__imp_CloseHandle]
    mov eax, TRACK_IDENTITY_CORRUPT
    jmp .done
.alloc_failed:
    mov rcx, [rsp + 0x38]
    call [__imp_CloseHandle]
.io:
    mov eax, TRACK_IDENTITY_IO_ERROR
    jmp .done
.read_failed:
    mov rcx, [rsp + 0x38]
    call [__imp_CloseHandle]
    mov rcx, [rsp + 0x40]
    xor edx, edx
    mov r8d, 0x8000
    call [__imp_VirtualFree]
    mov eax, TRACK_IDENTITY_IO_ERROR
    jmp .done
.close_failed:
    mov rcx, [rsp + 0x40]
    xor edx, edx
    mov r8d, 0x8000
    call [__imp_VirtualFree]
    mov eax, TRACK_IDENTITY_IO_ERROR
    jmp .done
.free_failed:
    mov eax, TRACK_IDENTITY_IO_ERROR
    jmp .done
.invalid:
    mov eax, TRACK_IDENTITY_INVALID
.done:
    add rsp, 0x80
    pop rdi
    pop rsi
    pop rbx
    ret
