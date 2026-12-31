; ============================================================
; 默认音乐播放器关联：HKCU 可逆注册/恢复（11 种支持格式）
; 设计：开启前把各扩展名原有 HKCU 默认值与 UserChoice 备份到
; HKCU\Software\MediaPlayer\Assoc\Backup；UserChoice 键用 RegRenameKey
; 改名保存（保留键时间戳与原始 Hash，关闭时原样改回），关闭时逐项还原。
; ============================================================
ASSOC_EXT_COUNT        equ 11
ASSOC_REC_SIZE         equ 524          ; flags(4) + 260 WCHAR prev class default
ASSOC_BACKUP_HEADER    equ 16
ASSOC_BACKUP_SIZE      equ ASSOC_BACKUP_HEADER + ASSOC_EXT_COUNT*ASSOC_REC_SIZE
ASSOC_BACKUP_MAGIC     equ 0x4B534142
KEY_WRITE_ASSOC        equ 0xF003F
KEY_ALL_ACCESS_ASSOC   equ 0xF003F
REG_SZ_ASSOC           equ 1
REG_BINARY_ASSOC       equ 3
REG_DWORD_ASSOC        equ 4
SHCNE_ASSOCCHANGED_A   equ 0x08000000
section .bss
global g_assoc_enabled
alignb 16
g_assoc_enabled        resd 1
alignb 16
g_assoc_exe            resb 1040
alignb 16
g_assoc_icon           resb 1100
alignb 16
g_assoc_cmd            resb 1100
alignb 16
g_assoc_backup         resb ASSOC_BACKUP_SIZE
alignb 16
g_assoc_keypath        resb 1040
alignb 16
g_assoc_path2          resb 1040
alignb 16
g_assoc_app_key        resb 1040
alignb 16
g_assoc_app_cmd        resb 1040
alignb 16
g_assoc_app_shellopen  resb 1040
alignb 16
g_assoc_app_shell      resb 1040
alignb 16
g_assoc_app_supported  resb 1040
alignb 16
g_assoc_hkey           resq 1
alignb 16
g_assoc_extbuf         resb 64
alignb 16
g_assoc_namebuf        resb 64
alignb 16
g_assoc_progdesc_buf   resb 128
alignb 16
g_assoc_appdesc_buf    resb 128
alignb 16
g_assoc_tmp            resb 64
section .data
assoc_ext_ptrs:
    dq s_ext_mp3, s_ext_wav, s_ext_flac, s_ext_aac, s_ext_m4a, s_ext_ogg
    dq s_ext_wma, s_ext_ape, s_ext_opus, s_ext_aiff, s_ext_aif
align 4
s_empty_str:
    dw 0
align 4
; diag removed
; diag removed
; diag removed
align 4
s_assoc_progid:
    dw 'M','e','d','i','a','P','l','a','y','e','r','.','A','u','d','i','o','F','i','l','e',0
align 4
s_reg_classes:
    dw 'S','o','f','t','w','a','r','e','\','C','l','a','s','s','e','s','\',0
align 4
s_reg_openwith:
    dw '\','O','p','e','n','W','i','t','h','P','r','o','g','i','d','s',0
align 4
s_reg_fileexts:
    dw 'S','o','f','t','w','a','r','e','\','M','i','c','r','o','s','o','f','t','\','W','i','n','d','o','w','s','\','C','u','r','r','e','n','t','V','e','r','s','i','o','n','\','E','x','p','l','o','r','e','r','\','F','i','l','e','E','x','t','s','\',0
align 4
s_reg_userchoice:
    dw '\','U','s','e','r','C','h','o','i','c','e',0
align 4
s_reg_ucbak_suffix:
    dw '\','U','s','e','r','C','h','o','i','c','e','.','m','p','b','a','c','k','u','p',0
align 4
s_reg_owpbak_suffix:
    dw '\','O','p','e','n','W','i','t','h','P','r','o','g','i','d','s','.','m','p','b','a','c','k','u','p',0
align 4
s_val_owp:
    dw 'O','p','e','n','W','i','t','h','P','r','o','g','i','d','s',0
align 4
s_val_owp_bak:
    dw 'O','p','e','n','W','i','t','h','P','r','o','g','i','d','s','.','m','p','b','a','c','k','u','p',0
align 4
s_val_userchoice:
    dw 'U','s','e','r','C','h','o','i','c','e',0
align 4
s_val_ucbak:
    dw 'U','s','e','r','C','h','o','i','c','e','.','m','p','b','a','c','k','u','p',0
align 4
s_reg_progid_key:
    dw 'S','o','f','t','w','a','r','e','\','C','l','a','s','s','e','s','\','M','e','d','i','a','P','l','a','y','e','r','.','A','u','d','i','o','F','i','l','e',0
