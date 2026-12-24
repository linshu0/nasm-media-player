; ============================================================
;  阶段7：metadata.dat 槽位到稳定曲目 ID 的侧存
;
; metadata.dat 的 v2 固定布局与版本不变。metadata_ids_v1.dat 保存一份
; 可整体验证的旧文件槽位映射；加载时任何条目缺失、重复、越界、解析失败
; 或摘要/代次不符都保持整份旧槽结果，不执行部分重排。
; ============================================================

%include "metadata_identity_constants.inc"
%include "track_identity_constants.inc"

META_IDS_FNV_OFFSET equ 0xCBF29CE484222325
META_IDS_FNV_PRIME  equ 0x00000100000001B3

global metadata_identity_build_path, metadata_identity_load
global metadata_identity_save, metadata_identity_flush, metadata_identity_set_checksum
global g_meta_identity_path, g_meta_identity_buf
global g_meta_identity_load_status, g_meta_identity_save_status
global g_meta_identity_save_blocked, g_meta_identity_records
global g_meta_identity_targets, g_meta_identity_ids
global g_meta_identity_save_dirty, g_meta_identity_save_candidate
global g_meta_identity_save_pending_status, g_meta_identity_recovery_pending
global g_meta_identity_recovery_barrier

section .bss
alignb 8
g_meta_identity_path         resb MEDIA_PATH_CAPACITY_CHARS*2
g_meta_identity_buf          resb META_IDS_FILE_SIZE
g_meta_identity_records      resb MAX_TRACKS*META_RECORD_BYTES
g_meta_identity_targets      resd MAX_TRACKS
g_meta_identity_ids          resq MAX_TRACKS
g_meta_identity_load_status  resd 1
g_meta_identity_save_status  resd 1
g_meta_identity_save_blocked resd 1
; 普通保存仍只以旧 DAT 的提交结果为准。下列变量只跟踪“已提交快照的
; 旁册尚未落地”：candidate=1 时 g_meta_identity_buf 是可原样重写的完整
; 候选；内存状态不冒充跨进程持久 dirty 文件或跨文件事务日志。
g_meta_identity_save_dirty     resd 1
g_meta_identity_save_candidate resd 1
g_meta_identity_save_pending_status resd 1
g_meta_identity_recovery_pending    resd 1
g_meta_identity_recovery_barrier    resd 1

section .data
s_meta_identity_magic:
    db 'MPMIDS01'
s_meta_identity_file:
    dw 'm','e','t','a','d','a','t','a','_','i','d','s','_','v','1','.','d','a','t',0

section .text

; 返回 1 表示已由应用目录构成 metadata_ids_v1.dat 完整路径。
metadata_identity_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_meta_identity_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_meta_identity_path]
    lea rdx, [rel s_meta_identity_file]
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
metadata_identity_fnv:
    mov rax, r8
    mov r9, META_IDS_FNV_PRIME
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

; 整体校验覆盖固定头的前 40 字节和全部 256 个 uint64 记录。
; 校验字段自身不参与计算。
metadata_identity_set_checksum:
    sub rsp, 0x38
    lea rcx, [rel g_meta_identity_buf]
    mov edx, META_IDS_HDR_CHECKSUM
    mov r8, META_IDS_FNV_OFFSET
    call metadata_identity_fnv
    mov [rsp+0x20], rax
    lea rcx, [rel g_meta_identity_buf + META_IDS_RECORDS]
    mov edx, META_IDS_FILE_SIZE - META_IDS_RECORDS
    mov r8, [rsp+0x20]
    call metadata_identity_fnv
    lea rdx, [rel g_meta_identity_buf]
    mov [rdx+META_IDS_HDR_CHECKSUM], rax
    add rsp, 0x38
    ret

