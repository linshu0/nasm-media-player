; ============================================================
; 稳定ID侧存 阶段6：用户歌单成员的稳定 ID 侧存。
;
; playlist_ids_v1.dat v1：
;   +0  magic "MPPIDS01"       +8  version/header_size
;   +16 generation             +24 旧 playlists.dat 完整字节 FNV-64
;   +32 歌单数                 +36 flags (bit0=存在无稳定 ID 成员)
;   +40 成员总数               +44 保留
;   +48 整体 FNV-64            +56 8 个 u32 歌单长度
;   +88 各歌单按原顺序的 u64 ID（缺失 ID 写 0，只作屏障）
;
; 加载仅在整份侧存有效、同代、旧文件摘要匹配且每个 ID 都唯一且可解析时
; 整体换入槽号；否则保留旧歌单加载结果。损坏/未来版本永久封锁侧存写入。
; ============================================================

%include "playlist_identity_constants.inc"

global playlist_identity_build_path, playlist_identity_load, playlist_identity_save
global g_playlist_identity_path, g_playlist_identity_buf, g_playlist_identity_candidate
global g_playlist_identity_load_status, g_playlist_identity_save_status
global g_playlist_identity_save_blocked, g_playlist_identity_dirty

section .bss
alignb 8
g_playlist_identity_path       resb MEDIA_PATH_CAPACITY_CHARS*2
g_playlist_identity_buf        resb PLAYLIST_IDS_MAX_FILE_SIZE
g_playlist_identity_candidate  resd PLAYLIST_IDS_MAX_ITEMS
g_playlist_identity_load_status resd 1
g_playlist_identity_save_status resd 1
g_playlist_identity_save_blocked resd 1
g_playlist_identity_dirty      resd 1

section .data
s_playlist_identity_file:
    dw 'p','l','a','y','l','i','s','t','_','i','d','s','_','v','1','.','d','a','t',0

section .text

playlist_identity_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_playlist_identity_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_playlist_identity_path]
    lea rdx, [rel s_playlist_identity_file]
    call path_append
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

; rcx=数据，edx=字节数，r8=初值；rax=FNV-1a 64。
playlist_identity_fnv:
    mov rax, r8
    mov r9, 0x00000100000001B3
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

; rcx=完整旧 v3 缓冲，edx=精确字节数。
; 随当前内存重建侧存；缺失 ID/单内重复写成 0 并由 flags 标示，仍生成有效屏障。
; 返回侧存字节数，旧缓冲不合法时返回 0。
playlist_identity_build_buffer:
    sub rsp, 0x78
    mov [rsp+0x20], rcx
    mov [rsp+0x28], edx
    test rcx, rcx
    jz .invalid
    cmp edx, 12
    jb .invalid
    cmp dword [rcx], 0x4C50504D
    jne .invalid
    cmp dword [rcx+4], 3
    jne .invalid
    mov eax, [rcx+8]
    cmp eax, MAX_USER_PLAYLISTS
    ja .invalid
    cmp eax, [rel g_user_playlist_count]
    jne .invalid
    imul edx, eax, PLAYLIST_REC_SIZE_V2
    add edx, 12
    cmp edx, [rsp+0x28]
    jne .invalid
    mov [rsp+0x30], eax

    call identity_runtime_get_generation
    test rax, rax
    jz .invalid
    mov [rsp+0x38], rax

    lea r10, [rel g_playlist_identity_buf]
    mov rax, 0x313053444950504D       ; "MPPIDS01"
    mov [r10], rax
    mov dword [r10+8], PLAYLIST_IDS_VERSION
    mov dword [r10+12], PLAYLIST_IDS_HEADER_SIZE
    mov rax, [rsp+0x38]
    mov [r10+16], rax
    mov dword [r10+32], 0
    mov eax, [rsp+0x30]
    mov [r10+32], eax
    mov dword [r10+36], 0
    mov dword [r10+40], 0
    mov dword [r10+44], 0
    mov qword [r10+48], 0
    xor eax, eax
    mov ecx, 8
.clear_lengths:
    mov dword [r10+PLAYLIST_IDS_LENGTHS_OFFSET+rax*4], 0
    inc eax
    cmp eax, ecx
    jl .clear_lengths

    mov rcx, [rsp+0x20]
    mov edx, [rsp+0x28]
    mov r8, 0xCBF29CE484222325
    call playlist_identity_fnv
    lea r10, [rel g_playlist_identity_buf]
    mov [r10+24], rax

    mov dword [rsp+0x34], 0          ; 歌单号
    mov dword [rsp+0x40], 0          ; 平铺 ID 下标
