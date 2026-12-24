; Playback statistics menu entry and result dialogs.
; The stats store/core own persistence and aggregation; this module only reads
; the 64-byte snapshot, optionally resolves the top track title, and renders a
; read-only summary or confirms the explicit clear action.

section .data
align 2
s_mi_stats_show:
    dw 0x64AD,0x653E,0x7EDF,0x8BA1,0x2026,0
s_mi_stats_clear:
    dw 0x6E05,0x9664,0x64AD,0x653E,0x7EDF,0x8BA1,0x2026,0
s_mi_check_files:
    dw 0x91CD,0x65B0,0x68C0,0x67E5,0x6587,0x4EF6,0x72B6,0x6001,0
s_stats_title:
    dw 0x64AD,0x653E,0x7EDF,0x8BA1,0
s_stats_summary_fmt:
    dw 0x603B,0x64AD,0x653E,0xFF1A,0x0025,'l','u',0x0020,0x6B21,0x000A
    dw 0x6700,0x8FD1,'7',0x5929,0xFF1A,0x0025,'l','u',0x0020,0x9996,0x000A
    dw 0x6700,0x8FD1,'3','0',0x5929,0xFF1A,0x0025,'l','u',0x0020,0x9996,0x000A
    dw 0x6700,0x5E38,0x64AD,0x653E,0xFF1A,0x0025,'s',0x000A
    dw 0x64AD,0x653E,0x0020,0x0025,'l','u',0x0020,0x6B21,0xFF0C
    dw 0x7D2F,0x8BA1,0x7EA6,0x0020,0x0025,'l','u',0x0020,0x5206,0x949F,0
s_stats_unknown_track:
    dw 0xFF08,0x66F2,0x76EE,0x5DF2,0x4E0D,0x5728,0x5A92,0x4F53,0x5E93,0xFF09,0
s_stats_empty:
    dw 0x6682,0x65E0,0x64AD,0x653E,0x7EDF,0x8BA1,0x3002,0
s_stats_failed:
    dw 0x65E0,0x6CD5,0x8BFB,0x53D6,0x64AD,0x653E,0x7EDF,0x8BA1,0x3002,0
s_stats_clear_confirm:
    dw 0x786E,0x5B9A,0x6E05,0x9664,0x5168,0x90E8,0x64AD,0x653E,0x7EDF,0x8BA1
    dw 0xFF1F,0x6B64,0x64CD,0x4F5C,0x4E0D,0x53EF,0x64A4,0x9500,0x3002,0
s_stats_clear_playing:
    dw 0x8BF7,0x5148,0x505C,0x6B62,0x64AD,0x653E,0xFF0C,0x518D,0x6E05,0x9664
    dw 0x64AD,0x653E,0x7EDF,0x8BA1,0x3002,0
s_stats_clear_done:
    dw 0x64AD,0x653E,0x7EDF,0x8BA1,0x5DF2,0x6E05,0x9664,0x3002,0
s_stats_clear_failed:
    dw 0x6E05,0x9664,0x64AD,0x653E,0x7EDF,0x8BA1,0x5931,0x8D25
    dw 0xFF1B,0x539F,0x7EDF,0x8BA1,0x5DF2,0x4FDD,0x7559,0x3002,0
s_mi_backup_help:
    dw 0x6570,0x636E,0x5907,0x4EFD,0x4E0E,0x6062,0x590D,0x8BF4,0x660E,0x2026,0
s_mi_search:
    dw 0x641C,0x7D22,0x2026,0
s_backup_help_title:
    dw 0x6570,0x636E,0x5907,0x4EFD,0x4E0E,0x6062,0x590D,0
s_backup_help_text:
    dw 0x6570,0x636E,0x5907,0x4EFD,0x002F,0x6062,0x590D,0x662F,0x79BB,0x7EBF,0x529F,0x80FD
    dw 0xFF1A,0x8BF7,0x5148,0x5B8C,0x5168,0x9000,0x51FA,0x64AD,0x653E,0x5668,0x3002
    dw 0x6E90,0x7801,0x5305,0x63D0,0x4F9B,0x0020,'t','o','o','l','s',0x005C
    dw 'm','e','d','i','a','_','d','a','t','a','_','b','a','c','k','u','p','.','p','y'
    dw 0xFF1B,0x5177,0x4F53,0x547D,0x4EE4,0x89C1,0x0020,'R','E','A','D','M','E'
    dw 0x7684,0x201C,0x5907,0x4EFD,0x4E0E,0x6062,0x590D,0x6570,0x636E,0x201D,0x3002
    dw 0x5F53,0x524D,0x64AD,0x653E,0x5668,0x5185,0x4E0D,0x4F1A,0x76F4,0x63A5,0x6267,0x884C
    dw 0x6062,0x590D,0xFF0C,0x4EE5,0x514D,0x4E0E,0x5E94,0x7528,0x5199,0x5165,0x51B2,0x7A81,0x3002,0