align 4
s_reg_progid_icon:
    dw 'S','o','f','t','w','a','r','e','\','C','l','a','s','s','e','s','\','M','e','d','i','a','P','l','a','y','e','r','.','A','u','d','i','o','F','i','l','e','\','D','e','f','a','u','l','t','I','c','o','n',0
align 4
s_reg_progid_cmd:
    dw 'S','o','f','t','w','a','r','e','\','C','l','a','s','s','e','s','\','M','e','d','i','a','P','l','a','y','e','r','.','A','u','d','i','o','F','i','l','e','\','s','h','e','l','l','\','o','p','e','n','\','c','o','m','m','a','n','d',0
align 4
s_reg_progid_shellopen:
    dw 'S','o','f','t','w','a','r','e','\','C','l','a','s','s','e','s','\','M','e','d','i','a','P','l','a','y','e','r','.','A','u','d','i','o','F','i','l','e','\','s','h','e','l','l','\','o','p','e','n',0
align 4
s_reg_progid_shell:
    dw 'S','o','f','t','w','a','r','e','\','C','l','a','s','s','e','s','\','M','e','d','i','a','P','l','a','y','e','r','.','A','u','d','i','o','F','i','l','e','\','s','h','e','l','l',0
align 4
s_reg_apps_prefix:
    dw 'S','o','f','t','w','a','r','e','\','C','l','a','s','s','e','s','\','A','p','p','l','i','c','a','t','i','o','n','s','\',0
align 4
s_exe_name:
    dw 0x97F3, 0x4E50, 0x64AD, 0x653E, 0x5668, '.','e','x','e',0
align 4
s_suffix_shellopen_cmd:
    dw '\','s','h','e','l','l','\','o','p','e','n','\','c','o','m','m','a','n','d',0
align 4
s_suffix_shellopen:
    dw '\','s','h','e','l','l','\','o','p','e','n',0
align 4
s_suffix_shell:
    dw '\','s','h','e','l','l',0
align 4
s_suffix_supported:
    dw '\','S','u','p','p','o','r','t','e','d','T','y','p','e','s',0
align 4
s_reg_caps:
    dw 'S','o','f','t','w','a','r','e','\','M','e','d','i','a','P','l','a','y','e','r','\','C','a','p','a','b','i','l','i','t','i','e','s',0
align 4
s_reg_caps_fa:
    dw 'S','o','f','t','w','a','r','e','\','M','e','d','i','a','P','l','a','y','e','r','\','C','a','p','a','b','i','l','i','t','i','e','s','\','F','i','l','e','A','s','s','o','c','i','a','t','i','o','n','s',0
align 4
s_reg_regapps:
    dw 'S','o','f','t','w','a','r','e','\','R','e','g','i','s','t','e','r','e','d','A','p','p','l','i','c','a','t','i','o','n','s',0
align 4
s_reg_state:
    dw 'S','o','f','t','w','a','r','e','\','M','e','d','i','a','P','l','a','y','e','r','\','A','s','s','o','c',0
align 4
s_caps_relpath:
    dw 'S','o','f','t','w','a','r','e','\','M','e','d','i','a','P','l','a','y','e','r','\','C','a','p','a','b','i','l','i','t','i','e','s',0
align 4
s_val_backup:
    dw 'B','a','c','k','u','p',0
align 4
s_val_progid:
    dw 'P','r','o','g','I','d',0
align 4
s_val_enabled:
    dw 'E','n','a','b','l','e','d',0
align 4
s_val_friendly:
    dw 'F','r','i','e','n','d','l','y','A','p','p','N','a','m','e',0
align 4
s_val_appname:
    dw 'A','p','p','l','i','c','a','t','i','o','n','N','a','m','e',0
align 4
s_val_appdesc:
    dw 'A','p','p','l','i','c','a','t','i','o','n','D','e','s','c','r','i','p','t','i','o','n',0
align 4
s_val_appicon:
    dw 'A','p','p','l','i','c','a','t','i','o','n','I','c','o','n',0
align 4
s_val_regapp:
    dw 'M','e','d','i','a','P','l','a','y','e','r',0
align 4
s_icon_suffix:
    dw ',','0',0
align 4
s_quote:
    dw '"',0
align 4
s_shell_open:
    dw 'o','p','e','n',0
