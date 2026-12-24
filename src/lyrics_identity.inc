; ============================================================
;  阶段8：歌词稳定归属侧存（lyrics_ids_v1.dat）
;
; 旧 lyrics.dat v3 不变；本侧存以“旧槽 -> uint64 稳定 ID”保存完整快照。
; 加载先在独立缓冲内按 ID 重建整个歌词域，全部记录唯一可解析才提交；
; 任一重复、缺失、越界、孤儿或代次/摘要失配都完整回退旧槽结果。
; ============================================================

%include "lyrics_identity_constants.inc"
%include "track_identity_constants.inc"

LYRICS_IDS_FNV_OFFSET equ 0xCBF29CE484222325
LYRICS_IDS_FNV_PRIME  equ 0x00000100000001B3

global lyrics_identity_build_path, lyrics_identity_load, lyrics_identity_save, lyrics_identity_flush
global lyrics_identity_set_checksum
global g_lyrics_identity_path, g_lyrics_identity_buf
global g_lyrics_identity_load_status, g_lyrics_identity_save_status
global g_lyrics_identity_save_blocked, g_lyrics_identity_binding_untrusted
global g_lyrics_identity_save_dirty, g_lyrics_identity_save_candidate
global g_lyrics_identity_save_pending_status, g_lyrics_identity_recovery_pending
global g_lyrics_identity_recovery_barrier

section .bss
alignb 8
g_lyrics_identity_path         resb MEDIA_PATH_CAPACITY_CHARS*2
g_lyrics_identity_buf          resb LYRICS_IDS_FILE_SIZE
g_lyrics_identity_remap_buf    resb LYRIC_TOTAL_BYTES
g_lyrics_identity_load_status  resd 1
g_lyrics_identity_save_status  resd 1
g_lyrics_identity_save_blocked resd 1
g_lyrics_identity_binding_untrusted resd 1
; 与 metadata 相同：候选镜像是已随旧 DAT 提交的快照，不表示新主文件格式。
g_lyrics_identity_save_dirty      resd 1
g_lyrics_identity_save_candidate  resd 1
g_lyrics_identity_save_pending_status resd 1
g_lyrics_identity_recovery_pending     resd 1
g_lyrics_identity_recovery_barrier     resd 1

section .data
s_lyrics_identity_magic:
    db 'MPLIDS01'
s_lyrics_identity_file:
    dw 'l','y','r','i','c','s','_','i','d','s','_','v','1','.','d','a','t',0

section .text

; 返回 1 表示已由应用目录构成 lyrics_ids_v1.dat 完整路径。
lyrics_identity_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_lyrics_identity_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_lyrics_identity_path]
    lea rdx, [rel s_lyrics_identity_file]
    call path_append
    test eax, eax
    jz .fail
    mov eax, 1
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

; rcx=数据，edx=字节数，r8=初值；rax=FNV-1a 64 续接结果。
lyrics_identity_fnv:
    mov rax, r8
    mov r9, LYRICS_IDS_FNV_PRIME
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

; 为固定侧存重新计算整体校验；校验覆盖头前 40 字节与全部 256 条记录。
lyrics_identity_set_checksum:
    sub rsp, 0x28
    lea rcx, [rel g_lyrics_identity_buf]
    mov edx, LYRICS_IDS_CHECKSUM_SIZE
    mov r8, LYRICS_IDS_FNV_OFFSET
    call lyrics_identity_fnv
    mov r8, rax
    lea rcx, [rel g_lyrics_identity_buf + LYRICS_IDS_RECORDS]
    mov edx, LYRICS_IDS_RECORDS_SIZE
    call lyrics_identity_fnv
    lea rdx, [rel g_lyrics_identity_buf]
    mov [rdx+LYRICS_IDS_HDR_CHECKSUM], rax
    add rsp, 0x28
    ret

