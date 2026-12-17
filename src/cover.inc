; ============================================================
; 自定义封面：GDI+ 解码缓存 + GDI 内存 DC 绘制
; ============================================================
BASS_TAG_FLAC_PICTURE equ 0x12000
BASS_TAG_MP4_COVERART equ 0x1400
BASS_TAG_OGG          equ 2
MAX_COVER_IMAGE_BYTES equ 0x1000000
MAX_OGG_PICTURE_BYTES equ 0x1000000
; 16 MiB 图片按 FLAC PICTURE 头额外留出空间，同时给 base64 长度一个硬上限
MAX_OGG_B64_BYTES     equ 0x1560000
MAX_COVER_DIM         equ 8192
MAX_COVER_PIXELS      equ 24000000

section .bss
g_gdiplus_token resq 1
g_gdiplus_ok    resd 1
g_cover_img     resq 1
g_cover_track   resd 1
g_pl_cover_img  resq MAX_USER_PLAYLISTS
g_pl_cover_state resd MAX_USER_PLAYLISTS
g_cover_src_dc    resq 1
g_cover_src_stock resq 1
g_cover_src_orig  resq 1
g_cover_src_sel   resq 1
g_cover_bmp       resq 1
g_cover_bmp_track resd 1
g_cover_bmp_dpi   resd 1
g_cover_bmp_bg    resd 1
g_cover_bmp_w     resd 1
g_cover_bmp_h     resd 1
g_pl_cover_bmp     resq MAX_USER_PLAYLISTS
g_pl_cover_bmp_dpi resd MAX_USER_PLAYLISTS
g_pl_cover_bmp_bg  resd MAX_USER_PLAYLISTS

section .data
ogg_pic_key db 'METADATA_BLOCK_PICTURE', 0

section .text

gdiplus_init:
    sub rsp, 0x48
    mov qword [rsp+0x20], 1
    mov qword [rsp+0x28], 0
    mov qword [rsp+0x30], 0
    lea rcx, [rel g_gdiplus_token]
    lea rdx, [rsp+0x20]
    xor r8d, r8d
    call [__imp_GdiplusStartup]
    test eax, eax
    jnz .fail
    mov dword [rel g_gdiplus_ok], 1
    jmp .done
.fail:
    mov dword [rel g_gdiplus_ok], 0
.done:
    add rsp, 0x48
    ret

cover_dispose:
    sub rsp, 0x28
    mov rcx, [rel g_cover_img]
    test rcx, rcx
    jz .clear
    call [__imp_GdipDisposeImage]
.clear:
    mov qword [rel g_cover_img], 0
    mov dword [rel g_cover_track], -1
    call cover_cache_free_current
    add rsp, 0x28
    ret

gdiplus_shutdown:
    sub rsp, 0x28
    call cover_dispose
    call playlist_covers_dispose_all
    call cover_cache_shutdown
    cmp dword [rel g_gdiplus_ok], 0
    je .done
    mov rcx, [rel g_gdiplus_token]
    call [__imp_GdiplusShutdown]
    mov dword [rel g_gdiplus_ok], 0
.done:
    add rsp, 0x28
    ret

; 尝试 FLAC 内嵌图片（支持多图，优先 apic=3 正面封面）；ecx=BASS 流句柄 -> eax=1 成功
cover_try_flac_pictures:
    sub rsp, 0x48
    mov [rsp+0x20], ecx
    mov dword [rsp+0x24], 0
.pass_loop:
    mov dword [rsp+0x28], 0
.idx_loop:
    cmp dword [rsp+0x28], 16
    jge .next_pass
    mov ecx, [rsp+0x20]
    mov edx, BASS_TAG_FLAC_PICTURE
    add edx, [rsp+0x28]
    call [rel g_pBASS_ChannelGetTags]
    test rax, rax
    jz .next_pass
    mov [rsp+0x30], rax
    mov rdx, [rax+8]
    test rdx, rdx
    jz .skip
    cmp word [rdx], 0x2D2D      ; mime 以 "--" 开头表示 URL 而非图片数据
    je .skip
    cmp dword [rsp+0x24], 0
    jne .try_load
    cmp dword [rax], 3
    jne .skip
.try_load:
    mov rcx, [rax+0x30]
    test rcx, rcx
    jz .skip
    mov edx, [rax+0x28]
    test edx, edx
    jz .skip
    call cover_load_mem_to_gcover
    test eax, eax
    jnz .ok
.skip:
    inc dword [rsp+0x28]
    jmp .idx_loop
.next_pass:
    inc dword [rsp+0x24]
    cmp dword [rsp+0x24], 2
    jl .pass_loop
    xor eax, eax
    add rsp, 0x48
    ret
.ok:
    mov eax, 1
    add rsp, 0x48
    ret

; rcx=base64 字节, edx=长度, r8=目标缓冲, r9d=容量；成功 eax=输出字节数，失败 -1
; 支持标准 base64、可选 '=' 填充、忽略空格/制表/CR/LF；所有字节做严格字符校验
cover_b64_decode:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    mov r12, rcx
    mov r13d, edx
    mov rbx, r8
    mov edi, r9d
    xor esi, esi
    xor r8d, r8d
    xor r9d, r9d
    xor r10d, r10d
    xor r11d, r11d
.loop:
    cmp r8d, r13d
    jge .finish
    movzx eax, byte [r12+r8]
    inc r8d
    cmp al, 0x20
    je .loop
    cmp al, 0x09
    je .loop
    cmp al, 0x0A
    je .loop
    cmp al, 0x0D
    je .loop
    test r11d, r11d
    jnz .pad_tail
    cmp al, '='
    je .pad_start
    mov edx, eax
    cmp al, 'A'
    jb .not_upper
    cmp al, 'Z'
    ja .not_upper
    sub eax, 'A'
    jmp .value
.not_upper:
    cmp al, 'a'
    jb .not_lower
    cmp al, 'z'
    ja .not_lower
    sub eax, 'a'-26
    jmp .value