align 4
s_settings_uri:
    dw 'm','s','-','s','e','t','t','i','n','g','s',':','d','e','f','a','u','l','t','a','p','p','s','?','r','e','g','i','s','t','e','r','e','d','A','p','p','U','s','e','r','=','%','E','9','%','9','F','%','B','3','%','E','4','%','B','9','%','9','0','%','E','6','%','9','2','%','A','D','%','E','6','%','9','4','%','B','E','%','E','5','%','9','9','%','A','8',0
align 4
s_cmd_suffix:
    dw '"',' ','"','%','1','"',0
section .text
global assoc_init, assoc_enable, assoc_disable, assoc_toggle
; rcx=dst, rdx=a, r8=b -> dst = a+b
assoc_build2:
    sub rsp, 0x48
    mov [rsp+0x30], rcx
    mov [rsp+0x38], r8
    call [__imp_lstrcpyW]
    mov rcx, [rsp+0x30]
    mov rdx, [rsp+0x38]
    call [__imp_lstrcatW]
    add rsp, 0x48
    ret
; rcx=subkey, rdx=valname, r8=str -> eax=1/0
assoc_reg_set_str:
    sub rsp, 0x88
    mov [rsp+0x50], rcx
    mov [rsp+0x58], rdx
    mov [rsp+0x60], r8
    mov qword [rsp+0x68], 0
    mov rcx, HKEY_CURRENT_USER
    mov rdx, [rsp+0x50]
    xor r8d, r8d
    xor r9d, r9d
    mov qword [rsp+0x20], 0
    mov qword [rsp+0x28], KEY_WRITE_ASSOC
    mov qword [rsp+0x30], 0
    lea rax, [rsp+0x68]
    mov [rsp+0x38], rax
    mov qword [rsp+0x40], 0
    call [__imp_RegCreateKeyExW]
    test eax, eax
    jnz .fail
    mov rcx, [rsp+0x60]
    call [__imp_lstrlenW]
    inc eax
    shl eax, 1
    mov [rsp+0x70], eax
    mov rcx, [rsp+0x68]
    mov rdx, [rsp+0x58]
    xor r8d, r8d
    mov r9d, REG_SZ_ASSOC
    mov rax, [rsp+0x60]
    mov [rsp+0x20], rax
    mov eax, [rsp+0x70]
    mov [rsp+0x28], rax
    call [__imp_RegSetValueExW]
    mov [rsp+0x74], eax
    mov rcx, [rsp+0x68]
    call [__imp_RegCloseKey]
    cmp dword [rsp+0x74], 0
    jne .fail
    mov eax, 1
    add rsp, 0x88
    ret
.fail:
    xor eax, eax
    add rsp, 0x88
    ret
; rcx=subkey, rdx=name, r8d=dword -> eax=1/0
assoc_reg_set_dword:
    sub rsp, 0x88
    mov [rsp+0x50], rcx
    mov [rsp+0x58], rdx
    mov [rsp+0x60], r8d
    mov qword [rsp+0x68], 0
    mov rcx, HKEY_CURRENT_USER
    mov rdx, [rsp+0x50]
    xor r8d, r8d
    xor r9d, r9d
    mov qword [rsp+0x20], 0
    mov qword [rsp+0x28], KEY_WRITE_ASSOC
    mov qword [rsp+0x30], 0
    lea rax, [rsp+0x68]
    mov [rsp+0x38], rax
    mov qword [rsp+0x40], 0
    call [__imp_RegCreateKeyExW]
    test eax, eax
    jnz .fail
    mov rcx, [rsp+0x68]
    mov rdx, [rsp+0x58]
    xor r8d, r8d
    mov r9d, REG_DWORD_ASSOC
    lea rax, [rsp+0x60]
    mov [rsp+0x20], rax
    mov qword [rsp+0x28], 4
    call [__imp_RegSetValueExW]
    mov [rsp+0x70], eax
    mov rcx, [rsp+0x68]
    call [__imp_RegCloseKey]
    cmp dword [rsp+0x70], 0
    jne .fail
    mov eax, 1
    add rsp, 0x88
    ret
.fail:
    xor eax, eax
    add rsp, 0x88
    ret
; rcx=subkey, rdx=name -> eax=value or 0
assoc_reg_get_dword:
    sub rsp, 0x88
    mov [rsp+0x50], rcx
    mov [rsp+0x58], rdx
    mov qword [rsp+0x68], 0
    mov rcx, HKEY_CURRENT_USER
    mov rdx, [rsp+0x50]
    xor r8d, r8d
    mov r9d, KEY_READ
    lea rax, [rsp+0x68]
    mov [rsp+0x20], rax
    call [__imp_RegOpenKeyExW]
    test eax, eax
    jnz .zero
    mov dword [rsp+0x70], 0
    mov dword [rsp+0x74], 4
    mov dword [rsp+0x78], 0
    mov rcx, [rsp+0x68]
    mov rdx, [rsp+0x58]
    xor r8d, r8d
    lea r9, [rsp+0x70]
    lea rax, [rsp+0x78]
    mov [rsp+0x20], rax
    lea rax, [rsp+0x74]
    mov [rsp+0x28], rax
    call [__imp_RegQueryValueExW]
    mov [rsp+0x7C], eax
    mov rcx, [rsp+0x68]
    call [__imp_RegCloseKey]
    cmp dword [rsp+0x7C], 0
    jne .zero
    cmp dword [rsp+0x70], REG_DWORD_ASSOC
    jne .zero
    mov eax, [rsp+0x78]
    add rsp, 0x88
    ret
