; ============================================================
; 标题栏搜索
; ============================================================
global g_search_len, g_search_text
SEARCH_HISTORY_MAGIC      equ 0x48435253
SEARCH_HISTORY_VERSION    equ 1
SEARCH_HISTORY_MAX        equ 8
SEARCH_HISTORY_STRIDE     equ SEARCH_HISTORY_TERM_CAPACITY_CHARS*2
SEARCH_HISTORY_FILE_BYTES equ 1040
GCS_COMPSTR   equ 0x0008
GCS_RESULTSTR equ 0x0800

section .bss
g_search_active resd 1
g_search_len    resd 1
g_search_text   resb SEARCH_TERM_CAPACITY_CHARS*2
g_ime_comp      resb 512
g_search_display resb 1024
g_search_history_path resb MEDIA_PATH_CAPACITY_CHARS*2
g_search_history_buf resb 1040
; 搜索增强：只保存匹配用的规范化副本，不改变上面的原始查询缓冲。
g_search_match_query resw SEARCH_TERM_CAPACITY_CHARS
g_search_match_query_len resd 1
g_search_match_ready resd 1
g_search_match_field resw SEARCH_NORM_CAP_UNITS

section .text

search_clear_state:
    mov dword [rel g_search_len], 0
    mov dword [rel g_search_active], 0
    mov word [rel g_search_text], 0
    mov word [rel g_ime_comp], 0
    ret

ime_composition_start:
    sub rsp, 0x88
    mov word [rel g_ime_comp], 0
    cmp dword [rel g_search_active], 0
    je .done
    mov rcx, [rel g_hwnd]
    call [__imp_ImmGetContext]
    test rax, rax
    jz .done
    mov [rsp+0x40], rax
    mov dword [rsp+0x48], 0x0002
    mov eax, [rel g_clientW]
    shr eax, 1
    sub eax, 170
    mov ecx, eax
    call dpi_scale_value
    mov [rsp+0x4C], eax
    mov ecx, 32
    call dpi_scale_value
    mov [rsp+0x50], eax
    mov dword [rsp+0x54], 0
    mov dword [rsp+0x58], 0
    mov dword [rsp+0x5C], 0
    mov dword [rsp+0x60], 0
    mov rcx, [rsp+0x40]
    lea rdx, [rsp+0x48]
    call [__imp_ImmSetCompositionWindow]
    mov rcx, [rel g_hwnd]
    mov rdx, [rsp+0x40]
    call [__imp_ImmReleaseContext]
.done:
    add rsp, 0x88
    ret

ime_composition_update:
    sub rsp, 0x58
    mov [rsp+0x48], ecx
    cmp dword [rel g_search_active], 0
    je .clear_only
    mov rcx, [rel g_hwnd]
    call [__imp_ImmGetContext]
    test rax, rax
    jz .done
    mov [rsp+0x40], rax
    test dword [rsp+0x48], GCS_COMPSTR
    jz .check_result
    mov rcx, [rsp+0x40]
    mov edx, GCS_COMPSTR
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_ImmGetCompositionStringW]
    test eax, eax
    jle .comp_clear
    mov ecx, eax
    cmp ecx, 510
    jle .comp_len_ok
    mov ecx, 510
.comp_len_ok:
    mov [rsp+0x4C], ecx
    mov rcx, [rsp+0x40]
    mov edx, GCS_COMPSTR
    lea r8, [rel g_ime_comp]
    mov r9d, [rsp+0x4C]
    call [__imp_ImmGetCompositionStringW]
    test eax, eax
    js .comp_clear
    cmp eax, 510
    jle .comp_store
    mov eax, 510
.comp_store:
    lea rdx, [rel g_ime_comp]
    mov word [rdx+rax], 0
    jmp .check_result
.comp_clear:
    mov word [rel g_ime_comp], 0
.check_result:
    test dword [rsp+0x48], GCS_RESULTSTR
    jz .release
    mov word [rel g_ime_comp], 0
.release:
    mov rcx, [rel g_hwnd]
    mov rdx, [rsp+0x40]
    call [__imp_ImmReleaseContext]
    jmp .invalidate