.not_lower:
    cmp al, '0'
    jb .not_digit
    cmp al, '9'
    ja .not_digit
    sub eax, '0'-52
    jmp .value
.not_digit:
    cmp al, '+'
    je .plus
    cmp al, '/'
    je .slash
    jmp .fail
.plus:
    mov eax, 62
    jmp .value
.slash:
    mov eax, 63
.value:
    ; 用 64 位累加器，避免连续字符尚未输出时 32 位移位丢失高位
    shl r9, 6
    or r9, rax
    add r10d, 6
    cmp r10d, 8
    jl .loop
    sub r10d, 8
    cmp esi, edi
    jae .fail
    mov ecx, r10d
    mov rax, r9
    shr rax, cl
    mov [rbx+rsi], al
    ; 只保留尚未输出的低 r10d 位，清除已输出高位避免污染后续字符
    mov eax, 1
    shl rax, cl
    dec rax
    and r9, rax
    inc esi
    jmp .loop
.pad_start:
    ; 填充只能出现在完整四字符组的前 2/3 个数据字符之后
    cmp r10d, 2
    je .pad_ok
    cmp r10d, 4
    jne .fail
.pad_ok:
    mov r11d, 1
    jmp .loop
.pad_tail:
    cmp al, '='
    je .loop
    ; 填充开始后只允许空白字符
    cmp al, 0x20
    je .loop
    cmp al, 0x09
    je .loop
    cmp al, 0x0A
    je .loop
    cmp al, 0x0D
    je .loop
    jmp .fail
.finish:
    ; 剩余 6 bit 表示最后一组只有一个有效字符，属于截断输入
    cmp r10d, 6
    je .fail
    mov eax, esi
    jmp .done
.fail:
    mov eax, -1
.done:
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=FLAC PICTURE 结构缓冲, edx=长度
; 成功 rax=图片数据指针, edx=图片字节数, ecx=图片类型；失败 rax=0
cover_parse_flac_picture_block:
    test rcx, rcx
    jz .fail
    cmp edx, 32
    jb .fail
    mov r10, rcx
    mov r11d, edx
    xor r8d, r8d
    ; 4 字节 type
    mov ecx, [r10]
    bswap ecx
    add r8, 4
    ; 4 字节 MIME 长度 + MIME
    mov eax, [r10+r8]
    bswap eax
    add r8, 4
    mov eax, eax
    add r8, rax
    jc .fail
    cmp r8, r11
    ja .fail
    ; 4 字节描述长度 + 描述
    mov eax, [r10+r8]
    bswap eax
    add r8, 4
    mov eax, eax
    add r8, rax
    jc .fail
    cmp r8, r11
    ja .fail
    ; width/height/depth/colors 共 16 字节，再加 4 字节图片长度
    mov rax, r11
    sub rax, r8
    cmp rax, 20
    jb .fail
    add r8, 16
    mov eax, [r10+r8]
    bswap eax
    add r8, 4
    test eax, eax
    jz .fail
    cmp eax, MAX_COVER_IMAGE_BYTES
    ja .fail
    mov r9d, eax
    mov edx, r11d
    sub edx, r8d
    cmp r9d, edx
    ja .fail
    lea rax, [r10+r8]
    mov edx, r9d
    ret
.fail:
    xor eax, eax
    ret

; ecx=BASS 流句柄；尝试 OGG/Opus Vorbis Comment 的 METADATA_BLOCK_PICTURE
; 两轮：先只接受 type=3（正面封面），再接受其它类型。成功 eax=1
cover_try_ogg_pictures:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x40
    mov r12d, ecx
    xor r13d, r13d
.pass_loop:
    mov ecx, r12d
    mov edx, BASS_TAG_OGG
    call [rel g_pBASS_ChannelGetTags]
    test rax, rax
    jz .next_pass
    mov rbx, rax
.entry_loop:
    cmp byte [rbx], 0
    je .next_pass
    xor edi, edi
.scan:
    cmp edi, MAX_OGG_B64_BYTES
    jge .next_pass
    cmp byte [rbx+rdi], 0
    je .scanned
    inc edi
    jmp .scan
.scanned:
    cmp edi, 23
    jb .next_full
    mov rcx, rbx
    mov edx, 22
    lea r8, [rel ogg_pic_key]
    mov r9d, 22
    call tag_key_match
    test eax, eax
    jz .next_full
    cmp byte [rbx+22], '='
    jne .next_full
    ; 在任何调用前算好下一条注释地址，避免失败路径依赖跨调用寄存器
    lea rax, [rbx+rdi+1]
    mov [rsp+0x28], rax
    lea rsi, [rbx+23]
    sub edi, 23
    test edi, edi
    jz .next_value
    cmp edi, MAX_OGG_B64_BYTES
    ja .next_value
    ; 分配上界：encoded*3/4+8，足够容纳解码输出
    mov eax, edi
    imul rax, rax, 3
    shr rax, 2
    add eax, 8
    cmp eax, MAX_OGG_PICTURE_BYTES+8
    jbe .cap_ok
    mov eax, MAX_OGG_PICTURE_BYTES+8
.cap_ok:
    mov [rsp+0x20], eax
    xor ecx, ecx
    mov edx, eax
    mov r8d, 0x3000
    mov r9d, 4
    call [__imp_VirtualAlloc]
    test rax, rax
    jz .next_value
    mov r15, rax
    mov [rsp+0x30], rax
    mov rcx, rsi
    mov edx, edi
    mov r8, r15
    mov r9d, [rsp+0x20]
    call cover_b64_decode
    test eax, eax
    jle .free_next
    mov [rsp+0x24], eax
    mov rcx, r15
    mov edx, [rsp+0x24]
    call cover_parse_flac_picture_block
    test rax, rax
    jz .free_next
    cmp r13d, 0
    jne .try_load
    cmp ecx, 3
    jne .free_next