; rcx=完整旧 metadata v2 字节，edx=META_TOTAL_BYTES。
; 旧 DAT 已写成功后才调用。全部当前槽都有唯一 ID 时写 ACTIVE 映射；
; 无 ID/代次失效/重复映射时写 INACTIVE 屏障，绝不留下错绑。
; EAX=1 只表示写出了 ACTIVE 绑定；调用者仍保持旧 DAT 的原返回语义。
metadata_identity_save:
    sub rsp, 0xa8
    mov [rsp+0x50], rcx
    mov [rsp+0x58], edx
    mov [rsp+0x80], rsi
    mov [rsp+0x88], rdi
    mov dword [rel g_meta_identity_save_status], META_IDS_SAVE_UNUSED
    ; 新一轮普通保存会重新形成候选；旧候选不能借给新的主文件快照。
    mov dword [rel g_meta_identity_save_candidate], 0
    mov dword [rel g_meta_identity_recovery_pending], 0
    cmp dword [rel g_meta_identity_save_blocked], 0
    je .check_input
    mov dword [rel g_meta_identity_save_status], META_IDS_SAVE_BLOCKED
    mov dword [rel g_meta_identity_save_dirty], 1
    jmp .return_zero
.check_input:
    test rcx, rcx
    jz .invalid
    cmp edx, META_TOTAL_BYTES
    jne .invalid
    cmp dword [rcx], 0x4154454D
    jne .invalid
    cmp dword [rcx+4], 2
    jne .invalid

    ; 先在 BSS 中构建完整新像，只有全部映射验证通过才启用 ACTIVE。
    lea rdi, [rel g_meta_identity_buf]
    xor eax, eax
    mov ecx, META_IDS_FILE_SIZE / 8
    cld
    rep stosq
    lea rdi, [rel g_meta_identity_buf]
    mov rax, [rel s_meta_identity_magic]
    mov [rdi+META_IDS_HDR_MAGIC], rax
    mov dword [rdi+META_IDS_HDR_VERSION], META_IDS_VERSION
    mov dword [rdi+META_IDS_HDR_SIZE], META_IDS_HEADER_SIZE

    mov rcx, [rsp+0x50]
    mov edx, META_TOTAL_BYTES
    mov r8, META_IDS_FNV_OFFSET
    call metadata_identity_fnv
    lea rdi, [rel g_meta_identity_buf]
    mov [rdi+META_IDS_HDR_DIGEST], rax

    call identity_runtime_get_generation
    mov [rsp+0x60], rax
    test rax, rax
    jz .generation_barrier
    mov [rdi+META_IDS_HDR_GENERATION], rax

    mov eax, [rel g_track_count]
    cmp eax, MAX_TRACKS
    ja .invalid_barrier
    mov [rsp+0x68], eax
    mov dword [rsp+0x6c], 0
.id_loop:
    mov ecx, [rsp+0x6c]
    cmp ecx, [rsp+0x68]
    jae .ids_checked
    lea rdx, [rsp+0x70]
    call identity_runtime_get_track_id
    test eax, eax
    jnz .no_id_barrier
    mov rax, [rsp+0x70]
    test rax, rax
    jz .no_id_barrier

    ; 即使身份册本身受损，也拒绝把重复 ID 写成看似有效的映射。
    xor r10d, r10d
.duplicate_loop:
    cmp r10d, [rsp+0x6c]
    jae .id_unique
    lea r11, [rel g_meta_identity_ids]
    cmp rax, [r11+r10*8]
    je .duplicate_barrier
    inc r10d
    jmp .duplicate_loop
.id_unique:
    lea r11, [rel g_meta_identity_ids]
    mov ecx, [rsp+0x6c]
    mov [r11+rcx*8], rax
    inc dword [rsp+0x6c]
    jmp .id_loop

