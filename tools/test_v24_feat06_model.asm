; Windowless FEAT-06 import-task state-machine fixture.
bits 64
default rel

%include "import_task.inc"
extern __imp_ExitProcess

global Entry

%assign check_id 0
%macro EXPECT 1
    %assign check_id check_id+1
    cmp eax, %1
    je %%ok
    inc dword [rel failed]
    cmp dword [rel first_fail], 0
    jne %%ok
    mov dword [rel first_fail], check_id
%%ok:
%endmacro

%macro EXPECT_SNAPSHOT 2
    %assign check_id check_id+1
    cmp dword [rel snapshot+%1], %2
    je %%ok
    inc dword [rel failed]
    cmp dword [rel first_fail], 0
    jne %%ok
    mov dword [rel first_fail], check_id
%%ok:
%endmacro

section .bss
align 4
failed     resd 1
first_fail resd 1
snapshot   resb IMPORT_TASK_SNAPSHOT_SIZE

section .text
Entry:
    sub rsp, 0x28

    ; reset creates an active, empty task; snapshot is a plain 32-byte copy.
    call import_task_reset
    lea rcx, [rel snapshot]
    call import_task_snapshot
    EXPECT 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_SCANNED, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_IMPORTED, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_SKIPPED, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_FAILED, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_CANCELED, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_ACTIVE, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_IN_FILE, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_CANCEL_REQUESTED, 0
    xor ecx, ecx
    call import_task_snapshot
    EXPECT 0

    ; A successful file is scanned once and closes only its current-file flag.
    call import_task_begin_file
    EXPECT 1
    call import_task_record_scanned
    EXPECT 1
    call import_task_record_scanned
    EXPECT 0
    call import_task_begin_file
    EXPECT 0
    call import_task_record_imported
    EXPECT 1
    lea rcx, [rel snapshot]
    call import_task_snapshot
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_SCANNED, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_IMPORTED, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_IN_FILE, 0

    ; Cancel requested during a file stays pending until that file is recorded.
    call import_task_begin_file
    EXPECT 1
    call import_task_record_scanned
    EXPECT 1
    call import_task_request_cancel
    EXPECT 1
    call import_task_should_cancel
    EXPECT 0
    call import_task_begin_file
    EXPECT 0
    call import_task_finish
    EXPECT 0
    call import_task_record_skipped
    EXPECT 1
    call import_task_should_cancel
    EXPECT 1
    call import_task_begin_file
    EXPECT 0
    call import_task_finish
    EXPECT 1
    lea rcx, [rel snapshot]
    call import_task_snapshot
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_SCANNED, 2
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_IMPORTED, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_SKIPPED, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_CANCELED, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_ACTIVE, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_IN_FILE, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_CANCEL_REQUESTED, 1
    call import_task_should_cancel
    EXPECT 0
    call import_task_finish
    EXPECT 0
    call import_task_request_cancel
    EXPECT 0

    ; reset discards the completed snapshot and all counters restart at zero.
    call import_task_reset
    call import_task_begin_file
    EXPECT 1
    call import_task_record_scanned
    EXPECT 1
    call import_task_record_failed
    EXPECT 1
    call import_task_finish
    EXPECT 1
    lea rcx, [rel snapshot]
    call import_task_snapshot
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_SCANNED, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_IMPORTED, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_SKIPPED, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_FAILED, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_CANCELED, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_ACTIVE, 0

    ; Misordered outcomes do not inflate counters or close an active file.
    call import_task_record_failed
    EXPECT 0
    call import_task_reset
    call import_task_begin_file
    EXPECT 1
    call import_task_record_scanned
    EXPECT 1
    call import_task_record_scanned
    EXPECT 0
    call import_task_request_cancel
    EXPECT 1
    call import_task_finish
    EXPECT 0
    lea rcx, [rel snapshot]
    call import_task_snapshot
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_FAILED, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_CANCELED, 0
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_ACTIVE, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_IN_FILE, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_CANCEL_REQUESTED, 1
    call import_task_record_failed
    EXPECT 1
    call import_task_finish
    EXPECT 1
    lea rcx, [rel snapshot]
    call import_task_snapshot
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_FAILED, 1
    EXPECT_SNAPSHOT IMPORT_TASK_SNAPSHOT_CANCELED, 1

    mov ecx, [rel failed]
    call [__imp_ExitProcess]
