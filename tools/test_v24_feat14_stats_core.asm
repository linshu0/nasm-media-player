bits 64
default rel

%define CAPACITY       256
%define BUFFER_SIZE    8232
%define MAGIC          0x0031565441545348

extern history_stats_reset
extern history_stats_record_start
extern history_stats_record_abort
extern history_stats_record_commit
extern history_stats_clear_all
extern history_stats_required_ms
extern history_stats_total_plays
extern history_stats_play_count
extern history_stats_track_total_ms
extern history_stats_last_played
extern history_stats_recent_count
extern history_stats_most_played
extern history_stats_checksum
extern history_stats_save
extern history_stats_load
extern __imp_ExitProcess

global Entry

%assign fail_site 0

%macro RECORD_EXPLICIT_FAILURE 1
    cmp dword [rel first_failure], 0
    jne %%recorded
    mov dword [rel first_failure], %1
%%recorded:
    inc dword [rel fail_count]
%endmacro

%macro EXPECT_EAX 1
    %assign fail_site fail_site + 1
    mov r11d, %1
    cmp eax, r11d
    je %%ok
    cmp dword [rel first_failure], 0
    jne %%recorded
    mov dword [rel first_failure], fail_site
%%recorded:
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_RAX 1
    %assign fail_site fail_site + 1
    mov r11, %1
    cmp rax, r11
    je %%ok
    cmp dword [rel first_failure], 0
    jne %%recorded
    mov dword [rel first_failure], fail_site
%%recorded:
    inc dword [rel fail_count]
%%ok:
%endmacro

section .rdata
abc: db "abc"

section .bss
alignb 16
fail_count: resd 1
first_failure: resd 1
alignb 8
token_a: resq 1
token_b: resq 1
alignb 16
frame: resb BUFFER_SIZE
alignb 16

section .text

Entry:
    sub rsp, 0x28

    ; Pure helpers and an initialized empty model.
    call history_stats_reset
    call history_stats_total_plays
    EXPECT_RAX 0

    mov rcx, 0
    call history_stats_required_ms
    EXPECT_RAX 30000
    mov rcx, 10001
    call history_stats_required_ms
    EXPECT_RAX 5001
    mov rcx, 120000
    call history_stats_required_ms
    EXPECT_RAX 30000

    lea rcx, [rel abc]
    mov edx, 3
    call history_stats_checksum
    EXPECT_EAX 0x1A47E90B

    ; Invalid IDs cannot start a session.
    xor ecx, ecx
    mov edx, 100
    xor r8d, r8d
    call history_stats_record_start
    EXPECT_EAX 0

    ; Half-duration threshold is inclusive for a short track. A second start is
    ; rejected; below-threshold and repeated commits never reach statistics.
    mov ecx, 10
    mov edx, 1000
    mov r8d, 10000
    call history_stats_record_start
    mov dword [rel token_a], eax
    test eax, eax
    jz .start_failed
    mov ecx, 99
    mov edx, 1001
    xor r8d, r8d
    call history_stats_record_start
    EXPECT_EAX 0
    mov ecx, dword [rel token_a]
    mov edx, 4999
    mov r8d, 2000
    call history_stats_record_commit
    EXPECT_EAX 2
    mov ecx, dword [rel token_a]
    mov edx, 5000
    mov r8d, 6000
    call history_stats_record_commit
    EXPECT_EAX 0
    mov ecx, 10
    call history_stats_play_count
    EXPECT_RAX 0
    jmp .threshold_checked

.start_failed:
    RECORD_EXPLICIT_FAILURE 1001
