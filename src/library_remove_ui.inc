; ============================================================
;  ：主媒体库移除入口、确认、汇总反馈与 UI 刷新。
;
; 曲目定位始终先转稳定 ID，再一次性交给 library_remove_ids。本文件只操作
; 窗口状态和程序事务，不直接处理磁盘媒体文件。
; ============================================================

LIBRARY_REMOVE_UI_MESSAGE_CHARS equ 4096
LIBRARY_REMOVE_UI_CONFIRM_FLAGS equ 0x00000124 ; YESNO|DEFBUTTON2|ICONQUESTION
LIBRARY_REMOVE_UI_INFO_FLAGS    equ 0x00000040 ; OK|ICONINFORMATION
LIBRARY_REMOVE_UI_ERROR_FLAGS   equ 0x00000010 ; OK|ICONERROR
LIBRARY_REMOVE_UI_WARN_FLAGS    equ 0x00000030 ; OK|ICONWARNING

section .bss
alignb 8
g_library_remove_ui_ids          resq MAX_TRACKS
g_library_remove_ui_primary_slot resd 1
g_library_remove_ui_was_batch    resd 1
g_library_remove_ui_message      resw LIBRARY_REMOVE_UI_MESSAGE_CHARS

section .text

; 仅主库可用的 Delete 门。窗口禁用、搜索编辑、鼠标/菜单捕获和其它视图均
; 返回 0，让窗口过程按原路径处理或交还 DefWindowProc。
library_remove_ui_delete_gate:
    sub rsp, 0x28
    cmp dword [rel g_view], VIEW_ALL
    jne .no
    cmp dword [rel g_search_active], 0
    jne .no
    mov rcx, [rel g_hwnd]
    call [__imp_IsWindowEnabled]
    test eax, eax
    jz .no
    call [__imp_GetCapture]
    test rax, rax
    jnz .no
    mov eax, 1
    jmp .done
.no:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

; ecx=0：Delete，当前选中优先，无有效选中时回退右键目标。
; ecx=1：右键菜单，右键目标优先，无有效目标时回退当前选中。
; 多选模式忽略 ecx，只扫描 g_checked_tracks 中的槽位，不使用过滤后的视图。
; 返回：>0 为稳定 ID 数，-1 为空集合，-2 为无稳定 ID/状态无效。
library_remove_ui_collect_ids:
    push rbx
    push r12
    sub rsp, 0x38
    mov r12d, ecx
    xor ebx, ebx
    mov dword [rsp+0x20], 0          ; 已收集数
    mov dword [rsp+0x24], -1         ; 首个槽，供单曲确认取曲名
    mov dword [rel g_library_remove_ui_primary_slot], -1
    cmp dword [rel g_track_count], MAX_TRACKS
    ja .no_id
    cmp dword [rel g_multi_select], 0
    je .single_target

    mov dword [rel g_library_remove_ui_was_batch], 1
    xor ebx, ebx
.batch_loop:
    cmp ebx, MAX_TRACKS
    jae .collected
    cmp ebx, [rel g_track_count]
    jae .collected
    lea r8, [rel g_checked_tracks]
    cmp byte [r8+rbx], 0
    je .batch_next
    mov ecx, ebx
    lea rdx, [rsp+0x28]
    call identity_runtime_get_track_id
    test eax, eax
    jnz .no_id
    mov rax, [rsp+0x28]
    test rax, rax
    jz .no_id
    mov ecx, [rsp+0x20]
    cmp ecx, MAX_TRACKS
    jae .no_id
    lea r8, [rel g_library_remove_ui_ids]
    mov [r8+rcx*8], rax
    cmp dword [rel g_library_remove_ui_primary_slot], -1
    jne .batch_keep_primary
    mov [rel g_library_remove_ui_primary_slot], ebx
.batch_keep_primary:
    inc dword [rsp+0x20]
.batch_next:
    inc ebx
    jmp .batch_loop