; rcx=本次完整旧歌词域，edx=精确字节数；仅在旧 lyrics.dat 已写成功后调用。
; EAX=1 表示同代完整绑定已写；不活动屏障或侧存错误返回 0，但旧 DAT 成功不回滚。
lyrics_identity_save:
    push rdi
    push rsi
    sub rsp, 0x88
    mov [rsp+0x70], rcx
    mov [rsp+0x78], edx
    mov dword [rel g_lyrics_identity_save_status], LYRICS_IDS_SAVE_UNUSED
    mov dword [rel g_lyrics_identity_save_candidate], 0
    mov dword [rel g_lyrics_identity_recovery_pending], 0

    cmp dword [rel g_lyrics_identity_save_blocked], 0
    je .check_input
    mov dword [rel g_lyrics_identity_save_status], LYRICS_IDS_SAVE_BLOCKED
    mov dword [rel g_lyrics_identity_save_dirty], 1
    jmp .fail
.check_input:
    test rcx, rcx
    jz .invalid
    cmp edx, LYRIC_TOTAL_BYTES
    jne .invalid
    cmp dword [rcx], 0x4352594C
    jne .invalid
    cmp dword [rcx+4], 3
    jne .invalid

    mov eax, [rel g_track_count]
    cmp eax, MAX_TRACKS
    ja .invalid
    mov [rsp+0x64], eax              ; 当前应完整绑定的槽数

    call identity_runtime_get_generation
    test rax, rax
    jz .generation
    mov [rsp+0x50], rax

    lea rdi, [rel g_lyrics_identity_buf]
    xor eax, eax
    mov ecx, LYRICS_IDS_FILE_SIZE / 8
    cld
    rep stosq
    lea rdi, [rel g_lyrics_identity_buf]
    mov rax, [rel s_lyrics_identity_magic]
    mov [rdi+LYRICS_IDS_HDR_MAGIC], rax
    mov dword [rdi+LYRICS_IDS_HDR_VERSION], LYRICS_IDS_VERSION
    mov dword [rdi+LYRICS_IDS_HDR_SIZE], LYRICS_IDS_HEADER_SIZE
    mov rax, [rsp+0x50]
    mov [rdi+LYRICS_IDS_HDR_GENERATION], rax

    mov rcx, [rsp+0x70]
    mov edx, LYRIC_TOTAL_BYTES
    mov r8, LYRICS_IDS_FNV_OFFSET
    call lyrics_identity_fnv
    lea rdi, [rel g_lyrics_identity_buf]
    mov [rdi+LYRICS_IDS_HDR_DIGEST], rax

    ; 回退后的旧槽载荷无法证明属于当前槽 ID。此时只写不活动屏障；
    ; 调用者改动仍正常保存到旧 DAT，但不会伪造稳定绑定。
    cmp dword [rel g_lyrics_identity_binding_untrusted], 0
    jne .barrier
    cmp dword [rel g_lyrics_identity_recovery_barrier], 0
    jne .barrier

    ; 只有当前媒体库每个槽都取得唯一活动 ID，才形成可采用的完整快照。
    mov dword [rsp+0x5C], 0          ; 槽号
.slot_loop:
    mov ecx, [rsp+0x5C]
    cmp ecx, [rsp+0x64]
    jae .active_shape
    lea rdx, [rsp+0x68]
    call identity_runtime_get_track_id
    test eax, eax
    jnz .barrier
    mov rax, [rsp+0x68]
    test rax, rax
    jz .barrier

    xor r10d, r10d
.duplicate_loop:
    cmp r10d, [rsp+0x5C]
    jae .store_id
    lea rdi, [rel g_lyrics_identity_buf + LYRICS_IDS_RECORDS]
    cmp [rdi+r10*8], rax
    je .barrier
    inc r10d
    jmp .duplicate_loop
.store_id:
    mov ecx, [rsp+0x5C]
    lea rdi, [rel g_lyrics_identity_buf + LYRICS_IDS_RECORDS]
    mov [rdi+rcx*8], rax
    inc dword [rsp+0x5C]
    jmp .slot_loop

.active_shape:
    cmp dword [rsp+0x64], 0
    je .barrier
    ; 当前库之外仍有旧载荷时无法判定它是否属于被删曲目；写不活动屏障，
    ; 避免把仍有效的槽映射误当成“整份旧歌词均已覆盖”。
    mov r10d, [rsp+0x64]
