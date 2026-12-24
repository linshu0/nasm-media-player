; ============================================================
;  阶段5：上次播放曲目稳定引用侧存（settings_ids_v1.dat）
;
; 旧 settings.dat 仍为 v9 / 668 字节。侧存固定 56 字节：magic、版本、
; generation、旧设置完整字节 FNV-64、last_track ID、状态、保留和整体校验。
; 它只补充偏移 52 的上次曲目槽；last_pos 与其余字段始终由旧文件承载。
; ============================================================

%include "settings_identity_constants.inc"
%include "track_identity_constants.inc"

SETTINGS_IDS_FNV_OFFSET equ 0xCBF29CE484222325
SETTINGS_IDS_FNV_PRIME  equ 0x00000100000001B3

global settings_identity_build_path, settings_identity_load
global settings_identity_save, settings_identity_flush, settings_identity_apply_pending
global settings_identity_discard_pending, settings_identity_set_checksum
global g_settings_identity_path, g_settings_identity_buf
global g_settings_identity_load_status, g_settings_identity_save_status
global g_settings_identity_save_blocked
global g_settings_identity_save_dirty, g_settings_identity_save_candidate
global g_settings_identity_save_pending_status, g_settings_identity_recovery_pending
global g_settings_identity_recovery_barrier

section .bss
alignb 8
g_settings_identity_path        resb MEDIA_PATH_CAPACITY_CHARS*2
g_settings_identity_buf         resb SETTINGS_IDS_HEADER_SIZE
g_settings_identity_load_status resd 1
g_settings_identity_save_status resd 1
g_settings_identity_save_blocked resd 1
g_settings_identity_save_dirty      resd 1
g_settings_identity_save_candidate  resd 1
g_settings_identity_save_pending_status resd 1
g_settings_identity_recovery_pending     resd 1
g_settings_identity_recovery_barrier     resd 1
g_settings_identity_pending      resd 1
g_settings_identity_pending_gen  resq 1
g_settings_identity_pending_id   resq 1
g_settings_identity_pending_slot resd 1
g_settings_identity_pending_pos  resd 1

section .data
s_settings_identity_magic:
    db 'MPSIDS01'
s_settings_identity_file:
    dw 's','e','t','t','i','n','g','s','_','i','d','s','_','v','1','.','d','a','t',0

section .text

; 返回 1 表示已由应用目录构成 settings_ids_v1.dat 完整路径。
settings_identity_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_settings_identity_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_settings_identity_path]
    lea rdx, [rel s_settings_identity_file]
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
settings_identity_fnv:
    mov rax, r8
    mov r9, SETTINGS_IDS_FNV_PRIME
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

; 为固定头部写入整体校验；校验值自身不参与计算。
settings_identity_set_checksum:
    sub rsp, 0x28
    lea rcx, [rel g_settings_identity_buf]
    mov edx, SETTINGS_IDS_CHECKSUM_SIZE
    mov r8, SETTINGS_IDS_FNV_OFFSET
    call settings_identity_fnv
    lea rdx, [rel g_settings_identity_buf]
    mov [rdx+SETTINGS_IDS_HDR_CHECKSUM], rax
    add rsp, 0x28
    ret

settings_identity_discard_pending:
    mov dword [rel g_settings_identity_pending], 0
    ret

; rcx=完整旧 settings.dat v9 字节，edx=精确字节数。
; 旧文件已成功原子写入后调用。活动 ID 可解析时为同代提交写侧存；
; 槽号无可解析 ID 时会写同摘要的不活动屏障，明确表示不得错绑。
; EAX=1 仅表示已写出活动绑定；普通设置保存成功不依赖本返回值。
settings_identity_save:
    sub rsp, 0x48
    mov [rsp+0x20], rcx
    mov [rsp+0x28], edx
    mov dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_UNUSED
    mov dword [rel g_settings_identity_save_candidate], 0
    mov dword [rel g_settings_identity_recovery_pending], 0
    cmp dword [rel g_settings_identity_save_blocked], 0
    je .check_input
    mov dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_BLOCKED
    mov dword [rel g_settings_identity_save_dirty], 1
    jmp .fail