.single_target:
    mov dword [rel g_library_remove_ui_was_batch], 0
    test r12d, r12d
    jnz .context_first
    mov eax, [rel g_selected]
    mov edx, [rel g_ctx_track]
    jmp .target_pair
.context_first:
    mov eax, [rel g_ctx_track]
    mov edx, [rel g_selected]
.target_pair:
    test eax, eax
    js .try_fallback
    cmp eax, MAX_TRACKS
    jae .try_fallback
    cmp eax, [rel g_track_count]
    jb .single_slot
.try_fallback:
    mov eax, edx
    test eax, eax
    js .collected
    cmp eax, MAX_TRACKS
    jae .collected
    cmp eax, [rel g_track_count]
    jae .collected
.single_slot:
    mov ebx, eax
    mov [rel g_library_remove_ui_primary_slot], eax
    mov ecx, eax
    lea rdx, [rsp+0x28]
    call identity_runtime_get_track_id
    test eax, eax
    jnz .no_id
    mov rax, [rsp+0x28]
    test rax, rax
    jz .no_id
    lea r8, [rel g_library_remove_ui_ids]
    mov [r8], rax
    mov dword [rsp+0x20], 1

.collected:
    mov eax, [rsp+0x20]
    test eax, eax
    jz .empty
    jmp .done
.empty:
    mov eax, -1
    jmp .done
.no_id:
    mov dword [rsp+0x20], 0
    mov eax, -2
.done:
    add rsp, 0x38
    pop r12
    pop rbx
    ret

; ecx=数量。默认按钮为“否”；无确认返回值按否处理。
library_remove_ui_confirm:
    sub rsp, 0x28
    mov [rsp+0x20], ecx
    cmp dword [rel g_library_remove_ui_was_batch], 0
    jne .batch
    mov eax, [rel g_library_remove_ui_primary_slot]
    imul eax, eax, TRACK_SIZE
    lea r10, [rel g_tracks]
    mov r8, [r10+rax]
    test r8, r8
    jnz .have_title
    lea r8, [rel s_rm_unknown_track]
.have_title:
    lea rcx, [rel g_library_remove_ui_message]
    lea rdx, [rel s_rm_confirm_single]
    mov r9d, [rsp+0x20]
    call [__imp_wsprintfW]
    jmp .show
.batch:
    lea rcx, [rel g_library_remove_ui_message]
    lea rdx, [rel s_rm_confirm_batch]
    mov r8d, [rsp+0x20]
    call [__imp_wsprintfW]
.show:
    xor ecx, ecx
    lea rdx, [rel g_library_remove_ui_message]
    lea r8, [rel s_rm_library_title]
    mov r9d, LIBRARY_REMOVE_UI_CONFIRM_FLAGS
    call [__imp_MessageBoxW]
    add rsp, 0x28
    ret

; 结果反馈类别；返回 0 表示回滚失败使用独立提示，其余为  错误类别文本。
library_remove_ui_failure_category:
    cmp ecx, LIBRARY_REMOVE_IDS_ROLLBACK_FAILED
    je .rollback
    test ecx, ecx
    jz .internal
    cmp ecx, LIBRARY_REMOVE_IDS_INTERNAL_FAILED
    ja .internal
    mov eax, ecx
    dec eax
    lea rdx, [rel library_remove_ui_failure_table]
    mov rax, [rdx+rax*8]
    ret
.rollback:
    xor eax, eax
    ret
.internal:
    lea rax, [rel s_rm_fail_internal]
    ret

; 成功结果由调用者先清理批量状态并刷新，再调用这里显示一次汇总。
library_remove_ui_report_success:
    sub rsp, 0x28
    mov [rsp+0x20], ecx
    lea rcx, [rel g_library_remove_ui_message]
    lea rdx, [rel s_rm_success]
    mov r8d, [rsp+0x20]
    call [__imp_wsprintfW]
    xor ecx, ecx
    lea rdx, [rel g_library_remove_ui_message]
    lea r8, [rel s_rm_library_title]
    mov r9d, LIBRARY_REMOVE_UI_INFO_FLAGS
    call [__imp_MessageBoxW]
    add rsp, 0x28
    ret

