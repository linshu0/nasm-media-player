; 播放统计 independent, caller-timed playback statistics core.
; Assembled directly as a Windows x64 NASM module. It performs no file I/O,
; graphics work, timer calls, or external calls. Times and elapsed playback are
; supplied explicitly. Access must be serialized by a future UI integration.

bits 64
default rel

%define HISTORY_STATS_CAPACITY       256
%define HISTORY_STATS_RECORD_SIZE    32
%define HISTORY_STATS_PAYLOAD_SIZE   8192
%define HISTORY_STATS_HEADER_SIZE    40
%define HISTORY_STATS_BUFFER_SIZE    8232
%define HISTORY_STATS_VERSION        1
%define HISTORY_STATS_MAGIC          0x0031565441545348
%define HISTORY_STATS_THRESHOLD_MS   30000

%define RECORD_TRACK_ID              0
%define RECORD_PLAY_COUNT            8
%define RECORD_RESERVED              12
%define RECORD_TOTAL_MS              16
%define RECORD_LAST_PLAYED           24

%define HEADER_MAGIC                 0
%define HEADER_VERSION               8
%define HEADER_HEADER_SIZE           12
%define HEADER_COUNT                 16
%define HEADER_CAPACITY              20
%define HEADER_PAYLOAD_SIZE          24
%define HEADER_CHECKSUM              32
%define HEADER_FLAGS                 36

; record_commit results. Zero means invalid or repeated. Non-success matching
; calls consume the session token too.
%define HISTORY_COMMIT_INVALID       0
%define HISTORY_COMMIT_COUNTED       1
%define HISTORY_COMMIT_BELOW         2
%define HISTORY_COMMIT_FULL          3
%define HISTORY_COMMIT_OVERFLOW      4

; load returns a signed dword in eax.
%define HISTORY_LOAD_OK              1
%define HISTORY_LOAD_BAD_LENGTH     -1
%define HISTORY_LOAD_BAD_HEADER     -2
%define HISTORY_LOAD_VERSION        -3
%define HISTORY_LOAD_CHECKSUM       -4
%define HISTORY_LOAD_BAD_RECORD     -5

global history_stats_reset
global history_stats_record_start
global history_stats_record_abort
global history_stats_record_commit
global history_stats_clear_all
global history_stats_required_ms
global history_stats_total_plays
global history_stats_play_count
global history_stats_track_total_ms
global history_stats_last_played
global history_stats_recent_count
global history_stats_most_played
global history_stats_checksum
global history_stats_save
global history_stats_load

section .bss
align 8
history_records:          resb HISTORY_STATS_PAYLOAD_SIZE
history_record_count:     resd 1
history_session_active:   resd 1
history_session_token:    resd 1
history_next_token:       resd 1
                          resd 1
history_session_track_id: resq 1
history_session_start:    resq 1
history_session_duration: resq 1

section .text

; Reset statistics and session state and restart token allocation at one.
; clear_all preserves tokens during a running application.
history_stats_reset:
    lea r8, [rel history_records]
    mov ecx, HISTORY_STATS_PAYLOAD_SIZE / 8
    xor eax, eax
.zero:
    mov qword [r8], rax
    add r8, 8
    dec ecx
    jnz .zero
    mov dword [rel history_record_count], 0
    mov dword [rel history_session_active], 0
    mov dword [rel history_session_token], 0
    mov qword [rel history_session_track_id], 0
    mov qword [rel history_session_start], 0
    mov qword [rel history_session_duration], 0
    mov dword [rel history_next_token], 1
    ret

; Clear records and any active session but preserve the next-token sequence.
history_stats_clear_all:
    lea r8, [rel history_records]
    mov ecx, HISTORY_STATS_PAYLOAD_SIZE / 8
    xor eax, eax
.zero:
    mov qword [r8], rax
    add r8, 8
    dec ecx
    jnz .zero
    mov dword [rel history_record_count], 0
    mov dword [rel history_session_active], 0
    mov dword [rel history_session_token], 0
    mov qword [rel history_session_track_id], 0
    mov qword [rel history_session_start], 0
    mov qword [rel history_session_duration], 0
    ret

; rcx=track ID (nonzero), rdx=start timestamp, r8=full duration (0=unknown).
; Returns eax=session token, or 0 for invalid ID or an already active session.
; Starting never changes statistics. Tokens wrap through one and are never 0.
history_stats_record_start:
    xor eax, eax
    test rcx, rcx
    jz .done
    cmp dword [rel history_session_active], 0
    jne .done

    mov eax, dword [rel history_next_token]
    test eax, eax
    jnz .have_token
    mov eax, 1