.try_load:
    mov rcx, rax
    ; edx = 图片字节数
    call cover_load_mem_to_gcover
    test eax, eax
    jz .free_next
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, 0x8000
    call [__imp_VirtualFree]
    mov eax, 1
    jmp .done
.free_next:
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, 0x8000
    call [__imp_VirtualFree]
.next_value:
    mov rbx, [rsp+0x28]
    jmp .entry_loop
.next_full:
    lea rbx, [rbx+rdi+1]
    jmp .entry_loop
.next_pass:
    inc r13d
    cmp r13d, 2
    jl .pass_loop
    xor eax, eax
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

; 当前曲目没有自定义封面时，尝试从其内嵌标签（ID3v2/FLAC/MP4/OGG）提取封面到内存缩略图
cover_try_embedded:
    sub rsp, 0x68
    cmp dword [rel g_bass_ok], 0
    je .fail
    call current_track
    mov rdx, [rax+64]
    test rdx, rdx
    jz .fail
    mov [rsp+0x48], rdx
    xor ecx, ecx
    xor r8d, r8d
    xor r9d, r9d
    mov eax, 0x80200000
    mov [rsp+0x20], rax
    call [rel g_pBASS_StreamCreateFile]
    test eax, eax
    jz .fail
    mov [rsp+0x40], eax
    mov dword [rsp+0x58], 0
    mov ecx, eax
    mov edx, BASS_TAG_ID3V2
    call [rel g_pBASS_ChannelGetTags]
    test rax, rax
    jz .try_flac
    mov rcx, rax
    call cover_parse_id3v2_apic
    test eax, eax
    jz .try_flac
    mov dword [rsp+0x58], 1
    jmp .finish
.try_flac:
    mov ecx, [rsp+0x40]
    call cover_try_flac_pictures
    test eax, eax
    jz .try_mp4
    mov dword [rsp+0x58], 1
    jmp .finish
.try_mp4:
    mov ecx, [rsp+0x40]
    mov edx, BASS_TAG_MP4_COVERART
    call [rel g_pBASS_ChannelGetTags]
    test rax, rax
    jz .try_ogg
    mov rcx, [rax]
    test rcx, rcx
    jz .try_ogg
    mov edx, [rax+8]
    test edx, edx
    jz .try_ogg
    call cover_load_mem_to_gcover
    test eax, eax
    jz .try_ogg
    mov dword [rsp+0x58], 1
    jmp .finish
.try_ogg:
    mov ecx, [rsp+0x40]
    call cover_try_ogg_pictures
    test eax, eax
    jz .finish
    mov dword [rsp+0x58], 1
.finish:
    mov ecx, [rsp+0x40]
    call [rel g_pBASS_StreamFree]
    cmp dword [rsp+0x58], 0
    je .fail
    mov eax, 1
    add rsp, 0x68
    ret
.fail:
    xor eax, eax
    add rsp, 0x68
    ret

; rcx = BASS_TAG_ID3V2 返回的 ID3v2 标签指针；成功加载封面返回 1
; 支持 v2.2 PIC、v2.3/v2.4 APIC、扩展头、整体/帧级非同步、v2.4 数据长度指示符
cover_parse_id3v2_apic:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x50
    mov qword [rsp+0x28], 0
    mov qword [rsp+0x40], 0
    mov r12, rcx
    cmp byte [r12], 'I'
    jne .fail
    cmp byte [r12+1], 'D'
    jne .fail
    cmp byte [r12+2], '3'
    jne .fail
    movzx ebx, byte [r12+3]
    cmp ebx, 2
    jb .fail
    cmp ebx, 4
    ja .fail
    movzx eax, byte [r12+5]
    mov [rsp+0x30], eax
    lea rcx, [r12+6]
    call tag_size_syncsafe
    cmp eax, 0x1000000            ; 标签声明长度上限 16 MiB，防止损坏/恶意文件越界读取
    ja .fail
    lea r14, [r12+10]
    mov ecx, eax
    lea r15, [r14+rcx]
    ; 整体非同步：先去除整个标签体的 FF 00 填充，再按帧解析
    test dword [rsp+0x30], 0x80
    jz .body_sync_ok
    test eax, eax
    jz .fail
    mov rcx, r14
    mov edx, eax
    call tag_unsync_dup
    test rax, rax
    jz .fail
    mov [rsp+0x28], rax
    mov r14, rax
    mov ecx, edx
    lea r15, [r14+rcx]
    and dword [rsp+0x30], ~0x80
.body_sync_ok:
    cmp ebx, 2
    je .frames
    test dword [rsp+0x30], 0x40
    jz .frames
    lea rcx, [r14+4]
    cmp rcx, r15
    ja .fail
    mov rcx, r14
    cmp ebx, 3
    je .ext23
    call tag_size_syncsafe
    cmp eax, 6
    jb .fail
    lea r14, [r14+rax]
    jmp .ext_check
.ext23:
    call tag_size_be
    cmp eax, 6
    jb .fail
    lea r14, [r14+4+rax]
.ext_check:
    cmp r14, r15
    ja .fail
.frames:
    cmp r14, r15
    jae .fail
    cmp ebx, 2
    je .frame22
    lea rax, [r14+10]
    cmp rax, r15
    ja .fail
    cmp byte [r14], 0
    je .fail
    lea rcx, [r14+4]
    cmp ebx, 4
    je .f24_size
    call tag_size_be
    jmp .size_ok
.f24_size:
    call tag_size_syncsafe
.size_ok:
    mov [rsp+0x34], eax
    test eax, eax
    jz .fail
    lea rcx, [r14+10]
    mov edx, eax
    add rcx, rdx
    cmp rcx, r15
    ja .fail
    mov dword [rsp+0x4C], 10
    mov qword [rsp+0x40], 0
    lea rcx, [r14+10]
    mov [rsp+0x38], rcx
    mov [rsp+0x48], eax
    xor edx, edx
    cmp ebx, 4
    jne .v4_flags_done
    movzx edx, byte [r14+9]