.check_input:
    test rcx, rcx
    jz .invalid
    cmp edx, 668
    jne .invalid
    cmp dword [rcx], 0x54544553
    jne .invalid
    cmp dword [rcx+4], 9
    jne .invalid

    lea rdi, [rel g_settings_identity_buf]
    xor eax, eax
    mov ecx, SETTINGS_IDS_HEADER_SIZE / 8
    cld
    rep stosq
    lea rdi, [rel g_settings_identity_buf]
    mov rax, [rel s_settings_identity_magic]
    mov [rdi+SETTINGS_IDS_HDR_MAGIC], rax
    mov dword [rdi+SETTINGS_IDS_HDR_VERSION], SETTINGS_IDS_VERSION
    mov dword [rdi+SETTINGS_IDS_HDR_SIZE], SETTINGS_IDS_HEADER_SIZE

    call identity_runtime_get_generation
    test rax, rax
    jz .generation
    lea rdi, [rel g_settings_identity_buf]
    mov [rdi+SETTINGS_IDS_HDR_GENERATION], rax

    mov rcx, [rsp+0x20]
    mov edx, 668
    mov r8, SETTINGS_IDS_FNV_OFFSET
    call settings_identity_fnv
    lea rdi, [rel g_settings_identity_buf]
    mov [rdi+SETTINGS_IDS_HDR_DIGEST], rax

    ; 先假定不活动；只有旧设置槽确属当前媒体库且身份册能给出非零 ID 才升级。
    mov dword [rsp+0x34], 0
    cmp dword [rel g_settings_identity_recovery_barrier], 0
    jne .checksum
    mov rax, [rsp+0x20]
    mov ecx, [rax+52]
    mov [rsp+0x38], ecx
    cmp ecx, MAX_TRACKS
    jae .checksum
    cmp ecx, [rel g_track_count]
    jae .checksum
    lea rdx, [rsp+0x30]
    call identity_runtime_get_track_id
    test eax, eax
    jnz .checksum
    mov rax, [rsp+0x30]
    test rax, rax
    jz .checksum
    lea rdi, [rel g_settings_identity_buf]
    mov [rdi+SETTINGS_IDS_HDR_TRACK_ID], rax
    mov dword [rdi+SETTINGS_IDS_HDR_FLAGS], SETTINGS_IDS_FLAG_ACTIVE
    mov dword [rsp+0x34], 1

.checksum:
    mov eax, SETTINGS_IDS_SAVE_NO_ID
    cmp dword [rsp+0x34], 0
    je .pending_status_ready
    mov eax, SETTINGS_IDS_SAVE_ACTIVE
.pending_status_ready:
    mov [rel g_settings_identity_save_pending_status], eax
    call settings_identity_set_checksum
    call settings_identity_build_path
    test eax, eax
    jz .io
    lea rcx, [rel g_settings_identity_path]
    lea rdx, [rel g_settings_identity_buf]
    mov r8d, SETTINGS_IDS_HEADER_SIZE
    call write_file_atomic
    test eax, eax
    jz .io
    mov dword [rel g_settings_identity_save_dirty], 0
    mov dword [rel g_settings_identity_save_candidate], 0
    cmp dword [rsp+0x34], 0
    je .inactive_written
    mov dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_ACTIVE
    mov eax, 1
    jmp .done
.inactive_written:
    ; 不活动屏障已经取代同摘要的旧绑定；普通设置保存仍按成功返回。
    mov dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_NO_ID
    xor eax, eax
    jmp .done
.invalid:
    mov dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_INVALID
    mov dword [rel g_settings_identity_save_dirty], 1
    jmp .fail
.generation:
    mov dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_GENERATION
    mov dword [rel g_settings_identity_save_dirty], 1
    jmp .fail