.orphan_save_slot:
    cmp r10d, MAX_TRACKS
    jae .orphan_save_checked
    mov eax, r10d
    imul rax, rax, LYRIC_RAW_BYTES
    mov rsi, [rsp+0x70]
    lea rsi, [rsi+rax+16]
    xor r11d, r11d
    xor ecx, ecx
.orphan_save_scan:
    cmp ecx, LYRIC_RAW_BYTES / 8
    jae .orphan_save_scan_done
    mov rax, [rsi+rcx*8]
    or r11, rax
    inc ecx
    jmp .orphan_save_scan
.orphan_save_scan_done:
    test r11, r11
    jnz .barrier
    inc r10d
    jmp .orphan_save_slot
.orphan_save_checked:
    lea rdi, [rel g_lyrics_identity_buf]
    mov eax, [rsp+0x64]
    mov [rdi+LYRICS_IDS_HDR_COUNT], eax
    mov dword [rdi+LYRICS_IDS_HDR_FLAGS], LYRICS_IDS_FLAG_COMPLETE
    mov dword [rsp+0x60], 1
    jmp .write_side

.barrier:
    ; 缺 ID、重复 ID 或墓碑后无活动槽时写同摘要空屏障，明确作废旧绑定。
    lea rdi, [rel g_lyrics_identity_buf + LYRICS_IDS_RECORDS]
    xor eax, eax
    mov ecx, LYRICS_IDS_CAPACITY
    cld
    rep stosq
    lea rdi, [rel g_lyrics_identity_buf]
    mov dword [rdi+LYRICS_IDS_HDR_COUNT], 0
    mov dword [rdi+LYRICS_IDS_HDR_FLAGS], 0
    mov dword [rsp+0x60], 0
    ; 若歌词域本身非空，本次屏障落地后当前内存仍不可升级为稳定快照。
    mov rsi, [rsp+0x70]
    xor r11d, r11d
    xor ecx, ecx
.barrier_payload_scan:
    cmp ecx, (LYRIC_TOTAL_BYTES-16)/8
    jae .barrier_payload_done
    mov rax, [rsi+rcx*8+16]
    or r11, rax
    inc ecx
    jmp .barrier_payload_scan
.barrier_payload_done:
    test r11, r11
    jz .write_side
    mov dword [rel g_lyrics_identity_binding_untrusted], 1

.write_side:
    mov eax, LYRICS_IDS_SAVE_BARRIER
    cmp dword [rsp+0x60], 0
    je .pending_status_ready
    mov eax, LYRICS_IDS_SAVE_ACTIVE
.pending_status_ready:
    mov [rel g_lyrics_identity_save_pending_status], eax
    call lyrics_identity_set_checksum
    call lyrics_identity_build_path
    test eax, eax
    jz .io
    lea rcx, [rel g_lyrics_identity_path]
    lea rdx, [rel g_lyrics_identity_buf]
    mov r8d, LYRICS_IDS_FILE_SIZE
    call write_file_atomic
    test eax, eax
    jz .io
    mov dword [rel g_lyrics_identity_save_dirty], 0
    mov dword [rel g_lyrics_identity_save_candidate], 0
    cmp dword [rsp+0x60], 0
    je .barrier_saved
    mov dword [rel g_lyrics_identity_save_status], LYRICS_IDS_SAVE_ACTIVE
    mov eax, 1
    jmp .done
.barrier_saved:
    mov dword [rel g_lyrics_identity_save_status], LYRICS_IDS_SAVE_BARRIER
    xor eax, eax
    jmp .done
.invalid:
    mov dword [rel g_lyrics_identity_save_status], LYRICS_IDS_SAVE_INVALID
    mov dword [rel g_lyrics_identity_save_dirty], 1
    jmp .fail
.generation:
    mov dword [rel g_lyrics_identity_save_status], LYRICS_IDS_SAVE_GENERATION
    mov dword [rel g_lyrics_identity_save_dirty], 1
    jmp .fail