.have_token:
    mov r9d, eax
    inc r9d
    jnz .store_next
    mov r9d, 1
.store_next:
    mov dword [rel history_next_token], r9d
    mov dword [rel history_session_token], eax
    mov qword [rel history_session_track_id], rcx
    mov qword [rel history_session_start], rdx
    mov qword [rel history_session_duration], r8
    mov dword [rel history_session_active], 1
.done:
    ret

; ecx=token. Aborts one matching session. Returns eax=1 once, then eax=0.
history_stats_record_abort:
    xor eax, eax
    cmp dword [rel history_session_active], 0
    je .done
    cmp dword [rel history_session_token], ecx
    jne .done
    mov dword [rel history_session_active], 0
    mov dword [rel history_session_token], 0
    mov qword [rel history_session_track_id], 0
    mov qword [rel history_session_start], 0
    mov qword [rel history_session_duration], 0
    mov eax, 1
.done:
    ret

; ecx=token, rdx=played milliseconds, r8=end timestamp.
; The first matching call consumes the session. It counts once when played_ms
; reaches min(30000, ceil(duration_ms/2)); duration 0 means 30000. A repeated
; callback cannot count again. Timestamp rollback also consumes the session.
history_stats_record_commit:
    xor eax, eax
    cmp dword [rel history_session_active], 0
    je .done
    cmp dword [rel history_session_token], ecx
    jne .done

    mov r9, rdx                         ; played_ms
    mov r10, r8                         ; end timestamp
    mov rdx, qword [rel history_session_track_id]
    mov rcx, qword [rel history_session_start]

    mov rax, qword [rel history_session_duration]
    test rax, rax
    jz .unknown_threshold
    shr rax, 1
    test byte [rel history_session_duration], 1
    jz .half_ready
    inc rax
.half_ready:
    mov r11d, HISTORY_STATS_THRESHOLD_MS
    cmp rax, r11
    jbe .threshold_ready
    mov rax, r11
    jmp .threshold_ready
.unknown_threshold:
    mov eax, HISTORY_STATS_THRESHOLD_MS
.threshold_ready:
    mov r11, rax                        ; required_ms

    ; Consume before later validation so every repeated callback is inert.
    mov dword [rel history_session_active], 0
    mov dword [rel history_session_token], 0
    mov qword [rel history_session_track_id], 0
    mov qword [rel history_session_start], 0
    mov qword [rel history_session_duration], 0

    cmp r10, rcx
    jb .invalid
    cmp r9, r11
    jb .below

    mov r11, r10                        ; end timestamp is the last-played value
    mov r10, rdx                        ; restore track ID after the checks
    ; Reload the ID from rdx before reusing it for the record index.
    mov rcx, r10
    lea r10, [rel history_records]
    mov edx, dword [rel history_record_count]
    xor r8d, r8d
.find:
    cmp r8d, edx
    jae .not_found
    cmp qword [r10 + RECORD_TRACK_ID], rcx
    je .found
    add r10, HISTORY_STATS_RECORD_SIZE
    inc r8d
    jmp .find

.found:
    cmp dword [r10 + RECORD_PLAY_COUNT], 0xFFFFFFFF
    je .overflow
    mov rax, qword [r10 + RECORD_TOTAL_MS]
    add rax, r9
    jc .overflow
    inc dword [r10 + RECORD_PLAY_COUNT]
    mov qword [r10 + RECORD_TOTAL_MS], rax
    mov qword [r10 + RECORD_LAST_PLAYED], r11
    mov eax, HISTORY_COMMIT_COUNTED
    ret

.not_found:
    cmp edx, HISTORY_STATS_CAPACITY
    jae .full
    ; r10 still points to the first free slot because the scan advanced only
    ; while its index was less than count.
    mov qword [r10 + RECORD_TRACK_ID], rcx
    mov dword [r10 + RECORD_PLAY_COUNT], 1
    mov dword [r10 + RECORD_RESERVED], 0
    mov qword [r10 + RECORD_TOTAL_MS], r9
    mov qword [r10 + RECORD_LAST_PLAYED], r11
    inc edx
    mov dword [rel history_record_count], edx
    mov eax, HISTORY_COMMIT_COUNTED
    ret

.invalid:
    xor eax, eax
    ret
.below:
    mov eax, HISTORY_COMMIT_BELOW
    ret
.full:
    mov eax, HISTORY_COMMIT_FULL
    ret
.overflow:
    mov eax, HISTORY_COMMIT_OVERFLOW