.zero:
    xor eax, eax
    add rsp, 0x88
    ret
; rcx=subkey, rdx=name, r8=out, r9d=cap chars -> eax=1 if REG_SZ found
assoc_reg_get_str:
    sub rsp, 0x88
    mov [rsp+0x50], rcx
    mov [rsp+0x58], rdx
    mov [rsp+0x60], r8
    mov [rsp+0x68], r9d
    mov qword [rsp+0x70], 0
    mov word [r8], 0
    mov rcx, HKEY_CURRENT_USER
    mov rdx, [rsp+0x50]
    xor r8d, r8d
    mov r9d, KEY_READ
    lea rax, [rsp+0x70]
    mov [rsp+0x20], rax
    call [__imp_RegOpenKeyExW]
    test eax, eax
    jnz .fail
    mov dword [rsp+0x78], 0
    mov eax, [rsp+0x68]
    dec eax
    shl eax, 1
    mov [rsp+0x7C], eax
    mov rcx, [rsp+0x70]
    mov rdx, [rsp+0x58]
    xor r8d, r8d
    lea r9, [rsp+0x78]
    mov rax, [rsp+0x60]
    mov [rsp+0x20], rax
    lea rax, [rsp+0x7C]
    mov [rsp+0x28], rax
    call [__imp_RegQueryValueExW]
    mov [rsp+0x80], eax
    mov rcx, [rsp+0x70]
    call [__imp_RegCloseKey]
    cmp dword [rsp+0x80], 0
    jne .fail
    cmp dword [rsp+0x78], REG_SZ_ASSOC
    jne .fail
    mov r8, [rsp+0x60]
    mov eax, [rsp+0x7C]
    shr eax, 1
    test eax, eax
    jnz .have_len
    mov eax, 1
.have_len:
    mov r9d, [rsp+0x68]
    cmp eax, r9d
    jbe .in_range
    mov eax, r9d
.in_range:
    dec eax
    mov word [r8+rax*2], 0
    mov eax, 1
    add rsp, 0x88
    ret
.fail:
    xor eax, eax
    add rsp, 0x88
    ret
; rcx=subkey -> eax=1 exists
assoc_reg_key_exists:
    sub rsp, 0x58
    mov [rsp+0x30], rcx
    mov qword [rsp+0x38], 0
    mov rcx, HKEY_CURRENT_USER
    mov rdx, [rsp+0x30]
    xor r8d, r8d
    mov r9d, KEY_READ
    lea rax, [rsp+0x38]
    mov [rsp+0x20], rax
    call [__imp_RegOpenKeyExW]
    test eax, eax
    jnz .no
    mov rcx, [rsp+0x38]
    call [__imp_RegCloseKey]
    mov eax, 1
    add rsp, 0x58
    ret
.no:
    xor eax, eax
    add rsp, 0x58
    ret
; rcx=subkey, rdx=valname -> eax=1 exists
assoc_reg_value_exists:
    sub rsp, 0x78
    mov [rsp+0x50], rcx
    mov [rsp+0x58], rdx
    mov qword [rsp+0x60], 0
    mov rcx, HKEY_CURRENT_USER
    mov rdx, [rsp+0x50]
    xor r8d, r8d
    mov r9d, KEY_READ
    lea rax, [rsp+0x60]
    mov [rsp+0x20], rax
    call [__imp_RegOpenKeyExW]
    test eax, eax
    jnz .no
    mov dword [rsp+0x68], 0
    mov dword [rsp+0x6C], 0
    mov rcx, [rsp+0x60]
    mov rdx, [rsp+0x58]
    xor r8d, r8d
    lea r9, [rsp+0x68]
    mov qword [rsp+0x20], 0
    lea rax, [rsp+0x6C]
    mov [rsp+0x28], rax
    call [__imp_RegQueryValueExW]
    mov [rsp+0x70], eax
    mov rcx, [rsp+0x60]
    call [__imp_RegCloseKey]
    cmp dword [rsp+0x70], 0
    jne .no
    mov eax, 1
    add rsp, 0x78
    ret
