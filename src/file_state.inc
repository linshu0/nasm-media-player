; File-state classification and per-slot cache for the playback library.
; Production window triggers queue the explicit startup scan and F5/menu
; refresh through fixed slices; playback preflight, Relink success, and open
; failure still address one slot. A synchronous full-scan compatibility entry
; remains available outside the windowed path.
; The state, validity flag, and tick are in-memory only and are rebuilt at
; startup.  The cache never turns repaint or the timer into a library scan.

bits 64
default rel

FILE_STATE_UNKNOWN            equ 0
FILE_STATE_AVAILABLE          equ 1
FILE_STATE_MISSING            equ 2
FILE_STATE_UNAVAILABLE        equ 3
FILE_STATE_PERMISSION_DENIED  equ 4
FILE_STATE_SLOT_COUNT         equ 256
FILE_STATE_DEFAULT_MAX_AGE_MS equ 30000
FILE_STATE_SCAN_SLICE_SLOTS   equ 8

; Existing TRACK_SIZE/TRACK path layout.  The state service does not alter it.
FILE_STATE_TRACK_SIZE        equ 72
FILE_STATE_TRACK_PATH_OFFSET equ 64

extern g_tracks
extern g_track_count
extern __imp_GetFileAttributesW
extern __imp_GetLastError
extern __imp_GetTickCount64

global g_track_file_state
global file_state_reset
global file_state_scan_begin
global file_state_scan_step
global file_state_scan_cancel
global file_state_classify_path
global file_state_classify_error
global file_state_mark_slot_at
global file_state_mark_slot
global file_state_refresh_slot
global file_state_get
global file_state_was_checked
global file_state_get_checked_tick
global file_state_is_stale_at
global file_state_refresh_if_stale
global file_state_count_state
global file_state_row_text_color
global file_state_row_text_color_checked

section .data
align 4
file_state_slot_limit: dd FILE_STATE_SLOT_COUNT

section .bss
alignb 4
g_track_file_state: resd FILE_STATE_SLOT_COUNT
alignb 8
file_state_checked_tick: resq FILE_STATE_SLOT_COUNT
file_state_checked: resb FILE_STATE_SLOT_COUNT
alignb 4
file_state_generation: resd 1
file_state_scan_cursor: resd 1
file_state_scan_limit: resd 1
file_state_scan_active: resd 1

section .text

; Reset every public state slot to UNKNOWN and discard its timestamp/validity.
; Advancing the generation cancels any queued UI slice before it can write.
file_state_reset:
    push rdi
    inc dword [rel file_state_generation]
    mov dword [rel file_state_scan_active], 0
    mov dword [rel file_state_scan_cursor], 0
    mov dword [rel file_state_scan_limit], 0
    lea rdi, [rel g_track_file_state]
    mov ecx, FILE_STATE_SLOT_COUNT
    xor eax, eax
    rep stosd
    lea rdi, [rel file_state_checked_tick]
    mov ecx, FILE_STATE_SLOT_COUNT * 8 / 4
    rep stosd
    lea rdi, [rel file_state_checked]
    mov ecx, FILE_STATE_SLOT_COUNT
    rep stosb
    pop rdi
    ret

; Start an incremental full-library scan and return its generation token in
; eax. The caller posts one self-message, then passes that token to each
; file_state_scan_step. Work is snapshotted to the current track count so a
; later import cannot extend an already-started generation.
file_state_scan_begin:
    sub rsp, 0x28
    call file_state_reset
    mov eax, [rel g_track_count]
    test eax, eax
    jns .count_nonnegative
    xor eax, eax
.count_nonnegative:
    cmp eax, FILE_STATE_SLOT_COUNT
    jbe .count_bounded
    mov eax, FILE_STATE_SLOT_COUNT
.count_bounded:
    mov [rel file_state_scan_limit], eax
    mov dword [rel file_state_scan_active], 1
    mov eax, [rel file_state_generation]
    add rsp, 0x28
    ret

; ecx=generation token from file_state_scan_begin. Process at most one fixed
; slice for that generation. Returns 1 when the scan completed, 0 when another
; message is required, and -1 when a reset/newer scan makes the token stale.
; A stale token never changes scan state or any slot, so queued F5 messages
; cannot restart or overwrite a newer generation.
file_state_scan_step:
    cmp ecx, [rel file_state_generation]
    jne .stale
    cmp dword [rel file_state_scan_active], 0
    je .stale
    push rbx
    push r12
    push r13
    sub rsp, 0x20
    mov ebx, [rel file_state_scan_cursor]
    mov r13d, [rel file_state_scan_limit]
    lea r12d, [rbx + FILE_STATE_SCAN_SLICE_SLOTS]
    cmp r12d, r13d
    jbe .slice_bounded
    mov r12d, r13d
.slice_bounded:
.slice_loop:
    cmp ebx, r12d
    jae .slice_done
    mov ecx, ebx
    call file_state_refresh_slot
    inc ebx
    jmp .slice_loop
