bits 64
default rel

VIEW_QUEUE      equ 3
VIEW_USER_BASE  equ 8
MAX_USER_PLAYLISTS equ 8

extern drag_reorder_start, drag_reorder_update, drag_reorder_commit
extern drag_reorder_cancel, drag_reorder_move_range, drag_reorder_find_track
extern drag_reorder_has_duplicate
extern g_drag_reorder_active, g_drag_reorder_insert
extern g_drag_reorder_destination, g_drag_reorder_changed
extern __imp_ExitProcess

global Entry

%assign check_site 0
%macro EXPECT_EAX 1
    %assign check_site check_site + 1
    cmp eax, %1
    je %%ok
    mov r11d, check_site
    call record_failure
%%ok:
%endmacro

%macro EXPECT_EDX 1
    %assign check_site check_site + 1
    cmp edx, %1
    je %%ok
    mov r11d, check_site
    call record_failure
%%ok:
%endmacro

%macro EXPECT_DWORD 2
    %assign check_site check_site + 1
    cmp dword [rel %1], %2
    je %%ok
    mov r11d, check_site
    call record_failure
%%ok:
%endmacro

section .bss
fail_count resd 1
first_fail resd 1

section .data
initial:  dd 10,20,30,40,50
duplicates: dd 7,8,7,9

section .text

record_failure:
    inc dword [rel fail_count]
    cmp dword [rel first_fail], 0
    jne .done
    mov [rel first_fail], r11d
.done:
    ret