.no:
    xor eax, eax
    add rsp, 0x78
    ret
; rcx=subkey, rdx=valname -> eax=1 deleted/absent
assoc_reg_delete_value:
    sub rsp, 0x78
    mov [rsp+0x50], rcx
    mov [rsp+0x58], rdx
    mov qword [rsp+0x60], 0
    mov rcx, HKEY_CURRENT_USER
    mov rdx, [rsp+0x50]
    xor r8d, r8d
    mov r9d, KEY_WRITE_ASSOC
    lea rax, [rsp+0x60]
    mov [rsp+0x20], rax
    call [__imp_RegOpenKeyExW]
    test eax, eax
    jnz .no
    mov rcx, [rsp+0x60]
    mov rdx, [rsp+0x58]
    call [__imp_RegDeleteValueW]
    mov [rsp+0x68], eax
    mov rcx, [rsp+0x60]
    call [__imp_RegCloseKey]
    cmp dword [rsp+0x68], 0
    jne .no
    mov eax, 1
    add rsp, 0x78
    ret
.no:
    xor eax, eax
    add rsp, 0x78
    ret
; rcx=full subkey -> eax=1 deleted
assoc_reg_delete_key:
    sub rsp, 0x28
    mov rdx, rcx
    mov rcx, HKEY_CURRENT_USER
    call [__imp_RegDeleteKeyW]
    test eax, eax
    jnz .no
    mov eax, 1
    add rsp, 0x28
    ret
.no:
    xor eax, eax
    add rsp, 0x28
    ret
; rcx=subkey, rdx=name, r8=data, r9d=size -> eax=1/0
assoc_reg_set_binary:
    sub rsp, 0x88
    mov [rsp+0x50], rcx
    mov [rsp+0x58], rdx
    mov [rsp+0x60], r8
    mov [rsp+0x68], r9d
    mov qword [rsp+0x70], 0
    mov rcx, HKEY_CURRENT_USER
    mov rdx, [rsp+0x50]
    xor r8d, r8d
    xor r9d, r9d
    mov qword [rsp+0x20], 0
    mov qword [rsp+0x28], KEY_WRITE_ASSOC
    mov qword [rsp+0x30], 0
    lea rax, [rsp+0x70]
    mov [rsp+0x38], rax
    mov qword [rsp+0x40], 0
    call [__imp_RegCreateKeyExW]
    test eax, eax
    jnz .fail
    mov rcx, [rsp+0x70]
    mov rdx, [rsp+0x58]
    xor r8d, r8d
    mov r9d, REG_BINARY_ASSOC
    mov rax, [rsp+0x60]
    mov [rsp+0x20], rax
    mov eax, [rsp+0x68]
    mov [rsp+0x28], rax
    call [__imp_RegSetValueExW]
    mov [rsp+0x78], eax
    mov rcx, [rsp+0x70]
    call [__imp_RegCloseKey]
    cmp dword [rsp+0x78], 0
    jne .fail
    mov eax, 1
    add rsp, 0x88
    ret
.fail:
    xor eax, eax
    add rsp, 0x88
    ret
; rcx=subkey, rdx=name, r8=out, r9d=size -> eax=1/0 exact match
assoc_reg_get_binary:
    sub rsp, 0x88
    mov [rsp+0x50], rcx
    mov [rsp+0x58], rdx
    mov [rsp+0x60], r8
    mov [rsp+0x68], r9d
    mov qword [rsp+0x70], 0
    mov rcx, HKEY_CURRENT_USER
    mov rdx, [rsp+0x50]
    xor r8d, r8d
    mov r9d, KEY_READ
    lea rax, [rsp+0x70]
    mov [rsp+0x20], rax
    call [__imp_RegOpenKeyExW]
    test eax, eax
    jnz .fail
    mov dword [rsp+0x78], 0
    mov eax, [rsp+0x68]
    mov [rsp+0x7C], eax
    mov rcx, [rsp+0x70]
    mov rdx, [rsp+0x58]
    xor r8d, r8d
    lea r9, [rsp+0x78]
    mov rax, [rsp+0x60]
    mov [rsp+0x20], rax
    lea rax, [rsp+0x7C]
    mov [rsp+0x28], rax
    call [__imp_RegQueryValueExW]
    mov [rsp+0x80], eax
    mov rcx, [rsp+0x70]
    call [__imp_RegCloseKey]
    cmp dword [rsp+0x80], 0
    jne .fail
    cmp dword [rsp+0x78], REG_BINARY_ASSOC
    jne .fail
    mov eax, [rsp+0x7C]
    cmp eax, [rsp+0x68]
    jne .fail
    mov eax, 1
    add rsp, 0x88
    ret