.threshold_checked:

    ; Unknown duration uses 30 seconds; a duplicate is inert.
    mov ecx, 10
    mov edx, 7000
    xor r8d, r8d
    call history_stats_record_start
    mov dword [rel token_a], eax
    mov ecx, eax
    mov edx, 30000
    mov r8d, 10000
    call history_stats_record_commit
    EXPECT_EAX 1
    mov ecx, dword [rel token_a]
    mov edx, 30000
    mov r8d, 11000
    call history_stats_record_commit
    EXPECT_EAX 0

    ; Known duration 50 seconds requires 25 seconds.
    mov ecx, 10
    mov edx, 12000
    mov r8d, 50000
    call history_stats_record_start
    mov ecx, eax
    mov edx, 24999
    mov r8d, 19999
    call history_stats_record_commit
    EXPECT_EAX 2
    mov ecx, 10
    mov edx, 20000
    mov r8d, 50000
    call history_stats_record_start
    mov ecx, eax
    mov edx, 25000
    mov r8d, 20000
    call history_stats_record_commit
    EXPECT_EAX 1

    ; A backward logical time consumes the callback without counting.
    mov ecx, 77
    mov edx, 500000
    mov r8d, 1000
    call history_stats_record_start
    mov ecx, eax
    mov edx, 500
    mov r8d, 499999
    call history_stats_record_commit
    EXPECT_EAX 0
    mov ecx, 77
    call history_stats_play_count
    EXPECT_RAX 0

    ; Build three tracks with two plays each, totals, and distinct last times.
    mov ecx, 20
    mov edx, 270000
    mov r8d, 10001
    call history_stats_record_start
    mov ecx, eax
    mov edx, 5001
    mov r8d, 300000
    call history_stats_record_commit
    EXPECT_EAX 1

    mov ecx, 30
    mov edx, 350000
    mov r8d, 30000
    call history_stats_record_start
    mov ecx, eax
    mov edx, 30000
    mov r8d, 400000
    call history_stats_record_commit
    EXPECT_EAX 1

    mov ecx, 30
    mov edx, 450000
    mov r8d, 30000
    call history_stats_record_start
    mov ecx, eax
    mov edx, 60000
    mov r8d, 500000
    call history_stats_record_commit
    EXPECT_EAX 1

    mov ecx, 20
    mov edx, 550000
    mov r8d, 30000
    call history_stats_record_start
    mov dword [rel token_b], eax
    mov ecx, eax
    mov edx, 30000
    mov r8d, 600000
    call history_stats_record_commit
    EXPECT_EAX 1

    call history_stats_total_plays
    EXPECT_RAX 6
    mov ecx, 10
    call history_stats_play_count
    EXPECT_RAX 2
    mov ecx, 10
    call history_stats_track_total_ms
    EXPECT_RAX 55000
    mov ecx, 20
    call history_stats_track_total_ms
    EXPECT_RAX 35001
    mov ecx, 30
    call history_stats_track_total_ms
    EXPECT_RAX 90000
    mov ecx, 20
    call history_stats_last_played
    EXPECT_RAX 600000

    ; Equal counts sort by ascending TrackID.
    xor ecx, ecx
    call history_stats_most_played
    EXPECT_RAX 10
    mov ecx, 1
    call history_stats_most_played
    EXPECT_RAX 20
    mov ecx, 2
    call history_stats_most_played
    EXPECT_RAX 30
    mov ecx, 3
    call history_stats_most_played
    EXPECT_RAX 0

    ; Explicit windows use inclusive [now-window, now]. Underflow is empty.
    mov ecx, 900000
    mov edx, 300000
    call history_stats_recent_count
    EXPECT_RAX 1
    mov ecx, 900000
    mov edx, 400000
    call history_stats_recent_count
    EXPECT_RAX 2
    mov ecx, 1000000
    mov edx, 300001
    call history_stats_recent_count
    EXPECT_RAX 0
    mov ecx, 100
    mov edx, 101
    call history_stats_recent_count
    EXPECT_RAX 0

    ; clear_all zeros data but preserves token order; abort consumes once.
    call history_stats_clear_all
    call history_stats_total_plays
    EXPECT_RAX 0
    mov ecx, 40
    mov edx, 700000
    mov r8d, 30000
    call history_stats_record_start
    mov dword [rel token_a], eax
    cmp eax, dword [rel token_b]
    jne .next_token_ok
    RECORD_EXPLICIT_FAILURE 1002
.next_token_ok:
    mov ecx, eax
    call history_stats_record_abort
    EXPECT_EAX 1
    mov ecx, dword [rel token_a]
    call history_stats_record_abort
    EXPECT_EAX 0
    mov ecx, dword [rel token_a]
    mov edx, 30000
    mov r8d, 700000
    call history_stats_record_commit
    EXPECT_EAX 0
    call history_stats_total_plays
    EXPECT_RAX 0

    mov ecx, 40
    mov edx, 700000
    mov r8d, 30000
    call history_stats_record_start
    mov dword [rel token_a], eax
    mov ecx, eax
    mov edx, 30000
    mov r8d, 900000
    call history_stats_record_commit
    EXPECT_EAX 1

    ; v1 fixed-frame serialization, header fields and checksum.
    lea rcx, [rel frame]
    mov edx, BUFFER_SIZE
    call history_stats_save
    EXPECT_EAX 1
    mov rax, MAGIC
    cmp qword [rel frame], rax
    je .magic_ok
    RECORD_EXPLICIT_FAILURE 1003
