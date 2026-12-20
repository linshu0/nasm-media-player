; ============================================================
; 同步导入的可见进度与协作取消（导入进度）
; ============================================================
; 导入仍在 UI 线程同步执行。这里不泵消息：文件边界只轮询 Esc，并通过
; InvalidateRect + UpdateWindow 请求一次同步重绘。绘制层只读取任务快照；
; 它不启动菜单、播放、保存或关闭流程。

IMPORT_PROGRESS_UI_TEXT_MAX equ 128
PM_NOREMOVE equ 0
PM_REMOVE   equ 1

section .bss align=4
g_import_progress_ui_visible resd 1
g_import_progress_ui_buf     resb IMPORT_PROGRESS_UI_TEXT_MAX*2

section .data
s_import_progress_fmt:
    ; Esc取消 扫描%u 导入%u 跳过%u 失败%u
    dw 0x0045, 0x0073, 0x0063, 0x53D6, 0x6D88, 0x0020
    dw 0x626B, 0x63CF, 0x0025, 0x0075, 0x0020
    dw 0x5BFC, 0x5165, 0x0025, 0x0075, 0x0020
    dw 0x8DF3, 0x8FC7, 0x0025, 0x0075, 0x0020
    dw 0x5931, 0x8D25, 0x0025, 0x0075, 0x0000

s_import_progress_canceling:
    ; 正在取消，完成当前文件后停止
    dw 0x6B63, 0x5728, 0x53D6, 0x6D88, 0xFF0C, 0x5B8C, 0x6210
    dw 0x5F53, 0x524D, 0x6587, 0x4EF6, 0x540E, 0x505C, 0x6B62, 0x0000

section .text

; 开始显示一批导入。任务状态由 import_task.inc 独立保存。
import_progress_ui_begin:
    sub rsp, 0x28
    mov dword [rel g_import_progress_ui_visible], 1
    call import_progress_ui_refresh
    add rsp, 0x28
    ret

; 批尾撤掉临时文本并立即恢复原艺术家/播放失败跳过 状态行。可安全重复调用。
import_progress_ui_end:
    sub rsp, 0x28
    mov dword [rel g_import_progress_ui_visible], 0
    call import_progress_ui_refresh
    add rsp, 0x28
    ret

; 请求同步重绘临时文本所在的播放器行；不读取或派发窗口消息。
import_progress_ui_refresh:
    sub rsp, 0x28
    cmp qword [rel g_hwnd], 0
    je .done
    mov ecx, 64
    mov edx, [rel g_playerY]
    add edx, 28
    mov r8d, 222
    mov r9d, 22
    call invalidate_rect
    mov rcx, [rel g_hwnd]
    test rcx, rcx
    jz .done
    call [__imp_UpdateWindow]
.done:
    add rsp, 0x28
    ret

; 文件边界只查看 WM_KEYDOWN：先无破坏地识别队首 Esc，确认后才移除它；
; 其他按键保持原样。随后再读物理状态，覆盖按键消息此前已处理但键仍按住
; 的情况。这里不调用 Translate/Dispatch，菜单或窗口处理器不会在导入中重入。
import_progress_ui_poll_cancel:
    sub rsp, 0x58
    cmp qword [rel g_hwnd], 0
    je .physical
    lea rcx, [rsp+0x28]
    mov rdx, [rel g_hwnd]
    mov r8d, WM_KEYDOWN
    mov r9d, WM_KEYDOWN
    mov dword [rsp+0x20], PM_NOREMOVE
    call [__imp_PeekMessageW]
    test eax, eax
    jz .physical
    cmp qword [rsp+0x28+0x10], VK_ESCAPE
    jne .physical
    ; 已确认是 Esc，仅移除这一条按键消息，避免导入返回后再次处理它。
    lea rcx, [rsp+0x28]
    mov rdx, [rel g_hwnd]
    mov r8d, WM_KEYDOWN
    mov r9d, WM_KEYDOWN
    mov dword [rsp+0x20], PM_REMOVE
    call [__imp_PeekMessageW]
    call import_task_request_cancel
    test eax, eax
    jz .done
    call import_progress_ui_refresh
    jmp .done
.physical:
    mov ecx, VK_ESCAPE
    call [__imp_GetAsyncKeyState]
    test ax, 0x8000
    jz .done
    call import_task_request_cancel
    test eax, eax
    jz .done
    call import_progress_ui_refresh
.done:
    add rsp, 0x58
    ret

; 每次真正绘制时从任务快照生成文本。仅覆盖底部播放条的艺术家/状态行；
; g_import_progress_ui_visible=0 时完全不绘制，原绘制结果自然恢复。
import_progress_ui_draw:
    sub rsp, 0x88
    cmp dword [rel g_import_progress_ui_visible], 0
    je .done
    lea rcx, [rsp+0x40]
    call import_task_snapshot
    test eax, eax
    jz .done
    cmp dword [rsp+0x40+IMPORT_TASK_SNAPSHOT_ACTIVE], 0
    je .done

    mov r10d, [rel g_clr_content]
    mov ecx, 64
    mov edx, [rel g_playerY]
    add edx, 28
    mov r8d, 222
    mov r9d, 22
    call fill_rect

    cmp dword [rsp+0x40+IMPORT_TASK_SNAPSHOT_CANCEL_REQUESTED], 0
    jne .canceling
    lea rcx, [rel g_import_progress_ui_buf]
    lea rdx, [rel s_import_progress_fmt]
    mov r8d, [rsp+0x40+IMPORT_TASK_SNAPSHOT_SCANNED]
    mov r9d, [rsp+0x40+IMPORT_TASK_SNAPSHOT_IMPORTED]
    mov eax, [rsp+0x40+IMPORT_TASK_SNAPSHOT_SKIPPED]
    mov [rsp+0x20], eax
    mov eax, [rsp+0x40+IMPORT_TASK_SNAPSHOT_FAILED]
    mov [rsp+0x28], eax
    call [__imp_wsprintfW]
    lea rcx, [rel g_import_progress_ui_buf]
    jmp .text_ready
.canceling:
    lea rcx, [rel s_import_progress_canceling]
.text_ready:
    SET_TEXT g_font_11, g_clr_text2, FLAG_LEFT, 18
    mov edx, 68
    mov r8d, [rel g_playerY]
    add r8d, 30
    mov r9d, 214
    call text_line
.done:
    add rsp, 0x88
    ret
