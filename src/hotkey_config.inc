; ============================================================
; 热键配置：全局媒体热键配置的纯状态逻辑
; 本文件不调用 Win32，不创建窗口，也不访问文件；可由无窗口夹具直接验证。
; 配置项为四个连续的 {vk, modifiers} 双字对。
; ============================================================
bits 64
default rel

HOTKEY_COUNT            equ 4
HOTKEY_MOD_ALT          equ 1
HOTKEY_MOD_CONTROL      equ 2
HOTKEY_MOD_SHIFT        equ 4
HOTKEY_MOD_WIN          equ 8
HOTKEY_MOD_MASK         equ 15
HOTKEY_FILE_VERSION     equ 1
HOTKEY_FILE_SIZE        equ 56
HOTKEY_DECODE_OK        equ 0
HOTKEY_DECODE_CORRUPT   equ 1
HOTKEY_DECODE_FUTURE    equ 2
HOTKEY_SET_OK           equ 0
HOTKEY_SET_INVALID      equ 1
HOTKEY_SET_DUPLICATE    equ 2

section .text
global hotkey_config_defaults, hotkey_config_normalize_mod, hotkey_config_vk_valid
global hotkey_config_set, hotkey_config_capture, hotkey_transaction_decision
global hotkey_config_commit_result
global hotkey_config_encode, hotkey_config_decode

; rcx=目标配置。写入规格要求的四个默认媒体键。
hotkey_config_defaults:
    ; Windows virtual-key order: NEXT=0xB0, PREV=0xB1, STOP=0xB2, PLAY_PAUSE=0xB3.
    ; Config layout is action order [prev, toggle, next, stop] as (vk, mods).
    mov dword [rcx],    0xB1
    mov dword [rcx+4],  0
    mov dword [rcx+8],  0xB3
    mov dword [rcx+12], 0
    mov dword [rcx+16], 0xB0
    mov dword [rcx+20], 0
    mov dword [rcx+24], 0xB2
    mov dword [rcx+28], 0
    ret

; ecx=原始修饰位，只保留 RegisterHotKey 支持的 Alt/Ctrl/Shift/Win。
hotkey_config_normalize_mod:
    mov eax, ecx
    and eax, HOTKEY_MOD_MASK
    ret

; ecx=VK；返回 1 表示可由用户捕获并注册。鼠标键、修饰键、未分配值均拒绝。
hotkey_config_vk_valid:
    cmp ecx, 1
    jb .no
    cmp ecx, 0xFE
    ja .no
    ; 鼠标按钮与修饰键由 modifier 字段表达，不能成为主键。
    cmp ecx, 0x06
    jbe .no
    cmp ecx, 0x10
    je .no
    cmp ecx, 0x11
    je .no
    cmp ecx, 0x12
    je .no
    cmp ecx, 0x5B
    je .no
    cmp ecx, 0x5C
    je .no
    ; Windows 保留/未分配的虚拟键号。
    cmp ecx, 0x0A
    je .no
    cmp ecx, 0x0B
    je .no
    cmp ecx, 0x0C
    je .no
    cmp ecx, 0x0E
    je .no
    cmp ecx, 0x0F
    je .no
    cmp ecx, 0x3A
    jb .valid
    cmp ecx, 0x3F
    jbe .no
    cmp ecx, 0x5E
    je .no
    cmp ecx, 0x88
    jb .valid
    cmp ecx, 0x8F
    jbe .no
    cmp ecx, 0x92
    jb .valid
    cmp ecx, 0x96
    jbe .no
    cmp ecx, 0x9E
    je .no
    cmp ecx, 0x9F
    je .no
    cmp ecx, 0xB8
    je .no
    cmp ecx, 0xB9
    je .no
    cmp ecx, 0xC1
    jb .valid
    cmp ecx, 0xC5
    jbe .no
.valid:
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

; rcx=配置；edx=动作 0..3；r8d=vk；r9d=原始 modifiers。
; 返回 HOTKEY_SET_*。拒绝时配置保持逐字节不变；相同动作可重复确认原键。
hotkey_config_set:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    mov [rsp+0x28], edx
    mov [rsp+0x2C], r8d
    mov ecx, r9d
    call hotkey_config_normalize_mod
    mov [rsp+0x30], eax
    cmp dword [rsp+0x28], HOTKEY_COUNT
    jae .invalid
    mov ecx, [rsp+0x2C]
    call hotkey_config_vk_valid
    test eax, eax
    jz .invalid
    mov dword [rsp+0x34], 0
.conflict_loop:
    mov eax, [rsp+0x34]
    cmp eax, HOTKEY_COUNT
    jge .store
    cmp eax, [rsp+0x28]
    je .conflict_next
    mov rdx, [rsp+0x20]
    mov ecx, eax
    shl ecx, 3
    add rdx, rcx
    mov ecx, [rsp+0x2C]
    cmp ecx, [rdx]
    jne .conflict_next
    mov ecx, [rsp+0x30]
    cmp ecx, [rdx+4]
    je .duplicate
.conflict_next:
    inc dword [rsp+0x34]
    jmp .conflict_loop
.store:
    mov rdx, [rsp+0x20]
    mov eax, [rsp+0x28]
    shl eax, 3
    add rdx, rax
    mov ecx, [rsp+0x2C]
    mov [rdx], ecx
    mov ecx, [rsp+0x30]
    mov [rdx+4], ecx
    xor eax, eax
    jmp .done
.duplicate:
    mov eax, HOTKEY_SET_DUPLICATE
    jmp .done
.invalid:
    mov eax, HOTKEY_SET_INVALID