.slice_done:
    mov [rel file_state_scan_cursor], ebx
    cmp ebx, r13d
    jb .more
    mov dword [rel file_state_scan_active], 0
    mov eax, 1
    jmp .return
.more:
    xor eax, eax
.return:
    add rsp, 0x20
    pop r13
    pop r12
    pop rbx
    ret
.stale:
    mov eax, -1
    ret

; Cancel scheduling without clearing already observed cache entries. Advancing
; the generation makes every queued slice inert; window teardown uses this
; path so a late message cannot touch shutdown state.
file_state_scan_cancel:
    inc dword [rel file_state_generation]
    mov dword [rel file_state_scan_active], 0
    mov dword [rel file_state_scan_cursor], 0
    mov dword [rel file_state_scan_limit], 0
    ret

; rcx=null-terminated UT path. Returns a state without changing any slot.
; NULL/empty => UNKNOWN. Existing file => AVAILABLE. Existing directory or a
; definite device/share failure => UNAVAILABLE. Definite access errors =>
; PERMISSION_DENIED. Unrecognized failures stay UNKNOWN rather than claiming
; that the path is absent or unusable.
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
; Only file/path-not-found are MISSING. Permission errors are explicit;
; known removable/network/device conditions are UNAVAILABLE; other codes stay
; UNKNOWN so a generic failure is not mislabeled.
file_state_classify_error:
    cmp ecx, 2                     ; ERROR_FILE_NOT_FOUND
    je .missing
    cmp ecx, 3                     ; ERROR_PATH_NOT_FOUND
    je .missing
    cmp ecx, 5                     ; ERROR_ACCESS_DENIED
    je .permission
    cmp ecx, 65                    ; ERROR_NETWORK_ACCESS_DENIED
    je .permission
    cmp ecx, 1314                  ; ERROR_PRIVILEGE_NOT_HELD
    je .permission
    cmp ecx, 15                    ; ERROR_INVALID_DRIVE
    je .unavailable
    cmp ecx, 19                    ; ERROR_WRITE_PROTECT (media unavailable)
    je .unavailable
    cmp ecx, 21                    ; ERROR_NOT_READY
    je .unavailable
    cmp ecx, 32                    ; ERROR_SHARING_VIOLATION
    je .unavailable
    cmp ecx, 33                    ; ERROR_LOCK_VIOLATION
    je .unavailable
    cmp ecx, 53                    ; ERROR_BAD_NETPATH
    je .unavailable
    cmp ecx, 55                    ; ERROR_DEV_NOT_EXIST
    je .unavailable
    cmp ecx, 54                    ; ERROR_NETWORK_BUSY
    je .unavailable
    cmp ecx, 58                    ; ERROR_BAD_NET_RESP
    je .unavailable
    cmp ecx, 59                    ; ERROR_UNEXP_NET_ERR
    je .unavailable
    cmp ecx, 64                    ; ERROR_NETNAME_DELETED
    je .unavailable
    cmp ecx, 66                    ; ERROR_BAD_DEV_TYPE
    je .unavailable
    cmp ecx, 67                    ; ERROR_BAD_NET_NAME
    je .unavailable
    cmp ecx, 68                    ; ERROR_TOO_MANY_NAMES
    je .unavailable
    cmp ecx, 70                    ; ERROR_TOO_MANY_SESS
    je .unavailable
    cmp ecx, 1117                 ; ERROR_IO_DEVICE
    je .unavailable
    cmp ecx, 1167                 ; ERROR_DEVICE_NOT_CONNECTED
    je .unavailable
    cmp ecx, 1200                 ; ERROR_BAD_DEVICE
    je .unavailable
    cmp ecx, 1203                 ; ERROR_NO_NETWORK
    je .unavailable
    cmp ecx, 2250                 ; ERROR_NOT_CONNECTED / no network resource
    je .unavailable
    mov eax, FILE_STATE_UNKNOWN
    ret
.missing:
    mov eax, FILE_STATE_MISSING
    ret
.permission:
    mov eax, FILE_STATE_PERMISSION_DENIED
    ret
.unavailable:
    mov eax, FILE_STATE_UNAVAILABLE
    ret

; ecx=slot, edx=already-known state, r8=tick. Pure metadata write used by a
; successful decoder open and by wrap/backward-clock tests. Invalid slot/state
; returns UNKNOWN and changes nothing. Nothing here is persisted.
file_state_mark_slot_at:
    cmp ecx, FILE_STATE_SLOT_COUNT
    jae .invalid
    cmp edx, FILE_STATE_PERMISSION_DENIED
    ja .invalid
    lea r9, [rel g_track_file_state]
    mov [r9 + rcx*4], edx
    lea r9, [rel file_state_checked_tick]
    mov [r9 + rcx*8], r8
    lea r9, [rel file_state_checked]
    mov byte [r9 + rcx], 1
    mov eax, edx
    ret
.invalid:
    xor eax, eax
    ret