.ids_checked:
    ; 冷启动只能证明旧 DAT 的字节，不能证明其旧槽仍属于当前槽序；
    ; 无提示重建必须落不活动屏障。同进程失败候选则保留原先证明过的映射。
    cmp dword [rel g_meta_identity_recovery_barrier], 0
    jne .recovery_barrier
    call identity_runtime_get_generation
    test rax, rax
    jz .generation_barrier
    cmp rax, [rsp+0x60]
    jne .generation_barrier

    lea rsi, [rel g_meta_identity_ids]
    lea rdi, [rel g_meta_identity_buf + META_IDS_RECORDS]
    mov ecx, [rsp+0x68]
    cld
    rep movsq
    lea rdi, [rel g_meta_identity_buf]
    mov eax, [rsp+0x68]
    mov [rdi+META_IDS_HDR_COUNT], eax
    mov dword [rdi+META_IDS_HDR_FLAGS], META_IDS_FLAG_ACTIVE
    mov dword [rsp+0x78], META_IDS_SAVE_ACTIVE
    jmp .write_sidecar

.recovery_barrier:
    mov dword [rsp+0x78], META_IDS_SAVE_NO_ID
    jmp .write_sidecar

; 以下各屏障均保留完整文件形状与当前旧 DAT 摘要，但明确不活动。
.invalid_barrier:
    mov dword [rsp+0x78], META_IDS_SAVE_INVALID
    jmp .write_sidecar
.generation_barrier:
    ; 若扫描期间代次变更，屏障记录观察到的当前代次；不会写回旧代泛型。
    call identity_runtime_get_generation
    lea rdi, [rel g_meta_identity_buf]
    mov [rdi+META_IDS_HDR_GENERATION], rax
    mov dword [rsp+0x78], META_IDS_SAVE_GENERATION
    jmp .write_sidecar
.no_id_barrier:
    mov dword [rsp+0x78], META_IDS_SAVE_NO_ID
    jmp .write_sidecar
.duplicate_barrier:
    mov dword [rsp+0x78], META_IDS_SAVE_DUPLICATE

.write_sidecar:
    mov eax, [rsp+0x78]
    mov [rel g_meta_identity_save_pending_status], eax
    call metadata_identity_set_checksum
    call metadata_identity_build_path
    test eax, eax
    jz .io
    lea rcx, [rel g_meta_identity_path]
    lea rdx, [rel g_meta_identity_buf]
    mov r8d, META_IDS_FILE_SIZE
    call write_file_atomic
    test eax, eax
    jz .io
    mov dword [rel g_meta_identity_save_dirty], 0
    mov dword [rel g_meta_identity_save_candidate], 0
    mov eax, [rsp+0x78]
    mov [rel g_meta_identity_save_status], eax
    cmp eax, META_IDS_SAVE_ACTIVE
    sete al
    movzx eax, al
    jmp .done
.invalid:
    mov dword [rel g_meta_identity_save_status], META_IDS_SAVE_INVALID
    mov dword [rel g_meta_identity_save_dirty], 1
    jmp .return_zero
.io:
    mov dword [rel g_meta_identity_save_status], META_IDS_SAVE_IO
    mov dword [rel g_meta_identity_save_dirty], 1
    mov dword [rel g_meta_identity_save_candidate], 1
.return_zero:
    xor eax, eax
.done:
    mov rsi, [rsp+0x80]
    mov rdi, [rsp+0x88]
    add rsp, 0xa8
    ret

; 无提示重放候选侧存；不重写旧 DAT，也不读取当前可能尚未提交的内存修改。
; 冷启动没有进程内候选时，按加载结果从已读取的旧 DAT 重建同摘要侧存。
; EAX=1 表示无待办，或本轮已成功写入候选/重建像。
metadata_identity_flush:
    sub rsp, 0x38
    cmp dword [rel g_meta_identity_save_dirty], 0
    jne .retry
    cmp dword [rel g_meta_identity_recovery_pending], 0
    je .clean
    mov dword [rel g_meta_identity_recovery_pending], 0
    mov dword [rel g_meta_identity_recovery_barrier], 1
    lea rcx, [rel g_meta_buf]
    mov edx, META_TOTAL_BYTES
    call metadata_identity_save
    mov dword [rel g_meta_identity_recovery_barrier], 0
    ; 不活动屏障也是完整提交，但 save 为保持旧接口仍只对 ACTIVE 返回 1。
    cmp dword [rel g_meta_identity_save_dirty], 0
    je .clean
    xor eax, eax
    jmp .done