.io:
    mov dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_IO
    mov dword [rel g_settings_identity_save_dirty], 1
    mov dword [rel g_settings_identity_save_candidate], 1
.fail:
    xor eax, eax
.done:
    add rsp, 0x48
    ret

; 重放失败时保留的精确候选；冷启动失配则从已提交旧设置域重建。
settings_identity_flush:
    sub rsp, 0x38
    cmp dword [rel g_settings_identity_save_dirty], 0
    jne .retry
    cmp dword [rel g_settings_identity_recovery_pending], 0
    je .clean
    mov dword [rel g_settings_identity_recovery_pending], 0
    mov dword [rel g_settings_identity_recovery_barrier], 1
    lea rcx, [rel g_settings_buf]
    mov edx, 668
    call settings_identity_save
    mov dword [rel g_settings_identity_recovery_barrier], 0
    cmp dword [rel g_settings_identity_save_dirty], 0
    je .clean
    xor eax, eax
    jmp .done
.retry:
    cmp dword [rel g_settings_identity_save_candidate], 0
    je .fail
    call settings_identity_build_path
    test eax, eax
    jz .io
    lea rcx, [rel g_settings_identity_path]
    lea rdx, [rel g_settings_identity_buf]
    mov r8d, SETTINGS_IDS_HEADER_SIZE
    call write_file_atomic
    test eax, eax
    jz .io
    mov dword [rel g_settings_identity_save_dirty], 0
    mov dword [rel g_settings_identity_save_candidate], 0
    mov eax, [rel g_settings_identity_save_pending_status]
    mov [rel g_settings_identity_save_status], eax
    mov eax, 1
    jmp .done
.io:
    mov dword [rel g_settings_identity_save_status], SETTINGS_IDS_SAVE_IO
    mov dword [rel g_settings_identity_save_dirty], 1
.fail:
    xor eax, eax
    jmp .done
.clean:
    mov eax, 1
.done:
    add rsp, 0x38
    ret

; rcx=本次完整读取的旧设置缓冲，edx=实际字节数，r8d=是否 v9/668 完整旧设置。
; 读取失败、旧格式/侧存无效均返回 0，旧槽号结果保持不动。
settings_identity_load:
    sub rsp, 0xa8
    mov [rsp+0x78], rcx
    mov [rsp+0x80], edx
    mov [rsp+0x84], r8d
    mov dword [rel g_settings_identity_load_status], SETTINGS_IDS_LOAD_UNUSED
    mov dword [rel g_settings_identity_save_blocked], 0
    mov dword [rel g_settings_identity_pending], 0
    mov dword [rel g_settings_identity_save_dirty], 0
    mov dword [rel g_settings_identity_save_candidate], 0
    mov dword [rel g_settings_identity_recovery_pending], 0
    mov dword [rel g_settings_identity_recovery_barrier], 0
    call settings_identity_build_path
    test eax, eax
    jz .path_fail

    lea rcx, [rel g_settings_identity_path]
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
    mov [rsp+0x40], rax

    mov rcx, rax
    lea rdx, [rsp+0x58]
    call [__imp_GetFileSize]
    cmp eax, -1
    je .io_close
    cmp dword [rsp+0x58], 0
    jne .size_bad_close
    cmp eax, SETTINGS_IDS_HEADER_SIZE
    jne .size_bad_close
    mov [rsp+0x50], rax

    mov dword [rsp+0x60], 0
    mov rcx, [rsp+0x40]
    lea rdx, [rel g_settings_identity_buf]
    mov r8d, SETTINGS_IDS_HEADER_SIZE
    lea r9, [rsp+0x60]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .io_close
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    mov qword [rsp+0x40], 0
    cmp dword [rsp+0x60], SETTINGS_IDS_HEADER_SIZE
    jne .corrupt

    lea rdx, [rel g_settings_identity_buf]
    mov rax, [rel s_settings_identity_magic]
    cmp [rdx+SETTINGS_IDS_HDR_MAGIC], rax
    jne .corrupt
    mov eax, [rdx+SETTINGS_IDS_HDR_VERSION]
    cmp eax, SETTINGS_IDS_VERSION
    ja .future
    jne .corrupt
    cmp dword [rdx+SETTINGS_IDS_HDR_SIZE], SETTINGS_IDS_HEADER_SIZE
    jne .corrupt
    cmp dword [rdx+SETTINGS_IDS_HDR_RESERVED], 0
    jne .corrupt

    mov ecx, [rdx+SETTINGS_IDS_HDR_FLAGS]
    cmp ecx, 0
    je .inactive_shape
    cmp ecx, SETTINGS_IDS_FLAG_ACTIVE
    jne .corrupt
    cmp qword [rdx+SETTINGS_IDS_HDR_TRACK_ID], 0
    je .corrupt
    jmp .checksum