section .bss
align 8
g_stats_snapshot        resb 64
g_stats_slot            resd 1
g_stats_text            resb 1024*2

section .text

; Read the current 64-byte statistics snapshot and show a non-destructive
; summary.  The top-track ID is resolved through the stable-ID runtime; if it
; no longer exists the numeric snapshot remains visible with an explicit label.
show_history_stats:
    sub rsp, 0x58
    call qword [rel g_history_stats_store_utc_hook]
    mov r8, rax
    lea rcx, [rel g_stats_snapshot]
    mov edx, HISTORY_STORE_SNAPSHOT_SIZE
    call history_stats_store_snapshot
    test eax, eax
    jz .failed
    mov rax, [rel g_stats_snapshot+8]
    test rax, rax
    jz .empty

    lea r10, [rel s_stats_unknown_track]
    mov rcx, [rel g_stats_snapshot+32]
    test rcx, rcx
    jz .title_ready
    lea rdx, [rel g_stats_slot]
    call identity_runtime_resolve_id
    test eax, eax
    jnz .title_ready
    mov eax, [rel g_stats_slot]
    cmp eax, [rel g_track_count]
    jae .title_ready
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    mov rcx, [rdx+rax]
    test rcx, rcx
    jz .title_ready
    mov r10, rcx
.title_ready:
    mov r8d, [rel g_stats_snapshot+8]
    mov r9d, [rel g_stats_snapshot+16]
    mov eax, [rel g_stats_snapshot+24]
    mov [rsp+0x20], rax
    mov [rsp+0x28], r10
    mov eax, [rel g_stats_snapshot+40]
    mov [rsp+0x30], rax
    mov rax, [rel g_stats_snapshot+48]
    xor edx, edx
    mov ecx, 60000
    div rcx
    mov [rsp+0x38], rax
    lea rcx, [rel g_stats_text]
    lea rdx, [rel s_stats_summary_fmt]
    xor eax, eax
    call [__imp_wsprintfW]
    lea rdx, [rel g_stats_text]
    jmp .show
.empty:
    lea rdx, [rel s_stats_empty]
    jmp .show
.failed:
    lea rdx, [rel s_stats_failed]
.show:
    xor ecx, ecx
    lea r8, [rel s_stats_title]
    mov r9d, 0x40
    call [__imp_MessageBoxW]
    add rsp, 0x58
    ret

; Explicit clear is only offered while playback is stopped.  The store owns
; reset-and-save semantics; a failed save reports that old disk data remains.
show_clear_history_stats:
    sub rsp, 0x28
    call playback_state_read
    test eax, eax
    jne .playing
    xor ecx, ecx
    lea rdx, [rel s_stats_clear_confirm]
    lea r8, [rel s_stats_title]
    mov r9d, 0x134
    call [__imp_MessageBoxW]
    cmp eax, 6
    jne .done
    call history_stats_store_clear
    test eax, eax
    jz .failed
    lea rdx, [rel s_stats_clear_done]
    jmp .show
.failed:
    lea rdx, [rel s_stats_clear_failed]
    jmp .show
.playing:
    lea rdx, [rel s_stats_clear_playing]
.show:
    xor ecx, ecx
    lea r8, [rel s_stats_title]
    mov r9d, 0x40
    call [__imp_MessageBoxW]
.done:
    add rsp, 0x28
    ret

; Offline backup/restore is intentionally not executed from the running app;
; this discovery entry explains the prerequisite and points to the tool/docs.
show_backup_help:
    sub rsp, 0x28
    xor ecx, ecx
    lea rdx, [rel s_backup_help_text]
    lea r8, [rel s_backup_help_title]
    mov r9d, 0x40
    call [__imp_MessageBoxW]
    add rsp, 0x28
    ret
