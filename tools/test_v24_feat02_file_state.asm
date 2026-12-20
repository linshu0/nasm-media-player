bits 64
default rel

%define STATE_UNKNOWN      0
%define STATE_AVAILABLE    1
%define STATE_MISSING      2
%define STATE_UNAVAILABLE  3
%define TRACK_SIZE         72
%define TRACK_PATH_OFFSET  64

extern g_tracks
extern g_track_file_state
extern file_state_reset
extern file_state_classify_path
extern file_state_classify_error
extern file_state_refresh_slot
extern file_state_get
extern file_state_count_state
extern __imp_ExitProcess

global Entry

%macro EXPECT 1
    cmp eax, %1
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

section .bss
align 16
; The harness supplies the existing public layout, so the module can be linked
; and exercised as its own object without the product executable.
g_tracks: resb 256 * TRACK_SIZE
fail_count: resd 1

section .data
test_file_path:
    dw 'f','e','a','t','0','2','_','p','r','o','b','e','.','w','a','v',0
test_dir_path:
    dw 'f','e','a','t','0','2','_','d','i','r',0
test_missing_path:
    dw 'f','e','a','t','0','2','_','m','i','s','s','i','n','g','.','w','a','v',0
empty_path:
    dw 0

section .text

Entry:
    sub rsp, 0x28

    ; reset must overwrite every slot, including one pre-filled sentinel.
    lea rdx, [rel g_track_file_state]
    mov ecx, 256
.fill:
    mov dword [rdx], STATE_AVAILABLE
    add rdx, 4
    dec ecx
    jnz .fill
    call file_state_reset
    mov ecx, STATE_UNKNOWN
    call file_state_count_state
    EXPECT 256
    mov ecx, STATE_AVAILABLE
    call file_state_count_state
    EXPECT 0

    ; Pure error-code classifier; only 2 and 3 are confirmed missing.
    mov ecx, 2
    call file_state_classify_error
    EXPECT STATE_MISSING
    mov ecx, 3
    call file_state_classify_error
    EXPECT STATE_MISSING
    mov ecx, 5
    call file_state_classify_error
    EXPECT STATE_UNAVAILABLE
    mov ecx, 32
    call file_state_classify_error
    EXPECT STATE_UNAVAILABLE
    mov ecx, 53
    call file_state_classify_error
    EXPECT STATE_UNAVAILABLE
    mov ecx, 55
    call file_state_classify_error
    EXPECT STATE_UNAVAILABLE
    mov ecx, 21
    call file_state_classify_error
    EXPECT STATE_UNAVAILABLE
    mov ecx, 0
    call file_state_classify_error
    EXPECT STATE_UNAVAILABLE
    mov ecx, 12345
    call file_state_classify_error
    EXPECT STATE_UNAVAILABLE
    mov ecx, 0xFFFFFFFF
    call file_state_classify_error
    EXPECT STATE_UNAVAILABLE

    ; Direct path classification must not write the public state array.
    xor ecx, ecx
    call file_state_classify_path
    EXPECT STATE_UNKNOWN
    lea rcx, [rel empty_path]
    call file_state_classify_path
    EXPECT STATE_UNKNOWN
    lea rcx, [rel test_file_path]
    call file_state_classify_path
    EXPECT STATE_AVAILABLE
    lea rcx, [rel test_dir_path]
    call file_state_classify_path
    EXPECT STATE_UNAVAILABLE
    lea rcx, [rel test_missing_path]
    call file_state_classify_path
    EXPECT STATE_MISSING
    xor ecx, ecx
    call file_state_get
    EXPECT STATE_UNKNOWN

    ; Install real fixture paths into the existing record layout.
    lea rax, [rel g_tracks]
    lea rcx, [rel test_file_path]
    mov [rax + TRACK_PATH_OFFSET], rcx
    lea rcx, [rel test_dir_path]
    mov [rax + TRACK_SIZE + TRACK_PATH_OFFSET], rcx
    lea rcx, [rel test_missing_path]
    mov [rax + 2*TRACK_SIZE + TRACK_PATH_OFFSET], rcx
    mov qword [rax + 3*TRACK_SIZE + TRACK_PATH_OFFSET], 0
    lea rcx, [rel test_file_path]
    mov [rax + 255*TRACK_SIZE + TRACK_PATH_OFFSET], rcx

    mov ecx, 0
    call file_state_refresh_slot
    EXPECT STATE_AVAILABLE
    mov ecx, 1
    call file_state_refresh_slot
    EXPECT STATE_UNAVAILABLE
    mov ecx, 2
    call file_state_refresh_slot
    EXPECT STATE_MISSING
    mov ecx, 3
    call file_state_refresh_slot
    EXPECT STATE_UNKNOWN
    mov ecx, 255
    call file_state_refresh_slot
    EXPECT STATE_AVAILABLE

    mov ecx, 0
    call file_state_get
    EXPECT STATE_AVAILABLE
    mov ecx, 1
    call file_state_get
    EXPECT STATE_UNAVAILABLE
    mov ecx, 2
    call file_state_get
    EXPECT STATE_MISSING
    mov ecx, 3
    call file_state_get
    EXPECT STATE_UNKNOWN
    mov ecx, 255
    call file_state_get
    EXPECT STATE_AVAILABLE

    ; Both array edges and out-of-range reads/refreshes are safe.
    mov ecx, 256
    call file_state_get
    EXPECT STATE_UNKNOWN
    mov ecx, 0xFFFFFFFF
    call file_state_get
    EXPECT STATE_UNKNOWN
    mov ecx, 256
    call file_state_refresh_slot
    EXPECT STATE_UNAVAILABLE
    mov ecx, 0xFFFFFFFF
    call file_state_refresh_slot
    EXPECT STATE_UNAVAILABLE

    mov ecx, STATE_UNKNOWN
    call file_state_count_state
    EXPECT 252
    mov ecx, STATE_AVAILABLE
    call file_state_count_state
    EXPECT 2
    mov ecx, STATE_MISSING
    call file_state_count_state
    EXPECT 1
    mov ecx, STATE_UNAVAILABLE
    call file_state_count_state
    EXPECT 1
    mov ecx, 4
    call file_state_count_state
    EXPECT 0
    mov ecx, 0xFFFFFFFF
    call file_state_count_state
    EXPECT 0

    ; A second reset must discard the refreshed values.
    call file_state_reset
    mov ecx, STATE_UNKNOWN
    call file_state_count_state
    EXPECT 256

    mov ecx, [rel fail_count]
    call [rel __imp_ExitProcess]
    hlt