.clear_only:
    mov word [rel g_ime_comp], 0
.invalidate:
    mov rcx, [rel g_hwnd]
    xor edx, edx
    xor r8d, r8d
    call [__imp_InvalidateRect]
.done:
    add rsp, 0x58
    ret

ime_composition_end:
    sub rsp, 0x28
    mov word [rel g_ime_comp], 0
    mov rcx, [rel g_hwnd]
    xor edx, edx
    xor r8d, r8d
    call [__imp_InvalidateRect]
    add rsp, 0x28
    ret

search_refresh:
    sub rsp, 0x28
    cmp dword [rel g_view], VIEW_SETTINGS
    je .settings
    mov dword [rel g_scroll_top], 0
    mov dword [rel g_hover_row], -1
    call rebuild_view
    call layout_update
    call invalidate_window
    jmp .done
.settings:
    call settings_update_search
    call invalidate_window
.done:
    add rsp, 0x28
    ret

; 输入一个 UTF-16 字符；在不聚焦搜索框时忽略
search_char:
    sub rsp, 0x28
    cmp dword [rel g_search_active], 0
    je .done
    cmp ecx, 13
    je .enter
    cmp ecx, 27
    je .escape
    cmp ecx, 8
    je .backspace
    cmp ecx, 32
    jl .done
    cmp ecx, 127
    je .done
    ; 修复 历史校验/历史校验：保证搜索框始终是合法 UTF-16，不写入孤立代理项
    cmp ecx, 0xD800
    jb .char_regular
    cmp ecx, 0xDBFF
    jbe .char_high
    cmp ecx, 0xDFFF
    jbe .char_low
    jmp .char_regular
.char_high:
    ; 高位代理项需要为低位代理项和 NUL 预留 2 个码元
    cmp dword [rel g_search_len], SEARCH_TERM_CAPACITY_CHARS-2
    jge .done
    jmp .char_regular
.char_low:
    ; 低位代理项只有在已存高位代理项时才接受
    mov eax, [rel g_search_len]
    test eax, eax
    jz .done
    lea rdx, [rel g_search_text]
    movzx eax, word [rdx+rax*2-2]
    cmp eax, 0xD800
    jb .done
    cmp eax, 0xDBFF
    ja .done
.char_regular:
    cmp dword [rel g_search_len], SEARCH_TERM_CAPACITY_CHARS-1
    jge .done
    mov eax, [rel g_search_len]
    lea rdx, [rel g_search_text]
    mov [rdx+rax*2], cx
    inc eax
    mov [rel g_search_len], eax
    mov word [rdx+rax*2], 0
    call search_refresh
    jmp .done
.backspace:
    mov eax, [rel g_search_len]
    test eax, eax
    jz .done
    dec eax
    lea rdx, [rel g_search_text]
    ; 修复 历史回归/历史校验：若删掉的是低位代理项且前一位是高位代理项，一次删除两个码元
    movzx ecx, word [rdx+rax*2]
    cmp ecx, 0xDC00
    jb .bs_cut
    cmp ecx, 0xDFFF
    ja .bs_cut
    test eax, eax
    jz .bs_cut
    movzx ecx, word [rdx+rax*2-2]
    cmp ecx, 0xD800
    jb .bs_cut
    cmp ecx, 0xDBFF
    ja .bs_cut
    dec eax
.bs_cut:
    mov [rel g_search_len], eax
    mov word [rdx+rax*2], 0
    call search_refresh
    jmp .done
.enter:
    cmp dword [rel g_search_len], 0
    je .enter_deactivate
    cmp dword [rel g_view], VIEW_SETTINGS
    je .enter_deactivate
    lea rcx, [rel g_search_text]
    call search_history_add
  .enter_deactivate:
  mov dword [rel g_search_active], 0
  mov word [rel g_ime_comp], 0
  call invalidate_window
    jmp .done
  .escape:
  mov dword [rel g_search_len], 0
  mov dword [rel g_search_active], 0
  mov word [rel g_search_text], 0
  mov word [rel g_ime_comp], 0
  call search_refresh