.io:
    mov dword [rel g_lyrics_identity_save_status], LYRICS_IDS_SAVE_IO
    mov dword [rel g_lyrics_identity_save_dirty], 1
    mov dword [rel g_lyrics_identity_save_candidate], 1
.fail:
    xor eax, eax
.done:
    add rsp, 0x88
    pop rsi
    pop rdi
    ret

; 重放失败时保留的精确候选；冷启动失配则从已提交旧歌词域重建。
lyrics_identity_flush:
    sub rsp, 0x38
    cmp dword [rel g_lyrics_identity_save_dirty], 0
    jne .retry
    cmp dword [rel g_lyrics_identity_recovery_pending], 0
    je .clean
    mov dword [rel g_lyrics_identity_recovery_pending], 0
    mov dword [rel g_lyrics_identity_recovery_barrier], 1
    lea rcx, [rel g_lyrics_buf]
    mov edx, LYRIC_TOTAL_BYTES
    call lyrics_identity_save
    mov dword [rel g_lyrics_identity_recovery_barrier], 0
    cmp dword [rel g_lyrics_identity_save_dirty], 0
    je .clean
    xor eax, eax
    jmp .done
.retry:
    cmp dword [rel g_lyrics_identity_save_candidate], 0
    je .fail
    call lyrics_identity_build_path
    test eax, eax
    jz .io
    lea rcx, [rel g_lyrics_identity_path]
    lea rdx, [rel g_lyrics_identity_buf]
    mov r8d, LYRICS_IDS_FILE_SIZE
    call write_file_atomic
    test eax, eax
    jz .io
    mov dword [rel g_lyrics_identity_save_dirty], 0
    mov dword [rel g_lyrics_identity_save_candidate], 0
    mov eax, [rel g_lyrics_identity_save_pending_status]
    mov [rel g_lyrics_identity_save_status], eax
    mov eax, 1
    jmp .done
.io:
    mov dword [rel g_lyrics_identity_save_status], LYRICS_IDS_SAVE_IO
    mov dword [rel g_lyrics_identity_save_dirty], 1
.fail:
    xor eax, eax
    jmp .done
.clean:
    mov eax, 1
.done:
    add rsp, 0x38
    ret

; rcx=本次解析出的完整内存域，edx=域字节数，r8d=磁盘上是否精确 v3。
; 返回 1 表示整域已按稳定 ID 重排；任何失败都保持 rcx 原内容不动。
lyrics_identity_load:
    push rdi
    push rsi
    sub rsp, 0xD8
    mov [rsp+0x70], rcx
    mov [rsp+0x78], edx
    mov [rsp+0x7C], r8d
    mov dword [rel g_lyrics_identity_load_status], LYRICS_IDS_LOAD_UNUSED
    mov dword [rel g_lyrics_identity_save_blocked], 0
    mov dword [rel g_lyrics_identity_binding_untrusted], 0
    mov dword [rel g_lyrics_identity_save_dirty], 0
    mov dword [rel g_lyrics_identity_save_candidate], 0
    mov dword [rel g_lyrics_identity_recovery_pending], 0
    mov dword [rel g_lyrics_identity_recovery_barrier], 0

    call lyrics_identity_build_path
    test eax, eax
    jz .path_fail
    lea rcx, [rel g_lyrics_identity_path]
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
    mov [rsp+0x80], rax

    mov qword [rsp+0x88], 0
    mov rcx, rax
    lea rdx, [rsp+0x88]
    call [__imp_GetFileSize]
    cmp eax, -1
    je .io_close
    cmp dword [rsp+0x8C], 0
    jne .corrupt_close
    cmp eax, LYRICS_IDS_FILE_SIZE
    jne .corrupt_close

    mov dword [rsp+0x98], 0
    mov rcx, [rsp+0x80]
    lea rdx, [rel g_lyrics_identity_buf]
    mov r8d, LYRICS_IDS_FILE_SIZE
    lea r9, [rsp+0x98]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .io_close
    mov rcx, [rsp+0x80]
    call [__imp_CloseHandle]
    mov qword [rsp+0x80], 0
    cmp dword [rsp+0x98], LYRICS_IDS_FILE_SIZE
    jne .corrupt

    lea rdx, [rel g_lyrics_identity_buf]
    mov rax, [rel s_lyrics_identity_magic]
    cmp [rdx+LYRICS_IDS_HDR_MAGIC], rax
    jne .corrupt
    mov eax, [rdx+LYRICS_IDS_HDR_VERSION]
    cmp eax, LYRICS_IDS_VERSION
    ja .future
    jne .corrupt
    cmp dword [rdx+LYRICS_IDS_HDR_SIZE], LYRICS_IDS_HEADER_SIZE
    jne .corrupt
    mov ecx, [rdx+LYRICS_IDS_HDR_FLAGS]
    test ecx, ecx
    jz .shape_ok
    cmp ecx, LYRICS_IDS_FLAG_COMPLETE
    jne .corrupt
