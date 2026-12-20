bits 64
default rel

extern history_stats_store_reset_runtime
extern history_stats_store_set_path
extern history_stats_store_load_file
extern history_stats_store_save
extern history_stats_store_clear
extern history_stats_store_begin
extern history_stats_store_set_playing
extern history_stats_store_tick
extern history_stats_store_finish
extern history_stats_store_cancel
extern history_stats_store_snapshot
extern g_history_stats_store_load_status
extern g_history_stats_store_save_status
extern g_history_stats_store_write_blocked
extern g_history_stats_store_dirty
extern g_history_stats_store_save_failures
extern g_history_stats_store_utc_hook

extern history_stats_total_plays
extern history_stats_play_count
extern history_stats_track_total_ms
extern history_stats_last_played

extern __imp_GetEnvironmentVariableW
extern __imp_ExitProcess

global Entry

%assign fail_site 0

%macro EXPECT_EAX 1
    %assign fail_site fail_site + 1
    cmp eax, %1
    je %%ok
    cmp dword [rel first_failure], 0
    jne %%recorded
    mov dword [rel first_failure], fail_site
%%recorded:
%%ok:
%endmacro

%macro EXPECT_RAX 1
    %assign fail_site fail_site + 1
    mov r10, %1
    cmp rax, r10
    je %%ok
    cmp dword [rel first_failure], 0
    jne %%recorded
    mov dword [rel first_failure], fail_site
%%recorded:
%%ok:
%endmacro

section .data
env_mode: dw 'F','E','A','T','1','4','_','M','O','D','E',0
path_session: dw 's','e','s','s','i','o','n','.','d','a','t',0
path_future:  dw 'f','u','t','u','r','e','.','d','a','t',0
path_bad:     dw 'b','a','d','.','d','a','t',0
path_checksum:dw 'c','h','e','c','k','s','u','m','.','d','a','t',0
path_old:     dw 'o','l','d','.','d','a','t',0
path_clear:   dw 'c','l','e','a','r','.','d','a','t',0

align 8
fake_utc: dq 3000000000

section .bss
alignb 8
first_failure resd 1
mode_text resb 32
snapshot_buf resb 64
mono_now resq 1
loop_left resd 1

section .text

history_test_fake_utc:
    mov rax, [rel fake_utc]
    ret

Entry:
    sub rsp, 0x28
    lea rcx, [rel env_mode]
    lea rdx, [rel mode_text]
    mov r8d, 16
    call [rel __imp_GetEnvironmentVariableW]
    test eax, eax
    jz .bad_mode
    movzx eax, word [rel mode_text]
    cmp ax, 's'
    je .session
    cmp ax, 'l'
    je .cross
    cmp ax, 'f'
    je .future
    cmp ax, 'b'
    je .bad
    cmp ax, 'k'
    je .checksum
    cmp ax, 'o'
    je .old
    cmp ax, 'x'
    je .fail_old
    cmp ax, 'v'
    je .verify_old
    cmp ax, 'c'
    je .clear
.bad_mode:
    mov dword [rel first_failure], 99
    jmp .finish
.session:
    call session_mode
    jmp .finish
.cross:
    call cross_mode
    jmp .finish
.future:
    call reject_mode
    jmp .finish
.bad:
    call reject_mode
    jmp .finish
.checksum:
    call reject_mode
    jmp .finish
.old:
    call make_old_mode
    jmp .finish
.fail_old:
    call fail_old_mode
    jmp .finish
.verify_old:
    call verify_old_mode
    jmp .finish
.clear:
    call clear_mode
.finish:
    mov ecx, [rel first_failure]
    call [rel __imp_ExitProcess]

set_fake_utc_hook:
    lea rax, [rel history_test_fake_utc]
    mov [rel g_history_stats_store_utc_hook], rax
    ret

session_mode:
    sub rsp, 0x68
    call set_fake_utc_hook
    call history_stats_store_reset_runtime
    lea rcx, [rel path_session]
    call history_stats_store_set_path
    EXPECT_EAX 1
    call history_stats_store_load_file
    EXPECT_EAX 1
    cmp dword [rel g_history_stats_store_load_status], 0
    je .missing_ok
    EXPECT_EAX 999
