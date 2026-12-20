; ============================================================
; 同步导入任务状态（导入进度）
; ============================================================
; This module is deliberately a leaf-only state machine.  It owns no worker,
; queue, timer or persistence and performs no calls.  All production batches
; still run synchronously on the UI thread.
;
; Classification contract for batch callers:
;   imported - a new library slot was committed;
;   skipped  - the normalized path already existed (duplicate);
;   failed   - the path was rejected, capacity was full, BASS could not open
;              the file, or no new slot was committed for another reason;
;   canceled - one or more later files were left untouched at a file boundary.
; A request made while a file is being decoded/tagged never interrupts that
; file.  Its success or failure is recorded first; only the next boundary may
; observe should_cancel.  finish refuses to close an in-flight file.

IMPORT_TASK_FLAG_ACTIVE          equ 0x00000001
IMPORT_TASK_FLAG_CANCEL_REQUESTED equ 0x00000002
IMPORT_TASK_FLAG_IN_FILE         equ 0x00000004
IMPORT_TASK_FLAG_CURRENT_SCANNED equ 0x00000008
IMPORT_TASK_FLAG_CANCELED        equ 0x00000010

; import_task_snapshot writes this 32-byte, dword-aligned record.
IMPORT_TASK_SNAPSHOT_SCANNED          equ 0
IMPORT_TASK_SNAPSHOT_IMPORTED         equ 4
IMPORT_TASK_SNAPSHOT_SKIPPED          equ 8
IMPORT_TASK_SNAPSHOT_FAILED           equ 12
IMPORT_TASK_SNAPSHOT_CANCELED         equ 16
IMPORT_TASK_SNAPSHOT_ACTIVE           equ 20
IMPORT_TASK_SNAPSHOT_IN_FILE          equ 24
IMPORT_TASK_SNAPSHOT_CANCEL_REQUESTED equ 28
IMPORT_TASK_SNAPSHOT_SIZE             equ 32

; Return values for the tracked batch-file wrapper.
IMPORT_TASK_RESULT_IMPORTED equ 0
IMPORT_TASK_RESULT_SKIPPED  equ 1
IMPORT_TASK_RESULT_FAILED   equ 2
IMPORT_TASK_RESULT_CANCELED equ 3

section .bss align=4
g_import_task_flags            resd 1
g_import_task_scanned          resd 1
g_import_task_imported         resd 1
g_import_task_skipped          resd 1
g_import_task_failed           resd 1

section .text

; Start a fresh synchronous batch.  reset intentionally discards an older
; snapshot and marks the new task active but not canceled.
import_task_reset:
    mov dword [rel g_import_task_flags], IMPORT_TASK_FLAG_ACTIVE
    mov dword [rel g_import_task_scanned], 0
    mov dword [rel g_import_task_imported], 0
    mov dword [rel g_import_task_skipped], 0
    mov dword [rel g_import_task_failed], 0
    ret

; Enter the file boundary.  Returns 1 only when a file may start.  A pending
; cancel request or an already-current file makes the call a no-op returning 0.
import_task_begin_file:
    xor eax, eax
    test dword [rel g_import_task_flags], IMPORT_TASK_FLAG_ACTIVE
    jz .done
    test dword [rel g_import_task_flags], IMPORT_TASK_FLAG_IN_FILE
    jnz .done
    test dword [rel g_import_task_flags], IMPORT_TASK_FLAG_CANCEL_REQUESTED
    jnz .done
    or dword [rel g_import_task_flags], IMPORT_TASK_FLAG_IN_FILE
    mov eax, 1
.done:
    ret

; Count the current file exactly once, after it has passed discovery/setup.
import_task_record_scanned:
    xor eax, eax
    mov edx, [rel g_import_task_flags]
    mov ecx, edx
    and ecx, (IMPORT_TASK_FLAG_ACTIVE | IMPORT_TASK_FLAG_IN_FILE | IMPORT_TASK_FLAG_CURRENT_SCANNED)
    cmp ecx, (IMPORT_TASK_FLAG_ACTIVE | IMPORT_TASK_FLAG_IN_FILE)
    jne .done
    test edx, IMPORT_TASK_FLAG_CURRENT_SCANNED
    jnz .done
    or edx, IMPORT_TASK_FLAG_CURRENT_SCANNED
    mov [rel g_import_task_flags], edx
    inc dword [rel g_import_task_scanned]
    mov eax, 1
.done:
    ret

; Record the terminal outcome for the current file and close only that file.
; A duplicate is skipped; a new-library commit is imported.  Every other file
; outcome, including full capacity and decoder failure, is failed.
import_task_record_imported:
    lea rdx, [rel g_import_task_imported]
    jmp import_task_close_record