.inactive_shape:
    cmp qword [rdx+SETTINGS_IDS_HDR_TRACK_ID], 0
    jne .corrupt

.checksum:
    lea rcx, [rel g_settings_identity_buf]
    mov edx, SETTINGS_IDS_CHECKSUM_SIZE
    mov r8, SETTINGS_IDS_FNV_OFFSET
    call settings_identity_fnv
    lea rdx, [rel g_settings_identity_buf]
    cmp rax, [rdx+SETTINGS_IDS_HDR_CHECKSUM]
    jne .corrupt
    ; 即使旧设置本身缺失或不是可配对的 v9/668，仍先检查侧存形状；这样
    ; 损坏/未来侧存不会因本轮无法采用而被随后保存覆盖。
    cmp dword [rsp+0x84], 0
    je .not_eligible
    cmp qword [rsp+0x78], 0
    je .not_eligible
    cmp dword [rdx+SETTINGS_IDS_HDR_FLAGS], 0
    je .inactive

    call identity_runtime_get_generation
    lea rdx, [rel g_settings_identity_buf]
    cmp rax, [rdx+SETTINGS_IDS_HDR_GENERATION]
    jne .generation_mismatch
    mov rax, [rdx+SETTINGS_IDS_HDR_GENERATION]
    mov [rel g_settings_identity_pending_gen], rax
    mov rax, [rdx+SETTINGS_IDS_HDR_TRACK_ID]
    mov [rel g_settings_identity_pending_id], rax
    mov rcx, [rsp+0x78]
    mov ecx, [rcx+52]
    mov [rel g_settings_identity_pending_slot], ecx
    mov rcx, [rsp+0x78]
    mov ecx, [rcx+56]
    mov [rel g_settings_identity_pending_pos], ecx
    mov dword [rel g_settings_identity_pending], 1

    mov rcx, [rsp+0x78]
    mov edx, 668
    mov r8, SETTINGS_IDS_FNV_OFFSET
    call settings_identity_fnv
    lea rdx, [rel g_settings_identity_buf]
    cmp rax, [rdx+SETTINGS_IDS_HDR_DIGEST]
    jne .digest_mismatch

    mov rcx, [rdx+SETTINGS_IDS_HDR_TRACK_ID]
    lea rdx, [rsp+0x5c]
    call identity_runtime_resolve_id
    test eax, eax
    jnz .unresolved
    mov eax, [rsp+0x5c]
    cmp eax, MAX_TRACKS
    jae .unresolved
    cmp eax, [rel g_track_count]
    jae .unresolved
    mov [rel g_settings_last_track], eax
    mov dword [rel g_settings_identity_pending], 0
    mov dword [rel g_settings_identity_load_status], SETTINGS_IDS_LOAD_APPLIED
    mov eax, 1
    jmp .done

.inactive:
    mov dword [rel g_settings_identity_load_status], SETTINGS_IDS_LOAD_INACTIVE
    jmp .fallback
.not_eligible:
    mov dword [rel g_settings_identity_load_status], SETTINGS_IDS_LOAD_UNUSED
    jmp .fallback