.retry:
    cmp dword [rel g_meta_identity_save_candidate], 0
    je .fail
    call metadata_identity_build_path
    test eax, eax
    jz .io
    lea rcx, [rel g_meta_identity_path]
    lea rdx, [rel g_meta_identity_buf]
    mov r8d, META_IDS_FILE_SIZE
    call write_file_atomic
    test eax, eax
    jz .io
    mov dword [rel g_meta_identity_save_dirty], 0
    mov dword [rel g_meta_identity_save_candidate], 0
    mov eax, [rel g_meta_identity_save_pending_status]
    mov [rel g_meta_identity_save_status], eax
    mov eax, 1
    jmp .done
.io:
    mov dword [rel g_meta_identity_save_status], META_IDS_SAVE_IO
    mov dword [rel g_meta_identity_save_dirty], 1
.fail:
    xor eax, eax
    jmp .done
.clean:
    mov eax, 1
.done:
    add rsp, 0x38
    ret

; rcx=已解析到内存的旧 metadata 缓冲；edx=实际读取字节数；
; r8d=它是否是完整 v2/固定长度。
; 有效 ACTIVE 映射只有在同代、摘要相符、所有 ID 唯一且全部解析到
; 当前有效槽时，才先把全部 payload 写入隔离区，再整份替换槽记录。
metadata_identity_load:
    sub rsp, 0xc8
    mov [rsp+0x50], rcx
    mov [rsp+0x58], rdx
    mov [rsp+0x60], r8
    mov [rsp+0x80], rsi
    mov [rsp+0x88], rdi
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_UNUSED
    mov dword [rel g_meta_identity_save_blocked], 0
    ; 新一次加载代表新的进程内状态；旧候选不能越过重新加载继续重放。
    mov dword [rel g_meta_identity_save_dirty], 0
    mov dword [rel g_meta_identity_save_candidate], 0
    mov dword [rel g_meta_identity_recovery_pending], 0
    mov dword [rel g_meta_identity_recovery_barrier], 0
    call metadata_identity_build_path
    test eax, eax
    jz .path_failed

    lea rcx, [rel g_meta_identity_path]
    mov edx, 0x80000000
    mov r8d, 7
    xor r9d, r9d
    mov qword [rsp+0x20], 3
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .open_failed
    mov [rsp+0x68], rax

    mov rcx, rax
    lea rdx, [rsp+0x70]
    call [__imp_GetFileSize]
    cmp eax, -1
    je .io_close
    cmp dword [rsp+0x70], 0
    jne .size_close
    cmp eax, META_IDS_FILE_SIZE
    jne .size_close

    mov dword [rsp+0x74], 0
    mov rcx, [rsp+0x68]
    lea rdx, [rel g_meta_identity_buf]
    mov r8d, META_IDS_FILE_SIZE
    lea r9, [rsp+0x74]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .io_close
    mov rcx, [rsp+0x68]
    call [__imp_CloseHandle]
    mov qword [rsp+0x68], 0
    cmp dword [rsp+0x74], META_IDS_FILE_SIZE
    jne .corrupt

    lea rdx, [rel g_meta_identity_buf]
    mov rax, [rel s_meta_identity_magic]
    cmp [rdx+META_IDS_HDR_MAGIC], rax
    jne .corrupt
    mov eax, [rdx+META_IDS_HDR_VERSION]
    cmp eax, META_IDS_VERSION
    ja .future
    jb .corrupt
    cmp dword [rdx+META_IDS_HDR_SIZE], META_IDS_HEADER_SIZE
    jne .corrupt
    mov ecx, [rdx+META_IDS_HDR_FLAGS]
    cmp ecx, META_IDS_FLAG_INACTIVE
    je .inactive_shape
    cmp ecx, META_IDS_FLAG_ACTIVE
    jne .corrupt
    mov eax, [rdx+META_IDS_HDR_COUNT]
    cmp eax, MAX_TRACKS
    ja .corrupt
    cmp qword [rdx+META_IDS_HDR_GENERATION], 0
    je .corrupt
    jmp .check_checksum