.fail:
    xor eax, eax
    add rsp, 0x88
    ret
; 预构建 Applications\<exe 名> 相关路径
assoc_prepare_paths:
    sub rsp, 0x28
    lea rcx, [rel g_assoc_namebuf]
    lea rdx, [rel s_app_name]
    call [__imp_lstrcpyW]
    lea rcx, [rel g_assoc_progdesc_buf]
    lea rdx, [rel s_assoc_progid_desc]
    call [__imp_lstrcpyW]
    lea rcx, [rel g_assoc_appdesc_buf]
    lea rdx, [rel s_assoc_app_desc]
    call [__imp_lstrcpyW]
    lea rcx, [rel g_assoc_app_key]
    lea rdx, [rel s_reg_apps_prefix]
    lea r8, [rel s_exe_name]
    call assoc_build2
    lea rcx, [rel g_assoc_app_cmd]
    lea rdx, [rel g_assoc_app_key]
    lea r8, [rel s_suffix_shellopen_cmd]
    call assoc_build2
    lea rcx, [rel g_assoc_app_shellopen]
    lea rdx, [rel g_assoc_app_key]
    lea r8, [rel s_suffix_shellopen]
    call assoc_build2
    lea rcx, [rel g_assoc_app_shell]
    lea rdx, [rel g_assoc_app_key]
    lea r8, [rel s_suffix_shell]
    call assoc_build2
    lea rcx, [rel g_assoc_app_supported]
    lea rdx, [rel g_assoc_app_key]
    lea r8, [rel s_suffix_supported]
    call assoc_build2
    add rsp, 0x28
    ret
; 构建 g_assoc_icon ("exe,0") 与 g_assoc_cmd ("\"exe\" \"%1\"")
assoc_build_icon_cmd:
    sub rsp, 0x28
    lea rcx, [rel g_assoc_icon]
    lea rdx, [rel g_assoc_exe]
    call [__imp_lstrcpyW]
    lea rcx, [rel g_assoc_icon]
    lea rdx, [rel s_icon_suffix]
    call [__imp_lstrcatW]
    lea rcx, [rel g_assoc_cmd]
    lea rdx, [rel s_quote]
    call [__imp_lstrcpyW]
    lea rcx, [rel g_assoc_cmd]
    lea rdx, [rel g_assoc_exe]
    call [__imp_lstrcatW]
    lea rcx, [rel g_assoc_cmd]
    lea rdx, [rel s_cmd_suffix]
    call [__imp_lstrcatW]
    add rsp, 0x28
    ret
assoc_notify:
    sub rsp, 0x28
    mov ecx, SHCNE_ASSOCCHANGED_A
    xor edx, edx
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_SHChangeNotify]
    add rsp, 0x28
    ret
; 创建 ProgId / Applications / Capabilities 注册项；eax=1/0
assoc_register:
    sub rsp, 0xB8
    lea rcx, [rel s_reg_progid_key]
    lea rdx, [rel s_empty_str]
    lea r8, [rel g_assoc_progdesc_buf]
    call assoc_reg_set_str
    test eax, eax
    jz .fail
    lea rcx, [rel s_reg_progid_icon]
    lea rdx, [rel s_empty_str]
    lea r8, [rel g_assoc_icon]
    call assoc_reg_set_str
    test eax, eax
    jz .fail
    lea rcx, [rel s_reg_progid_cmd]
    lea rdx, [rel s_empty_str]
    lea r8, [rel g_assoc_cmd]
    call assoc_reg_set_str
    test eax, eax
    jz .fail
    lea rcx, [rel g_assoc_app_key]
    lea rdx, [rel s_val_friendly]
    lea r8, [rel g_assoc_namebuf]
    call assoc_reg_set_str
    test eax, eax
    jz .fail
    lea rcx, [rel g_assoc_app_cmd]
    lea rdx, [rel s_empty_str]
    lea r8, [rel g_assoc_cmd]
    call assoc_reg_set_str
    test eax, eax
    jz .fail
    ; SupportedTypes 每格式一个空值
    mov dword [rsp+0x50], 0
.st_loop:
    mov eax, [rsp+0x50]
    cmp eax, ASSOC_EXT_COUNT
    jge .st_done
    lea rdx, [rel assoc_ext_ptrs]
    mov rdx, [rdx+rax*8]
    lea rcx, [rel g_assoc_extbuf]
    call [__imp_lstrcpyW]
    lea rcx, [rel g_assoc_app_supported]
    lea rdx, [rel g_assoc_extbuf]
    lea r8, [rel s_empty_str]
    call assoc_reg_set_str
    test eax, eax
    jz .fail
    inc dword [rsp+0x50]
    jmp .st_loop
