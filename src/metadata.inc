; ============================================================
; 音乐信息/自定义封面覆盖层（不改写音频文件）
; metadata.dat: 16 字节头 + MAX_TRACKS 条记录
; 每条记录 4 个 UT 字段：标题/艺术家/专辑/封面路径
; ============================================================
META_HEADER_BYTES   equ 16
META_FIELD_BYTES    equ 520
META_FIELD_CHARS    equ 260
META_OFF_TITLE      equ 0
META_OFF_ARTIST     equ 520
META_OFF_ALBUM      equ 1040
META_OFF_COVER      equ 1560
META_RECORD_BYTES   equ 2080
META_TOTAL_BYTES    equ META_HEADER_BYTES + MAX_TRACKS*META_RECORD_BYTES

;  阶段7：独立侧存的常量与实现。旧 metadata.dat v2 布局不变。
%include "metadata_identity_constants.inc"
%include "metadata_identity.inc"

section .bss
g_meta_buf          resb META_TOTAL_BYTES
g_meta_path         resb MEDIA_PATH_CAPACITY_CHARS*2
g_meta_orig_title   resq MAX_TRACKS
g_meta_orig_artist  resq MAX_TRACKS
g_meta_orig_album   resq MAX_TRACKS

section .data
meta_orig_arrays:
    dq g_meta_orig_title, g_meta_orig_artist, g_meta_orig_album

section .text

global metadata_save_no_notify

metadata_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_meta_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_meta_path]
    lea rdx, [rel s_metadata_file]
    call path_append
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

; ecx = 曲目索引；返回该曲目 metadata 记录指针
metadata_record_for_index:
    mov eax, ecx
    imul eax, eax, META_RECORD_BYTES
    lea rdx, [rel g_meta_buf]
    add rdx, META_HEADER_BYTES
    add rax, rdx
    ret

; 返回当前曲目封面路径指针；没有封面返回 0
metadata_cover_ptr:
    mov eax, [rel g_current]
    imul eax, eax, META_RECORD_BYTES
    lea rdx, [rel g_meta_buf]
    add rdx, META_HEADER_BYTES
    add rdx, rax
    add rdx, META_OFF_COVER
    cmp word [rdx], 0
    je .empty
    mov rax, rdx
    ret
.empty:
    xor eax, eax
    ret

metadata_apply:
    xor ecx, ecx
.loop:
    cmp ecx, [rel g_track_count]
    jge .done
    mov eax, ecx
    imul eax, eax, TRACK_SIZE
    lea r8, [rel g_tracks]
    add r8, rax
    mov eax, ecx
    imul eax, eax, META_RECORD_BYTES
    lea r9, [rel g_meta_buf]
    add r9, META_HEADER_BYTES
    add r9, rax
    ; 标题
    lea r10, [rel g_meta_orig_title]
    mov rax, [r10+rcx*8]
    test rax, rax
    jnz .title_orig_ok
    mov rax, [r8+0]
    mov [r10+rcx*8], rax
.title_orig_ok:
    lea rdx, [r9+META_OFF_TITLE]
    cmp word [rdx], 0
    je .title_restore
    mov [r8+0], rdx
    jmp .artist
.title_restore:
    mov rax, [r10+rcx*8]
    mov [r8+0], rax
.artist:
    lea r10, [rel g_meta_orig_artist]
    mov rax, [r10+rcx*8]
    test rax, rax
    jnz .artist_orig_ok
    mov rax, [r8+8]
    mov [r10+rcx*8], rax
.artist_orig_ok:
    lea rdx, [r9+META_OFF_ARTIST]
    cmp word [rdx], 0
    je .artist_restore
    mov [r8+8], rdx
    jmp .album
.artist_restore:
    mov rax, [r10+rcx*8]
    mov [r8+8], rax
.album:
    lea r10, [rel g_meta_orig_album]
    mov rax, [r10+rcx*8]
    test rax, rax
    jnz .album_orig_ok
    mov rax, [r8+16]
    mov [r10+rcx*8], rax
.album_orig_ok:
    lea rdx, [r9+META_OFF_ALBUM]
    cmp word [rdx], 0
    je .album_restore
    mov [r8+16], rdx
    jmp .next
