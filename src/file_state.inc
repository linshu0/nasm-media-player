; 文件状态 independent file-state service.
; This module is explicit-only: nothing in production calls it yet.

bits 64
default rel

FILE_STATE_UNKNOWN      equ 0
FILE_STATE_AVAILABLE    equ 1
FILE_STATE_MISSING      equ 2
FILE_STATE_UNAVAILABLE  equ 3
FILE_STATE_SLOT_COUNT   equ 256

; Existing TRACK_SIZE/TRACK path layout. The state service does not alter it.
FILE_STATE_TRACK_SIZE        equ 72
FILE_STATE_TRACK_PATH_OFFSET equ 64

extern g_tracks
extern __imp_GetFileAttributesW
extern __imp_GetLastError

global g_track_file_state
global file_state_reset
global file_state_classify_path
global file_state_classify_error
global file_state_refresh_slot
global file_state_get
global file_state_count_state
global file_state_row_text_color

section .data
align 4
file_state_slot_limit: dd FILE_STATE_SLOT_COUNT

section .bss
align 4
g_track_file_state: resd FILE_STATE_SLOT_COUNT

section .text

; Reset every public state slot to UNKNOWN.
file_state_reset:
    push rdi
    lea rdi, [rel g_track_file_state]
    mov ecx, FILE_STATE_SLOT_COUNT
    xor eax, eax
    rep stosd
    pop rdi
    ret

; rcx=null-terminated UTF-16 path. Returns a state without changing any slot.
; NULL/empty => UNKNOWN. Existing file => AVAILABLE. Existing directory or
; any other attribute result => UNAVAILABLE. Only file/path-not-found WinErrors
; are classified MISSING; transient, access, device and unknown errors remain
; UNAVAILABLE.
file_state_classify_path:
    test rcx, rcx
    jz .unknown
    cmp word [rcx], 0
    je .unknown

    sub rsp, 0x28
    call [rel __imp_GetFileAttributesW]
    cmp eax, 0xFFFFFFFF
    je .attributes_failed
    test eax, 0x10                 ; FILE_ATTRIBUTE_DIRECTORY
    jnz .unavailable
    mov eax, FILE_STATE_AVAILABLE
    add rsp, 0x28
    ret

.attributes_failed:
    call [rel __imp_GetLastError]
    mov ecx, eax
    call file_state_classify_error
    add rsp, 0x28
    ret

.unknown:
    mov eax, FILE_STATE_UNKNOWN
    ret
.unavailable:
    mov eax, FILE_STATE_UNAVAILABLE
    add rsp, 0x28
    ret

; ecx=Win32 error code. Pure classifier: no filesystem or UI access.
file_state_classify_error:
    cmp ecx, 2                     ; ERROR_FILE_NOT_FOUND
    je .missing
    cmp ecx, 3                     ; ERROR_PATH_NOT_FOUND
    je .missing
    mov eax, FILE_STATE_UNAVAILABLE
    ret
.missing:
    mov eax, FILE_STATE_MISSING
    ret

; ecx=slot (0..255). Uses the existing g_tracks record's saved path pointer,
; classifies it, stores the result and returns the same state. An out-of-range
; slot is not accessed and is reported explicitly as UNAVAILABLE.
file_state_refresh_slot:
    cmp ecx, FILE_STATE_SLOT_COUNT
    jae .invalid_slot
    push rbx
    sub rsp, 0x20
    mov ebx, ecx
    imul rax, rbx, FILE_STATE_TRACK_SIZE
    lea rcx, [rel g_tracks]
    add rcx, rax
    mov rcx, [rcx + FILE_STATE_TRACK_PATH_OFFSET]
    call file_state_classify_path
    lea rdx, [rel g_track_file_state]
    mov [rdx + rbx*4], eax
    add rsp, 0x20
    pop rbx
    ret
.invalid_slot:
    mov eax, FILE_STATE_UNAVAILABLE
    ret

; ecx=slot. Reads are bounds-safe; out-of-range reads report UNKNOWN.
file_state_get:
    cmp ecx, FILE_STATE_SLOT_COUNT
    jae .unknown
    lea rdx, [rel g_track_file_state]
    mov eax, [rdx + rcx*4]
    ret
.unknown:
    mov eax, FILE_STATE_UNKNOWN
    ret

; ecx=state. Counts across all 256 slots. Unknown state arguments return 0.
file_state_count_state:
    cmp ecx, FILE_STATE_UNAVAILABLE
    ja .none
    xor eax, eax
    xor edx, edx
    lea r8, [rel g_track_file_state]
.count_loop:
    cmp edx, FILE_STATE_SLOT_COUNT
    jae .done
    cmp [r8 + rdx*4], ecx
    jne .next
    inc eax
.next:
    inc edx
    jmp .count_loop
.done:
    ret
.none:
    xor eax, eax
    ret

; ecx=state, edx=normal color, r8d=disabled color. Pure presentation choice:
; only MISSING/UNAVAILABLE are disabled; UNKNOWN/AVAILABLE keep the normal color.
file_state_row_text_color:
    mov eax, edx
    cmp ecx, FILE_STATE_MISSING
    je .disabled
    cmp ecx, FILE_STATE_UNAVAILABLE
    jne .done
.disabled:
    mov eax, r8d
.done:
    ret
