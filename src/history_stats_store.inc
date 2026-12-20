; 播放统计 playback-session and fixed-frame persistence adapter.
; The pure statistics model remains in history_stats.inc. This module owns only
; session timing, UTC timestamps, the 8232-byte v1 file and failure state.

%ifndef HISTORY_STATS_STORE_EMBEDDED
bits 64
default rel
%endif

%define HISTORY_STORE_PATH_CHARS          520
%define HISTORY_STORE_FRAME_SIZE           8232
%define HISTORY_STORE_READ_SIZE            8233
%define HISTORY_STORE_SNAPSHOT_SIZE          64
%define HISTORY_STORE_MAX_TICK_DELTA_MS    1000
%define HISTORY_STORE_WEEK_MS          604800000
%define HISTORY_STORE_MONTH_MS        2592000000
%define HISTORY_STORE_SNAPSHOT_MAGIC  0x31545348

; g_history_stats_store_load_status:
;   0 absent -> empty book; 1 loaded v1; core negative value = rejected frame.
;   -100 = read/access failure; -101 = path failure.
; g_history_stats_store_save_status:
;   0 not attempted/cleared; 1 success; -1 I/O failure; -2 rejected load blocked.

%ifndef HISTORY_STATS_STORE_EMBEDDED
extern history_stats_reset
extern history_stats_record_start
extern history_stats_record_abort
extern history_stats_record_commit
extern history_stats_clear_all
extern history_stats_required_ms
extern history_stats_total_plays
extern history_stats_play_count
extern history_stats_track_total_ms
extern history_stats_recent_count
extern history_stats_most_played
extern history_stats_save
extern history_stats_load
%endif

extern __imp_GetSystemTimeAsFileTime
extern __imp_CreateFileW
extern __imp_ReadFile
extern __imp_WriteFile
extern __imp_FlushFileBuffers
extern __imp_CloseHandle
extern __imp_MoveFileExW
extern __imp_DeleteFileW
extern __imp_GetLastError
extern __imp_lstrlenW
extern __imp_lstrcpynW

global g_history_stats_store_path
global g_history_stats_store_load_status
global g_history_stats_store_save_status
global g_history_stats_store_write_blocked
global g_history_stats_store_dirty
global g_history_stats_store_save_failures
global g_history_stats_store_commits
global g_history_stats_store_last_error
global g_history_stats_store_utc_hook
global history_stats_store_reset_runtime
global history_stats_store_set_path
global history_stats_store_mark_io_blocked
global history_stats_store_load_file
global history_stats_store_save
global history_stats_store_clear
global history_stats_store_begin
global history_stats_store_set_playing
global history_stats_store_tick
global history_stats_store_finish
global history_stats_store_cancel
global history_stats_store_snapshot

section .data
align 8
g_history_stats_store_utc_hook: dq history_stats_store_utc_now

section .bss
alignb 8
g_history_stats_store_path          resb HISTORY_STORE_PATH_CHARS*2
g_history_stats_store_tmp_path      resb HISTORY_STORE_PATH_CHARS*2
g_history_stats_store_frame         resb HISTORY_STORE_FRAME_SIZE
g_history_stats_store_read_buf      resb HISTORY_STORE_READ_SIZE

alignb 4
g_history_stats_store_load_status   resd 1
g_history_stats_store_save_status   resd 1
g_history_stats_store_write_blocked resd 1
g_history_stats_store_dirty         resd 1
g_history_stats_store_save_failures resd 1
g_history_stats_store_commits       resd 1
g_history_stats_store_last_error    resd 1

alignb 8
history_store_session_token         resq 1
history_store_session_track_id      resq 1
history_store_session_duration_ms   resq 1
history_store_played_ms             resq 1
history_store_segment_start_ms      resq 1

alignb 4
history_store_session_active        resd 1
history_store_session_playing       resd 1
history_store_session_settled       resd 1

section .text

