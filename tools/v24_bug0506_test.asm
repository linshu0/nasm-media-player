bits 64
default rel

extern module_path_validate, load_fonts, reload_ui_fonts
extern font_remove_builtin_loaded, font_shutdown
extern g_path_buf, g_settings_ui_scale
extern g_builtin_font_regular_loaded
extern g_builtin_font_medium_loaded
extern g_builtin_font_bold_loaded
extern __imp_ExitProcess

global test_entry
global __imp_AddFontResourceExW
global __imp_RemoveFontResourceExW

section .data
; 产品源码通过 __imp_* 数据槽间接调用；数据槽指向夹具函数。
__imp_AddFontResourceExW: dq fake_add_font
__imp_RemoveFontResourceExW: dq fake_remove_font
valid_module: dw 'C',':',0x005C,'a','p','p',0x005C,'p','l','a','y','e','r','.','e','x','e',0
no_separator: dw 'p','l','a','y','e','r','.','e','x','e',0
trailing_separator: dw 'C',':',0x005C,'a','p','p',0x005C,0
test_root: dw 'C',':',0x005C,'t','e','s','t',0x005C,0

section .bss
path_scratch resb 1042
fail_count resd 1
add_plan_mask resd 1
add_plan_index resd 1
remove_plan_mask resd 1
remove_plan_index resd 1
add_calls resq 1
add_successes resq 1
remove_calls resq 1
remove_successes resq 1

%macro EXPECT_FALSE 0
    test eax, eax
    jz %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_TRUE 0
    test eax, eax
    jnz %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_QWORD 2
    cmp qword [rel %1], %2
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_STATES 3
    cmp byte [rel g_builtin_font_regular_loaded], %1
    je %%regular_ok
    inc dword [rel fail_count]
%%regular_ok:
    cmp byte [rel g_builtin_font_medium_loaded], %2
    je %%medium_ok
    inc dword [rel fail_count]
%%medium_ok:
    cmp byte [rel g_builtin_font_bold_loaded], %3
    je %%bold_ok
    inc dword [rel fail_count]
%%bold_ok:
%endmacro

section .text

; 隔离夹具替代两项 Win32 注册 API；计划位图决定对应调用成功或失败。
fake_add_font:
    inc qword [rel add_calls]
    mov eax, [rel add_plan_index]
    inc dword [rel add_plan_index]
    and eax, 7
    mov ecx, eax
    mov eax, [rel add_plan_mask]
    bt eax, ecx
    jnc .fail
    inc qword [rel add_successes]
    mov eax, 1
    ret
.fail:
    xor eax, eax
    ret

fake_remove_font:
    inc qword [rel remove_calls]
    mov eax, [rel remove_plan_index]
    inc dword [rel remove_plan_index]
    and eax, 7
    mov ecx, eax
    mov eax, [rel remove_plan_mask]
    bt eax, ecx
    jnc .fail
    inc qword [rel remove_successes]
    mov eax, 1
    ret
.fail:
    xor eax, eax
    ret