.v4_flags_done:
    test edx, 1
    jz .no_dli
    cmp dword [rsp+0x48], 4
    jb .advance
    add qword [rsp+0x38], 4
    sub dword [rsp+0x48], 4
.no_dli:
    mov ecx, [rsp+0x30]
    test ecx, 0x80
    jnz .need_unsync
    test edx, 2
    jz .match
.need_unsync:
    mov rcx, [rsp+0x38]
    mov edx, [rsp+0x48]
    call tag_unsync_dup
    test rax, rax
    jz .advance
    mov [rsp+0x40], rax
    mov [rsp+0x38], rax
    mov [rsp+0x48], edx
.match:
    mov eax, [r14]
    cmp eax, 0x43495041      ; APIC
    jne .free_advance
    mov rsi, [rsp+0x38]
    mov edi, [rsp+0x48]
    cmp edi, 1
    jb .free_advance
    movzx r8d, byte [rsi]
    inc rsi
    dec edi
.mime_loop:
    test edi, edi
    jz .free_advance
    cmp byte [rsi], 0
    je .mime_done
    inc rsi
    dec edi
    jmp .mime_loop
.mime_done:
    inc rsi
    dec edi
    test edi, edi
    jz .free_advance
    inc rsi
    dec edi
    jmp .desc
.frame22:
    lea rax, [r14+6]
    cmp rax, r15
    ja .fail
    cmp byte [r14], 0
    je .fail
    lea rcx, [r14+3]
    call tag_size_be24
    mov [rsp+0x34], eax
    test eax, eax
    jz .fail
    lea rcx, [r14+6]
    mov edx, eax
    add rcx, rdx
    cmp rcx, r15
    ja .fail
    mov dword [rsp+0x4C], 6
    mov qword [rsp+0x40], 0
    lea rcx, [r14+6]
    mov [rsp+0x38], rcx
    mov [rsp+0x48], eax
    test dword [rsp+0x30], 0x80
    jz .f22_match
    mov rcx, [rsp+0x38]
    mov edx, [rsp+0x48]
    call tag_unsync_dup
    test rax, rax
    jz .advance
    mov [rsp+0x40], rax
    mov [rsp+0x38], rax
    mov [rsp+0x48], edx
.f22_match:
    cmp byte [r14], 'P'
    jne .free_advance
    cmp byte [r14+1], 'I'
    jne .free_advance
    cmp byte [r14+2], 'C'
    jne .free_advance
    mov rsi, [rsp+0x38]
    mov edi, [rsp+0x48]
    cmp edi, 4
    jb .free_advance
    movzx r8d, byte [rsi]
    add rsi, 4
    sub edi, 4
    test edi, edi
    jz .free_advance
    inc rsi
    dec edi
.desc:
    test edi, edi
    jz .free_advance
    cmp r8d, 1
    je .desc_wide
    cmp r8d, 2
    je .desc_wide
.desc_byte:
    test edi, edi
    jz .free_advance
    cmp byte [rsi], 0
    je .desc_byte_end
    inc rsi
    dec edi
    jmp .desc_byte
.desc_byte_end:
    inc rsi
    dec edi
    jmp .image
.desc_wide:
    cmp edi, 2
    jb .free_advance
    cmp word [rsi], 0
    je .desc_wide_end
    add rsi, 2
    sub edi, 2
    jmp .desc_wide
.desc_wide_end:
    add rsi, 2
    sub edi, 2
.image:
    test edi, edi
    jle .free_advance
    mov rcx, rsi
    mov edx, edi
    call cover_load_mem_to_gcover
    test eax, eax
    jz .free_advance
    mov rcx, [rsp+0x40]
    test rcx, rcx
    jz .ok
    call [__imp_GlobalFree]
.ok:
    mov eax, 1
    jmp .ret
.free_advance:
    mov rcx, [rsp+0x40]
    test rcx, rcx
    jz .advance
    call [__imp_GlobalFree]
    mov qword [rsp+0x40], 0
.advance:
    mov eax, [rsp+0x34]
    mov ecx, [rsp+0x4C]
    lea r14, [r14+rcx]
    add r14, rax
    jmp .frames
.fail:
    mov rcx, [rsp+0x40]
    test rcx, rcx
    jz .fail_ret
    call [__imp_GlobalFree]
.fail_ret:
    xor eax, eax
.ret:
    mov [rsp+0x24], eax
    mov rcx, [rsp+0x28]
    test rcx, rcx
    jz .ret_clean
    call [__imp_GlobalFree]
.ret_clean:
    mov eax, [rsp+0x24]
    add rsp, 0x50
    pop r15
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; 将源 GpImage 缩放为缩略图并释放源图；rcx=源图, edx=w, r8d=h -> rax=缩略图
cover_make_thumb:
    sub rsp, 0x48
    mov [rsp+0x30], rcx
    mov [rsp+0x38], edx
    mov [rsp+0x3C], r8d
    mov qword [rsp+0x40], 0
    mov qword [rsp+0x20], 0
    mov qword [rsp+0x28], 0
    lea r9, [rsp+0x40]
    call [__imp_GdipGetImageThumbnail]
    test eax, eax
    jnz .fail
    mov rax, [rsp+0x40]
    test rax, rax
    jz .fail
    mov rcx, [rsp+0x30]
    call [__imp_GdipDisposeImage]
    mov rax, [rsp+0x40]
    add rsp, 0x48
    ret
.fail:
    mov rcx, [rsp+0x30]
    call [__imp_GdipDisposeImage]
    xor eax, eax
    add rsp, 0x48
    ret