import_task_record_skipped:
    lea rdx, [rel g_import_task_skipped]
    jmp import_task_close_record

import_task_record_failed:
    lea rdx, [rel g_import_task_failed]

import_task_close_record:
    xor eax, eax
    mov r8d, [rel g_import_task_flags]
    mov ecx, r8d
    and ecx, (IMPORT_TASK_FLAG_ACTIVE | IMPORT_TASK_FLAG_IN_FILE | IMPORT_TASK_FLAG_CURRENT_SCANNED)
    cmp ecx, (IMPORT_TASK_FLAG_ACTIVE | IMPORT_TASK_FLAG_IN_FILE | IMPORT_TASK_FLAG_CURRENT_SCANNED)
    jne .done
    inc dword [rdx]
    and r8d, ~(IMPORT_TASK_FLAG_IN_FILE | IMPORT_TASK_FLAG_CURRENT_SCANNED)
    mov [rel g_import_task_flags], r8d
    mov eax, 1
.done:
    ret

; Request cancellation without changing the current file.  Inactive tasks
; ignore the request.  The request remains pending until finish records it.
import_task_request_cancel:
    xor eax, eax
    test dword [rel g_import_task_flags], IMPORT_TASK_FLAG_ACTIVE
    jz .done
    or dword [rel g_import_task_flags], IMPORT_TASK_FLAG_CANCEL_REQUESTED
    mov eax, 1
.done:
    ret

; Cooperative cancel poll.  It is true only between files, so a decoder/BASS
; call or an atomic save already in progress is never interrupted.
import_task_should_cancel:
    xor eax, eax
    mov edx, [rel g_import_task_flags]
    mov ecx, edx
    and ecx, (IMPORT_TASK_FLAG_ACTIVE | IMPORT_TASK_FLAG_CANCEL_REQUESTED | IMPORT_TASK_FLAG_IN_FILE)
    cmp ecx, (IMPORT_TASK_FLAG_ACTIVE | IMPORT_TASK_FLAG_CANCEL_REQUESTED)
    jne .done
    mov eax, 1
.done:
    ret

; Finish the batch only at a clean file boundary.  The five counters and final
; canceled state remain available through import_task_snapshot after finish.
import_task_finish:
    xor eax, eax
    test dword [rel g_import_task_flags], IMPORT_TASK_FLAG_ACTIVE
    jz .done
    test dword [rel g_import_task_flags], IMPORT_TASK_FLAG_IN_FILE
    jnz .done
    test dword [rel g_import_task_flags], IMPORT_TASK_FLAG_CANCEL_REQUESTED
    jz .not_canceled
    or dword [rel g_import_task_flags], IMPORT_TASK_FLAG_CANCELED
.not_canceled:
    and dword [rel g_import_task_flags], ~IMPORT_TASK_FLAG_ACTIVE
    mov eax, 1
.done:
    ret

; rcx=32-byte destination.  Returns 1 on success, 0 for a null destination.
import_task_snapshot:
    test rcx, rcx
    jz .fail
    mov eax, [rel g_import_task_scanned]
    mov [rcx+IMPORT_TASK_SNAPSHOT_SCANNED], eax
    mov eax, [rel g_import_task_imported]
    mov [rcx+IMPORT_TASK_SNAPSHOT_IMPORTED], eax
    mov eax, [rel g_import_task_skipped]
    mov [rcx+IMPORT_TASK_SNAPSHOT_SKIPPED], eax
    mov eax, [rel g_import_task_failed]
    mov [rcx+IMPORT_TASK_SNAPSHOT_FAILED], eax
    xor eax, eax
    test dword [rel g_import_task_flags], IMPORT_TASK_FLAG_CANCELED
    setnz al
    mov [rcx+IMPORT_TASK_SNAPSHOT_CANCELED], eax
    xor eax, eax
    test dword [rel g_import_task_flags], IMPORT_TASK_FLAG_ACTIVE
    setnz al
    mov [rcx+IMPORT_TASK_SNAPSHOT_ACTIVE], eax
    xor eax, eax
    test dword [rel g_import_task_flags], IMPORT_TASK_FLAG_IN_FILE
    setnz al
    mov [rcx+IMPORT_TASK_SNAPSHOT_IN_FILE], eax
    xor eax, eax
    test dword [rel g_import_task_flags], IMPORT_TASK_FLAG_CANCEL_REQUESTED
    setnz al
    mov [rcx+IMPORT_TASK_SNAPSHOT_CANCEL_REQUESTED], eax
    mov eax, 1
    ret
.fail:
    xor eax, eax
    ret