.shape_ok:
    cmp dword [rdx+LYRICS_IDS_HDR_COUNT], MAX_TRACKS
    ja .corrupt

    lea rcx, [rel g_lyrics_identity_buf]
    mov edx, LYRICS_IDS_CHECKSUM_SIZE
    mov r8, LYRICS_IDS_FNV_OFFSET
    call lyrics_identity_fnv
    mov r8, rax
    lea rcx, [rel g_lyrics_identity_buf + LYRICS_IDS_RECORDS]
    mov edx, LYRICS_IDS_RECORDS_SIZE
    call lyrics_identity_fnv
    lea rdx, [rel g_lyrics_identity_buf]
    cmp rax, [rdx+LYRICS_IDS_HDR_CHECKSUM]
    jne .corrupt

    ; 即使本轮旧歌词不可配对，也已完成损坏/未来版检查，防止随后覆盖未知格式。
    cmp dword [rsp+0x7C], 0
    je .unused
    mov rcx, [rsp+0x70]
    test rcx, rcx
    jz .unused
    cmp dword [rsp+0x78], LYRIC_TOTAL_BYTES
    jne .unused
    cmp dword [rcx], 0x4352594C
    jne .unused
    cmp dword [rcx+4], 3
    jne .unused

    call identity_runtime_get_generation
    lea rdx, [rel g_lyrics_identity_buf]
    test rax, rax
    jz .generation
    cmp rax, [rdx+LYRICS_IDS_HDR_GENERATION]
    jne .generation

    mov rcx, [rsp+0x70]
    mov edx, LYRIC_TOTAL_BYTES
    mov r8, LYRICS_IDS_FNV_OFFSET
    call lyrics_identity_fnv
    lea rdx, [rel g_lyrics_identity_buf]
    cmp rax, [rdx+LYRICS_IDS_HDR_DIGEST]
    jne .digest

    cmp dword [rdx+LYRICS_IDS_HDR_FLAGS], 0
    je .inactive

    ; 先做纯内存结构检查：计数等于非零记录数，且所有 ID 无重复。
    mov dword [rsp+0x9C], 0          ; observed count
    mov dword [rsp+0xA0], 0          ; record index
.check_count_loop:
    mov ecx, [rsp+0xA0]
    cmp ecx, LYRICS_IDS_CAPACITY
    jae .check_count_done
    lea rdx, [rel g_lyrics_identity_buf + LYRICS_IDS_RECORDS]
    mov rax, [rdx+rcx*8]
    test rax, rax
    jz .check_count_next
    inc dword [rsp+0x9C]
    xor r10d, r10d
.check_dup_inner:
    cmp r10d, ecx
    jae .check_count_next
    cmp [rdx+r10*8], rax
    je .duplicate
    inc r10d
    jmp .check_dup_inner
.check_count_next:
    inc dword [rsp+0xA0]
    jmp .check_count_loop