Entry:
    sub rsp, 0x28
    mov dword [rel fail_count], 0
    mov dword [rel first_fail], 0

    ; 视图、行数、源槽位边界均拒绝；失败启动清空旧活动态。
    mov ecx, 16
    xor edx, edx
    mov r8d, 5
    call drag_reorder_start
    EXPECT_EAX 0
    EXPECT_DWORD g_drag_reorder_active, 0
    mov ecx, VIEW_QUEUE
    mov edx, 5
    mov r8d, 5
    call drag_reorder_start
    EXPECT_EAX 0
    mov ecx, VIEW_QUEUE
    xor edx, edx
    mov r8d, 257
    call drag_reorder_start
    EXPECT_EAX 0

    ; 原位两侧边界都不改变；向上/向下/首尾都投影到最终槽位。
    mov ecx, VIEW_QUEUE
    mov edx, 1
    mov r8d, 5
    call drag_reorder_start
    EXPECT_EAX 1
    mov ecx, 1
    call drag_reorder_update
    EXPECT_EAX 1
    EXPECT_EDX 0
    EXPECT_DWORD g_drag_reorder_destination, 1
    mov ecx, 2
    call drag_reorder_update
    EXPECT_EAX 2
    EXPECT_EDX 0
    EXPECT_DWORD g_drag_reorder_destination, 1
    mov ecx, 4
    call drag_reorder_update
    EXPECT_EAX 4
    EXPECT_EDX 1
    EXPECT_DWORD g_drag_reorder_destination, 3
    mov ecx, 0
    call drag_reorder_update
    EXPECT_EAX 0
    EXPECT_EDX 1
    EXPECT_DWORD g_drag_reorder_destination, 0
    mov ecx, -1
    call drag_reorder_update
    EXPECT_EAX -1
    EXPECT_EDX 0
    EXPECT_DWORD g_drag_reorder_insert, 0
    mov ecx, 6
    call drag_reorder_update
    EXPECT_EAX -1
    EXPECT_EDX 0
    EXPECT_DWORD g_drag_reorder_insert, 0
    mov ecx, 5
    call drag_reorder_update
    EXPECT_EAX 5
    EXPECT_EDX 1
    EXPECT_DWORD g_drag_reorder_destination, 4
    call drag_reorder_cancel
    EXPECT_EAX 1
    EXPECT_DWORD g_drag_reorder_active, 0
    call drag_reorder_cancel
    EXPECT_EAX 0
    call drag_reorder_commit
    EXPECT_EAX -1
    EXPECT_EDX 0

    ; 用户歌单同样受支持；提交返回最终位置和变化位并停用。
    mov ecx, VIEW_USER_BASE
    mov edx, 3
    mov r8d, 5
    call drag_reorder_start
    EXPECT_EAX 1
    mov ecx, 1
    call drag_reorder_update
    EXPECT_EAX 1
    EXPECT_EDX 1
    call drag_reorder_commit
    EXPECT_EAX 1
    EXPECT_EDX 1
    EXPECT_DWORD g_drag_reorder_active, 0

    ; 移首、移尾、向下搬移；原数组备份由窗口层负责。
    mov ecx, VIEW_QUEUE
    mov edx, 2
    mov r8d, 5
    call drag_reorder_start
    xor ecx, ecx
    call drag_reorder_update
    EXPECT_EAX 0
    EXPECT_DWORD g_drag_reorder_destination, 0
    call drag_reorder_cancel
    xor ecx, ecx
    call drag_reorder_cancel
    lea rcx, [rel initial]
    mov edx, 5
    mov r8d, 3
    mov r9d, 1
    call drag_reorder_move_range
    EXPECT_EAX 1
    EXPECT_DWORD initial, 10
    EXPECT_DWORD initial+4, 40
    EXPECT_DWORD initial+8, 20
    EXPECT_DWORD initial+12, 30
    EXPECT_DWORD initial+16, 50
    lea rcx, [rel initial]
    mov edx, 5
    xor r8d, r8d
    mov r9d, 3
    call drag_reorder_move_range
    EXPECT_EAX 1
    EXPECT_DWORD initial, 40
    EXPECT_DWORD initial+4, 20
    EXPECT_DWORD initial+8, 30
    EXPECT_DWORD initial+12, 10
    EXPECT_DWORD initial+16, 50
    lea rcx, [rel initial]
    mov edx, 5
    mov r8d, 2
    mov r9d, 2
    call drag_reorder_move_range
    EXPECT_EAX 0
    lea rcx, [rel initial]
    mov edx, 5
    mov r8d, 5
    xor r9d, r9d
    call drag_reorder_move_range
    EXPECT_EAX 0
    EXPECT_DWORD initial, 40

    ; 当前播放/选择保存的是曲目 ID；按 ID 在移动后的序列重新求位置。
    lea rcx, [rel initial]
    mov edx, 5
    mov r8d, 30
    call drag_reorder_find_track
    EXPECT_EAX 2
    lea rcx, [rel initial]
    mov edx, 5
    mov r8d, 99
    call drag_reorder_find_track
    EXPECT_EAX -1

    ; 重复检测供队列入口拒绝；歌单按槽位连续搬移仍保留两个重复实例。
    lea rcx, [rel initial]
    mov edx, 5
    call drag_reorder_has_duplicate
    EXPECT_EAX 0
    lea rcx, [rel duplicates]
    mov edx, 4
    call drag_reorder_has_duplicate
    EXPECT_EAX 1
    lea rcx, [rel duplicates]
    mov edx, 4
    xor r8d, r8d
    mov r9d, 2
    call drag_reorder_move_range
    EXPECT_EAX 1
    EXPECT_DWORD duplicates, 8
    EXPECT_DWORD duplicates+4, 7
    EXPECT_DWORD duplicates+8, 7
    EXPECT_DWORD duplicates+12, 9
    lea rcx, [rel duplicates]
    mov edx, 4
    mov r8d, 3
    mov r9d, 1
    call drag_reorder_move_range
    EXPECT_EAX 1
    EXPECT_DWORD duplicates, 8
    EXPECT_DWORD duplicates+4, 9
    EXPECT_DWORD duplicates+8, 7
    EXPECT_DWORD duplicates+12, 7

    mov ecx, [rel fail_count]
    call [__imp_ExitProcess]