.done:
    add rsp, 0x28
    ret

; rcx=haystack, rdx=needle；返回 eax=1 表示包含
; 修复 稳定ID侧存/历史校验：改用 CompareStringOrdinal(TRUE) 做 Unicode 序数不区分大小写匹配
wcs_contains_ci:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x40
    mov rbx, rcx
    mov rsi, rdx
    xor edi, edi
.nlen:
    movzx eax, word [rsi+rdi*2]
    test eax, eax
    jz .nlen_done
    inc edi
    jmp .nlen
.nlen_done:
    test edi, edi
    jz .found
    xor ecx, ecx
.hlen:
    movzx eax, word [rbx+rcx*2]
    test eax, eax
    jz .hlen_done
    inc ecx
    jmp .hlen
.hlen_done:
    cmp ecx, edi
    jb .not_found
    sub ecx, edi
    mov [rsp+0x30], ecx
    mov dword [rsp+0x34], 0
.loop:
    mov eax, [rsp+0x34]
    cmp eax, [rsp+0x30]
    ja .not_found
    lea rcx, [rbx+rax*2]
    mov edx, edi
    mov r8, rsi
    mov r9d, edi
    mov qword [rsp+0x20], 1
    call [__imp_CompareStringOrdinal]
    cmp eax, 2
    je .found
    inc dword [rsp+0x34]
    jmp .loop
.found:
    mov eax, 1
    jmp .ret
.not_found:
    xor eax, eax
.ret:
    add rsp, 0x40
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=已规范化 haystack；edx=码元数
; r8=已规范化 needle；r9d=码元数。只读比较，返回 1/0。
; 起点只落在完整代理对的边界；调用者保证两份输入已经由 core 验证。
search_match_contains_ready:
    test rcx, rcx
    jz .no
    test r8, r8
    jz .no
    test edx, edx
    js .no
    test r9d, r9d
    js .no
    test r9d, r9d
    jz .yes
    cmp edx, r9d
    jb .no
    sub edx, r9d                 ; 最后一个允许的起点
    xor r10d, r10d
.start_loop:
    cmp r10d, edx
    ja .no
    movzx eax, word [rcx+r10*2]
    cmp eax, 0xDC00
    jb .compare_start
    cmp eax, 0xDFFF
    jbe .next_start
.compare_start:
    xor r11d, r11d
.compare_loop:
    mov eax, r10d
    add eax, r11d
    movzx eax, word [rcx+rax*2]
    cmp ax, word [r8+r11*2]
    jne .next_start
    inc r11d
    cmp r11d, r9d
    jb .compare_loop
.yes:
    mov eax, 1
    ret
.next_start:
    inc r10d
    jmp .start_loop
.no:
    xor eax, eax
    ret

; 每次过滤调用一次。rcx=原始 UTF-16 查询，edx=g_search_len。
; 大于原始缓冲容量的长度直接拒绝，且在读取源缓冲前完成检查。
search_match_prepare_query:
    sub rsp, 0x48
    mov dword [rel g_search_match_ready], 0
    mov dword [rel g_search_match_query_len], 0
    test edx, edx
    jle .no
    cmp edx, SEARCH_TERM_CAPACITY_CHARS
    jae .no
    test rcx, rcx
    jz .no
    lea r8, [rel g_search_match_query]
    mov r9d, SEARCH_TERM_CAPACITY_CHARS
    lea rax, [rsp+0x28]
    mov qword [rsp+0x20], rax
    call normalize_to_buffer
    cmp eax, SEARCH_NORM_OK
    jne .no
    mov eax, [rsp+0x28]
    test eax, eax
    jz .no
    mov [rel g_search_match_query_len], eax
    mov dword [rel g_search_match_ready], 1
    mov eax, 1
    add rsp, 0x48
    ret
.no:
    xor eax, eax
    add rsp, 0x48
    ret