.playlist_loop:
    mov ecx, [rsp+0x34]
    cmp ecx, [rsp+0x30]
    jge .finish
    lea r11, [rel g_user_playlist_counts]
    mov eax, [r11+rcx*4]
    cmp eax, 64
    ja .invalid
    lea r10, [rel g_playlist_identity_buf]
    mov [r10+PLAYLIST_IDS_LENGTHS_OFFSET+rcx*4], eax
    add [r10+40], eax
    lea r11, [rel g_user_playlist_tracks]
    shl ecx, 8
    add r11, rcx
    mov [rsp+0x50], r11
    mov dword [rsp+0x68], 0
.member_loop:
    mov ecx, [rsp+0x68]
    mov eax, [rsp+0x34]
    lea r11, [rel g_user_playlist_counts]
    cmp ecx, [r11+rax*4]
    jge .playlist_next
    mov r11, [rsp+0x50]
    mov ecx, [r11+rcx*4]
    cmp ecx, TRACK_COUNT
    jb .no_id
    cmp ecx, [rel g_track_count]
    jae .no_id
    lea rdx, [rsp+0x58]
    call identity_runtime_get_track_id
    mov ecx, eax
    mov rax, [rsp+0x58]
    test ecx, ecx
    jnz .no_id
    test rax, rax
    jz .no_id
    mov [rsp+0x60], rax
    ; 只允许同一首歌在一个歌单出现一次。
    xor edx, edx
.dup_scan:
    cmp edx, [rsp+0x68]
    jge .store_id
    mov ecx, [rsp+0x40]
    sub ecx, [rsp+0x68]
    add ecx, edx
    lea r10, [rel g_playlist_identity_buf]
    cmp [r10+PLAYLIST_IDS_IDS_OFFSET+rcx*8], rax
    je .duplicate
    inc edx
    jmp .dup_scan
.duplicate:
    lea r10, [rel g_playlist_identity_buf]
    or dword [r10+36], PLAYLIST_IDS_FLAG_INCOMPLETE
.no_id:
    xor eax, eax
    lea r10, [rel g_playlist_identity_buf]
    or dword [r10+36], PLAYLIST_IDS_FLAG_INCOMPLETE
    jmp .write_id
.store_id:
    mov rax, [rsp+0x60]
.write_id:
    mov ecx, [rsp+0x40]
    lea r10, [rel g_playlist_identity_buf]
    mov [r10+PLAYLIST_IDS_IDS_OFFSET+rcx*8], rax
    inc dword [rsp+0x40]
    inc dword [rsp+0x68]
    jmp .member_loop
.playlist_next:
    inc dword [rsp+0x34]
    jmp .playlist_loop

.finish:
    lea r10, [rel g_playlist_identity_buf]
    mov rcx, r10
    mov edx, PLAYLIST_IDS_CHECKSUM_OFFSET
    mov r8, 0xCBF29CE484222325
    call playlist_identity_fnv
    mov [rsp+0x38], rax
    lea rcx, [rel g_playlist_identity_buf+PLAYLIST_IDS_LENGTHS_OFFSET]
    mov edx, 32
    mov eax, [rel g_playlist_identity_buf+40]
    shl eax, 3
    add edx, eax
    mov r8, [rsp+0x38]
    call playlist_identity_fnv
    lea r10, [rel g_playlist_identity_buf]
    mov [r10+PLAYLIST_IDS_CHECKSUM_OFFSET], rax
    mov eax, [r10+40]
    shl eax, 3
    add eax, PLAYLIST_IDS_HEADER_SIZE
    jmp .done
.invalid:
    xor eax, eax
.done:
    add rsp, 0x78
    ret

; rcx=该路径不存在的旧侧存缓冲；仅辅助保持单入口。
; rcx=当前旧文件缓冲（可空），edx=完整字节数。返回 1 已应用，0 回退。
playlist_identity_load:
    sub rsp, 0xb8
    mov [rsp+0x70], rcx
    mov dword [rsp+0x78], edx
    mov dword [rel g_playlist_identity_load_status], PLAYLIST_IDS_LOAD_UNUSED
    mov dword [rel g_playlist_identity_save_blocked], 0
    cmp qword [rsp+0x70], 0
    jz .open
    cmp dword [rsp+0x78], 12
    jb .open