.done:
    ret

; Pure threshold helper. rcx=duration_ms (0=unknown), rax=required played_ms.
history_stats_required_ms:
    test rcx, rcx
    jz .unknown
    mov rax, rcx
    shr rax, 1
    test cl, 1
    jz .rounded
    inc rax
.rounded:
    cmp rax, HISTORY_STATS_THRESHOLD_MS
    jbe .done
    mov eax, HISTORY_STATS_THRESHOLD_MS
.done:
    ret
.unknown:
    mov eax, HISTORY_STATS_THRESHOLD_MS
    ret

; Pure 32-bit FNV-1a over rcx=buffer, rdx=byte length. Null or zero is empty.
history_stats_checksum:
    mov eax, 0x811C9DC5
    test rcx, rcx
    jz .done
    test rdx, rdx
    jz .done
.loop:
    movzx r8d, byte [rcx]
    xor eax, r8d
    imul eax, eax, 0x01000193
    inc rcx
    dec rdx
    jnz .loop
.done:
    ret

; rax=sum of all stored play counters.
history_stats_total_plays:
    lea r8, [rel history_records]
    mov r9d, dword [rel history_record_count]
    xor edx, edx
    xor eax, eax
.loop:
    cmp edx, r9d
    jae .done
    mov ecx, dword [r8 + RECORD_PLAY_COUNT]
    add rax, rcx
    add r8, HISTORY_STATS_RECORD_SIZE
    inc edx
    jmp .loop
.done:
    ret

; rcx=track ID. rax=play count, zero when absent.
history_stats_play_count:
    lea r8, [rel history_records]
    mov r9d, dword [rel history_record_count]
    xor edx, edx
.loop:
    cmp edx, r9d
    jae .none
    cmp qword [r8 + RECORD_TRACK_ID], rcx
    je .found
    add r8, HISTORY_STATS_RECORD_SIZE
    inc edx
    jmp .loop
.found:
    mov eax, dword [r8 + RECORD_PLAY_COUNT]
    ret
.none:
    xor eax, eax
    ret

; rcx=track ID. rax=summed played milliseconds, zero when absent.
history_stats_track_total_ms:
    lea r8, [rel history_records]
    mov r9d, dword [rel history_record_count]
    xor edx, edx
.loop:
    cmp edx, r9d
    jae .none
    cmp qword [r8 + RECORD_TRACK_ID], rcx
    je .found
    add r8, HISTORY_STATS_RECORD_SIZE
    inc edx
    jmp .loop
.found:
    mov rax, qword [r8 + RECORD_TOTAL_MS]
    ret
.none:
    xor eax, eax
    ret

; rcx=track ID. rax=logical end timestamp of the latest counted play, or zero.
history_stats_last_played:
    lea r8, [rel history_records]
    mov r9d, dword [rel history_record_count]
    xor edx, edx
.loop:
    cmp edx, r9d
    jae .none
    cmp qword [r8 + RECORD_TRACK_ID], rcx
    je .found
    add r8, HISTORY_STATS_RECORD_SIZE
    inc edx
    jmp .loop
.found:
    mov rax, qword [r8 + RECORD_LAST_PLAYED]
    ret
.none:
    xor eax, eax
    ret

; rcx=exclusive upper timestamp "now", rdx=window length.
; Returns the number of tracks whose last counted play is inside
; [now-window, now]. now < window underflows and therefore returns zero.
history_stats_recent_count:
    xor eax, eax
    cmp rcx, rdx
    jb .done
    mov r11, rcx
    mov r8, rcx
    sub r8, rdx
    lea r9, [rel history_records]
    mov r10d, dword [rel history_record_count]
    xor edx, edx
.loop:
    cmp edx, r10d
    jae .done
    mov rcx, qword [r9 + RECORD_LAST_PLAYED]
    cmp rcx, r8
    jb .next
    cmp rcx, r11
    ja .next
    cmp dword [r9 + RECORD_PLAY_COUNT], 0
    je .next
    inc eax
.next:
    add r9, HISTORY_STATS_RECORD_SIZE
    inc edx
    jmp .loop
.done:
    ret

; rcx=zero-based rank. Returns the TrackID ordered by play count descending,
; then TrackID ascending for ties. Missing ranks and empty state return zero.
; This scans without a mutable sort buffer and is bounded by fixed capacity.
history_stats_most_played:
    xor eax, eax
    cmp rcx, HISTORY_STATS_CAPACITY
    jae .done
    push rsi
    mov r11, rcx
    lea r8, [rel history_records]
    mov r9d, dword [rel history_record_count]
    xor ecx, ecx
