bits 64
default rel

extern main_keydown
extern g_view_count
extern g_view_order
extern g_track_count
extern g_selected
extern g_current
extern g_playing
extern g_scroll_top
extern g_visible_rows
extern g_multi_select
extern g_checked_tracks
extern g_search_active
extern __imp_ExitProcess

global feat10_no_window_entry

%macro EXPECT_EAX 1
    cmp eax, %1
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_DWORD 2
    cmp dword [rel %1], %2
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro CLEAR_CHECKS 0
    lea rax, [rel g_checked_tracks]
    mov dword [rax], 0
%endmacro

section .bss
align 4
fail_count: resd 1

section .text
feat10_no_window_entry:
    sub rsp, 0x28

    mov dword [rel g_view_count], 3
    lea rax, [rel g_view_order]
    mov dword [rax], 0
    mov dword [rax+4], 1
    mov dword [rax+8], 2
    mov dword [rel g_track_count], 3
    mov dword [rel g_selected], 0
    mov dword [rel g_current], 0x55
    mov dword [rel g_playing], 0
    mov dword [rel g_scroll_top], 0
    mov dword [rel g_visible_rows], 2
    mov dword [rel g_multi_select], 0
    CLEAR_CHECKS

    ; Down/Up 只移动列表焦点并跟随滚动；两端不环绕，不碰当前曲目/播放态。
    mov ecx, 0x28
    xor edx, edx
    mov r8d, 1
    call main_keydown
    EXPECT_EAX 1
    EXPECT_DWORD g_selected, 1
    EXPECT_DWORD g_scroll_top, 0
    EXPECT_DWORD g_current, 0x55
    EXPECT_DWORD g_playing, 0

    mov ecx, 0x28
    xor edx, edx
    mov r8d, 1
    call main_keydown
    EXPECT_DWORD g_selected, 2
    EXPECT_DWORD g_scroll_top, 1

    mov ecx, 0x28
    xor edx, edx
    mov r8d, 1
    call main_keydown
    EXPECT_DWORD g_selected, 2
    EXPECT_DWORD g_scroll_top, 1

    mov ecx, 0x26
    xor edx, edx
    mov r8d, 1
    call main_keydown
    EXPECT_DWORD g_selected, 1
    EXPECT_DWORD g_scroll_top, 1

    mov ecx, 0x26
    xor edx, edx
    mov r8d, 1
    call main_keydown
    EXPECT_DWORD g_selected, 0
    EXPECT_DWORD g_scroll_top, 0

    mov ecx, 0x26
    xor edx, edx
    mov r8d, 1
    call main_keydown
    EXPECT_EAX 1
    EXPECT_DWORD g_selected, 0
    EXPECT_DWORD g_scroll_top, 0
    EXPECT_DWORD g_current, 0x55
    EXPECT_DWORD g_playing, 0

    ; 旧裸 A 保持；Ctrl+A 同样调用现有 batch_select_all；其他修饰键/重复不误触。
    mov dword [rel g_multi_select], 1
    mov ecx, 0x41
    xor edx, edx
    mov r8d, 1
    call main_keydown
    EXPECT_EAX 1
    lea rax, [rel g_checked_tracks]
    cmp byte [rax], 1
    je .bare_first_ok
    inc dword [rel fail_count]
.bare_first_ok:
    cmp byte [rax+1], 1
    je .bare_second_ok
    inc dword [rel fail_count]
.bare_second_ok:
    cmp byte [rax+2], 1
    je .bare_third_ok
    inc dword [rel fail_count]
.bare_third_ok:

    CLEAR_CHECKS
    mov ecx, 0x41
    mov edx, 1
    mov r8d, 1
    call main_keydown
    EXPECT_EAX 1
    lea rax, [rel g_checked_tracks]
    cmp byte [rax], 1
    je .ctrl_first_ok
    inc dword [rel fail_count]
.ctrl_first_ok:
    cmp byte [rax+1], 1
    je .ctrl_second_ok
    inc dword [rel fail_count]
.ctrl_second_ok:
    cmp byte [rax+2], 1
    je .ctrl_third_ok
    inc dword [rel fail_count]
.ctrl_third_ok:

    CLEAR_CHECKS
    mov ecx, 0x41
    mov edx, 1
    mov r8d, 0x40000001
    call main_keydown
    EXPECT_EAX 1
    lea rax, [rel g_checked_tracks]
    cmp byte [rax], 0
    je .repeat_zero_ok
    inc dword [rel fail_count]
.repeat_zero_ok:

    mov ecx, 0x41
    mov edx, 2
    mov r8d, 1
    call main_keydown
    EXPECT_EAX 0
    mov ecx, 0x28
    mov edx, 1
    mov r8d, 1
    call main_keydown
    EXPECT_EAX 0
    EXPECT_DWORD g_selected, 0

    ; Ctrl+F 复用主搜索框的焦点入口；重复态不再重复进入。
    mov dword [rel g_search_active], 0
    mov ecx, 0x46
    mov edx, 1
    mov r8d, 0x40000001
    call main_keydown
    EXPECT_EAX 1
    EXPECT_DWORD g_search_active, 0
    mov ecx, 0x46
    mov edx, 1
    mov r8d, 1
    call main_keydown
    EXPECT_EAX 1
    EXPECT_DWORD g_search_active, 1
    mov dword [rel g_search_active], 0

    mov dword [rel g_multi_select], 0
    mov ecx, 0x41
    mov edx, 1
    mov r8d, 1
    call main_keydown
    EXPECT_EAX 0

    ; Esc 仅在批量模式退出；普通列表不消费模态/默认处理。
    mov dword [rel g_multi_select], 1
    mov ecx, 0x1B
    xor edx, edx
    mov r8d, 1
    call main_keydown
    EXPECT_EAX 1
    EXPECT_DWORD g_multi_select, 0
    mov ecx, 0x1B
    xor edx, edx
    mov r8d, 1
    call main_keydown
    EXPECT_EAX 0

    mov ecx, [rel fail_count]
    call [rel __imp_ExitProcess]
    hlt