; ecx= 返回值。只显示对应失败类别，不清理选择、不刷新成成功状态。
library_remove_ui_report_failure:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    call library_remove_ui_failure_category
    test rax, rax
    jz .rollback
    mov [rsp+0x28], rax
    lea rcx, [rel g_library_remove_ui_message]
    lea rdx, [rel s_rm_failure_format]
    mov r8, [rsp+0x28]
    call [__imp_wsprintfW]
    lea rdx, [rel g_library_remove_ui_message]
    mov r9d, LIBRARY_REMOVE_UI_ERROR_FLAGS
    jmp .show
.rollback:
    lea rdx, [rel s_rm_fail_rollback]
    mov r9d, LIBRARY_REMOVE_UI_WARN_FLAGS
.show:
    xor ecx, ecx
    lea r8, [rel s_rm_library_title]
    call [__imp_MessageBoxW]
    add rsp, 0x38
    ret

; ecx=0/1，语义同 collect_ids。所有提示和事务都在这里汇合。
library_remove_ui_request:
    sub rsp, 0x38
    call library_remove_ui_collect_ids
    cmp eax, -1
    je .empty
    cmp eax, -2
    je .no_id
    test eax, eax
    jle .empty
    mov [rsp+0x20], eax
    mov ecx, eax
    call library_remove_ui_confirm
    cmp eax, 6                       ; IDYES
    jne .done

    ; 一次确认后只提交一次整个稳定 ID 集合。
    lea rcx, [rel g_library_remove_ui_ids]
    mov edx, [rsp+0x20]
    call library_remove_ids
    test eax, eax
    jnz .failed

    ; 成功后才退出多选并清空勾选；搜索过滤、重建、布局和文件状态一次刷新。
    call batch_reset
    call search_refresh
    call file_state_scan_tracks
    call invalidate_window
    mov ecx, [rsp+0x20]
    call library_remove_ui_report_success
    jmp .done
.failed:
    ;  可能在回滚保留的“已停止”状态上返回失败；只重绘现状，不执行成功清理。
    mov [rsp+0x28], eax
    call invalidate_window
    mov ecx, [rsp+0x28]
    call library_remove_ui_report_failure
    jmp .done
.empty:
    xor ecx, ecx
    lea rdx, [rel s_rm_empty]
    lea r8, [rel s_rm_library_title]
    mov r9d, LIBRARY_REMOVE_UI_INFO_FLAGS
    call [__imp_MessageBoxW]
    jmp .done
.no_id:
    xor ecx, ecx
    lea rdx, [rel s_rm_no_id]
    lea r8, [rel s_rm_library_title]
    mov r9d, LIBRARY_REMOVE_UI_WARN_FLAGS
    call [__imp_MessageBoxW]
.done:
    add rsp, 0x38
    ret

; 菜单命令的防御性视图门；正常路径只在 VIEW_ALL 用过，直接消息也不能绕过。
library_remove_ui_command:
    sub rsp, 0x28
    cmp dword [rel g_view], VIEW_ALL
    jne .done
    mov ecx, 1
    call library_remove_ui_request
.done:
    add rsp, 0x28
    ret

section .data
library_remove_ui_failure_table:
    dq s_rm_fail_plan
    dq s_rm_fail_identity
    dq s_rm_fail_queue
    dq s_rm_fail_custom
    dq s_rm_fail_history
    dq s_rm_fail_playlist
    dq s_rm_fail_metadata
    dq s_rm_fail_lyrics
    dq s_rm_fail_settings
    dq s_rm_fail_favorite
    dq s_rm_fail_library
    dq 0                            ; ROLLBACK_FAILED 使用专门的人工备份提示
    dq s_rm_fail_internal