.done:
    add rsp, 0x38
    ret

; 捕获入口与 set 共用同一规范化/冲突决策，保留独立符号便于设置页调用。
hotkey_config_capture:
    jmp hotkey_config_set

; 纯事务决策。ecx=注册是否成功，edx=保存是否成功，r8d=旧绑定此前是否已注册。
; 返回 0=提交新配置；1=系统注册失败并恢复旧注册；2=保存失败回滚新注册并恢复旧注册。
hotkey_transaction_decision:
    test ecx, ecx
    jz .register_failed
    test edx, edx
    jz .save_failed
    xor eax, eax
    ret
.register_failed:
    mov eax, 1
    test r8d, r8d
    jnz .done
    mov eax, 2
    jmp .done
.save_failed:
    mov eax, 2
.done:
    ret

; rcx=当前配置，rdx=候选配置，r8d=事务决策。只有 0 才提交；失败时旧配置保持不变。
hotkey_config_commit_result:
    test r8d, r8d
    jnz .keep_old
    xor eax, eax
.copy:
    mov r9d, [rdx+rax*4]
    mov [rcx+rax*4], r9d
    inc eax
    cmp eax, 8
    jl .copy
    mov eax, 1
    ret
.keep_old:
    xor eax, eax
    ret

; rcx=配置，rdx=56 字节输出，eax=1。
; 固定小端格式：magic/version/count/size + 四条绑定 + FNV-1a32 + 保留零。
hotkey_config_encode:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    mov [rsp+0x28], rdx
    mov dword [rdx], 0x46434B48       ; 'HKCF'
    mov dword [rdx+4], HOTKEY_FILE_VERSION
    mov dword [rdx+8], HOTKEY_COUNT
    mov dword [rdx+12], HOTKEY_FILE_SIZE
    mov eax, 0
.copy:
    cmp eax, 8
    jge .checksum
    mov r8, [rsp+0x20]
    mov r9d, [r8+rax*4]
    mov rdx, [rsp+0x28]
    mov [rdx+rax*4+16], r9d
    inc eax
    jmp .copy
.checksum:
    mov r8d, 0x811C9DC5
    mov rdx, [rsp+0x28]
    xor eax, eax
.hash_loop:
    cmp eax, 48
    jge .hash_done
    xor r8d, 0
    movzx ecx, byte [rdx+rax]
    xor r8d, ecx
    imul r8d, r8d, 0x01000193
    inc eax
    jmp .hash_loop
.hash_done:
    mov [rdx+48], r8d
    mov dword [rdx+52], 0
    mov eax, 1
    add rsp, 0x38
    ret

; rcx=输入，edx=长度，r8=目标配置。返回 OK/CORRUPT/FUTURE；失败不改目标。
hotkey_config_decode:
    sub rsp, 0x48
    mov [rsp+0x20], rcx
    mov [rsp+0x38], r8
    cmp edx, HOTKEY_FILE_SIZE
    jne .corrupt
    cmp dword [rcx], 0x46434B48
    jne .corrupt
    mov eax, [rcx+4]
    cmp eax, HOTKEY_FILE_VERSION
    jne .future
    cmp dword [rcx+8], HOTKEY_COUNT
    jne .corrupt
    cmp dword [rcx+12], HOTKEY_FILE_SIZE
    jne .corrupt
    cmp dword [rcx+52], 0
    jne .corrupt
    mov r9d, 0x811C9DC5
    xor eax, eax
.hash_loop:
    cmp eax, 48
    jge .hash_done
    movzx r10d, byte [rcx+rax]
    xor r9d, r10d
    imul r9d, r9d, 0x01000193
    inc eax
    jmp .hash_loop
.hash_done:
    cmp r9d, [rcx+48]
    jne .corrupt
    mov dword [rsp+0x2C], 0
.validate_loop:
    mov eax, [rsp+0x2C]
    cmp eax, HOTKEY_COUNT
    jge .copy
    mov rcx, [rsp+0x20]
    shl eax, 3
    add eax, 16
    mov r10d, [rcx+rax]
    mov r11d, [rcx+rax+4]
    cmp r11d, HOTKEY_MOD_MASK
    ja .corrupt
    mov ecx, r10d
    call hotkey_config_vk_valid
    test eax, eax
    jz .corrupt
    mov dword [rsp+0x30], 0
.dup_loop:
    mov eax, [rsp+0x30]
    cmp eax, [rsp+0x2C]
    jge .validate_next
    mov rcx, [rsp+0x20]
    add rcx, 16
    mov edx, [rsp+0x30]
    shl edx, 3
    mov r8d, [rcx+rdx]
    cmp r8d, r10d
    jne .dup_next
    mov r8d, [rcx+rdx+4]
    cmp r8d, r11d
    je .corrupt
.dup_next:
    inc dword [rsp+0x30]
    jmp .dup_loop
.validate_next:
    inc dword [rsp+0x2C]
    jmp .validate_loop
.copy:
    mov rcx, [rsp+0x20]
    mov r8, [rsp+0x38]
    xor eax, eax
.copy_loop:
    cmp eax, 8
    jge .ok
    mov edx, [rcx+rax*4+16]
    mov [r8+rax*4], edx
    inc eax
    jmp .copy_loop
.ok:
    mov eax, HOTKEY_DECODE_OK
    jmp .done
.future:
    mov eax, HOTKEY_DECODE_FUTURE
    jmp .done
.corrupt:
    mov eax, HOTKEY_DECODE_CORRUPT
.done:
    add rsp, 0x48
    ret