.open:
    call playlist_identity_build_path
    test eax, eax
    jz .path
    lea rcx, [rel g_playlist_identity_path]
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
    xor edx, edx
    call [__imp_GetFileSize]
    cmp eax, -1
    je .io_close
    test eax, eax
    jz .corrupt_close
    cmp eax, PLAYLIST_IDS_MAX_FILE_SIZE
    ja .corrupt_close
    mov [rsp+0x50], rax
    mov rcx, [rsp+0x40]
    lea rdx, [rel g_playlist_identity_buf]
    mov r8d, eax
    lea r9, [rsp+0x5c]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .io_close
    mov eax, [rsp+0x5c]
    cmp rax, [rsp+0x50]
    jne .io_close
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    mov qword [rsp+0x40], 0

    lea r10, [rel g_playlist_identity_buf]
    mov rax, 0x313053444950504D
    cmp [r10], rax
    jne .corrupt
    mov eax, [r10+8]
    cmp eax, PLAYLIST_IDS_VERSION
    je .version_ok
    ja .future
    jmp .corrupt
.version_ok:
    cmp dword [r10+12], PLAYLIST_IDS_HEADER_SIZE
    jne .corrupt
    mov eax, [r10+32]
    cmp eax, MAX_USER_PLAYLISTS
    ja .corrupt
    mov [rsp+0x68], eax
    mov ecx, [r10+36]
    test ecx, ~PLAYLIST_IDS_FLAG_INCOMPLETE
    jnz .corrupt
    cmp dword [r10+44], 0
    jne .corrupt
    mov eax, [r10+40]
    cmp eax, PLAYLIST_IDS_MAX_ITEMS
    ja .corrupt
    mov [rsp+0x6c], eax
    shl eax, 3
    add eax, PLAYLIST_IDS_HEADER_SIZE
    mov ecx, eax
    cmp rcx, [rsp+0x50]
    jne .corrupt

    lea rcx, [rel g_playlist_identity_buf]
    mov edx, PLAYLIST_IDS_CHECKSUM_OFFSET
    mov r8, 0xCBF29CE484222325
    call playlist_identity_fnv
    mov [rsp+0x58], rax
    lea rcx, [rel g_playlist_identity_buf+PLAYLIST_IDS_LENGTHS_OFFSET]
    mov edx, 32
    mov eax, [rel g_playlist_identity_buf+40]
    shl eax, 3
    add edx, eax
    mov r8, [rsp+0x58]
    call playlist_identity_fnv
    lea r10, [rel g_playlist_identity_buf]
    cmp rax, [r10+PLAYLIST_IDS_CHECKSUM_OFFSET]
    jne .corrupt

    ; 长度数组本身也受校验；每单 <=64，总数相符，未使用项必须为 0。
    xor ecx, ecx
    xor edx, edx
.length_loop:
    cmp ecx, 8
    jge .length_done
    lea r10, [rel g_playlist_identity_buf]
    mov eax, [r10+PLAYLIST_IDS_LENGTHS_OFFSET+rcx*4]
    cmp ecx, [rsp+0x68]
    jb .used_length
    test eax, eax
    jnz .corrupt
    inc ecx
    jmp .length_loop
.used_length:
    cmp eax, 64
    ja .corrupt
    add edx, eax
    inc ecx
    jmp .length_loop
.length_done:
    cmp edx, [rsp+0x6c]
    jne .corrupt

    ; 只有旧 v3 的规范完整文件可供本侧存配对。异常旧格式保持原兼容加载。
    mov rcx, [rsp+0x70]
    test rcx, rcx
    jz .legacy
    cmp dword [rcx], 0x4C50504D
    jne .legacy
    cmp dword [rcx+4], 3
    jne .legacy
    mov eax, [rcx+8]
    cmp eax, MAX_USER_PLAYLISTS
    ja .legacy
    cmp eax, [rsp+0x68]
    jne .legacy
    imul eax, eax, PLAYLIST_REC_SIZE_V2
    add eax, 12
    cmp eax, [rsp+0x78]
    jne .legacy

    call identity_runtime_get_generation
    cmp rax, [rel g_playlist_identity_buf+16]
    jne .generation
    mov rcx, [rsp+0x70]
    mov edx, [rsp+0x78]
    mov r8, 0xCBF29CE484222325
    call playlist_identity_fnv
    cmp rax, [rel g_playlist_identity_buf+24]
    jne .digest
    test dword [rel g_playlist_identity_buf+36], PLAYLIST_IDS_FLAG_INCOMPLETE
    jnz .no_id

    ; 每个歌单的旧声明长度必须与侧存长度一致，避免用错列表成员的 ID。
    mov dword [rsp+0x60], 0