.missing_ok:

    mov ecx, 11
    mov edx, 10000
    mov r8d, 1000
    call history_stats_store_begin
    EXPECT_EAX 1

    ; A suspended-process jump is capped instead of becoming played time.
    mov ecx, 10500
    call history_stats_store_tick
    xor ecx, ecx
    mov edx, 11000
    call history_stats_store_set_playing
    mov ecx, 1
    mov edx, 41000                  ; ten paused seconds contribute nothing
    call history_stats_store_set_playing
    mov ecx, 41500
    call history_stats_store_tick
    xor ecx, ecx
    mov edx, 41600
    call history_stats_store_set_playing
    mov ecx, 11
    call history_stats_play_count
    EXPECT_RAX 0

    mov ecx, 1
    mov edx, 50000
    call history_stats_store_set_playing
    mov ecx, 51000
    call history_stats_store_tick
    mov ecx, 55000                  ; another wall jump, capped at 1000 ms
    call history_stats_store_tick
    xor ecx, ecx
    mov edx, 55000
    call history_stats_store_set_playing
    mov ecx, 1
    mov edx, 60000
    call history_stats_store_set_playing
    mov ecx, 61000
    call history_stats_store_tick      ; 5 counted seconds -> one commit

    mov ecx, 11
    call history_stats_play_count
    EXPECT_RAX 1
    mov ecx, 11
    call history_stats_track_total_ms
    EXPECT_RAX 5100
    mov ecx, 11
    call history_stats_last_played
    EXPECT_RAX 3000000000

    ; Repeated callbacks, pause/resume and finish cannot count this token again.
    mov ecx, 62000
    call history_stats_store_tick
    xor ecx, ecx
    mov edx, 63000
    call history_stats_store_set_playing
    mov ecx, 1
    mov edx, 64000
    call history_stats_store_set_playing
    mov ecx, 65000
    call history_stats_store_tick
    mov ecx, 70000
    call history_stats_store_finish
    mov ecx, 11
    call history_stats_play_count
    EXPECT_RAX 1

    ; A separate explicit replay gets a fresh token, but cancellation discards it.
    mov ecx, 11
    mov edx, 10000
    mov r8d, 80000
    call history_stats_store_begin
    EXPECT_EAX 1
    mov ecx, 81000
    call history_stats_store_tick
    call history_stats_store_cancel
    mov ecx, 11
    call history_stats_play_count
    EXPECT_RAX 1

    ; 29.001 seconds of a 60-second track is below ceil(duration/2).
    mov ecx, 12
    mov edx, 60000
    mov r8d, 90000
    call history_stats_store_begin
    EXPECT_EAX 1
    mov qword [rel mono_now], 90000
    mov dword [rel loop_left], 29
.below_loop:
    add qword [rel mono_now], 1000
    mov rcx, [rel mono_now]
    call history_stats_store_tick
    dec dword [rel loop_left]
    jnz .below_loop
    mov rcx, [rel mono_now]
    inc rcx
    call history_stats_store_finish
    mov ecx, 12
    call history_stats_play_count
    EXPECT_RAX 0

    ; Read-only snapshot covers total, 7/30-day windows and the most played row.
    lea rcx, [rel snapshot_buf]
    mov edx, 64
    mov r8d, 3000001000
    call history_stats_store_snapshot
    EXPECT_EAX 1
    lea rdx, [rel snapshot_buf]
    cmp dword [rdx], 0x31545348
    je .snap_magic_ok
    EXPECT_EAX 999
.snap_magic_ok:
    mov rax, [rdx+8]
    EXPECT_RAX 1
    mov rax, [rdx+16]
    EXPECT_RAX 1
    mov rax, [rdx+24]
    EXPECT_RAX 1
    mov rax, [rdx+32]
    EXPECT_RAX 11
    mov rax, [rdx+40]
    EXPECT_RAX 1
    mov rax, [rdx+48]
    EXPECT_RAX 5100

    call history_stats_store_save
    EXPECT_EAX 1
    cmp dword [rel g_history_stats_store_dirty], 0
    je .dirty_ok
    EXPECT_EAX 999
.dirty_ok:
    add rsp, 0x68
    ret

cross_mode:
    sub rsp, 0x38
    call set_fake_utc_hook
    call history_stats_store_reset_runtime
    lea rcx, [rel path_session]
    call history_stats_store_set_path
    call history_stats_store_load_file
    EXPECT_EAX 1
    mov ecx, 11
    call history_stats_play_count
    EXPECT_RAX 1
    mov ecx, 11
    call history_stats_track_total_ms
    EXPECT_RAX 5100
    mov ecx, 11
    call history_stats_last_played
    EXPECT_RAX 3000000000
    lea rcx, [rel snapshot_buf]
    mov edx, 64
    mov r8d, 3000001000
    call history_stats_store_snapshot
    EXPECT_EAX 1
    add rsp, 0x38
    ret