.outer:
    cmp ecx, r9d
    jae .not_found
    cmp dword [r8 + RECORD_PLAY_COUNT], 0
    je .next_outer
    xor edx, edx
    lea r10, [rel history_records]
    xor esi, esi
.inner:
    cmp esi, r9d
    jae .rank_ready
    cmp dword [r10 + RECORD_PLAY_COUNT], 0
    je .next_inner
    mov eax, dword [r8 + RECORD_PLAY_COUNT]
    cmp dword [r10 + RECORD_PLAY_COUNT], eax
    ja .outranks
    jb .next_inner
    mov rax, qword [r8 + RECORD_TRACK_ID]
    cmp qword [r10 + RECORD_TRACK_ID], rax
    jb .outranks
    jmp .next_inner
.outranks:
    inc edx
.next_inner:
    add r10, HISTORY_STATS_RECORD_SIZE
    inc esi
    jmp .inner
.rank_ready:
    cmp rdx, r11
    jne .next_outer
    mov rax, qword [r8 + RECORD_TRACK_ID]
    pop rsi
    ret
.next_outer:
    add r8, HISTORY_STATS_RECORD_SIZE
    inc ecx
    jmp .outer
.not_found:
    pop rsi
.done:
    xor eax, eax
    ret
; rcx=buffer, rdx=buffer capacity. Saves a fixed 8232-byte canonical v1 frame.
; Returns eax=1 on success, 0 on null or short buffer. Bytes beyond the frame
; are untouched. The checksum is FNV-1a with the checksum field zeroed.
history_stats_save:
    xor eax, eax
    test rcx, rcx
    jz .done
    cmp rdx, HISTORY_STATS_BUFFER_SIZE
    jb .done
    mov r10, rcx
    mov rax, HISTORY_STATS_MAGIC
    mov qword [r10 + HEADER_MAGIC], rax
    mov dword [r10 + HEADER_VERSION], HISTORY_STATS_VERSION
    mov dword [r10 + HEADER_HEADER_SIZE], HISTORY_STATS_HEADER_SIZE
    mov eax, dword [rel history_record_count]
    mov dword [r10 + HEADER_COUNT], eax
    mov dword [r10 + HEADER_CAPACITY], HISTORY_STATS_CAPACITY
    mov qword [r10 + HEADER_PAYLOAD_SIZE], HISTORY_STATS_PAYLOAD_SIZE
    mov dword [r10 + HEADER_CHECKSUM], 0
    mov dword [r10 + HEADER_FLAGS], 0

    lea r8, [rel history_records]
    lea r9, [r10 + HISTORY_STATS_HEADER_SIZE]
    mov ecx, HISTORY_STATS_PAYLOAD_SIZE / 8
.copy:
    mov rax, qword [r8]
    mov qword [r9], rax
    add r8, 8
    add r9, 8
    dec ecx
    jnz .copy

    mov r8, r10
    mov ecx, HISTORY_STATS_BUFFER_SIZE
    mov r9d, 0x811C9DC5
.hash_loop:
    movzx edx, byte [r8]
    xor r9d, edx
    imul r9d, r9d, 0x01000193
    inc r8
    dec ecx
    jnz .hash_loop
    mov dword [r10 + HEADER_CHECKSUM], r9d
    mov eax, 1
.done:
    ret

; rcx=buffer, rdx=length. Validates a complete canonical v1 frame and checksum
; before replacing records. Failures leave statistics and any active session
; untouched. Success clears active sessions but preserves next-token order.
; Return values are HISTORY_LOAD_* above. Magic, version, header lengths,
; capacity, payload size, flags, record layout and duplicate IDs are checked.
history_stats_load:
    push rbx
    mov rbx, rcx
    test rcx, rcx
    jz .bad_length
    cmp rdx, HISTORY_STATS_BUFFER_SIZE
    jne .bad_length

    mov rax, HISTORY_STATS_MAGIC
    cmp qword [rbx + HEADER_MAGIC], rax
    jne .bad_header
    mov eax, dword [rbx + HEADER_VERSION]
    cmp eax, HISTORY_STATS_VERSION
    ja .bad_version
    jb .bad_header
    cmp dword [rbx + HEADER_HEADER_SIZE], HISTORY_STATS_HEADER_SIZE
    jne .bad_header
    cmp dword [rbx + HEADER_CAPACITY], HISTORY_STATS_CAPACITY
    jne .bad_header
    cmp qword [rbx + HEADER_PAYLOAD_SIZE], HISTORY_STATS_PAYLOAD_SIZE
    jne .bad_header
    cmp dword [rbx + HEADER_FLAGS], 0
    jne .bad_header
    mov eax, dword [rbx + HEADER_COUNT]
    cmp eax, HISTORY_STATS_CAPACITY
    ja .bad_header

    ; FNV-1a as if the checksum dword were four zero bytes. This avoids changing
    ; caller-owned input.
    xor r8d, r8d
    mov r9d, 0x811C9DC5