.compare_length_loop:
    mov ecx, [rsp+0x60]
    cmp ecx, [rsp+0x68]
    jge .resolve_setup
    mov r10, [rsp+0x70]
    cmp ecx, MAX_USER_PLAYLISTS
    jae .length_mismatch
    imul eax, ecx, PLAYLIST_REC_SIZE_V2
    mov eax, [r10+rax+12+648]
    cmp eax, 64
    ja .length_mismatch
    lea r11, [rel g_playlist_identity_buf]
    cmp eax, [r11+PLAYLIST_IDS_LENGTHS_OFFSET+rcx*4]
    jne .length_mismatch
    inc dword [rsp+0x60]
    jmp .compare_length_loop

.resolve_setup:
    mov dword [rsp+0x60], 0       ; 平铺候选下标
    mov dword [rsp+0x64], 0       ; 平铺侧存 ID 下标
.resolve_playlist:
    mov ecx, [rsp+0x60]
    ; 歌单号由另一个循环变量推出，复用 0x7c。
    mov dword [rsp+0x7c], 0
.resolve_pl_loop:
    mov ecx, [rsp+0x7c]
    cmp ecx, [rsp+0x68]
    jge .apply
    mov dword [rsp+0x80], 0       ; 本单成员号
.resolve_member:
    mov ecx, [rsp+0x7c]
    lea r11, [rel g_playlist_identity_buf]
    mov edx, [r11+PLAYLIST_IDS_LENGTHS_OFFSET+rcx*4]
    cmp [rsp+0x80], edx
    jge .resolve_next_playlist
    mov eax, [rsp+0x64]
    mov r10, [r11+PLAYLIST_IDS_IDS_OFFSET+rax*8]
    test r10, r10
    jz .no_id
    ; 同单 ID 重复检查。
    xor edx, edx
.id_dup_loop:
    cmp edx, [rsp+0x80]
    jge .resolve_id
    mov eax, [rsp+0x64]
    sub eax, [rsp+0x80]
    add eax, edx
    cmp r10, [r11+PLAYLIST_IDS_IDS_OFFSET+rax*8]
    je .duplicate
    inc edx
    jmp .id_dup_loop
.resolve_id:
    mov rcx, r10
    lea rdx, [rsp+0x88]
    call identity_runtime_resolve_id
    test eax, eax
    jnz .unresolved
    mov eax, [rsp+0x88]
    cmp eax, TRACK_COUNT
    jb .unresolved
    cmp eax, [rel g_track_count]
    jae .unresolved
    ; 同一单解析到同一槽也视为歧义。
    xor edx, edx
    lea r11, [rel g_playlist_identity_candidate]
    mov ecx, [rsp+0x60]
    sub ecx, [rsp+0x80]
.slot_dup_loop:
    cmp edx, [rsp+0x80]
    jge .store_slot
    mov r9d, ecx
    add r9d, edx
    cmp eax, [r11+r9*4]
    je .unresolved
    inc edx
    jmp .slot_dup_loop
.store_slot:
    mov edx, [rsp+0x60]
    mov [r11+rdx*4], eax
    inc dword [rsp+0x60]
    inc dword [rsp+0x64]
    inc dword [rsp+0x80]
    jmp .resolve_member
.resolve_next_playlist:
    inc dword [rsp+0x7c]
    jmp .resolve_pl_loop

.apply:
    xor ecx, ecx
    xor r9d, r9d
.apply_playlist:
    cmp ecx, [rsp+0x68]
    jge .applied
    lea r10, [rel g_playlist_identity_buf]
    mov edx, [r10+PLAYLIST_IDS_LENGTHS_OFFSET+rcx*4]
    lea r11, [rel g_user_playlist_counts]
    mov [r11+rcx*4], edx
    lea r11, [rel g_playlist_identity_candidate]
    lea r10, [rel g_user_playlist_tracks]
    ; 候选按歌单紧排，目标按 64 项定长；逐项复制。
    xor r8d, r8d
    mov eax, ecx
    shl eax, 8
    add r10, rax
.copy_member:
    cmp r8d, edx
    jge .apply_next
    mov eax, [r11+r9*4]
    mov [r10+r8*4], eax
    inc r8d
    inc r9d
    jmp .copy_member
.apply_next:
    inc ecx
    jmp .apply_playlist