; rcx=只读、NUL 结尾字段。规范化到共享字段副本后与已准备查询比较。
; 无 NUL、超过 1023 码元、嵌入 NUL 或孤立代理均保守返回无匹配。
search_match_field:
    sub rsp, 0x48
    cmp dword [rel g_search_match_ready], 0
    je .no
    test rcx, rcx
    jz .no
    mov [rsp+0x30], rcx
    xor eax, eax
.length_loop:
    movzx edx, word [rcx+rax*2]
    test edx, edx
    jz .length_ready
    inc eax
    cmp eax, SEARCH_NORM_CAP_UNITS
    jb .length_loop
    jmp .no
.length_ready:
    mov [rsp+0x28], eax
    mov rcx, [rsp+0x30]
    mov edx, eax
    lea r8, [rel g_search_match_field]
    mov r9d, SEARCH_NORM_CAP_UNITS
    lea rax, [rsp+0x28]
    mov qword [rsp+0x20], rax
    call normalize_to_buffer
    cmp eax, SEARCH_NORM_OK
    jne .no
    mov edx, [rsp+0x28]
    lea rcx, [rel g_search_match_field]
    lea r8, [rel g_search_match_query]
    mov r9d, [rel g_search_match_query_len]
    call search_match_contains_ready
    add rsp, 0x48
    ret
.no:
    xor eax, eax
    add rsp, 0x48
    ret

; rcx=track pointer；搜索标题/艺术家/专辑/路径。
; 路径包含文件名；规范化副本只用于匹配，不改曲目、身份或持久化字段。
track_matches_search:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    mov rax, [rsp+0x20]
    mov rcx, [rax]
    test rcx, rcx
    jz .artist
    call search_match_field
    test eax, eax
    jnz .yes
.artist:
    mov rax, [rsp+0x20]
    mov rcx, [rax+8]
    test rcx, rcx
    jz .album
    call search_match_field
    test eax, eax
    jnz .yes
.album:
    mov rax, [rsp+0x20]
    mov rcx, [rax+16]
    test rcx, rcx
    jz .path
    call search_match_field
    test eax, eax
    jnz .yes
.path:
    mov rax, [rsp+0x20]
    mov rcx, [rax+64]
    test rcx, rcx
    jz .no
    call search_match_field
    test eax, eax
    jnz .yes
.no:
    xor eax, eax
    add rsp, 0x38
    ret
.yes:
    mov eax, 1
    add rsp, 0x38
    ret

filter_view_by_search:
    sub rsp, 0x48
    cmp dword [rel g_search_len], 0
    je .done
    lea rcx, [rel g_search_text]
    mov edx, [rel g_search_len]
    call search_match_prepare_query
    test eax, eax
    jz .no_matches
    mov dword [rsp+0x20], 0
    mov dword [rsp+0x24], 0
    mov eax, [rel g_view_count]
    mov [rsp+0x28], eax
.loop:
    mov eax, [rsp+0x20]
    cmp eax, [rsp+0x28]
    jge .finish
    lea rdx, [rel g_view_order]
    mov ecx, [rdx+rax*4]
    imul ecx, ecx, TRACK_SIZE
    lea rax, [rel g_tracks]
    add rax, rcx
    mov rcx, rax
    call track_matches_search
    test eax, eax
    jz .next
    mov eax, [rsp+0x20]
    lea rdx, [rel g_view_order]
    mov ecx, [rdx+rax*4]
    mov eax, [rsp+0x24]
    lea rdx, [rel g_view_order]
    mov [rdx+rax*4], ecx
    inc dword [rsp+0x24]
.next:
    inc dword [rsp+0x20]
    jmp .loop
.finish:
    mov eax, [rsp+0x24]
    mov [rel g_view_count], eax
    jmp .done
.no_matches:
    mov dword [rel g_view_count], 0
.done:
    add rsp, 0x48
    ret

search_paste:
    sub rsp, 0x48
    cmp dword [rel g_search_active], 0
    je .done
    mov dword [rsp+0x24], 0
    mov rcx, [rel g_hwnd]
    call [__imp_OpenClipboard]
    test eax, eax
    jz .done
    mov ecx, 13
    call [__imp_GetClipboardData]
    test rax, rax
    jz .close
    mov [rsp+0x20], rax
    mov rcx, rax
    call [__imp_GlobalLock]
    test rax, rax
    jz .close
    mov r8, rax