.magic_ok:
    cmp dword [rel frame + 8], 1
    je .version_ok
    RECORD_EXPLICIT_FAILURE 1004
.version_ok:
    cmp dword [rel frame + 16], 1
    je .count_ok
    RECORD_EXPLICIT_FAILURE 1005
.count_ok:
    cmp dword [rel frame + 20], CAPACITY
    je .capacity_ok
    RECORD_EXPLICIT_FAILURE 1006
.capacity_ok:
    cmp dword [rel frame + 32], 0
    jne .checksum_ok
    RECORD_EXPLICIT_FAILURE 1007
.checksum_ok:
    lea rcx, [rel frame]
    mov edx, BUFFER_SIZE - 1
    call history_stats_save
    EXPECT_EAX 0
    xor ecx, ecx
    mov edx, BUFFER_SIZE
    call history_stats_save
    EXPECT_EAX 0

    ; Loading replaces data and invalidates a pre-existing active session.
    mov ecx, 99
    mov edx, 910000
    xor r8d, r8d
    call history_stats_record_start
    mov dword [rel token_a], eax
    lea rcx, [rel frame]
    mov edx, BUFFER_SIZE
    call history_stats_load
    EXPECT_EAX 1
    mov ecx, dword [rel token_a]
    mov edx, 30000
    mov r8d, 920000
    call history_stats_record_commit
    EXPECT_EAX 0
    mov ecx, 40
    call history_stats_play_count
    EXPECT_RAX 1
    mov ecx, 40
    call history_stats_track_total_ms
    EXPECT_RAX 30000
    mov ecx, 40
    call history_stats_last_played
    EXPECT_RAX 900000
    mov ecx, 99
    call history_stats_play_count
    EXPECT_RAX 0

    ; Bad checksum, length and future version reject atomically.
    xor byte [rel frame + 40 + 16], 1
    lea rcx, [rel frame]
    mov edx, BUFFER_SIZE
    call history_stats_load
    EXPECT_EAX -4
    xor byte [rel frame + 40 + 16], 1
    mov ecx, 40
    call history_stats_track_total_ms
    EXPECT_RAX 30000

    lea rcx, [rel frame]
    mov edx, BUFFER_SIZE - 1
    call history_stats_load
    EXPECT_EAX -1

    mov dword [rel frame + 8], 2
    lea rcx, [rel frame]
    mov edx, BUFFER_SIZE
    call history_stats_load
    EXPECT_EAX -3
    mov dword [rel frame + 8], 1
    mov dword [rel frame + 20], 255
    lea rcx, [rel frame]
    mov edx, BUFFER_SIZE
    call history_stats_load
    EXPECT_EAX -2
    mov dword [rel frame + 20], CAPACITY
    mov ecx, 40
    call history_stats_play_count
    EXPECT_RAX 1

    ; Fill all 256 slots. An unseen ID at capacity is rejected without change.
    call history_stats_reset
    mov r12d, 1000
    mov r13d, CAPACITY
.fill_loop:
    mov ecx, r12d
    mov rdx, 1000000
    mov r8d, 1000
    call history_stats_record_start
    mov r14d, eax
    test r14d, r14d
    jnz .fill_token_ok
    RECORD_EXPLICIT_FAILURE 1008
.fill_token_ok:
    mov ecx, r14d
    mov edx, 500
    mov r8, 1000000
    call history_stats_record_commit
    cmp eax, 1
    je .fill_commit_ok
    RECORD_EXPLICIT_FAILURE 1009
.fill_commit_ok:
    inc r12d
    dec r13d
    jnz .fill_loop
    call history_stats_total_plays
    EXPECT_RAX 256

    mov ecx, 9999
    mov rdx, 1000000
    mov r8d, 1000
    call history_stats_record_start
    mov ecx, eax
    mov edx, 500
    mov r8, 1000000
    call history_stats_record_commit
    EXPECT_EAX 3
    call history_stats_total_plays
    EXPECT_RAX 256

    cmp dword [rel fail_count], 0
    je .passed
    mov ecx, dword [rel first_failure]
    jmp .exit
.passed:
    xor ecx, ecx
.exit:
    call [rel __imp_ExitProcess]
    int3