.check_count_done:
    lea rdx, [rel g_lyrics_identity_buf]
    mov eax, [rsp+0x9C]
    cmp eax, [rdx+LYRICS_IDS_HDR_COUNT]
    jne .count
    cmp eax, [rel g_track_count]
    jne .count

    ; 临时域整体清零并写规范 v3 头；此后所有拷贝都只进入临时域。
    lea rdi, [rel g_lyrics_identity_remap_buf]
    xor eax, eax
    mov ecx, LYRIC_TOTAL_BYTES / 8
    cld
    rep stosq
    lea rdi, [rel g_lyrics_identity_remap_buf]
    mov dword [rdi], 0x4352594C
    mov dword [rdi+4], 3

    mov dword [rsp+0xA0], 0          ; source slot
.map_loop:
    mov ecx, [rsp+0xA0]
    cmp ecx, LYRICS_IDS_CAPACITY
    jae .check_orphans
    lea rdx, [rel g_lyrics_identity_buf + LYRICS_IDS_RECORDS]
    mov rax, [rdx+rcx*8]
    test rax, rax
    jz .map_next
    mov [rsp+0xA8], rax
    mov rcx, rax
    lea rdx, [rsp+0xB0]
    call identity_runtime_resolve_id
    test eax, eax
    jnz .unresolved
    mov eax, [rsp+0xB0]
    cmp eax, MAX_TRACKS
    jae .unresolved
    cmp eax, [rel g_track_count]
    jae .unresolved

    mov ecx, [rsp+0xA0]
    imul rcx, rcx, LYRIC_RAW_BYTES
    mov rsi, [rsp+0x70]
    lea rsi, [rsi+rcx+16]
    mov eax, [rsp+0xB0]
    imul rax, rax, LYRIC_RAW_BYTES
    lea rdi, [rel g_lyrics_identity_remap_buf]
    lea rdi, [rdi+rax+16]
    mov ecx, LYRIC_RAW_BYTES / 8
    cld
    rep movsq
.map_next:
    inc dword [rsp+0xA0]
    jmp .map_loop

    ; 无记录的源槽若仍有任一非零字节，说明无法无损保留孤儿载荷，整域回退。
.check_orphans:
    mov dword [rsp+0xA0], 0
.orphan_slot:
    mov ecx, [rsp+0xA0]
    cmp ecx, LYRICS_IDS_CAPACITY
    jae .commit
    lea rdx, [rel g_lyrics_identity_buf + LYRICS_IDS_RECORDS]
    cmp qword [rdx+rcx*8], 0
    jne .orphan_next
    imul rcx, rcx, LYRIC_RAW_BYTES
    mov rsi, [rsp+0x70]
    lea rsi, [rsi+rcx+16]
    xor r10d, r10d
    xor ecx, ecx
.orphan_scan:
    cmp ecx, LYRIC_RAW_BYTES / 8
    jae .orphan_scan_done
    mov rax, [rsi+rcx*8]
    or r10, rax
    inc ecx
    jmp .orphan_scan
.orphan_scan_done:
    test r10, r10
    jnz .orphan
.orphan_next:
    inc dword [rsp+0xA0]
    jmp .orphan_slot

.commit:
    lea rsi, [rel g_lyrics_identity_remap_buf]
    mov rdi, [rsp+0x70]
    mov ecx, LYRIC_TOTAL_BYTES / 8
    cld
    rep movsq
    mov dword [rel g_lyrics_identity_load_status], LYRICS_IDS_LOAD_APPLIED
    mov eax, 1
    jmp .done

.open_failed:
    call [__imp_GetLastError]
    cmp eax, 2
    je .absent
    cmp eax, 3
    je .absent
    mov dword [rel g_lyrics_identity_load_status], LYRICS_IDS_LOAD_IO
    jmp .mark_untrusted
.io_close:
    mov rcx, [rsp+0x80]
    call [__imp_CloseHandle]
    mov dword [rel g_lyrics_identity_load_status], LYRICS_IDS_LOAD_IO
    jmp .mark_untrusted
.corrupt_close:
    mov rcx, [rsp+0x80]
    call [__imp_CloseHandle]