.inactive_shape:
    cmp dword [rdx+META_IDS_HDR_COUNT], 0
    jne .corrupt

.check_checksum:
    lea rcx, [rel g_meta_identity_buf]
    mov edx, META_IDS_HDR_CHECKSUM
    mov r8, META_IDS_FNV_OFFSET
    call metadata_identity_fnv
    mov [rsp+0x90], rax
    lea rcx, [rel g_meta_identity_buf + META_IDS_RECORDS]
    mov edx, META_IDS_FILE_SIZE - META_IDS_RECORDS
    mov r8, [rsp+0x90]
    call metadata_identity_fnv
    lea rdx, [rel g_meta_identity_buf]
    cmp rax, [rdx+META_IDS_HDR_CHECKSUM]
    jne .corrupt

    ; 条数以外的记录必须是零，防止两个语义不同但校验正确的形状。
    mov ecx, [rdx+META_IDS_HDR_COUNT]
.tail_loop:
    cmp ecx, MAX_TRACKS
    jae .shape_done
    cmp qword [rdx + META_IDS_RECORDS + rcx*8], 0
    jne .corrupt
    inc ecx
    jmp .tail_loop
.shape_done:
    cmp dword [rdx+META_IDS_HDR_FLAGS], META_IDS_FLAG_ACTIVE
    je .active
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_INACTIVE
    jmp .fallback

.active:
    cmp dword [rsp+0x60], 0
    je .not_eligible
    cmp qword [rsp+0x50], 0
    je .not_eligible
    cmp dword [rsp+0x58], META_TOTAL_BYTES
    jne .not_eligible
    mov eax, [rel g_track_count]
    cmp eax, MAX_TRACKS
    ja .count_mismatch
    cmp eax, [rdx+META_IDS_HDR_COUNT]
    jne .count_mismatch

    call identity_runtime_get_generation
    lea rdx, [rel g_meta_identity_buf]
    cmp rax, [rdx+META_IDS_HDR_GENERATION]
    jne .generation_mismatch

    mov rcx, [rsp+0x50]
    mov edx, META_TOTAL_BYTES
    mov r8, META_IDS_FNV_OFFSET
    call metadata_identity_fnv
    lea rdx, [rel g_meta_identity_buf]
    cmp rax, [rdx+META_IDS_HDR_DIGEST]
    jne .digest_mismatch

    mov dword [rsp+0x98], 0
.resolve_loop:
    mov ecx, [rsp+0x98]
    cmp ecx, [rdx+META_IDS_HDR_COUNT]
    jae .mapping_valid
    mov r11, [rdx + META_IDS_RECORDS + rcx*8]
    test r11, r11
    jz .no_id

    ; 重复 ID 单独识别；身份册也可能被测试夹具故意损坏。
    xor r10d, r10d
.dup_previous:
    cmp r10d, ecx
    jae .resolve
    cmp r11, [rdx + META_IDS_RECORDS + r10*8]
    je .duplicate
    inc r10d
    jmp .dup_previous

.resolve:
    mov rcx, r11
    lea rdx, [rsp+0xa0]
    call identity_runtime_resolve_id
    test eax, eax
    jnz .unresolved
    mov eax, [rsp+0xa0]
    cmp eax, MAX_TRACKS
    jae .out_of_range
    cmp eax, [rel g_track_count]
    jae .out_of_range

    ; 目标槽也必须尚未被另一 ID 占用，防止部分重映射或碰撞。
    xor r10d, r10d
.check_target:
    cmp r10d, [rsp+0x98]
    jae .target_unique
    lea r11, [rel g_meta_identity_targets]
    cmp eax, [r11+r10*4]
    je .duplicate
    inc r10d
    jmp .check_target