; ecx=slot, edx=already-known state. Sample the monotonic tick, then record it.
file_state_mark_slot:
    sub rsp, 0x28
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    call [rel __imp_GetTickCount64]
    mov r8, rax
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    add rsp, 0x28
    jmp file_state_mark_slot_at

; ecx=slot (0..255). Uses the existing g_tracks record's saved path, classifies
; it, records the result and its monotonic tick, and returns the same state.
; An out-of-range slot is not accessed and reports UNAVAILABLE as before.
file_state_refresh_slot:
    cmp ecx, FILE_STATE_SLOT_COUNT
    jae .invalid_slot
    push rbx
    sub rsp, 0x30
    mov ebx, ecx
    imul rax, rbx, FILE_STATE_TRACK_SIZE
    lea rcx, [rel g_tracks]
    add rcx, rax
    mov rcx, [rcx + FILE_STATE_TRACK_PATH_OFFSET]
    call file_state_classify_path
    mov [rsp+0x20], eax
    call [rel __imp_GetTickCount64]
    lea rdx, [rel g_track_file_state]
    mov ecx, [rsp+0x20]
    mov [rdx + rbx*4], ecx
    lea rdx, [rel file_state_checked_tick]
    mov [rdx + rbx*8], rax
    lea rdx, [rel file_state_checked]
    mov byte [rdx + rbx], 1
    mov eax, ecx
    add rsp, 0x30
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

; ecx=slot. Distinguishes an unchecked/reset slot from a checked UNKNOWN.
file_state_was_checked:
    cmp ecx, FILE_STATE_SLOT_COUNT
    jae .no
    lea rdx, [rel file_state_checked]
    movzx eax, byte [rdx + rcx]
    ret
.no:
    xor eax, eax
    ret

; ecx=slot. Returns the 64-bit check tick, or zero when no check is recorded.
; Callers that need to distinguish a valid zero tick use file_state_was_checked.
file_state_get_checked_tick:
    cmp ecx, FILE_STATE_SLOT_COUNT
    jae .empty
    lea rdx, [rel file_state_checked]
    cmp byte [rdx + rcx], 0
    je .empty
    lea rdx, [rel file_state_checked_tick]
    mov rax, [rdx + rcx*8]
    ret
.empty:
    xor eax, eax
    ret

; ecx=slot, rdx=comparison tick, r8d=max age in milliseconds. Pure age test
; (no clock/API access). Unsigned modular subtraction is wrap-safe for the
; monotonic 64-bit tick; an ordinary backward jump produces a huge age and is
; therefore stale. elapsed >= max age is stale.
file_state_is_stale_at:
    cmp ecx, FILE_STATE_SLOT_COUNT
    jae .stale
    lea r9, [rel file_state_checked]
    cmp byte [r9 + rcx], 0
    je .stale
    lea r9, [rel file_state_checked_tick]
    mov rax, rdx
    sub rax, [r9 + rcx*8]
    cmp rax, r8
    jae .stale
    xor eax, eax
    ret
.stale:
    mov eax, 1
    ret

; ecx=slot. On-demand entry point: reuse a result younger than the default
; lease, otherwise probe this one slot. It never scans other slots.
file_state_refresh_if_stale:
    push rbx
    sub rsp, 0x20
    mov ebx, ecx
    call [rel __imp_GetTickCount64]
    mov rdx, rax
    mov ecx, ebx
    mov r8d, FILE_STATE_DEFAULT_MAX_AGE_MS
    call file_state_is_stale_at
    test eax, eax
    jz .fresh
    mov ecx, ebx
    call file_state_refresh_slot
    add rsp, 0x20
    pop rbx
    ret
.fresh:
    mov ecx, ebx
    call file_state_get
    add rsp, 0x20
    pop rbx
    ret

; ecx=state. Counts across all 256 slots. Unknown state arguments return 0.
file_state_count_state:
    cmp ecx, FILE_STATE_PERMISSION_DENIED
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

; ecx=state, edx=normal color, r8d=disabled color. This legacy pure mapping
; keeps UNKNOWN normal for callers without a validity bit; it now also disables
; PERMISSION_DENIED.
file_state_row_text_color:
    mov eax, edx
    cmp ecx, FILE_STATE_MISSING
    je .disabled
    cmp ecx, FILE_STATE_UNAVAILABLE
    je .disabled
    cmp ecx, FILE_STATE_PERMISSION_DENIED
    jne .done
.disabled:
    mov eax, r8d
.done:
    ret

; ecx=state, edx=normal, r8d=disabled, r9d=was_checked. Unchecked slots retain
; the normal first-frame color; a checked UNKNOWN is shown as disabled.
file_state_row_text_color_checked:
    mov eax, edx
    test r9d, r9d
    jz .done
    cmp ecx, FILE_STATE_MISSING
    je .disabled
    cmp ecx, FILE_STATE_UNAVAILABLE
    je .disabled
    cmp ecx, FILE_STATE_PERMISSION_DENIED
    je .disabled
    cmp ecx, FILE_STATE_UNKNOWN
    jne .done
.disabled:
    mov eax, r8d
.done:
    ret