.applied:
    mov dword [rel g_playlist_identity_load_status], PLAYLIST_IDS_LOAD_APPLIED
    mov eax, 1
    jmp .done

.open_failed:
    call [__imp_GetLastError]
    cmp eax, 2
    je .absent
    cmp eax, 3
    je .absent
    mov dword [rel g_playlist_identity_load_status], PLAYLIST_IDS_LOAD_IO
    jmp .fallback
.absent:
    mov dword [rel g_playlist_identity_load_status], PLAYLIST_IDS_LOAD_ABSENT
    jmp .fallback
.io_close:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    mov dword [rel g_playlist_identity_load_status], PLAYLIST_IDS_LOAD_IO
    jmp .fallback
.corrupt_close:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
.corrupt:
    mov dword [rel g_playlist_identity_load_status], PLAYLIST_IDS_LOAD_CORRUPT
    mov dword [rel g_playlist_identity_save_blocked], 1
    jmp .fallback
.future:
    mov dword [rel g_playlist_identity_load_status], PLAYLIST_IDS_LOAD_FUTURE
    mov dword [rel g_playlist_identity_save_blocked], 1
    jmp .fallback
.generation:
    mov dword [rel g_playlist_identity_load_status], PLAYLIST_IDS_LOAD_GENERATION
    jmp .fallback
.digest:
    mov dword [rel g_playlist_identity_load_status], PLAYLIST_IDS_LOAD_DIGEST_MISMATCH
    jmp .fallback
.legacy:
    mov dword [rel g_playlist_identity_load_status], PLAYLIST_IDS_LOAD_LEGACY
    jmp .fallback
.length_mismatch:
    mov dword [rel g_playlist_identity_load_status], PLAYLIST_IDS_LOAD_LEGACY
    jmp .fallback
.no_id:
    mov dword [rel g_playlist_identity_load_status], PLAYLIST_IDS_LOAD_NO_ID
    jmp .fallback
.duplicate:
    mov dword [rel g_playlist_identity_load_status], PLAYLIST_IDS_LOAD_DUPLICATE
    jmp .fallback
.unresolved:
    mov dword [rel g_playlist_identity_load_status], PLAYLIST_IDS_LOAD_UNRESOLVED
    jmp .fallback
.path:
    mov dword [rel g_playlist_identity_load_status], PLAYLIST_IDS_LOAD_PATH
.fallback:
    xor eax, eax
.done:
    add rsp, 0xb8
    ret

; rcx=已成功原子写出的旧 v3 完整缓冲，edx=精确字节数。
; 返回 1 表示侧存（含明确的缺失 ID 屏障）已写出；0 表示不能宣称完整保存。
playlist_identity_save:
    sub rsp, 0x48
    mov [rsp+0x20], rcx
    mov [rsp+0x28], edx
    mov dword [rel g_playlist_identity_dirty], 1
    cmp dword [rel g_playlist_identity_save_blocked], 0
    je .build
    mov dword [rel g_playlist_identity_save_status], PLAYLIST_IDS_SAVE_BLOCKED
    jmp .fail
.build:
    mov rcx, [rsp+0x20]
    mov edx, [rsp+0x28]
    call playlist_identity_build_buffer
    test eax, eax
    jnz .write
    mov dword [rel g_playlist_identity_save_status], PLAYLIST_IDS_SAVE_INVALID
    jmp .fail
.write:
    mov [rsp+0x30], eax
    call playlist_identity_build_path
    test eax, eax
    jnz .atomic
    mov dword [rel g_playlist_identity_save_status], PLAYLIST_IDS_SAVE_PATH
    jmp .fail
.atomic:
    lea rcx, [rel g_playlist_identity_path]
    lea rdx, [rel g_playlist_identity_buf]
    mov r8d, [rsp+0x30]
    call write_file_atomic
    test eax, eax
    jz .io
    mov ecx, PLAYLIST_IDS_SAVE_SAVED
    test dword [rel g_playlist_identity_buf+36], PLAYLIST_IDS_FLAG_INCOMPLETE
    jz .status
    mov ecx, PLAYLIST_IDS_SAVE_NO_ID
.status:
    mov [rel g_playlist_identity_save_status], ecx
    mov dword [rel g_playlist_identity_dirty], 0
    mov eax, 1
    jmp .done
.io:
    mov dword [rel g_playlist_identity_save_status], PLAYLIST_IDS_SAVE_IO
.fail:
    xor eax, eax
.done:
    add rsp, 0x48
    ret