.target_unique:
    lea r11, [rel g_meta_identity_targets]
    mov ecx, [rsp+0x98]
    mov [r11+rcx*4], eax
    inc dword [rsp+0x98]
    lea rdx, [rel g_meta_identity_buf]
    jmp .resolve_loop

.mapping_valid:
    ; 先构造完整隔离像。以槽数作上界且目标互异，已验证它是当前槽的完整置换。
    mov dword [rsp+0x98], 0
.stage_loop:
    mov r10d, [rsp+0x98]
    cmp r10d, [rel g_track_count]
    jae .commit
    mov rax, r10
    imul rax, META_RECORD_BYTES
    mov rsi, [rsp+0x50]
    add rsi, META_HEADER_BYTES
    add rsi, rax
    lea r11, [rel g_meta_identity_targets]
    mov eax, [r11+r10*4]
    imul rax, META_RECORD_BYTES
    lea rdi, [rel g_meta_identity_records]
    add rdi, rax
    mov ecx, META_RECORD_BYTES / 8
    cld
    rep movsq
    inc dword [rsp+0x98]
    jmp .stage_loop
.commit:
    lea rsi, [rel g_meta_identity_records]
    mov rdi, [rsp+0x50]
    add rdi, META_HEADER_BYTES
    mov ecx, [rel g_track_count]
    imul ecx, ecx, META_RECORD_BYTES / 8
    cld
    rep movsq
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_APPLIED
    mov eax, 1
    jmp .done

.not_eligible:
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_UNUSED
    jmp .fallback
.count_mismatch:
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_COUNT
    jmp .fallback
.generation_mismatch:
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_GENERATION
    jmp .fallback
.digest_mismatch:
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_DIGEST
    jmp .fallback
.no_id:
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_NO_ID
    jmp .fallback
.duplicate:
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_DUPLICATE
    jmp .fallback
.out_of_range:
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_OUT_OF_RANGE
    jmp .fallback
.unresolved:
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_UNRESOLVED
    jmp .fallback
.open_failed:
    call [__imp_GetLastError]
    cmp eax, 2
    je .absent
    cmp eax, 3
    je .absent
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_IO
    jmp .fallback
.absent:
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_ABSENT
    jmp .fallback
.io_close:
    mov rcx, [rsp+0x68]
    call [__imp_CloseHandle]
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_IO
    jmp .fallback
.size_close:
    mov rcx, [rsp+0x68]
    call [__imp_CloseHandle]
.corrupt:
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_CORRUPT
    mov dword [rel g_meta_identity_save_blocked], 1
    jmp .fallback
.future:
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_FUTURE
    mov dword [rel g_meta_identity_save_blocked], 1
    jmp .fallback
.path_failed:
    mov dword [rel g_meta_identity_load_status], META_IDS_LOAD_PATH
.fallback:
    xor eax, eax
.done:
    ; 旧 DAT 完整时，缺册或仅关系失配可由派生侧存无提示重建；损坏、
    ; 未来版、读失败和路径失败均退出自动重建，仍由 load_status 报告。
    cmp dword [rsp+0x60], 0
    je .status_done
    mov edx, [rel g_meta_identity_load_status]
    cmp edx, META_IDS_LOAD_ABSENT
    je .recovery
    cmp edx, META_IDS_LOAD_GENERATION
    je .recovery
    cmp edx, META_IDS_LOAD_DIGEST
    je .recovery
    cmp edx, META_IDS_LOAD_NO_ID
    je .recovery
    cmp edx, META_IDS_LOAD_DUPLICATE
    je .recovery
    cmp edx, META_IDS_LOAD_OUT_OF_RANGE
    je .recovery
    cmp edx, META_IDS_LOAD_UNRESOLVED
    je .recovery
    cmp edx, META_IDS_LOAD_COUNT
    je .recovery
    jmp .status_done
.recovery:
    mov dword [rel g_meta_identity_recovery_pending], 1
.status_done:
    mov rsi, [rsp+0x80]
    mov rdi, [rsp+0x88]
    add rsp, 0xc8
    ret