; Windows FILETIME is UTC. Keeping it in milliseconds since 1601 is deliberate:
; every persisted and queried timestamp uses the same UTC scale.
history_stats_store_utc_now:
    sub rsp, 0x38
    lea rcx, [rsp+0x20]
    call [rel __imp_GetSystemTimeAsFileTime]
    mov rax, [rsp+0x20]
    xor edx, edx
    mov ecx, 10000
    div rcx
    add rsp, 0x38
    ret

; Reset only in-memory runtime state. Callers use set_path + load_file at startup.
; The injectable UTC hook is intentionally preserved.
history_stats_store_reset_runtime:
    sub rsp, 0x28
    call history_stats_reset
    call history_stats_store_clear_session_mirror
    mov dword [rel g_history_stats_store_load_status], 0
    mov dword [rel g_history_stats_store_save_status], 0
    mov dword [rel g_history_stats_store_write_blocked], 0
    mov dword [rel g_history_stats_store_dirty], 0
    mov dword [rel g_history_stats_store_save_failures], 0
    mov dword [rel g_history_stats_store_commits], 0
    lea r8, [rel g_history_stats_store_path]
    mov ecx, HISTORY_STORE_PATH_CHARS*2 / 8
    xor eax, eax
.zero_path:
    mov qword [r8], rax
    add r8, 8
    dec ecx
    jnz .zero_path
    add rsp, 0x28
    ret

; rcx=UTF-16 absolute or current-directory-relative path. Copies without truncation.
history_stats_store_set_path:
    sub rsp, 0x28
    test rcx, rcx
    jz .fail
    mov [rsp+0x20], rcx
    call [rel __imp_lstrlenW]
    test eax, eax
    jz .fail
    cmp eax, HISTORY_STORE_PATH_CHARS-1
    ja .fail
    lea rcx, [rel g_history_stats_store_path]
    mov rdx, [rsp+0x20]
    mov r8d, HISTORY_STORE_PATH_CHARS
    call [rel __imp_lstrcpynW]
    mov eax, 1
    add rsp, 0x28
    ret
.fail:
    lea rcx, [rel g_history_stats_store_path]
    mov word [rcx], 0
    xor eax, eax
    add rsp, 0x28
    ret

; Used when the application root cannot even form the data-file path.
history_stats_store_mark_io_blocked:
    mov dword [rel g_history_stats_store_load_status], -101
    mov dword [rel g_history_stats_store_write_blocked], 1
    xor eax, eax
    ret

