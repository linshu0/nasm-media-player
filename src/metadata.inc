; ============================================================
; 音乐信息/自定义封面覆盖层（不改写音频文件）
; metadata.dat: 16 字节头 + MAX_TRACKS 条记录
; 每条记录 4 个 UTF-16 字段：标题/艺术家/专辑/封面路径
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

section .bss
g_meta_buf          resb META_TOTAL_BYTES
g_meta_path         resb 1040
g_meta_orig_title   resq MAX_TRACKS
g_meta_orig_artist  resq MAX_TRACKS
g_meta_orig_album   resq MAX_TRACKS

section .text

metadata_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_meta_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    lea rcx, [rel g_meta_path]
    lea rdx, [rel s_metadata_file]
    call path_append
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
    call metadata_build_path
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
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    cmp dword [rsp+0x48], META_HEADER_BYTES
    jb .invalid
    lea rdx, [rel g_meta_buf]
    cmp dword [rdx], 0x4154454D
    jne .invalid
    cmp dword [rdx+4], 1
    jne .invalid
    jmp .apply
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
    push rdi
    lea rdi, [rel g_meta_buf]
    xor eax, eax
    cld
    rep stosq
    pop rdi
.apply:
    call metadata_apply
    add rsp, 0x68
    ret

metadata_save:
    sub rsp, 0x68
    lea rax, [rel g_meta_buf]
    mov dword [rax], 0x4154454D
    mov dword [rax+4], 1
    mov dword [rax+8], 0
    mov dword [rax+12], 0
    call metadata_build_path
    lea rcx, [rel g_meta_path]
    lea rdx, [rel g_meta_buf]
    mov r8d, META_TOTAL_BYTES
    call write_file_atomic
    add rsp, 0x68
    ret