.album_restore:
    mov rax, [r10+rcx*8]
    mov [r8+16], rax
.next:
    inc ecx
    jmp .loop
.done:
    ret

metadata_load:
    sub rsp, 0x68
    ; Win64 ABI：RSI/RDI 为非易失寄存器，迁移分支的 rep movsq/rep stosq 会改写它们
    mov [rsp+0x50], rsi
    mov [rsp+0x58], rdi
    mov dword [rsp+0x48], 0
    mov dword [rsp+0x60], 0
    call metadata_build_path
    test eax, eax
    jz .apply
    lea rcx, [rel g_meta_path]
    mov edx, 0x80000000
    mov r8d, 1
    xor r9d, r9d
    mov qword [rsp+0x20], 3
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .apply
    mov [rsp+0x40], rax
    mov dword [rsp+0x48], 0
    mov rcx, rax
    lea rdx, [rel g_meta_buf]
    mov r8d, META_TOTAL_BYTES
    lea r9, [rsp+0x48]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .read_fail
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    cmp dword [rsp+0x48], META_HEADER_BYTES
    jb .invalid
    lea rdx, [rel g_meta_buf]
    cmp dword [rdx], 0x4154454D
    jne .invalid
    mov eax, [rdx+4]
    cmp eax, 1
    je .check_v1
    cmp eax, 2
    je .check_v2
    jmp .invalid
.check_v1:
    ; 修复 ：v1 必须覆盖 16 + 44×2080 字节
    cmp dword [rsp+0x48], META_HEADER_BYTES + LEGACY_MAX_TRACKS*META_RECORD_BYTES
    jb .invalid
    jmp .migrate_v1
.check_v2:
    ; 修复 ：v2 必须覆盖 16 + 256×2080 字节
    cmp dword [rsp+0x48], META_TOTAL_BYTES
    jb .invalid
    mov dword [rsp+0x60], 1
    jmp .apply
.migrate_v1:
    ; v1：旧 44 条记录中导入曲目位于 12..43，前移到 0..31，尾部清零
    ; 目标下标始终小于源下标，从低到高复制不会覆盖未读源记录
    lea rsi, [rel g_meta_buf]
    add rsi, META_HEADER_BYTES
    add rsi, LEGACY_TRACKS*META_RECORD_BYTES
    lea rdi, [rel g_meta_buf]
    add rdi, META_HEADER_BYTES
    xor r8d, r8d
.copy_loop:
    cmp r8d, LEGACY_MAX_TRACKS - LEGACY_TRACKS
    jge .copy_done
    mov ecx, META_RECORD_BYTES/8
    cld
    rep movsq
    inc r8d
    jmp .copy_loop
.copy_done:
    ; 清零 32..MAX_TRACKS-1 记录
    lea rdi, [rel g_meta_buf]
    add rdi, META_HEADER_BYTES
    add rdi, (LEGACY_MAX_TRACKS - LEGACY_TRACKS)*META_RECORD_BYTES
    mov ecx, MAX_TRACKS - (LEGACY_MAX_TRACKS - LEGACY_TRACKS)
    imul ecx, ecx, META_RECORD_BYTES/8
    xor eax, eax
    cld
    rep stosq
    ; 同步迁移 g_meta_orig_* 指针缓存：旧 12..43 -> 新 0..31，尾部清零
    lea r10, [rel meta_orig_arrays]
    xor r11d, r11d
.orig_arrays:
    cmp r11d, 3
    jge .orig_done
    mov r8, [r10+r11*8]
    xor ecx, ecx
.orig_shift:
    cmp ecx, LEGACY_MAX_TRACKS - LEGACY_TRACKS
    jge .orig_clear
    mov rax, [r8+rcx*8+LEGACY_TRACKS*8]
    mov [r8+rcx*8], rax
    inc ecx
    jmp .orig_shift
.orig_clear:
    mov ecx, LEGACY_MAX_TRACKS - LEGACY_TRACKS
