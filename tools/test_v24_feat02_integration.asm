bits 64
default rel

%define STATE_UNKNOWN      0
%define STATE_AVAILABLE    1
%define STATE_MISSING      2
%define STATE_UNAVAILABLE  3

extern g_track_count
extern g_track_file_state
extern file_state_classify_path
extern file_state_count_state
extern file_state_row_text_color
extern file_state_scan_tracks
extern __imp_ExitProcess

global feat02_integration_entry

%macro EXPECT_EAX 1
    cmp eax, %1
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

section .bss
align 4
fail_count: resd 1

section .data
fixture_file:    dw 'f','e','a','t','0','2','_','f','i','x','t','u','r','e','.','w','a','v',0
fixture_dir:     dw 'f','e','a','t','0','2','_','f','i','x','t','u','r','e','_','d','i','r',0
fixture_missing: dw 'f','e','a','t','0','2','_','f','i','x','t','u','r','e','_','m','i','s','s','i','n','g','.','w','a','v',0

section .text
feat02_integration_entry:
    sub rsp, 0x28

    ; Production scan entry point: zero populated tracks must reset all slots.
    lea rdx, [rel g_track_file_state]
    mov ecx, 256
.fill:
    mov dword [rdx], STATE_AVAILABLE
    add rdx, 4
    dec ecx
    jnz .fill
    mov dword [rel g_track_count], 0
    call file_state_scan_tracks
    mov ecx, STATE_UNKNOWN
    call file_state_count_state
    EXPECT_EAX 256
    mov ecx, STATE_AVAILABLE
    call file_state_count_state
    EXPECT_EAX 0

    ; Real filesystem results populated into the public production state array.
    lea rcx, [rel fixture_file]
    call file_state_classify_path
    EXPECT_EAX STATE_AVAILABLE
    lea rdx, [rel g_track_file_state]
    mov [rdx], eax
    lea rcx, [rel fixture_dir]
    call file_state_classify_path
    EXPECT_EAX STATE_UNAVAILABLE
    lea rdx, [rel g_track_file_state]
    mov [rdx+4], eax
    lea rcx, [rel fixture_missing]
    call file_state_classify_path
    EXPECT_EAX STATE_MISSING
    lea rdx, [rel g_track_file_state]
    mov [rdx+8], eax

    mov ecx, STATE_AVAILABLE
    call file_state_count_state
    EXPECT_EAX 1
    mov ecx, STATE_MISSING
    call file_state_count_state
    EXPECT_EAX 1
    mov ecx, STATE_UNAVAILABLE
    call file_state_count_state
    EXPECT_EAX 1

    ; Color helper is pure and preserves normal colors for the affirmative states.
    mov ecx, STATE_UNKNOWN
    mov edx, 0x11223344
    mov r8d, 0x55667788
    call file_state_row_text_color
    EXPECT_EAX 0x11223344
    mov ecx, STATE_AVAILABLE
    call file_state_row_text_color
    EXPECT_EAX 0x11223344
    mov ecx, STATE_MISSING
    call file_state_row_text_color
    EXPECT_EAX 0x55667788
    mov ecx, STATE_UNAVAILABLE
    call file_state_row_text_color
    EXPECT_EAX 0x55667788

    mov ecx, [rel fail_count]
    call [rel __imp_ExitProcess]
    hlt