.corrupt:
    mov dword [rel g_lyrics_identity_load_status], LYRICS_IDS_LOAD_CORRUPT
    mov dword [rel g_lyrics_identity_save_blocked], 1
    jmp .mark_untrusted
.future:
    mov dword [rel g_lyrics_identity_load_status], LYRICS_IDS_LOAD_FUTURE
    mov dword [rel g_lyrics_identity_save_blocked], 1
    jmp .mark_untrusted
.generation:
    mov dword [rel g_lyrics_identity_load_status], LYRICS_IDS_LOAD_GENERATION
    jmp .mark_untrusted
.digest:
    mov dword [rel g_lyrics_identity_load_status], LYRICS_IDS_LOAD_DIGEST
    jmp .mark_untrusted
.duplicate:
    mov dword [rel g_lyrics_identity_load_status], LYRICS_IDS_LOAD_DUPLICATE
    jmp .mark_untrusted
.count:
    mov dword [rel g_lyrics_identity_load_status], LYRICS_IDS_LOAD_COUNT
    jmp .mark_untrusted
.unresolved:
    mov dword [rel g_lyrics_identity_load_status], LYRICS_IDS_LOAD_UNRESOLVED
    jmp .mark_untrusted
.orphan:
    mov dword [rel g_lyrics_identity_load_status], LYRICS_IDS_LOAD_ORPHAN
    jmp .mark_untrusted
.inactive:
    mov dword [rel g_lyrics_identity_load_status], LYRICS_IDS_LOAD_INACTIVE
    ; 空屏障且歌词域全零是清库后的干净基线；非空则仍可能是旧槽载荷。
    mov rcx, [rsp+0x70]
    test rcx, rcx
    jz .inactive_untrusted
    cmp dword [rsp+0x78], LYRIC_TOTAL_BYTES
    jne .inactive_untrusted
    xor r10d, r10d
    xor ecx, ecx
.inactive_scan:
    cmp ecx, (LYRIC_TOTAL_BYTES-16)/8
    jae .inactive_scan_done
    mov rdx, [rsp+0x70]
    mov rax, [rdx+rcx*8+16]
    or r10, rax
    inc ecx
    jmp .inactive_scan
.inactive_scan_done:
    test r10, r10
    jz .fallback
.inactive_untrusted:
    mov dword [rel g_lyrics_identity_binding_untrusted], 1
    jmp .fallback
.unused:
    mov dword [rel g_lyrics_identity_load_status], LYRICS_IDS_LOAD_UNUSED
    mov dword [rel g_lyrics_identity_binding_untrusted], 1
    jmp .fallback
.absent:
    mov dword [rel g_lyrics_identity_load_status], LYRICS_IDS_LOAD_ABSENT
    jmp .fallback
.path_fail:
    mov dword [rel g_lyrics_identity_load_status], LYRICS_IDS_LOAD_PATH
    mov dword [rel g_lyrics_identity_binding_untrusted], 1
    jmp .fallback
.mark_untrusted:
    mov dword [rel g_lyrics_identity_binding_untrusted], 1
.fallback:
    xor eax, eax
.done:
    cmp dword [rsp+0x7C], 0
    je .status_done
    mov edx, [rel g_lyrics_identity_load_status]
    cmp edx, LYRICS_IDS_LOAD_ABSENT
    je .recovery
    cmp edx, LYRICS_IDS_LOAD_GENERATION
    je .recovery
    cmp edx, LYRICS_IDS_LOAD_DIGEST
    je .recovery
    cmp edx, LYRICS_IDS_LOAD_DUPLICATE
    je .recovery
    cmp edx, LYRICS_IDS_LOAD_COUNT
    je .recovery
    cmp edx, LYRICS_IDS_LOAD_UNRESOLVED
    je .recovery
    cmp edx, LYRICS_IDS_LOAD_ORPHAN
    je .recovery
    jmp .status_done
.recovery:
    mov dword [rel g_lyrics_identity_recovery_pending], 1
.status_done:
    add rsp, 0xD8
    pop rsi
    pop rdi
    ret