; 从文件加载并直接生成缩略图；rcx=路径, edx=w, r8d=h -> rax=GpImage*
cover_load_thumb_file:
    sub rsp, 0x78
    mov [rsp+0x38], rcx
    mov [rsp+0x40], edx
    mov [rsp+0x44], r8d
    mov qword [rsp+0x50], 0
    ; 先检查源文件大小，避免异常大图一次性解码
    mov edx, 0x80000000
    mov r8d, 7
    xor r9d, r9d
    mov qword [rsp+0x20], 3
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .fail
    mov [rsp+0x48], rax
    mov dword [rsp+0x4C], 0
    mov rcx, rax
    lea rdx, [rsp+0x4C]
    call [__imp_GetFileSize]
    mov [rsp+0x54], eax
    mov rcx, [rsp+0x48]
    call [__imp_CloseHandle]
    cmp dword [rsp+0x4C], 0
    jne .fail
    mov eax, [rsp+0x54]
    test eax, eax
    jz .fail
    cmp eax, MAX_COVER_IMAGE_BYTES
    ja .fail
    mov rcx, [rsp+0x38]
    lea rdx, [rsp+0x50]
    call [__imp_GdipCreateBitmapFromFile]
    test eax, eax
    jnz .fail
    mov rcx, [rsp+0x50]
    test rcx, rcx
    jz .fail
    mov dword [rsp+0x58], 0
    mov dword [rsp+0x5C], 0
    mov rcx, [rsp+0x50]
    lea rdx, [rsp+0x58]
    call [__imp_GdipGetImageWidth]
    test eax, eax
    jnz .fail_dispose
    mov rcx, [rsp+0x50]
    lea rdx, [rsp+0x5C]
    call [__imp_GdipGetImageHeight]
    test eax, eax
    jnz .fail_dispose
    mov eax, [rsp+0x58]
    test eax, eax
    jz .fail_dispose
    cmp eax, MAX_COVER_DIM
    ja .fail_dispose
    mov ecx, [rsp+0x5C]
    test ecx, ecx
    jz .fail_dispose
    cmp ecx, MAX_COVER_DIM
    ja .fail_dispose
    imul rax, rcx
    cmp rax, MAX_COVER_PIXELS
    ja .fail_dispose
    mov rcx, [rsp+0x50]
    mov edx, [rsp+0x40]
    mov r8d, [rsp+0x44]
    call cover_make_thumb
    add rsp, 0x78
    ret
.fail_dispose:
    mov rcx, [rsp+0x50]
    test rcx, rcx
    jz .fail
    call [__imp_GdipDisposeImage]
.fail:
    xor eax, eax
    add rsp, 0x78
    ret

; 从内存图片字节生成缩略图（不落盘）；rcx=数据, edx=长度, r8d=w, r9d=h -> rax=GpImage*
; 栈布局：0x20 源指针(qword)、0x28 长度、0x2C 宽、0x30 高、0x38 已写字节、0x40 IStream、0x48 位图、0x50 结果
cover_load_mem_thumb:
    push rdi
    push rsi
    sub rsp, 0x58
    test edx, edx
    jle .fail
    cmp edx, MAX_COVER_IMAGE_BYTES
    ja .fail
    mov [rsp+0x20], rcx
    mov [rsp+0x28], edx
    mov [rsp+0x2C], r8d
    mov [rsp+0x30], r9d
    mov qword [rsp+0x38], 0
    mov qword [rsp+0x40], 0
    mov qword [rsp+0x48], 0
    mov qword [rsp+0x50], 0
    ; 空 HGLOBAL 由流对象自行分配和扩容，再把图片字节写入流；
    ; 避免预先创建 HGLOBAL 在部分 OGG 封面路径触发流创建失败。
    ; SHCreateMemStream 直接由内存字节建立只读内存流，避免 HGLOBAL 所有权转移差异
    ; 独立虚拟内存页承载不可信图片数据，不与进程堆元数据混放
    mov rcx, [rsp+0x20]
    mov edx, [rsp+0x28]
    call [__imp_SHCreateMemStream]
    test rax, rax
    jz .fail
    mov [rsp+0x40], rax
    mov rcx, rax
    lea rdx, [rsp+0x48]
    call [__imp_GdipCreateBitmapFromStream]
    test eax, eax
    jnz .fail_release
    mov rcx, [rsp+0x48]
    test rcx, rcx
    jz .fail_release
    mov edx, [rsp+0x2C]
    mov r8d, [rsp+0x30]
    call cover_make_thumb      ; 同时释放源 GpImage
    mov [rsp+0x50], rax
    mov rcx, [rsp+0x40]
    test rcx, rcx
    jz .ret_result
    mov rax, [rcx]
    call qword [rax+16]        ; IStream::Release
.ret_result:
    mov rax, [rsp+0x50]
    add rsp, 0x58
    pop rsi
    pop rdi
    ret
.fail_release:
    mov rcx, [rsp+0x40]
    test rcx, rcx
    jz .release_bitmap
    mov rax, [rcx]
    call qword [rax+16]
    mov qword [rsp+0x40], 0
.release_bitmap:
    mov rcx, [rsp+0x48]
    test rcx, rcx
    jz .fail
    call [__imp_GdipDisposeImage]
.fail:
    xor eax, eax
    add rsp, 0x58
    pop rsi
    pop rdi
    ret

; 从内存封面加载到 g_cover_img；返回 eax=1 成功
cover_load_mem_to_gcover:
    sub rsp, 0x28
    mov r8d, 96
    mov r9d, 96
    call cover_load_mem_thumb
    test rax, rax
    jz .fail
    mov [rel g_cover_img], rax
    mov eax, 1
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

; 确保当前曲目封面已加载；返回 GpImage*，无图返回 0
cover_prepare_current:
    sub rsp, 0x48
    cmp dword [rel g_gdiplus_ok], 0
    je .none
    mov eax, [rel g_current]
    cmp eax, [rel g_cover_track]
    je .cached
    call cover_dispose
    mov eax, [rel g_current]
    mov [rel g_cover_track], eax
    call metadata_cover_ptr
    test rax, rax
    jz .try_embed
    mov rcx, rax
    mov edx, 96
    mov r8d, 96
    call cover_load_thumb_file
    test rax, rax
    jz .none
    mov [rel g_cover_img], rax
    jmp .done
.try_embed:
    call cover_try_embedded
    test eax, eax
    jz .none
    mov rax, [rel g_cover_img]
    jmp .done