.open_failed:
    call [__imp_GetLastError]
    cmp eax, 2
    je .absent
    cmp eax, 3
    je .absent
    mov dword [rel g_settings_identity_load_status], SETTINGS_IDS_LOAD_IO
    jmp .fallback
.absent:
    mov dword [rel g_settings_identity_load_status], SETTINGS_IDS_LOAD_ABSENT
    jmp .fallback
.io_close:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    mov dword [rel g_settings_identity_load_status], SETTINGS_IDS_LOAD_IO
    jmp .fallback
.size_bad_close:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
.corrupt:
    mov dword [rel g_settings_identity_load_status], SETTINGS_IDS_LOAD_CORRUPT
    mov dword [rel g_settings_identity_save_blocked], 1
    jmp .fallback
.future:
    mov dword [rel g_settings_identity_load_status], SETTINGS_IDS_LOAD_FUTURE
    mov dword [rel g_settings_identity_save_blocked], 1
    jmp .fallback
.generation_mismatch:
    mov dword [rel g_settings_identity_load_status], SETTINGS_IDS_LOAD_GENERATION
    jmp .fallback
.digest_mismatch:
    mov dword [rel g_settings_identity_pending], 0
    mov dword [rel g_settings_identity_load_status], SETTINGS_IDS_LOAD_DIGEST
    jmp .fallback
.unresolved:
    mov dword [rel g_settings_identity_load_status], SETTINGS_IDS_LOAD_UNRESOLVED
.fallback:
    xor eax, eax
    jmp .done
.path_fail:
    mov dword [rel g_settings_identity_load_status], SETTINGS_IDS_LOAD_PATH
    xor eax, eax
.done:
    cmp dword [rsp+0x84], 0
    je .status_done
    mov edx, [rel g_settings_identity_load_status]
    cmp edx, SETTINGS_IDS_LOAD_ABSENT
    je .recovery
    cmp edx, SETTINGS_IDS_LOAD_GENERATION
    je .recovery
    cmp edx, SETTINGS_IDS_LOAD_DIGEST
    je .recovery
    cmp edx, SETTINGS_IDS_LOAD_UNRESOLVED
    je .recovery
    jmp .status_done
.recovery:
    mov dword [rel g_settings_identity_recovery_pending], 1
.status_done:
    add rsp, 0xa8
    ret

; 启动早段 settings_load 尚无槽位映射时，媒体库加载后在恢复播放前再解析一次。
; 只有用户尚未改写内存 last_track/last_pos 且代次仍相同才采用候选；本次后丢弃。
settings_identity_apply_pending:
    sub rsp, 0x38
    cmp dword [rel g_settings_identity_pending], 0
    je .not_applied
    mov eax, [rel g_settings_identity_pending_slot]
    cmp [rel g_settings_last_track], eax
    jne .discard
    mov eax, [rel g_settings_identity_pending_pos]
    cmp [rel g_settings_last_pos], eax
    jne .discard
    call identity_runtime_get_generation
    cmp rax, [rel g_settings_identity_pending_gen]
    jne .generation
    mov rcx, [rel g_settings_identity_pending_id]
    lea rdx, [rsp+0x30]
    call identity_runtime_resolve_id
    test eax, eax
    jnz .unresolved
    mov eax, [rsp+0x30]
    cmp eax, MAX_TRACKS
    jae .unresolved
    cmp eax, [rel g_track_count]
    jae .unresolved
    mov [rel g_settings_last_track], eax
    mov dword [rel g_settings_identity_load_status], SETTINGS_IDS_LOAD_APPLIED
    mov dword [rel g_settings_identity_pending], 0
    mov eax, 1
    jmp .done
.generation:
    mov dword [rel g_settings_identity_load_status], SETTINGS_IDS_LOAD_GENERATION
    jmp .discard
.unresolved:
    mov dword [rel g_settings_identity_load_status], SETTINGS_IDS_LOAD_UNRESOLVED
.discard:
    mov dword [rel g_settings_identity_pending], 0
.not_applied:
    xor eax, eax
.done:
    add rsp, 0x38
    ret