.hash_loop:
    cmp r8d, HISTORY_STATS_BUFFER_SIZE
    jae .hash_done
    cmp r8d, HEADER_CHECKSUM
    jb .hash_byte
    cmp r8d, HEADER_CHECKSUM + 4
    jb .hash_zero_byte
.hash_byte:
    movzx edx, byte [rbx + r8]
    jmp .hash_mix
.hash_zero_byte:
    ; Save hashed the checksum field after writing four zero bytes. Feeding
    ; zeros is not equivalent to skipping them: each byte still multiplies
    ; the running FNV-1a value.
    xor edx, edx
.hash_mix:
    xor r9d, edx
    imul r9d, r9d, 0x01000193
.hash_next:
    inc r8d
    jmp .hash_loop
.hash_done:
    cmp r9d, dword [rbx + HEADER_CHECKSUM]
    jne .bad_checksum

    ; Validate every used record and require canonical zero bytes in unused slots.
    lea r8, [rbx + HISTORY_STATS_HEADER_SIZE]
    mov ecx, dword [rbx + HEADER_COUNT]
    xor r9d, r9d
.record_loop:
    cmp r9d, HISTORY_STATS_CAPACITY
    jae .duplicates
    cmp r9d, ecx
    jae .unused_record
    cmp qword [r8 + RECORD_TRACK_ID], 0
    je .bad_record
    cmp dword [r8 + RECORD_PLAY_COUNT], 0
    je .bad_record
    cmp dword [r8 + RECORD_RESERVED], 0
    jne .bad_record
    cmp qword [r8 + RECORD_TOTAL_MS], 0
    je .bad_record
    jmp .record_next
.unused_record:
    mov rax, qword [r8 + 0]
    or rax, qword [r8 + 8]
    or rax, qword [r8 + 16]
    or rax, qword [r8 + 24]
    jnz .bad_record
.record_next:
    add r8, HISTORY_STATS_RECORD_SIZE
    inc r9d
    jmp .record_loop

.duplicates:
    lea r8, [rbx + HISTORY_STATS_HEADER_SIZE]
    xor r9d, r9d
.dup_outer:
    cmp r9d, ecx
    jae .copy_records
    lea r10, [r8 + HISTORY_STATS_RECORD_SIZE]
    mov edx, r9d
    inc edx
.dup_inner:
    cmp edx, ecx
    jae .dup_next
    mov rax, qword [r8 + RECORD_TRACK_ID]
    cmp qword [r10 + RECORD_TRACK_ID], rax
    je .bad_record
    add r10, HISTORY_STATS_RECORD_SIZE
    inc edx
    jmp .dup_inner
.dup_next:
    add r8, HISTORY_STATS_RECORD_SIZE
    inc r9d
    jmp .dup_outer

.copy_records:
    lea r8, [rbx + HISTORY_STATS_HEADER_SIZE]
    lea r9, [rel history_records]
    mov ecx, HISTORY_STATS_PAYLOAD_SIZE / 8
.copy_loop:
    mov rax, qword [r8]
    mov qword [r9], rax
    add r8, 8
    add r9, 8
    dec ecx
    jnz .copy_loop
    mov eax, dword [rbx + HEADER_COUNT]
    mov dword [rel history_record_count], eax
    mov dword [rel history_session_active], 0
    mov dword [rel history_session_token], 0
    mov qword [rel history_session_track_id], 0
    mov qword [rel history_session_start], 0
    mov qword [rel history_session_duration], 0
    mov eax, HISTORY_LOAD_OK
    pop rbx
    ret

.bad_length:
    mov eax, HISTORY_LOAD_BAD_LENGTH
    jmp .return
.bad_header:
    mov eax, HISTORY_LOAD_BAD_HEADER
    jmp .return
.bad_version:
    mov eax, HISTORY_LOAD_VERSION
    jmp .return
.bad_checksum:
    mov eax, HISTORY_LOAD_CHECKSUM
    jmp .return
.bad_record:
    mov eax, HISTORY_LOAD_BAD_RECORD
.return:
    pop rbx
    ret