; Load a complete v1 frame. A missing file creates an empty book; every other
; open/read/length/core validation failure blocks later saves and preserves disk.
history_stats_store_load_file:
    sub rsp, 0x78
    mov dword [rel g_history_stats_store_load_status], -100
    mov dword [rel g_history_stats_store_save_status], 0
    mov dword [rel g_history_stats_store_write_blocked], 1
    cmp word [rel g_history_stats_store_path], 0
    je .blocked_return

    lea rcx, [rel g_history_stats_store_path]
    mov edx, 0x80000000
    mov r8d, 1
    xor r9d, r9d
    mov qword [rsp+0x20], 3
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [rel __imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    jne .opened
    call [rel __imp_GetLastError]
    cmp eax, 2
    je .missing
    cmp eax, 3
    je .missing
    jmp .blocked_return
.missing:
    mov dword [rel g_history_stats_store_load_status], 0
    mov dword [rel g_history_stats_store_write_blocked], 0
    mov dword [rel g_history_stats_store_dirty], 0
    mov eax, 1
    add rsp, 0x78
    ret

.opened:
    mov [rsp+0x48], rax
    mov dword [rsp+0x40], 0
    mov rcx, rax
    lea rdx, [rel g_history_stats_store_read_buf]
    mov r8d, HISTORY_STORE_READ_SIZE
    lea r9, [rsp+0x40]
    mov qword [rsp+0x20], 0
    call [rel __imp_ReadFile]
    mov [rsp+0x44], eax
    mov rcx, [rsp+0x48]
    call [rel __imp_CloseHandle]
    cmp dword [rsp+0x44], 0
    je .blocked_return
    cmp dword [rsp+0x40], HISTORY_STORE_FRAME_SIZE
    jne .bad_length

    lea rcx, [rel g_history_stats_store_read_buf]
    mov edx, HISTORY_STORE_FRAME_SIZE
    call history_stats_load
    test eax, eax
    jle .core_rejected
    call history_stats_store_clear_session_mirror
    mov dword [rel g_history_stats_store_load_status], 1
    mov dword [rel g_history_stats_store_write_blocked], 0
    mov dword [rel g_history_stats_store_dirty], 0
    mov eax, 1
    add rsp, 0x78
    ret
.bad_length:
    mov dword [rel g_history_stats_store_load_status], -1
    xor eax, eax
    add rsp, 0x78
    ret
.core_rejected:
    mov dword [rel g_history_stats_store_load_status], eax
.blocked_return:
    xor eax, eax
    add rsp, 0x78
    ret

; Write the already completed 8232-byte v1 frame through a flushed .tmp file and
; one atomic replacement. Any failure leaves the destination untouched.
history_stats_store_write_atomic:
    sub rsp, 0x78
    mov dword [rsp+0x48], 0
    lea rcx, [rel g_history_stats_store_tmp_path]
    lea rdx, [rel g_history_stats_store_path]
    call history_stats_store_copy_path
    test eax, eax
    jz .fail
    lea rcx, [rel g_history_stats_store_tmp_path]
    call history_stats_store_append_tmp
    test eax, eax
    jz .fail

    lea rcx, [rel g_history_stats_store_tmp_path]
    mov edx, 0x40000000
    xor r8d, r8d
    xor r9d, r9d
    mov qword [rsp+0x20], 2
    mov qword [rsp+0x28], 0x80
    mov qword [rsp+0x30], 0
    call [rel __imp_CreateFileW]
    mov rdx, -1
    cmp rax, rdx
    je .record_error
    mov [rsp+0x40], rax
    mov dword [rsp+0x48], 1
    mov rcx, rax
    lea rdx, [rel g_history_stats_store_frame]
    mov r8d, HISTORY_STORE_FRAME_SIZE
    lea r9, [rsp+0x4C]
    mov qword [rsp+0x20], 0
    call [rel __imp_WriteFile]
    test eax, eax
    jz .fail_close
    cmp dword [rsp+0x4C], HISTORY_STORE_FRAME_SIZE
    jne .fail_close
    mov rcx, [rsp+0x40]
    call [rel __imp_FlushFileBuffers]
    test eax, eax
    jz .fail_close
    mov rcx, [rsp+0x40]
    call [rel __imp_CloseHandle]
    mov dword [rsp+0x48], 0
    test eax, eax
    jz .record_error_delete

    lea rcx, [rel g_history_stats_store_tmp_path]
    lea rdx, [rel g_history_stats_store_path]
    mov r8d, 9                       ; REPLACE_EXISTING | WRITE_THROUGH
    call [rel __imp_MoveFileExW]
    test eax, eax
    jz .record_error_delete
    mov eax, 1
    add rsp, 0x78
    ret
.fail_close:
    mov rcx, [rsp+0x40]
    call [rel __imp_CloseHandle]
    mov dword [rsp+0x48], 0
    jmp .record_error_delete
.record_error_delete:
    call [rel __imp_GetLastError]
    mov [rsp+0x50], eax
    lea rcx, [rel g_history_stats_store_tmp_path]
    call [rel __imp_DeleteFileW]
    mov eax, [rsp+0x50]
    mov [rsp+0x44], eax
    jmp .fail
.record_error:
    call [rel __imp_GetLastError]
    mov [rsp+0x44], eax
    jmp .fail
.fail:
    cmp dword [rsp+0x48], 0
    je .fail_done
    mov rcx, [rsp+0x40]
    call [rel __imp_CloseHandle]
    lea rcx, [rel g_history_stats_store_tmp_path]
    call [rel __imp_DeleteFileW]
.fail_done:
    mov eax, [rsp+0x44]
    mov [rel g_history_stats_store_last_error], eax
    xor eax, eax
    add rsp, 0x78
    ret

; Internal path helpers avoid relying on application-only path_copy.
history_stats_store_copy_path:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    mov [rsp+0x28], rdx
    test rcx, rcx
    jz .fail
    test rdx, rdx
    jz .fail
    mov rcx, rdx
    call [rel __imp_lstrlenW]
    test eax, eax
    jz .fail
    cmp eax, HISTORY_STORE_PATH_CHARS-1
    ja .fail
    mov rcx, [rsp+0x20]
    mov rdx, [rsp+0x28]
    mov r8d, HISTORY_STORE_PATH_CHARS
    call [rel __imp_lstrcpynW]
    mov eax, 1
    add rsp, 0x38
    ret
.fail:
    xor eax, eax
    add rsp, 0x38
    ret

history_stats_store_append_tmp:
    sub rsp, 0x28
    mov [rsp+0x20], rcx
    call [rel __imp_lstrlenW]
    cmp eax, HISTORY_STORE_PATH_CHARS-5
    ja .fail
    mov rcx, [rsp+0x20]
    mov edx, eax
    lea rcx, [rcx+rdx*2]
    mov word [rcx+0], '.'
    mov word [rcx+2], 't'
    mov word [rcx+4], 'm'
    mov word [rcx+6], 'p'
    mov word [rcx+8], 0
    mov eax, 1
    add rsp, 0x28
    ret
.fail:
    xor eax, eax
    add rsp, 0x28
    ret

; Persist on explicit shutdown/clear. A rejected load is never auto-overwritten.
history_stats_store_save:
    sub rsp, 0x28
    cmp dword [rel g_history_stats_store_write_blocked], 0
    je .allowed
    mov dword [rel g_history_stats_store_save_status], -2
    xor eax, eax
    add rsp, 0x28
    ret
.allowed:
    lea rcx, [rel g_history_stats_store_frame]
    mov edx, HISTORY_STORE_FRAME_SIZE
    call history_stats_save
    test eax, eax
    jz .failed
    call history_stats_store_write_atomic
    test eax, eax
    jz .failed
    mov dword [rel g_history_stats_store_dirty], 0
    mov dword [rel g_history_stats_store_save_status], 1
    mov dword [rel g_history_stats_store_last_error], 0
    mov eax, 1
    add rsp, 0x28
    ret
.failed:
    mov dword [rel g_history_stats_store_dirty], 1
    mov dword [rel g_history_stats_store_save_status], -1
    inc dword [rel g_history_stats_store_save_failures]
    xor eax, eax
    add rsp, 0x28
    ret

; Explicit clear intentionally recovers a rejected frame by writing canonical empty
; v1. If that I/O fails, memory remains empty and the old disk frame is preserved.
history_stats_store_clear:
    sub rsp, 0x28
    call history_stats_clear_all
    call history_stats_store_clear_session_mirror
    mov dword [rel g_history_stats_store_write_blocked], 0
    mov dword [rel g_history_stats_store_save_status], 0
    mov dword [rel g_history_stats_store_load_status], 0
    mov dword [rel g_history_stats_store_dirty], 1
    call history_stats_store_save
    add rsp, 0x28
    ret

; rcx=track ID, rdx=duration_ms, r8=caller monotonic milliseconds.
; A different active track is finished first. Repeating Begin for the same active
; track only supplies resume state, so duplicate start hooks cannot reset timing.
history_stats_store_begin:
    sub rsp, 0x58
    mov [rsp+0x20], rcx
    mov [rsp+0x28], rdx
    mov [rsp+0x30], r8
    test rcx, rcx
    jz .fail
    cmp dword [rel history_store_session_active], 0
    je .new_session
    cmp qword [rel history_store_session_track_id], rcx
    jne .end_previous
    cmp dword [rel history_store_session_playing], 0
    jne .ok
    mov dword [rel history_store_session_playing], 1
    mov [rel history_store_segment_start_ms], r8
    jmp .ok
.end_previous:
    mov rcx, [rsp+0x30]
    call history_stats_store_finish_at
.new_session:
    mov rcx, [rsp+0x20]
    xor edx, edx                     ; core never compares stored start with UTC end
    mov r8, [rsp+0x28]
    call history_stats_record_start
    test eax, eax
    jz .fail
    mov dword [rel history_store_session_active], 1
    mov [rel history_store_session_token], rax
    mov rax, [rsp+0x20]
    mov [rel history_store_session_track_id], rax
    mov rax, [rsp+0x28]
    mov [rel history_store_session_duration_ms], rax
    mov qword [rel history_store_played_ms], 0
    mov dword [rel history_store_session_playing], 1
    mov dword [rel history_store_session_settled], 0
    mov rax, [rsp+0x30]
    mov [rel history_store_segment_start_ms], rax
.ok:
    mov eax, 1
    add rsp, 0x58
    ret
.fail:
    xor eax, eax
    add rsp, 0x58
    ret

; ecx=playing flag, rdx=caller monotonic milliseconds.
history_stats_store_set_playing:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov [rsp+0x28], rdx
    cmp dword [rel history_store_session_active], 0
    je .done
    test ecx, ecx
    jnz .play
    cmp dword [rel history_store_session_playing], 0
    je .done
    mov rcx, rdx
    call history_stats_store_sample_at
    mov dword [rel history_store_session_playing], 0
    mov rax, [rsp+0x28]
    mov [rel history_store_segment_start_ms], rax
    jmp .done
.play:
    cmp dword [rel history_store_session_playing], 0
    jne .done
    mov dword [rel history_store_session_playing], 1
    mov rax, [rsp+0x28]
    mov [rel history_store_segment_start_ms], rax
.done:
    mov eax, 1
    add rsp, 0x38
    ret

; rcx=caller monotonic milliseconds. Wall-clock jumps are capped per sample.
history_stats_store_tick:
    sub rsp, 0x28
    call history_stats_store_sample_at
    add rsp, 0x28
    ret

history_stats_store_sample_at:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    cmp dword [rel history_store_session_active], 0
    je .done
    cmp dword [rel history_store_session_playing], 0
    je .done
    cmp dword [rel history_store_session_settled], 0
    jne .done
    mov rax, [rel history_store_segment_start_ms]
    cmp rcx, rax
    jb .time_rollback
    sub rcx, rax
    test rcx, rcx
    jz .done
    cmp rcx, HISTORY_STORE_MAX_TICK_DELTA_MS
    jbe .delta_ready
    mov ecx, HISTORY_STORE_MAX_TICK_DELTA_MS
.delta_ready:
    mov [rsp+0x28], rcx
    mov rax, [rel history_store_played_ms]
    add rax, rcx
    jc .saturate
    jmp .store_played
.saturate:
    mov rax, -1
.store_played:
    mov [rel history_store_played_ms], rax
    mov rcx, [rsp+0x20]
    mov [rel history_store_segment_start_ms], rcx
    call history_stats_store_commit_if_ready
    jmp .done
.time_rollback:
    mov rax, [rsp+0x20]
    mov [rel history_store_segment_start_ms], rax
.done:
    add rsp, 0x38
    ret

; Commit once the core threshold is met. The core call consumes its token, so a
; subsequent timer or pause/resume callback cannot count the same session.
history_stats_store_commit_if_ready:
    sub rsp, 0x38
    cmp dword [rel history_store_session_active], 0
    je .done
    cmp dword [rel history_store_session_settled], 0
    jne .done
    mov rcx, [rel history_store_session_duration_ms]
    call history_stats_required_ms
    cmp [rel history_store_played_ms], rax
    jb .done
    call qword [rel g_history_stats_store_utc_hook]
    mov r8, rax
    mov rcx, [rel history_store_session_token]
    mov rdx, [rel history_store_played_ms]
    call history_stats_record_commit
    mov dword [rel history_store_session_settled], 1
    cmp eax, 1
    jne .done
    mov dword [rel g_history_stats_store_dirty], 1
    inc dword [rel g_history_stats_store_commits]
.done:
    add rsp, 0x38
    ret

; rcx=caller monotonic milliseconds. Finalize the current playback attempt.
history_stats_store_finish:
    sub rsp, 0x28
    call history_stats_store_finish_at
    add rsp, 0x28
    ret

history_stats_store_finish_at:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    cmp dword [rel history_store_session_active], 0
    je .done
    call history_stats_store_sample_at
    call history_stats_store_commit_if_ready
    cmp dword [rel history_store_session_settled], 0
    jne .clear
    mov ecx, dword [rel history_store_session_token]
    call history_stats_record_abort
.clear:
    call history_stats_store_clear_session_mirror
.done:
    add rsp, 0x38
    ret

; Playback failure cancels an uncommitted attempt without adding its partial time.
history_stats_store_cancel:
    sub rsp, 0x28
    cmp dword [rel history_store_session_active], 0
    je .done
    cmp dword [rel history_store_session_settled], 0
    jne .clear
    mov ecx, dword [rel history_store_session_token]
    call history_stats_record_abort
.clear:
    call history_stats_store_clear_session_mirror
.done:
    add rsp, 0x28
    ret

history_stats_store_clear_session_mirror:
    mov dword [rel history_store_session_active], 0
    mov dword [rel history_store_session_playing], 0
    mov dword [rel history_store_session_settled], 0
    mov qword [rel history_store_session_token], 0
    mov qword [rel history_store_session_track_id], 0
    mov qword [rel history_store_session_duration_ms], 0
    mov qword [rel history_store_played_ms], 0
    mov qword [rel history_store_segment_start_ms], 0
    ret

; rcx=64-byte output, rdx=capacity, r8=current UTC milliseconds.
; This is a read-only UI boundary: total, 7/30-day distinct-track windows, and
; most-played. Per-track total/last remain available through the core queries.
history_stats_store_snapshot:
    sub rsp, 0x58
    mov [rsp+0x20], rcx
    mov [rsp+0x28], rdx
    mov [rsp+0x30], r8
    test rcx, rcx
    jz .fail
    cmp rdx, HISTORY_STORE_SNAPSHOT_SIZE
    jb .fail
    xor eax, eax
    mov r8, [rsp+0x20]
    mov ecx, HISTORY_STORE_SNAPSHOT_SIZE / 8
.zero_snapshot:
    mov qword [r8], rax
    add r8, 8
    dec ecx
    jnz .zero_snapshot
    mov rax, [rsp+0x20]
    mov dword [rax], HISTORY_STORE_SNAPSHOT_MAGIC
    call history_stats_total_plays
    mov rdx, [rsp+0x20]
    mov [rdx+8], rax
    mov rcx, [rsp+0x30]
    mov rdx, HISTORY_STORE_WEEK_MS
    call history_stats_recent_count
    mov rdx, [rsp+0x20]
    mov [rdx+16], rax
    mov rcx, [rsp+0x30]
    mov rdx, HISTORY_STORE_MONTH_MS
    call history_stats_recent_count
    mov rdx, [rsp+0x20]
    mov [rdx+24], rax
    xor ecx, ecx
    call history_stats_most_played
    test rax, rax
    jz .success
    mov rdx, [rsp+0x20]
    mov [rdx+32], rax
    mov rcx, rax
    call history_stats_play_count
    mov rdx, [rsp+0x20]
    mov [rdx+40], rax
    mov rcx, [rdx+32]
    call history_stats_track_total_ms
    mov rdx, [rsp+0x20]
    mov [rdx+48], rax
.success:
    mov eax, 1
    add rsp, 0x58
    ret
.fail:
    xor eax, eax
    add rsp, 0x58
    ret