.cached:
    mov rax, [rel g_cover_img]
    jmp .done
.none:
    mov qword [rel g_cover_img], 0
    xor eax, eax
.done:
    add rsp, 0x48
    ret

; ============================================================
; 封面位图缓存：GDI+ 仅缓存失效时渲染，高频绘制改用 BitBlt
; ============================================================
cover_src_dc_ensure:
    sub rsp, 0x28
    cmp qword [rel g_cover_src_dc], 0
    jne .done
    mov rcx, [rel g_window_dc]
    test rcx, rcx
    jz .fail
    call [__imp_CreateCompatibleDC]
    test rax, rax
    jz .fail
    mov [rel g_cover_src_dc], rax
    mov rcx, [rel g_window_dc]
    mov edx, 1
    mov r8d, 1
    call [__imp_CreateCompatibleBitmap]
    test rax, rax
    jz .fail_dc
    mov [rel g_cover_src_stock], rax
    mov rcx, [rel g_cover_src_dc]
    mov rdx, rax
    call [__imp_SelectObject]
    mov [rel g_cover_src_orig], rax
    mov rax, [rel g_cover_src_stock]
    mov [rel g_cover_src_sel], rax
.done:
    add rsp, 0x28
    ret
.fail_dc:
    mov rcx, [rel g_cover_src_dc]
    call [__imp_DeleteDC]
    mov qword [rel g_cover_src_dc], 0
.fail:
    add rsp, 0x28
    ret

; rcx=需要释放的缓存 HBITMAP（0 忽略）
cover_free_cached_bmp:
    sub rsp, 0x28
    test rcx, rcx
    jz .done
    mov [rsp+0x20], rcx
    cmp qword [rel g_cover_src_dc], 0
    je .del
    cmp rcx, [rel g_cover_src_sel]
    jne .del
    mov rcx, [rel g_cover_src_dc]
    mov rdx, [rel g_cover_src_stock]
    call [__imp_SelectObject]
    mov rax, [rel g_cover_src_stock]
    mov [rel g_cover_src_sel], rax
.del:
    mov rcx, [rsp+0x20]
    call [__imp_DeleteObject]
.done:
    add rsp, 0x28
    ret

cover_cache_free_current:
    sub rsp, 0x28
    mov rcx, [rel g_cover_bmp]
    test rcx, rcx
    jz .clear
    call cover_free_cached_bmp
.clear:
    mov qword [rel g_cover_bmp], 0
    mov dword [rel g_cover_bmp_track], -1
    add rsp, 0x28
    ret

; ecx=歌单索引
playlist_cover_cache_free_index:
    sub rsp, 0x28
    cmp ecx, MAX_USER_PLAYLISTS
    jae .done
    mov [rsp+0x20], ecx
    mov eax, ecx
    lea rdx, [rel g_pl_cover_bmp]
    mov rcx, [rdx+rax*8]
    test rcx, rcx
    jz .clear
    call cover_free_cached_bmp
.clear:
    mov ecx, [rsp+0x20]
    lea rdx, [rel g_pl_cover_bmp]
    mov qword [rdx+rcx*8], 0
    lea rdx, [rel g_pl_cover_bmp_dpi]
    mov dword [rdx+rcx*4], 0
    lea rdx, [rel g_pl_cover_bmp_bg]
    mov dword [rdx+rcx*4], 0
.done:
    add rsp, 0x28
    ret

cover_cache_shutdown:
    sub rsp, 0x28
    call cover_cache_free_current
    mov dword [rsp+0x20], 0
.loop:
    mov ecx, [rsp+0x20]
    cmp ecx, MAX_USER_PLAYLISTS
    jge .close
    call playlist_cover_cache_free_index
    inc dword [rsp+0x20]
    jmp .loop
.close:
    cmp qword [rel g_cover_src_dc], 0
    je .done
    mov rcx, [rel g_cover_src_dc]
    mov rdx, [rel g_cover_src_orig]
    call [__imp_SelectObject]
    mov rcx, [rel g_cover_src_stock]
    test rcx, rcx
    jz .del_dc
    call [__imp_DeleteObject]
    mov qword [rel g_cover_src_stock], 0
.del_dc:
    mov rcx, [rel g_cover_src_dc]
    call [__imp_DeleteDC]
    mov qword [rel g_cover_src_dc], 0
    mov qword [rel g_cover_src_sel], 0
.done:
    add rsp, 0x28
    ret

; rcx=GpImage*, edx=physW, r8d=physH, r9d=radiusPhys, r10d=bgColorref -> rax=HBITMAP
cover_render_bmp:
    sub rsp, 0x98
    mov [rsp+0x50], rcx
    mov [rsp+0x58], edx
    mov [rsp+0x5C], r8d
    mov [rsp+0x60], r9d
    mov [rsp+0x64], r10d
    mov rcx, [rel g_window_dc]
    test rcx, rcx
    jz .fail
    mov edx, [rsp+0x58]
    mov r8d, [rsp+0x5C]
    call [__imp_CreateCompatibleBitmap]
    test rax, rax
    jz .fail
    mov [rsp+0x68], rax
    mov rcx, [rel g_window_dc]
    call [__imp_CreateCompatibleDC]
    test rax, rax
    jz .fail_del_bmp
    mov [rsp+0x70], rax
    mov rcx, rax
    mov rdx, [rsp+0x68]
    call [__imp_SelectObject]
    mov [rsp+0x78], rax
    mov ecx, [rsp+0x64]
    call get_solid_brush
    mov [rsp+0x80], rax
    mov dword [rsp+0x30], 0
    mov dword [rsp+0x34], 0
    mov eax, [rsp+0x58]
    mov [rsp+0x38], eax
    mov eax, [rsp+0x5C]
    mov [rsp+0x3C], eax
    mov rcx, [rsp+0x70]
    lea rdx, [rsp+0x30]
    mov r8, [rsp+0x80]
    call [__imp_FillRect]
    mov rcx, [rsp+0x70]
    lea rdx, [rsp+0x88]
    mov qword [rsp+0x88], 0
    call [__imp_GdipCreateFromHDC]
    test eax, eax
    jnz .finish_dc
    mov rcx, [rsp+0x88]
    mov edx, 7
    call [__imp_GdipSetInterpolationMode]
    xor ecx, ecx
    xor edx, edx
    mov r8d, [rsp+0x58]
    inc r8d
    mov r9d, [rsp+0x5C]
    inc r9d
    mov eax, [rsp+0x60]
    mov [rsp+0x20], rax
    mov [rsp+0x28], rax
    call [__imp_CreateRoundRectRgn]
    mov [rsp+0x90], rax
    test rax, rax
    jz .no_clip
    mov rcx, [rsp+0x88]
    mov rdx, rax
    xor r8d, r8d
    call [__imp_GdipSetClipHrgn]