.paste_loop:
    movzx eax, word [r8]
    test eax, eax
    jz .finish
    add r8, 2
    ; 修复 历史校验/历史校验：代理对必须成对粘贴，缓冲区上限处不切开代理对
    cmp eax, 0xD800
    jb .paste_regular
    cmp eax, 0xDBFF
    jbe .paste_high
    cmp eax, 0xDFFF
    jbe .paste_loop
    jmp .paste_regular
.paste_high:
    movzx r9d, word [r8]
    test r9d, r9d
    jz .paste_loop
    cmp r9d, 0xDC00
    jb .paste_loop
    cmp r9d, 0xDFFF
    ja .paste_loop
    mov ecx, [rel g_search_len]
    cmp ecx, 62
    jae .finish
    lea rdx, [rel g_search_text]
    mov [rdx+rcx*2], ax
    mov [rdx+rcx*2+2], r9w
    add ecx, 2
    mov [rel g_search_len], ecx
    mov word [rdx+rcx*2], 0
    mov dword [rsp+0x24], 1
    add r8, 2
    jmp .paste_loop
.paste_regular:
    cmp eax, 32
    jb .paste_loop
    cmp eax, 127
    je .paste_loop
    mov ecx, [rel g_search_len]
    cmp ecx, 63
    jge .finish
    lea rdx, [rel g_search_text]
    mov [rdx+rcx*2], ax
    inc ecx
    mov [rel g_search_len], ecx
    mov word [rdx+rcx*2], 0
    mov dword [rsp+0x24], 1
    jmp .paste_loop
.finish:
    mov rcx, [rsp+0x20]
    call [__imp_GlobalUnlock]
.close:
    call [__imp_CloseClipboard]
    cmp dword [rsp+0x24], 0
    je .done
    call search_refresh
.done:
    add rsp, 0x48
    ret