.orig_clear_loop:
    cmp ecx, MAX_TRACKS
    jge .orig_next
    mov qword [r8+rcx*8], 0
    inc ecx
    jmp .orig_clear_loop
.orig_next:
    inc r11d
    jmp .orig_arrays
.orig_done:
    lea rdx, [rel g_meta_buf]
    mov dword [rdx+4], 2
    jmp .apply
.read_fail:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    jmp .invalid
.invalid:
    ; 只清零实际读入的脏数据，未触碰的 BSS 页保持为零
    mov ecx, [rsp+0x48]
    add ecx, 7
    shr ecx, 3
    cmp ecx, META_TOTAL_BYTES/8
    jbe .zero_ok
    mov ecx, META_TOTAL_BYTES/8
.zero_ok:
    test ecx, ecx
    jz .apply
    lea rdi, [rel g_meta_buf]
    xor eax, eax
    cld
    rep stosq
.apply:
    ; 侧存先独立验完整。仅在旧 v2 完整、同代、摘要和全部槽映射同时有效时，
    ; metadata_identity_load 才会整份重排；否则 g_meta_buf 保持旧槽结果。
    lea rcx, [rel g_meta_buf]
    mov edx, [rsp+0x48]
    mov r8d, [rsp+0x60]
    call metadata_identity_load
    call metadata_apply
    mov rsi, [rsp+0x50]
    mov rdi, [rsp+0x58]
    add rsp, 0x68
    ret

metadata_save:
    sub rsp, 0x28
    call metadata_save_core
    test eax, eax
    jnz .done
    call notify_save_failure
    xor eax, eax
.done:
    add rsp, 0x28
    ret

;   事务入口：旧 DAT 和稳定归属侧存的成功状态都由调用者分别核对。
metadata_save_no_notify:
    sub rsp, 0x28
    call metadata_save_core
    add rsp, 0x28
    ret

metadata_save_core:
    sub rsp, 0x68
    lea rax, [rel g_meta_buf]
    mov dword [rax], 0x4154454D
    mov dword [rax+4], 2
    mov dword [rax+8], 0
    mov dword [rax+12], 0
    call metadata_build_path
    test eax, eax
    jz .save_failed
    lea rcx, [rel g_meta_path]
    lea rdx, [rel g_meta_buf]
    mov r8d, META_TOTAL_BYTES
    call write_file_atomic
    test eax, eax
    jz .save_failed
    ; 顺序固定为旧 DAT 成功后再提交侧存。普通保存的既有成功值独立保存并
    ; 原样返回，侧存被封锁、无 ID 或 I/O 失败都不把普通保存改成失败。
    mov [rsp+0x20], eax
    lea rcx, [rel g_meta_buf]
    mov edx, META_TOTAL_BYTES
    call metadata_identity_save
    mov eax, [rsp+0x20]
    jmp .saved
.save_failed:
    xor eax, eax
.saved:
    add rsp, 0x68
    ret

; 清空导入曲目槽位（TRACK_COUNT..MAX_TRACKS-1）的元数据记录并持久化
; 修复 R1/：清空媒体库后不残留旧标题/艺术家/专辑/封面路径与原指针缓存
metadata_clear_imported:
    push rdi
    sub rsp, 0x30
    mov eax, TRACK_COUNT
    imul eax, eax, META_RECORD_BYTES
    lea rdi, [rel g_meta_buf]
    add rdi, META_HEADER_BYTES
    add rdi, rax
    mov ecx, MAX_TRACKS - TRACK_COUNT
    imul ecx, ecx, META_RECORD_BYTES
    shr ecx, 3
    xor eax, eax
    cld
    rep stosq
    mov ecx, TRACK_COUNT
.orig_loop:
    cmp ecx, MAX_TRACKS
    jge .save
    lea r8, [rel g_meta_orig_title]
    mov qword [r8+rcx*8], 0
    lea r8, [rel g_meta_orig_artist]
    mov qword [r8+rcx*8], 0
    lea r8, [rel g_meta_orig_album]
    mov qword [r8+rcx*8], 0
    inc ecx
    jmp .orig_loop
.save:
    call metadata_save
    add rsp, 0x30
    pop rdi
    ret