.no_clip:
    mov rcx, [rsp+0x88]
    mov rdx, [rsp+0x50]
    xor r8d, r8d
    xor r9d, r9d
    mov eax, [rsp+0x58]
    mov [rsp+0x20], rax
    mov eax, [rsp+0x5C]
    mov [rsp+0x28], rax
    call [__imp_GdipDrawImageRectI]
    mov rcx, [rsp+0x88]
    call [__imp_GdipResetClip]
    mov rcx, [rsp+0x90]
    test rcx, rcx
    jz .no_del_rgn
    call [__imp_DeleteObject]
.no_del_rgn:
    mov rcx, [rsp+0x88]
    call [__imp_GdipDeleteGraphics]
.finish_dc:
    mov rcx, [rsp+0x70]
    mov rdx, [rsp+0x78]
    call [__imp_SelectObject]
    mov rcx, [rsp+0x70]
    call [__imp_DeleteDC]
    mov rax, [rsp+0x68]
    add rsp, 0x98
    ret
.fail_del_bmp:
    mov rcx, [rsp+0x68]
    call [__imp_DeleteObject]
.fail:
    xor eax, eax
    add rsp, 0x98
    ret

; rcx=HBITMAP, edx=physX, r8d=physY, r9d=physW, r10d=physH
cover_blit_bmp:
    sub rsp, 0x58
    mov [rsp+0x30], rcx
    mov [rsp+0x38], edx
    mov [rsp+0x3C], r8d
    mov [rsp+0x40], r9d
    mov [rsp+0x44], r10d
    call cover_src_dc_ensure
    cmp qword [rel g_cover_src_dc], 0
    je .fail
    mov rax, [rsp+0x30]
    cmp rax, [rel g_cover_src_sel]
    je .selected
    mov rcx, [rel g_cover_src_dc]
    mov rdx, rax
    call [__imp_SelectObject]
    mov rax, [rsp+0x30]
    mov [rel g_cover_src_sel], rax
.selected:
    mov rcx, [rel g_draw_dc]
    call dpi_mapping_reset
    mov rcx, [rel g_draw_dc]
    mov edx, [rsp+0x38]
    mov r8d, [rsp+0x3C]
    mov r9d, [rsp+0x40]
    mov eax, [rsp+0x44]
    mov [rsp+0x20], rax
    mov rax, [rel g_cover_src_dc]
    mov [rsp+0x28], rax
    mov qword [rsp+0x30], 0
    mov qword [rsp+0x38], 0
    mov qword [rsp+0x40], SRCCOPY
    call [__imp_BitBlt]
    mov rcx, [rel g_draw_dc]
    call dpi_mapping_apply
    add rsp, 0x58
    ret
.fail:
    add rsp, 0x58
    ret

; rcx=x, edx=y, r8d=w, r9d=h；成功返回 1
cover_draw_current:
    sub rsp, 0x88
    mov [rsp+0x30], ecx
    mov [rsp+0x34], edx
    mov [rsp+0x38], r8d
    mov [rsp+0x3C], r9d
    call cover_prepare_current
    test rax, rax
    jz .fail
    mov [rsp+0x50], rax
    mov ecx, [rsp+0x30]
    call dpi_scale_value
    mov [rsp+0x30], eax
    mov ecx, [rsp+0x34]
    call dpi_scale_value
    mov [rsp+0x34], eax
    mov ecx, [rsp+0x38]
    call dpi_scale_value
    mov [rsp+0x58], eax
    mov ecx, [rsp+0x3C]
    call dpi_scale_value
    mov [rsp+0x5C], eax
    cmp qword [rel g_cover_bmp], 0
    je .rebuild
    mov eax, [rel g_cover_bmp_track]
    cmp eax, [rel g_current]
    jne .rebuild
    mov eax, [rel g_cover_bmp_dpi]
    cmp eax, [rel g_dpi]
    jne .rebuild
    mov eax, [rel g_cover_bmp_bg]
    cmp eax, [rel g_clr_content]
    jne .rebuild
    mov eax, [rel g_cover_bmp_w]
    cmp eax, [rsp+0x58]
    jne .rebuild
    mov eax, [rel g_cover_bmp_h]
    cmp eax, [rsp+0x5C]
    je .blit
.rebuild:
    call cover_cache_free_current
    mov ecx, 10
    call dpi_scale_value
    mov r9d, eax
    mov rcx, [rsp+0x50]
    mov edx, [rsp+0x58]
    mov r8d, [rsp+0x5C]
    mov r10d, [rel g_clr_content]
    call cover_render_bmp
    test rax, rax
    jz .fail
    mov [rel g_cover_bmp], rax
    mov eax, [rel g_current]
    mov [rel g_cover_bmp_track], eax
    mov eax, [rel g_dpi]
    mov [rel g_cover_bmp_dpi], eax
    mov eax, [rel g_clr_content]
    mov [rel g_cover_bmp_bg], eax
    mov eax, [rsp+0x58]
    mov [rel g_cover_bmp_w], eax
    mov eax, [rsp+0x5C]
    mov [rel g_cover_bmp_h], eax