; ============================================================
; 搜索历史（search_history.dat）
; ============================================================
search_history_build_path:
    sub rsp, 0x28
    lea rcx, [rel g_search_history_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .fail
    lea rcx, [rel g_search_history_path]
    lea rdx, [rel s_search_history_file]
    call path_append
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

search_history_copy_slot:
    xor eax, eax
.copy_loop:
    mov r8d, [rdx+rax*4]
    mov [rcx+rax*4], r8d
    inc eax
    cmp eax, 32
    jl .copy_loop
    ret

search_history_load:
    sub rsp, 0x68
    lea rax, [rel g_search_history_buf]
    xor ecx, ecx
    xor edx, edx
.zero_loop:
    mov qword [rax+rcx*8], rdx
    inc ecx
    cmp ecx, 130
    jl .zero_loop
    mov dword [rax], SEARCH_HISTORY_MAGIC
    mov dword [rax+4], SEARCH_HISTORY_VERSION
    mov dword [rax+8], 0
    call search_history_build_path
    test eax, eax
    jz .done
    lea rcx, [rel g_search_history_path]
    mov edx, 0x80000000
    mov r8d, 1
    xor r9d, r9d
    mov qword [rsp+0x20], 3
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [__imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .done
    mov [rsp+0x40], rax
    mov dword [rsp+0x48], 0
    mov rcx, rax
    lea rdx, [rel g_search_history_buf]
    mov r8d, SEARCH_HISTORY_FILE_BYTES
    lea r9, [rsp+0x48]
    mov qword [rsp+0x20], 0
    call [__imp_ReadFile]
    test eax, eax
    jz .read_fail
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    cmp dword [rsp+0x48], 16
    jb .reset
    lea rax, [rel g_search_history_buf]
    cmp dword [rax], SEARCH_HISTORY_MAGIC
    jne .reset
    cmp dword [rax+4], SEARCH_HISTORY_VERSION
    jne .reset
    mov ecx, [rax+8]
    cmp ecx, SEARCH_HISTORY_MAX
    jbe .count_ok
    mov ecx, SEARCH_HISTORY_MAX
.count_ok:
    ; 修复 帧长度校验：校验实际字节数覆盖 header + count×128，拒绝截断文件
    mov edx, ecx
    shl edx, 7
    add edx, 16
    cmp [rsp+0x48], edx
    jb .reset
    mov [rax+8], ecx
    xor edx, edx
.sanitize_loop:
    cmp edx, ecx
    jge .done
    mov r8d, edx
    imul r8d, SEARCH_HISTORY_STRIDE
    lea r9, [rax+16]
    add r9, r8
    mov word [r9+126], 0
    inc edx
    jmp .sanitize_loop
.reset:
    lea rax, [rel g_search_history_buf]
    mov dword [rax], SEARCH_HISTORY_MAGIC
    mov dword [rax+4], SEARCH_HISTORY_VERSION
    mov dword [rax+8], 0
.done:
    add rsp, 0x68
    ret
.read_fail:
    mov rcx, [rsp+0x40]
    call [__imp_CloseHandle]
    jmp .reset

search_history_save:
    sub rsp, 0x28
    call search_history_build_path
    test eax, eax
    jz .path_failed
    lea rcx, [rel g_search_history_path]
    lea rdx, [rel g_search_history_buf]
    mov r8d, SEARCH_HISTORY_FILE_BYTES
    call write_file_atomic
    add rsp, 0x28
    ret
.path_failed:
    xor eax, eax
    add rsp, 0x28
    ret

; rcx = 要记录的查询字符串
search_history_add:
    sub rsp, 0x58
    mov [rsp+0x20], rcx
    call [__imp_lstrlenW]
    test eax, eax
    jz .done
    lea rax, [rel g_search_history_buf]
    mov ecx, [rax+8]
    cmp ecx, SEARCH_HISTORY_MAX
    jbe .count_ok
    mov ecx, SEARCH_HISTORY_MAX
    mov [rax+8], ecx
.count_ok:
    mov [rsp+0x28], ecx
    mov dword [rsp+0x2C], 0
.find_loop:
    mov eax, [rsp+0x2C]
    cmp eax, [rsp+0x28]
    jge .not_found
    mov ecx, eax
    imul ecx, SEARCH_HISTORY_STRIDE
    lea r8, [rel g_search_history_buf+16]
    add r8, rcx
    mov rcx, r8
    mov rdx, [rsp+0x20]
    call [__imp_lstrcmpiW]
    test eax, eax
    jz .found
    inc dword [rsp+0x2C]
    jmp .find_loop
.found:
    mov eax, [rsp+0x2C]
    test eax, eax
    jz .insert
    mov [rsp+0x30], eax
.shift_found:
    mov eax, [rsp+0x30]
    test eax, eax
    jz .insert
    mov ecx, eax
    imul ecx, SEARCH_HISTORY_STRIDE
    lea rdx, [rel g_search_history_buf+16]
    add rdx, rcx
    lea r8, [rdx-128]
    mov rcx, rdx
    mov rdx, r8
    call search_history_copy_slot
    dec dword [rsp+0x30]
    jmp .shift_found
.not_found:
    mov eax, [rsp+0x28]
    cmp eax, SEARCH_HISTORY_MAX
    jae .count_full
    inc eax
    jmp .new_count_ok
.count_full:
    mov eax, SEARCH_HISTORY_MAX
.new_count_ok:
    mov [rsp+0x34], eax
    dec eax
    mov [rsp+0x30], eax
.shift_new:
    mov eax, [rsp+0x30]
    cmp eax, 1
    jl .insert_new
    mov ecx, eax
    imul ecx, SEARCH_HISTORY_STRIDE
    lea rdx, [rel g_search_history_buf+16]
    add rdx, rcx
    lea r8, [rdx-128]
    mov rcx, rdx
    mov rdx, r8
    call search_history_copy_slot
    dec dword [rsp+0x30]
    jmp .shift_new
.insert_new:
    mov eax, [rsp+0x34]
    mov [rel g_search_history_buf+8], eax
.insert:
    lea rcx, [rel g_search_history_buf+16]
    mov rdx, [rsp+0x20]
    mov r8d, SEARCH_HISTORY_TERM_CAPACITY_CHARS
    call [__imp_lstrcpynW]
    call search_history_save
.done:
    add rsp, 0x58
    ret

search_history_clear:
    sub rsp, 0x28
    lea rax, [rel g_search_history_buf]
    mov dword [rax], SEARCH_HISTORY_MAGIC
    mov dword [rax+4], SEARCH_HISTORY_VERSION
    mov dword [rax+8], 0
    lea rax, [rax+16]
    xor ecx, ecx
    xor edx, edx
.zero_loop:
    mov qword [rax+rcx*8], rdx
    inc ecx
    cmp ecx, 128
    jl .zero_loop
    call search_history_save
    add rsp, 0x28
    ret

; ecx = 历史条目索引，0 为最新
search_history_apply:
    sub rsp, 0x38
    cmp ecx, SEARCH_HISTORY_MAX
    jae .done
    mov eax, [rel g_search_history_buf+8]
    cmp ecx, eax
    jae .done
    mov eax, ecx
    imul eax, SEARCH_HISTORY_STRIDE
    lea rdx, [rel g_search_history_buf+16]
    add rdx, rax
    lea rcx, [rel g_search_text]
    mov r8d, 64
    call [__imp_lstrcpynW]
    lea rcx, [rel g_search_text]
    call [__imp_lstrlenW]
    mov [rel g_search_len], eax
    mov dword [rel g_search_active], 1
    lea rcx, [rel g_search_text]
    call search_history_add
    call search_refresh
.done:
    add rsp, 0x38
    ret

show_search_history_menu:
    sub rsp, 0x58
    call [__imp_CreatePopupMenu]
    test rax, rax
    jz .done
    mov [rsp+0x30], rax
    mov ecx, [rel g_search_history_buf+8]
    cmp ecx, SEARCH_HISTORY_MAX
    jbe .count_ok
    mov ecx, SEARCH_HISTORY_MAX
.count_ok:
    mov [rsp+0x40], ecx
    test ecx, ecx
    jnz .has_items
    mov rcx, [rsp+0x30]
    mov edx, 0x3
    xor r8d, r8d
    lea r9, [rel s_search_history_empty]
    call [__imp_AppendMenuW]
    jmp .after_items
.has_items:
    mov dword [rsp+0x44], 0
.item_loop:
    mov eax, [rsp+0x44]
    cmp eax, [rsp+0x40]
    jge .after_items
    imul ecx, eax, SEARCH_HISTORY_STRIDE
    lea r9, [rel g_search_history_buf+16]
    add r9, rcx
    mov r8d, eax
    add r8d, CMD_SEARCH_HISTORY_BASE
    mov rcx, [rsp+0x30]
    xor edx, edx
    call [__imp_AppendMenuW]
    inc dword [rsp+0x44]
    jmp .item_loop
.after_items:
    mov rcx, [rsp+0x30]
    mov edx, 0x800
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_AppendMenuW]
    mov edx, 0x3
    cmp dword [rsp+0x40], 0
    je .clear_disabled
    xor edx, edx
.clear_disabled:
    mov rcx, [rsp+0x30]
    mov r8d, CMD_SEARCH_HISTORY_CLEAR
    lea r9, [rel s_search_history_clear]
    call [__imp_AppendMenuW]
    lea rcx, [rsp+0x38]
    call [__imp_GetCursorPos]
    mov rcx, [rel g_hwnd]
    call [__imp_SetForegroundWindow]
    mov rcx, [rsp+0x30]
    xor edx, edx
    mov r8d, [rsp+0x38]
    mov r9d, [rsp+0x3C]
    mov rax, [rel g_hwnd]
    mov [rsp+0x20], rax
    mov qword [rsp+0x28], 0
    call [__imp_TrackPopupMenuEx]
    mov rcx, [rel g_hwnd]
    xor edx, edx
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_PostMessageW]
    mov rcx, [rsp+0x30]
    call [__imp_DestroyMenu]
.done:
    add rsp, 0x58
    ret