.st_done:
    lea rcx, [rel s_reg_caps]
    lea rdx, [rel s_val_appname]
    lea r8, [rel g_assoc_namebuf]
    call assoc_reg_set_str
    test eax, eax
    jz .fail
    lea rcx, [rel s_reg_caps]
    lea rdx, [rel s_val_appdesc]
    lea r8, [rel g_assoc_appdesc_buf]
    call assoc_reg_set_str
    test eax, eax
    jz .fail
    lea rcx, [rel s_reg_caps]
    lea rdx, [rel s_val_appicon]
    lea r8, [rel g_assoc_icon]
    call assoc_reg_set_str
    test eax, eax
    jz .fail
    ; FileAssociations: ext -> ProgId
    mov dword [rsp+0x50], 0
.fa_loop:
    mov eax, [rsp+0x50]
    cmp eax, ASSOC_EXT_COUNT
    jge .fa_done
    lea rdx, [rel assoc_ext_ptrs]
    mov rdx, [rdx+rax*8]
    lea rcx, [rel g_assoc_extbuf]
    call [__imp_lstrcpyW]
    lea rcx, [rel s_reg_caps_fa]
    lea rdx, [rel g_assoc_extbuf]
    lea r8, [rel s_assoc_progid]
    call assoc_reg_set_str
    test eax, eax
    jz .fail
    inc dword [rsp+0x50]
    jmp .fa_loop
.fa_done:
    lea rcx, [rel s_reg_regapps]
    lea rdx, [rel g_assoc_namebuf]
    lea r8, [rel s_caps_relpath]
    call assoc_reg_set_str
    test eax, eax
    jz .fail
    mov eax, 1
    add rsp, 0xB8
    ret
.fail:
    xor eax, eax
    add rsp, 0xB8
    ret
; ecx = 已存在项位图（1 ProgId,2 App,4 Capabilities,8 RegisteredApplications）
assoc_unregister:
    sub rsp, 0x58
    lea rcx, [rel s_reg_progid_cmd]
    call assoc_reg_delete_key
    lea rcx, [rel s_reg_progid_shellopen]
    call assoc_reg_delete_key
    lea rcx, [rel s_reg_progid_shell]
    call assoc_reg_delete_key
    lea rcx, [rel s_reg_progid_icon]
    call assoc_reg_delete_key
    lea rcx, [rel s_reg_progid_key]
    call assoc_reg_delete_key
    lea rcx, [rel g_assoc_app_cmd]
    call assoc_reg_delete_key
    lea rcx, [rel g_assoc_app_shellopen]
    call assoc_reg_delete_key
    lea rcx, [rel g_assoc_app_shell]
    call assoc_reg_delete_key
    lea rcx, [rel g_assoc_app_supported]
    call assoc_reg_delete_key
    lea rcx, [rel g_assoc_app_key]
    call assoc_reg_delete_key
    lea rcx, [rel s_reg_caps_fa]
    call assoc_reg_delete_key
    lea rcx, [rel s_reg_caps]
    call assoc_reg_delete_key
    lea rcx, [rel s_reg_regapps]
    lea rdx, [rel g_assoc_namebuf]
    call assoc_reg_delete_value
    add rsp, 0x58
    ret

assoc_init:
    sub rsp, 0x28
    lea rcx, [rel s_reg_state]
    lea rdx, [rel s_val_enabled]
    call assoc_reg_get_dword
    cmp eax, 1
    sete al
    movzx eax, al
    mov [rel g_assoc_enabled], eax
    add rsp, 0x28
    ret
assoc_toggle:
    sub rsp, 0x28
    cmp dword [rel g_assoc_enabled], 0
    jne .off
    call assoc_enable
    jmp .done
.off:
    call assoc_disable
.done:
    add rsp, 0x28
    ret
; 开启：备份 -> 逐格式改名 UserChoice/设默认 -> 注册 -> 写标记；eax=1/0
assoc_enable:
    sub rsp, 0xB8
    lea rcx, [rel s_reg_state]
    lea rdx, [rel s_val_enabled]
    call assoc_reg_get_dword
    cmp eax, 1
    jne .proceed
    lea rcx, [rel s_reg_state]
    lea rdx, [rel s_val_backup]
    call assoc_reg_value_exists
    test eax, eax
    jnz .already