test_entry:
    push rbx
    push rsi
    push rdi
    push r12
    sub rsp, 0x28

    ; BUG-06：普通路径、cap-1、cap、超容量、失败/截断/嵌入 NUL/目录语义。
    lea rcx, [rel valid_module]
    mov edx, 17
    mov r8d, 520
    call module_path_validate
    EXPECT_TRUE

    lea rdi, [rel path_scratch]
    mov ax, 'A'
    mov ecx, 521
    cld
    rep stosw
    mov word [rel path_scratch], 'C'
    mov word [rel path_scratch+2], ':'
    mov word [rel path_scratch+4], 0x5C
    mov word [rel path_scratch+519*2], 0
    lea rcx, [rel path_scratch]
    mov edx, 519
    mov r8d, 520
    call module_path_validate
    EXPECT_TRUE
    mov edx, 520
    call module_path_validate
    EXPECT_FALSE
    mov edx, 521
    call module_path_validate
    EXPECT_FALSE
    mov edx, 0
    call module_path_validate
    EXPECT_FALSE

    lea rcx, [rel valid_module]
    mov edx, 17
    mov r8d, 520
    mov word [rel valid_module+17*2], 'x'
    call module_path_validate
    EXPECT_FALSE
    mov word [rel valid_module+17*2], 0

    mov word [rel valid_module+10*2], 0
    call module_path_validate
    EXPECT_FALSE
    mov word [rel valid_module+10*2], 'y'

    lea rcx, [rel no_separator]
    mov edx, 10
    mov r8d, 520
    call module_path_validate
    EXPECT_FALSE

    lea rcx, [rel trailing_separator]
    mov edx, 7
    mov r8d, 520
    call module_path_validate
    EXPECT_FALSE

    xor ecx, ecx
    mov edx, 17
    mov r8d, 520
    call module_path_validate
    EXPECT_FALSE

    ; BUG-05：使用真实 load/reload/shutdown，仅替换字体注册 API 便于计数。
    lea rsi, [rel test_root]
    lea rdi, [rel g_path_buf]
    mov ecx, 9
    cld
    rep movsw
    mov dword [rel g_settings_ui_scale], 100

    mov dword [rel add_plan_mask], 255
    mov dword [rel add_plan_index], 0
    mov dword [rel remove_plan_mask], 255
    mov dword [rel remove_plan_index], 0

    call load_fonts
    EXPECT_QWORD add_calls, 3
    EXPECT_QWORD add_successes, 3
    EXPECT_QWORD remove_calls, 0
    EXPECT_STATES 1, 1, 1

    ; 直接重入必须替换 HFONT 且保持注册净数为三，不覆盖旧句柄。
    call load_fonts
    EXPECT_QWORD add_calls, 6
    EXPECT_QWORD add_successes, 6
    EXPECT_QWORD remove_calls, 3
    EXPECT_QWORD remove_successes, 3
    EXPECT_STATES 1, 1, 1

%rep 100
    call reload_ui_fonts
    EXPECT_TRUE
%endrep
    EXPECT_QWORD add_calls, 306
    EXPECT_QWORD add_successes, 306
    EXPECT_QWORD remove_calls, 303
    EXPECT_QWORD remove_successes, 303
    EXPECT_STATES 1, 1, 1

    ; Remove 部分失败：成功项清位，失败项保留，后续只重试仍标记的一项。
    mov dword [rel remove_plan_mask], 5
    mov dword [rel remove_plan_index], 0
    call font_remove_builtin_loaded
    EXPECT_QWORD remove_calls, 306
    EXPECT_QWORD remove_successes, 305
    EXPECT_STATES 0, 1, 0
    mov dword [rel remove_plan_mask], 255
    mov dword [rel remove_plan_index], 0
    call font_remove_builtin_loaded
    EXPECT_QWORD remove_calls, 307
    EXPECT_QWORD remove_successes, 306
    EXPECT_STATES 0, 0, 0

    ; 退出清理执行两次：第二次必须没有 Remove 调用。
    call load_fonts
    call font_shutdown
    call font_shutdown
    EXPECT_QWORD add_calls, 309
    EXPECT_QWORD add_successes, 309
    EXPECT_QWORD remove_calls, 310
    EXPECT_QWORD remove_successes, 309
    EXPECT_STATES 0, 0, 0

    ; Add 部分失败不得置位；下一次 load 仅用新注册补齐。
    mov dword [rel add_plan_mask], 5
    mov dword [rel add_plan_index], 0
    call load_fonts
    EXPECT_QWORD add_calls, 312
    EXPECT_QWORD add_successes, 311
    EXPECT_STATES 1, 0, 1
    mov dword [rel add_plan_mask], 7
    mov dword [rel add_plan_index], 0
    call load_fonts
    call font_shutdown
    EXPECT_QWORD add_calls, 315
    EXPECT_QWORD add_successes, 314
    EXPECT_QWORD remove_calls, 315
    EXPECT_QWORD remove_successes, 314
    EXPECT_STATES 0, 0, 0

    mov ecx, [rel fail_count]
    call [rel __imp_ExitProcess]
    int3
