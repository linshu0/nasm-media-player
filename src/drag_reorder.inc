; ============================================================
; 拖动排序 队列/用户歌单拖动排序纯模型。
;
; 数组元素始终按源槽位操作，因此重复歌曲也只移动被拖动的实例。
; 插入位置使用“原始列表中的边界槽”：0=首行前，count=末行后。
; 提交只返回最终位置，不调用保存、窗口或其它运行时服务。
; ============================================================

DRAG_REORDER_MAX equ 256
%ifndef VIEW_QUEUE
    %define VIEW_QUEUE 3
%endif
%ifndef VIEW_USER_BASE
    %define VIEW_USER_BASE 8
%endif
%ifndef MAX_USER_PLAYLISTS
    %define MAX_USER_PLAYLISTS 8
%endif

global drag_reorder_start, drag_reorder_update
global drag_reorder_commit, drag_reorder_cancel
global drag_reorder_move_range, drag_reorder_find_track
global drag_reorder_has_duplicate
global g_drag_reorder_active, g_drag_reorder_view, g_drag_reorder_source
global g_drag_reorder_row_count, g_drag_reorder_insert
global g_drag_reorder_destination, g_drag_reorder_changed

section .bss
alignb 4
g_drag_reorder_active      resd 1
g_drag_reorder_view        resd 1
g_drag_reorder_source      resd 1
g_drag_reorder_row_count   resd 1
g_drag_reorder_insert      resd 1
g_drag_reorder_destination resd 1
g_drag_reorder_changed     resd 1

section .text

; ecx=view，edx=源槽位，r8d=行数；eax=1 启动，0 拒绝并清空旧状态。
drag_reorder_start:
    mov dword [rel g_drag_reorder_active], 0
    mov dword [rel g_drag_reorder_changed], 0
    mov dword [rel g_drag_reorder_insert], -1
    mov dword [rel g_drag_reorder_destination], -1
    cmp ecx, VIEW_QUEUE
    je .view_ok
    cmp ecx, VIEW_USER_BASE
    jb .reject
    cmp ecx, VIEW_USER_BASE + MAX_USER_PLAYLISTS
    jae .reject
.view_ok:
    cmp r8d, 1
    jl .reject
    cmp r8d, DRAG_REORDER_MAX
    jg .reject
    cmp edx, r8d
    jae .reject
    mov [rel g_drag_reorder_view], ecx
    mov [rel g_drag_reorder_source], edx
    mov [rel g_drag_reorder_row_count], r8d
    mov [rel g_drag_reorder_insert], edx
    mov [rel g_drag_reorder_destination], edx
    mov dword [rel g_drag_reorder_active], 1
    mov eax, 1
    ret
.reject:
    xor eax, eax
    ret

; ecx=原始列表插槽边界；eax=该边界（无效时 -1），edx=是否改变最终位置。
; 越界更新整体拒绝，保留上一有效指示位置。
drag_reorder_update:
    cmp dword [rel g_drag_reorder_active], 0
    je .invalid
    test ecx, ecx
    js .invalid
    cmp ecx, [rel g_drag_reorder_row_count]
    jg .invalid
    mov eax, ecx
    mov r8d, ecx
    mov ecx, [rel g_drag_reorder_source]
    cmp r8d, ecx
    jle .destination_ready
    dec r8d
.destination_ready:
    mov [rel g_drag_reorder_insert], eax
    mov [rel g_drag_reorder_destination], r8d
    xor edx, edx
    cmp r8d, ecx
    setne dl
    mov [rel g_drag_reorder_changed], edx
    ret
.invalid:
    mov eax, -1
    xor edx, edx
    ret

; eax=最终位置，edx=是否改变；结束后停用。无活动拖动时 eax=-1。
drag_reorder_commit:
    cmp dword [rel g_drag_reorder_active], 0
    je .inactive
    mov eax, [rel g_drag_reorder_destination]
    mov edx, [rel g_drag_reorder_changed]
    mov dword [rel g_drag_reorder_active], 0
    ret
.inactive:
    mov eax, -1
    xor edx, edx
    ret

; eax=1 表示确实取消了一个活动拖动，0 表示本来未活动。
drag_reorder_cancel:
    cmp dword [rel g_drag_reorder_active], 0
    je .inactive
    mov dword [rel g_drag_reorder_active], 0
    mov dword [rel g_drag_reorder_changed], 0
    mov eax, 1
    ret
.inactive:
    xor eax, eax
    ret

; rcx=数组，edx=行数，r8d=源槽位，r9d=最终槽位。
; 原地搬移一个槽位实例；eax=1 已移动，0 为无效或原位。
drag_reorder_move_range:
    test rcx, rcx
    jz .no_move
    cmp edx, 1
    jl .no_move
    cmp edx, DRAG_REORDER_MAX
    jg .no_move
    cmp r8d, edx
    jae .no_move
    cmp r9d, edx
    jae .no_move
    cmp r8d, r9d
    je .no_move
    mov r10d, [rcx+r8*4]
    cmp r9d, r8d
    jl .move_up
    mov eax, r8d
.down_loop:
    cmp eax, r9d
    jge .store
    mov r11d, [rcx+rax*4+4]
    mov [rcx+rax*4], r11d
    inc eax
    jmp .down_loop
.move_up:
    mov eax, r8d
.up_loop:
    cmp eax, r9d
    jle .store
    mov r11d, [rcx+rax*4-4]
    mov [rcx+rax*4], r11d
    dec eax
    jmp .up_loop
.store:
    mov [rcx+r9*4], r10d
    mov eax, 1
    ret
.no_move:
    xor eax, eax
    ret

; rcx=数组，edx=行数，r8d=曲目 ID；eax=重排后首个匹配槽位，未找到 -1。
drag_reorder_find_track:
    xor eax, eax
.find_loop:
    cmp eax, edx
    jge .not_found
    cmp [rcx+rax*4], r8d
    je .found
    inc eax
    jmp .find_loop
.not_found:
    mov eax, -1
.found:
    ret

; rcx=数组，edx=行数；eax=1 表示存在重复值。旧队列格式加载会去重，
; 窗口层据此拒绝队列重复槽拖动；歌单可继续按槽位实例安全移动。
drag_reorder_has_duplicate:
    xor r8d, r8d
.outer:
    cmp r8d, edx
    jge .unique
    mov eax, [rcx+r8*4]
    mov r9d, r8d
    inc r9d
.inner:
    cmp r9d, edx
    jge .next
    cmp [rcx+r9*4], eax
    je .duplicate
    inc r9d
    jmp .inner
.next:
    inc r8d
    jmp .outer
.duplicate:
    mov eax, 1
    ret
.unique:
    xor eax, eax
    ret