.proceed:
    call assoc_prepare_paths
    xor ecx, ecx
    lea rdx, [rel g_assoc_exe]
    mov r8d, 520
    call [__imp_GetModuleFileNameW]
    test eax, eax
    jz .fail
    call assoc_build_icon_cmd
    mov dword [rsp+0x50], 0
.ow_loop:
    mov eax, [rsp+0x50]
    cmp eax, ASSOC_EXT_COUNT
    jge .ow_done
    mov ecx, [rsp+0x50]
    lea rdx, [rel assoc_ext_ptrs]
    mov r8, [rdx+rcx*8]
    lea rcx, [rel g_assoc_path2]
    lea rdx, [rel s_reg_classes]
    call assoc_build2
    lea rcx, [rel g_assoc_path2]
    lea rdx, [rel s_reg_openwith]
    call [__imp_lstrcatW]
    lea rcx, [rel g_assoc_path2]
    lea rdx, [rel s_assoc_progid]
    lea r8, [rel s_empty_str]
    call assoc_reg_set_str
    test eax, eax
    jz .fail_cleanup
    inc dword [rsp+0x50]
    jmp .ow_loop
.ow_done:
    call assoc_register
    test eax, eax
    jz .fail_cleanup
    lea rcx, [rel s_reg_state]
    lea rdx, [rel s_val_enabled]
    mov r8d, 1
    call assoc_reg_set_dword
    test eax, eax
    jz .fail_cleanup
    call assoc_notify
    call assoc_open_settings
    mov dword [rel g_assoc_enabled], 1
    mov eax, 1
    add rsp, 0xB8
    ret
.fail_cleanup:
    call assoc_disable
    xor eax, eax
    add rsp, 0xB8
    ret
.already:
    mov dword [rel g_assoc_enabled], 1
    mov eax, 1
    add rsp, 0xB8
    ret
.fail:
    xor eax, eax
    add rsp, 0xB8
    ret

; 打开 Windows“默认应用”里本程序的页面，由用户在系统界面确认“设为默认”
assoc_open_settings:
    sub rsp, 0x38
    xor ecx, ecx
    lea rdx, [rel s_shell_open]
    lea r8, [rel s_settings_uri]
    xor r9d, r9d
    mov qword [rsp+0x20], 0
    mov qword [rsp+0x28], 1
    call [__imp_ShellExecuteW]
    add rsp, 0x38
    ret

; 关闭：移除本程序注册项与 OpenWithProgids 值；若某格式当前默认正是本程序则清除该 UserChoice
assoc_disable:
    sub rsp, 0xB8
    call assoc_prepare_paths
    mov dword [rsp+0x50], 0
.loop:
    mov eax, [rsp+0x50]
    cmp eax, ASSOC_EXT_COUNT
    jge .done
    mov ecx, [rsp+0x50]
    lea rdx, [rel assoc_ext_ptrs]
    mov rax, [rdx+rcx*8]
    mov [rsp+0x60], rax
    lea rcx, [rel g_assoc_path2]
    lea rdx, [rel s_reg_classes]
    mov r8, [rsp+0x60]
    call assoc_build2
    lea rcx, [rel g_assoc_path2]
    lea rdx, [rel s_reg_openwith]
    call [__imp_lstrcatW]
    lea rcx, [rel g_assoc_path2]
    lea rdx, [rel s_assoc_progid]
    call assoc_reg_delete_value
    lea rcx, [rel g_assoc_keypath]
    lea rdx, [rel s_reg_fileexts]
    mov r8, [rsp+0x60]
    call assoc_build2
    lea rcx, [rel g_assoc_keypath]
    lea rdx, [rel s_reg_userchoice]
    call [__imp_lstrcatW]
    lea rcx, [rel g_assoc_keypath]
    lea rdx, [rel s_val_progid]
    lea r8, [rel g_assoc_tmp]
    mov r9d, 32
    call assoc_reg_get_str
    test eax, eax
    jz .next
    lea rcx, [rel g_assoc_tmp]
    lea rdx, [rel s_assoc_progid]
    call [__imp_lstrcmpiW]
    test eax, eax
    jnz .next
    lea rcx, [rel g_assoc_keypath]
    call assoc_reg_delete_key
.next:
    inc dword [rsp+0x50]
    jmp .loop
.done:
    call assoc_unregister
    lea rcx, [rel s_reg_state]
    lea rdx, [rel s_val_enabled]
    call assoc_reg_delete_value
    lea rcx, [rel s_reg_state]
    lea rdx, [rel s_val_backup]
    call assoc_reg_delete_value
    lea rcx, [rel s_reg_state]
    call assoc_reg_delete_key
    call assoc_notify
    mov dword [rel g_assoc_enabled], 0
    mov eax, 1
    add rsp, 0xB8
    ret