reject_mode:
    sub rsp, 0x38
    call history_stats_store_reset_runtime
    movzx eax, word [rel mode_text]
    lea rcx, [rel path_future]
    cmp ax, 'f'
    je .path_ready
    lea rcx, [rel path_bad]
    cmp ax, 'b'
    je .path_ready
    lea rcx, [rel path_checksum]
.path_ready:
    call history_stats_store_set_path
    call history_stats_store_load_file
    EXPECT_EAX 0
    cmp dword [rel g_history_stats_store_write_blocked], 0
    jne .blocked_ok
    EXPECT_EAX 999
.blocked_ok:
    movzx eax, word [rel mode_text]
    cmp ax, 'f'
    jne .check_bad
    cmp dword [rel g_history_stats_store_load_status], -3
    je .status_ok
    EXPECT_EAX 999
.check_bad:
    cmp ax, 'b'
    jne .check_checksum
    cmp dword [rel g_history_stats_store_load_status], -1
    je .status_ok
    EXPECT_EAX 999
.check_checksum:
    cmp dword [rel g_history_stats_store_load_status], -4
    je .status_ok
    EXPECT_EAX 999
.status_ok:
    call history_stats_store_save
    EXPECT_EAX 0
    cmp dword [rel g_history_stats_store_save_status], -2
    je .save_blocked_ok
    EXPECT_EAX 999
.save_blocked_ok:
    add rsp, 0x38
    ret

make_old_mode:
    sub rsp, 0x38
    call set_fake_utc_hook
    call history_stats_store_reset_runtime
    lea rcx, [rel path_old]
    call history_stats_store_set_path
    call history_stats_store_load_file
    mov ecx, 99
    mov edx, 10000
    mov r8d, 100000
    call history_stats_store_begin
    mov qword [rel mono_now], 100000
    mov dword [rel loop_left], 5
.old_ticks:
    add qword [rel mono_now], 1000
    mov rcx, [rel mono_now]
    call history_stats_store_tick
    dec dword [rel loop_left]
    jnz .old_ticks
    mov ecx, 99
    call history_stats_play_count
    EXPECT_RAX 1
    call history_stats_store_save
    EXPECT_EAX 1
    add rsp, 0x38
    ret

fail_old_mode:
    sub rsp, 0x38
    call set_fake_utc_hook
    mov qword [rel fake_utc], 2000000000
    call history_stats_store_reset_runtime
    lea rcx, [rel path_old]
    call history_stats_store_set_path
    call history_stats_store_load_file
    EXPECT_EAX 1
    mov ecx, 100
    mov edx, 10000
    mov r8d, 500000
    call history_stats_store_begin
    mov qword [rel mono_now], 500000
    mov dword [rel loop_left], 5
.fail_ticks:
    add qword [rel mono_now], 1000
    mov rcx, [rel mono_now]
    call history_stats_store_tick
    dec dword [rel loop_left]
    jnz .fail_ticks
    call history_stats_store_save
    EXPECT_EAX 0
    cmp dword [rel g_history_stats_store_save_status], -1
    je .failed_status_ok
    EXPECT_EAX 999
.failed_status_ok:
    cmp dword [rel g_history_stats_store_dirty], 0
    jne .dirty_kept
    EXPECT_EAX 999
.dirty_kept:
    cmp dword [rel g_history_stats_store_save_failures], 1
    je .failure_count_ok
    EXPECT_EAX 999
.failure_count_ok:
    add rsp, 0x38
    ret

verify_old_mode:
    sub rsp, 0x38
    call history_stats_store_reset_runtime
    lea rcx, [rel path_old]
    call history_stats_store_set_path
    call history_stats_store_load_file
    EXPECT_EAX 1
    mov ecx, 99
    call history_stats_play_count
    EXPECT_RAX 1
    mov ecx, 100
    call history_stats_play_count
    EXPECT_RAX 0
    add rsp, 0x38
    ret

clear_mode:
    sub rsp, 0x38
    call history_stats_store_reset_runtime
    lea rcx, [rel path_clear]
    call history_stats_store_set_path
    call history_stats_store_load_file
    EXPECT_EAX 0
    call history_stats_store_clear
    EXPECT_EAX 1
    call history_stats_total_plays
    EXPECT_RAX 0
    cmp dword [rel g_history_stats_store_write_blocked], 0
    je .unblocked
    EXPECT_EAX 999
.unblocked:
    call history_stats_store_reset_runtime
    lea rcx, [rel path_clear]
    call history_stats_store_set_path
    call history_stats_store_load_file
    EXPECT_EAX 1
    call history_stats_total_plays
    EXPECT_RAX 0
    add rsp, 0x38
    ret