.blit:
    mov rcx, [rel g_cover_bmp]
    mov edx, [rsp+0x30]
    mov r8d, [rsp+0x34]
    mov r9d, [rsp+0x58]
    mov r10d, [rsp+0x5C]
    call cover_blit_bmp
    mov eax, 1
    add rsp, 0x88
    ret
.fail:
    xor eax, eax
    add rsp, 0x88
    ret

; ============================================================
; 歌单侧栏封面缓存与圆角绘制
; ============================================================
; ecx = 歌单索引；释放缓存图像并重置状态
playlist_cover_dispose_index:
    sub rsp, 0x28
    cmp ecx, MAX_USER_PLAYLISTS
    jae .done
    mov [rsp+0x20], ecx
    mov eax, ecx
    lea rdx, [rel g_pl_cover_img]
    mov rcx, [rdx+rax*8]
    test rcx, rcx
    jz .clear
    call [__imp_GdipDisposeImage]
.clear:
    mov ecx, [rsp+0x20]
    lea rdx, [rel g_pl_cover_img]
    mov qword [rdx+rcx*8], 0
    lea rdx, [rel g_pl_cover_state]
    mov dword [rdx+rcx*4], 0
    call playlist_cover_cache_free_index
.done:
    add rsp, 0x28
    ret

playlist_covers_dispose_all:
    sub rsp, 0x28
    mov dword [rsp+0x20], 0
.loop:
    mov ecx, [rsp+0x20]
    cmp ecx, MAX_USER_PLAYLISTS
    jge .done
    call playlist_cover_dispose_index
    inc dword [rsp+0x20]
    jmp .loop
.done:
    add rsp, 0x28
    ret

; ecx = 歌单索引；返回 GpImage*，无封面或加载失败返回 0
playlist_cover_prepare:
    sub rsp, 0x48
    mov [rsp+0x20], ecx
    cmp ecx, MAX_USER_PLAYLISTS
    jae .fail
    cmp ecx, [rel g_user_playlist_count]
    jae .fail
    cmp dword [rel g_gdiplus_ok], 0
    je .fail
    lea rdx, [rel g_pl_cover_state]
    mov eax, [rdx+rcx*4]
    cmp eax, 1
    je .cached
    cmp eax, 2
    je .fail
    mov eax, ecx
    imul eax, eax, PLAYLIST_COVER_BYTES
    lea rdx, [rel g_user_playlist_covers]
    add rdx, rax
    cmp word [rdx], 0
    je .mark_fail
    mov rcx, rdx
    mov edx, 64
    mov r8d, 64
    call cover_load_thumb_file
    test rax, rax
    jz .mark_fail
    mov ecx, [rsp+0x20]
    lea rdx, [rel g_pl_cover_img]
    mov [rdx+rcx*8], rax
    lea rdx, [rel g_pl_cover_state]
    mov dword [rdx+rcx*4], 1
    add rsp, 0x48
    ret
.cached:
    lea rdx, [rel g_pl_cover_img]
    mov rax, [rdx+rcx*8]
    add rsp, 0x48
    ret
.mark_fail:
    mov ecx, [rsp+0x20]
    lea rdx, [rel g_pl_cover_state]
    mov dword [rdx+rcx*4], 2
.fail:
    xor eax, eax
    add rsp, 0x48
    ret

; ecx=歌单索引, edx=x, r8d=y, r9d=size；成功返回 1
playlist_cover_draw_item:
    sub rsp, 0x78
    mov [rsp+0x2C], ecx
    mov [rsp+0x30], edx
    mov [rsp+0x34], r8d
    mov [rsp+0x38], r9d
    call playlist_cover_prepare
    test rax, rax
    jz .fail
    mov [rsp+0x50], rax
    mov ecx, [rsp+0x30]
    call dpi_scale_value
    mov [rsp+0x30], eax
    mov ecx, [rsp+0x34]
    call dpi_scale_value
    mov [rsp+0x34], eax
    mov ecx, [rsp+0x38]
    call dpi_scale_value
    mov [rsp+0x58], eax
    mov ecx, [rsp+0x2C]
    lea rdx, [rel g_pl_cover_bmp]
    mov rax, [rdx+rcx*8]
    test rax, rax
    jz .rebuild
    lea rdx, [rel g_pl_cover_bmp_dpi]
    mov eax, [rdx+rcx*4]
    cmp eax, [rel g_dpi]
    jne .rebuild
    lea rdx, [rel g_pl_cover_bmp_bg]
    mov eax, [rdx+rcx*4]
    cmp eax, [rel g_clr_sidebar]
    je .blit
.rebuild:
    mov ecx, [rsp+0x2C]
    call playlist_cover_cache_free_index
    mov ecx, 4
    call dpi_scale_value
    mov r9d, eax
    mov rcx, [rsp+0x50]
    mov edx, [rsp+0x58]
    mov r8d, [rsp+0x58]
    mov r10d, [rel g_clr_sidebar]
    call cover_render_bmp
    test rax, rax
    jz .fail
    mov ecx, [rsp+0x2C]
    lea rdx, [rel g_pl_cover_bmp]
    mov [rdx+rcx*8], rax
    lea rdx, [rel g_pl_cover_bmp_dpi]
    mov eax, [rel g_dpi]
    mov [rdx+rcx*4], eax
    lea rdx, [rel g_pl_cover_bmp_bg]
    mov eax, [rel g_clr_sidebar]
    mov [rdx+rcx*4], eax
.blit:
    mov ecx, [rsp+0x2C]
    lea rdx, [rel g_pl_cover_bmp]
    mov rcx, [rdx+rcx*8]
    mov edx, [rsp+0x30]
    mov r8d, [rsp+0x34]
    mov r9d, [rsp+0x58]
    mov r10d, [rsp+0x58]
    call cover_blit_bmp
    mov eax, 1
    add rsp, 0x78
    ret
.fail:
    xor eax, eax
    add rsp, 0x78
    ret
