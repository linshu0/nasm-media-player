; ============================================================
; 原生模态对话框：音乐信息、歌词、歌单命名
; ============================================================
DIALOG_META     equ 0
DIALOG_LYRICS   equ 1
DIALOG_PROMPT   equ 2
DIALOG_EQ       equ 3

IDD_META        equ 200
IDD_LYRICS      equ 201
IDD_PROMPT      equ 202
IDD_EQ          equ 203

IDC_META_TITLE_LABEL    equ 1001
IDC_META_TITLE_EDIT     equ 1002
IDC_META_ARTIST_LABEL   equ 1003
IDC_META_ARTIST_EDIT    equ 1004
IDC_META_ALBUM_LABEL    equ 1005
IDC_META_ALBUM_EDIT     equ 1006
IDC_META_NOTE           equ 1007
IDC_LYRICS_EDIT         equ 1100
IDC_LYRICS_HINT         equ 1101
IDC_PROMPT_LABEL        equ 1200
IDC_PROMPT_EDIT         equ 1201
IDC_EQ_LOW_LABEL        equ 1300
IDC_EQ_LOW_TRACK        equ 1301
IDC_EQ_MID_LABEL        equ 1302
IDC_EQ_MID_TRACK        equ 1303
IDC_EQ_HIGH_LABEL       equ 1304
IDC_EQ_HIGH_TRACK       equ 1305
IDC_EQ_HINT             equ 1306

WM_INITDIALOG           equ 0x0110
WM_HSCROLL              equ 0x0114
WM_CTLCOLOREDIT         equ 0x0133
WM_CTLCOLORBTN          equ 0x0135
WM_CTLCOLORDLG          equ 0x0136
WM_CTLCOLORSTATIC       equ 0x0138

TBM_GETPOS              equ 0x0400
TBM_SETPOS              equ 0x0405
TBM_SETRANGE            equ 0x0406
TBM_SETTICFREQ          equ 0x0414

section .bss
g_dlg_kind          resd 1
g_dlg_track         resd 1
g_dlg_bg_brush      resq 1
g_dlg_edit_brush    resq 1
g_prompt_mode       resd 1
g_prompt_index      resd 1
g_prompt_result     resb 520
g_eq_dialog_pos     resd 3
g_eq_label_buf      resb 160

section .data
init_common_controls_ex:
    dd 8, 4
eq_track_ids:
    dd IDC_EQ_LOW_TRACK, IDC_EQ_MID_TRACK, IDC_EQ_HIGH_TRACK
eq_label_ids:
    dd IDC_EQ_LOW_LABEL, IDC_EQ_MID_LABEL, IDC_EQ_HIGH_LABEL
eq_band_names:
    dq s_eq_low, s_eq_mid, s_eq_high

section .text

dialog_create_brushes:
    sub rsp, 0x28
    mov ecx, [rel g_clr_window]
    call [__imp_CreateSolidBrush]
    mov [rel g_dlg_bg_brush], rax
    mov ecx, [rel g_clr_input]
    call [__imp_CreateSolidBrush]
    mov [rel g_dlg_edit_brush], rax
    add rsp, 0x28
    ret

dialog_destroy_brushes:
    sub rsp, 0x28
    mov rcx, [rel g_dlg_bg_brush]
    test rcx, rcx
    jz .edit
    call [__imp_DeleteObject]
    mov qword [rel g_dlg_bg_brush], 0
.edit:
    mov rcx, [rel g_dlg_edit_brush]
    test rcx, rcx
    jz .done
    call [__imp_DeleteObject]
    mov qword [rel g_dlg_edit_brush], 0
.done:
    add rsp, 0x28
    ret

dialog_common_init:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    call [__imp_SetWindowTextW]
    mov rcx, [rsp+0x20]
    mov edx, 20
    lea r8, [rel g_theme_dark]
    mov r9d, 4
    call [__imp_DwmSetWindowAttribute]
    call dialog_create_brushes
    add rsp, 0x38
    ret

dialog_proc:
    sub rsp, 0x58
    mov [rsp+0x20], rcx
    mov [rsp+0x28], r8
    cmp edx, WM_INITDIALOG
    je .init
    cmp edx, WM_COMMAND
    je .command
    cmp edx, WM_HSCROLL
    je .hscroll
    cmp edx, WM_CLOSE
    je .close
    cmp edx, WM_DESTROY
    je .destroy
    cmp edx, WM_CTLCOLORDLG
    je .ctldlg
    cmp edx, WM_CTLCOLORSTATIC
    je .ctlstatic
    cmp edx, WM_CTLCOLOREDIT
    je .ctledit
    cmp edx, WM_CTLCOLORBTN
    je .ctlbtn
    xor eax, eax
    jmp .ret
.init:
    mov eax, [rel g_dlg_kind]
    cmp eax, DIALOG_META
    jne .init_not_meta
    lea rdx, [rel s_meta_dialog_title]
    jmp .init_caption
.init_not_meta:
    cmp eax, DIALOG_EQ
    jne .init_not_eq
    lea rdx, [rel s_eq_dialog_title]
    jmp .init_caption
.init_not_eq:
    cmp eax, DIALOG_LYRICS
    jne .init_prompt_caption
    lea rdx, [rel s_lyrics_dialog_title]
    jmp .init_caption
.init_prompt_caption:
    cmp dword [rel g_prompt_mode], 0
    jne .init_rename_caption
    lea rdx, [rel s_prompt_new_playlist]
    jmp .init_caption
.init_rename_caption:
    lea rdx, [rel s_prompt_rename_playlist]
.init_caption:
    mov rcx, [rsp+0x20]
    call dialog_common_init
    mov eax, [rel g_dlg_kind]
    cmp eax, DIALOG_META
    je .init_meta
    cmp eax, DIALOG_LYRICS
    je .init_lyrics
    cmp eax, DIALOG_EQ
    je .init_eq
    ; prompt
    mov rcx, [rsp+0x20]
    mov edx, IDC_PROMPT_LABEL
    lea r8, [rel s_prompt_name_label]
    call [__imp_SetDlgItemTextW]
    mov rcx, [rsp+0x20]
    mov edx, 1
    lea r8, [rel s_dialog_save]
    call [__imp_SetDlgItemTextW]
    mov rcx, [rsp+0x20]
    mov edx, 2
    lea r8, [rel s_dialog_cancel]
    call [__imp_SetDlgItemTextW]
    cmp dword [rel g_prompt_mode], 0
    jne .init_prompt_rename
    lea rcx, [rel g_prompt_result]
    lea rdx, [rel s_playlist_name_fmt]
    mov r8d, [rel g_prompt_index]
    inc r8d
    call [__imp_wsprintfW]
    jmp .init_prompt_set
.init_prompt_rename:
    mov eax, [rel g_prompt_index]
    shl eax, 7
    lea rdx, [rel g_user_playlist_names]
    add rdx, rax
    lea rcx, [rel g_prompt_result]
    call [__imp_lstrcpyW]
.init_prompt_set:
    mov rcx, [rsp+0x20]
    mov edx, IDC_PROMPT_EDIT
    lea r8, [rel g_prompt_result]
    call [__imp_SetDlgItemTextW]
    mov dword [rsp+0x50], IDC_PROMPT_EDIT
    jmp .init_focus
.init_meta:
    mov rcx, [rsp+0x20]
    mov edx, IDC_META_TITLE_LABEL
    lea r8, [rel s_meta_label_title]
    call [__imp_SetDlgItemTextW]
    mov rcx, [rsp+0x20]
    mov edx, IDC_META_ARTIST_LABEL
    lea r8, [rel s_meta_label_artist]
    call [__imp_SetDlgItemTextW]
    mov rcx, [rsp+0x20]
    mov edx, IDC_META_ALBUM_LABEL
    lea r8, [rel s_meta_label_album]
    call [__imp_SetDlgItemTextW]
    mov rcx, [rsp+0x20]
    mov edx, IDC_META_NOTE
    lea r8, [rel s_meta_note]
    call [__imp_SetDlgItemTextW]
    mov rcx, [rsp+0x20]
    mov edx, 1
    lea r8, [rel s_dialog_save]
    call [__imp_SetDlgItemTextW]
    mov rcx, [rsp+0x20]
    mov edx, 2
    lea r8, [rel s_dialog_cancel]
    call [__imp_SetDlgItemTextW]
    mov eax, [rel g_dlg_track]
    imul eax, eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    add rdx, rax
    mov [rsp+0x30], rdx
    mov rcx, [rsp+0x20]
    mov edx, IDC_META_TITLE_EDIT
    mov r8, [rsp+0x30]
    mov r8, [r8]
    call [__imp_SetDlgItemTextW]
    mov rcx, [rsp+0x20]
    mov edx, IDC_META_ARTIST_EDIT
    mov r8, [rsp+0x30]
    mov r8, [r8+8]
    call [__imp_SetDlgItemTextW]
    mov rcx, [rsp+0x20]
    mov edx, IDC_META_ALBUM_EDIT
    mov r8, [rsp+0x30]
    mov r8, [r8+16]
    call [__imp_SetDlgItemTextW]
    mov dword [rsp+0x50], IDC_META_TITLE_EDIT
    jmp .init_focus
.init_lyrics:
    mov rcx, [rsp+0x20]
    mov edx, IDC_LYRICS_HINT
    lea r8, [rel s_lyrics_hint]
    call [__imp_SetDlgItemTextW]
    mov rcx, [rsp+0x20]
    mov edx, 1
    lea r8, [rel s_dialog_save]
    call [__imp_SetDlgItemTextW]
    mov rcx, [rsp+0x20]
    mov edx, 2
    lea r8, [rel s_dialog_cancel]
    call [__imp_SetDlgItemTextW]
    mov ecx, [rel g_dlg_track]
    call lyrics_export_builtin_to_raw
    mov ecx, [rel g_dlg_track]
    call lyrics_raw_for_index
    mov r8, rax
    mov rcx, [rsp+0x20]
    mov edx, IDC_LYRICS_EDIT
    call [__imp_SetDlgItemTextW]
    mov dword [rsp+0x50], IDC_LYRICS_EDIT
    jmp .init_focus
.init_eq:
    mov rcx, [rsp+0x20]
    mov edx, 1
    lea r8, [rel s_dialog_apply]
    call [__imp_SetDlgItemTextW]
    mov rcx, [rsp+0x20]
    mov edx, 2
    lea r8, [rel s_dialog_cancel]
    call [__imp_SetDlgItemTextW]
    mov rcx, [rsp+0x20]
    mov edx, IDC_EQ_HINT
    lea r8, [rel s_eq_hint]
    call [__imp_SetDlgItemTextW]
    mov rcx, [rsp+0x20]
    call eq_dialog_init
    mov dword [rsp+0x50], IDC_EQ_LOW_TRACK
.init_focus:
    mov rcx, [rsp+0x20]
    mov edx, [rsp+0x50]
    call [__imp_GetDlgItem]
    mov rcx, rax
    call [__imp_SetFocus]
    mov eax, 1
    jmp .ret
.command:
    movzx eax, word [rsp+0x28]
    cmp eax, 1
    je .command_ok
    cmp eax, 2
    je .command_cancel
    xor eax, eax
    jmp .ret
.command_ok:
    mov eax, [rel g_dlg_kind]
    cmp eax, DIALOG_META
    je .collect_meta
    cmp eax, DIALOG_LYRICS
    je .collect_lyrics
    cmp eax, DIALOG_EQ
    je .collect_eq
    mov rcx, [rsp+0x20]
    mov edx, IDC_PROMPT_EDIT
    lea r8, [rel g_prompt_result]
    mov r9d, 260
    call [__imp_GetDlgItemTextW]
    jmp .end_ok
.collect_meta:
    mov ecx, [rel g_dlg_track]
    call metadata_record_for_index
    mov [rsp+0x30], rax
    mov rcx, [rsp+0x20]
    mov edx, IDC_META_TITLE_EDIT
    mov r8, [rsp+0x30]
    add r8, META_OFF_TITLE
    mov r9d, META_FIELD_CHARS
    call [__imp_GetDlgItemTextW]
    mov rcx, [rsp+0x20]
    mov edx, IDC_META_ARTIST_EDIT
    mov r8, [rsp+0x30]
    add r8, META_OFF_ARTIST
    mov r9d, META_FIELD_CHARS
    call [__imp_GetDlgItemTextW]
    mov rcx, [rsp+0x20]
    mov edx, IDC_META_ALBUM_EDIT
    mov r8, [rsp+0x30]
    add r8, META_OFF_ALBUM
    mov r9d, META_FIELD_CHARS
    call [__imp_GetDlgItemTextW]
    jmp .end_ok
.collect_lyrics:
    mov ecx, [rel g_dlg_track]
    call lyrics_raw_for_index
    mov r8, rax
    mov rcx, [rsp+0x20]
    mov edx, IDC_LYRICS_EDIT
    mov r9d, 2048
    call [__imp_GetDlgItemTextW]
    jmp .end_ok
.collect_eq:
    mov rcx, [rsp+0x20]
    call eq_dialog_apply
    jmp .end_ok
.end_ok:
    mov rcx, [rsp+0x20]
    mov edx, 1
    call [__imp_EndDialog]
    mov eax, 1
    jmp .ret
.command_cancel:
    mov rcx, [rsp+0x20]
    xor edx, edx
    call [__imp_EndDialog]
    mov eax, 1
    jmp .ret
.hscroll:
    cmp dword [rel g_dlg_kind], DIALOG_EQ
    jne .hscroll_done
    mov rcx, [rsp+0x20]
    call eq_dialog_update_labels
.hscroll_done:
    xor eax, eax
    jmp .ret
.close:
    mov rcx, [rsp+0x20]
    xor edx, edx
    call [__imp_EndDialog]
    xor eax, eax
    jmp .ret
.destroy:
    call dialog_destroy_brushes
    xor eax, eax
    jmp .ret
.ctldlg:
    mov rcx, [rsp+0x28]
    mov edx, [rel g_clr_window]
    call [__imp_SetBkColor]
    mov rax, [rel g_dlg_bg_brush]
    jmp .ret
.ctlstatic:
    mov rcx, [rsp+0x28]
    mov edx, [rel g_clr_text2]
    call [__imp_SetTextColor]
    mov rcx, [rsp+0x28]
    mov edx, TRANSPARENT
    call [__imp_SetBkMode]
    mov rax, [rel g_dlg_bg_brush]
    jmp .ret
.ctledit:
    mov rcx, [rsp+0x28]
    mov edx, [rel g_clr_text]
    call [__imp_SetTextColor]
    mov rcx, [rsp+0x28]
    mov edx, [rel g_clr_input]
    call [__imp_SetBkColor]
    mov rax, [rel g_dlg_edit_brush]
    jmp .ret
.ctlbtn:
    mov rcx, [rsp+0x28]
    mov edx, [rel g_clr_text2]
    call [__imp_SetTextColor]
    mov rcx, [rsp+0x28]
    mov edx, [rel g_clr_window]
    call [__imp_SetBkColor]
    mov rax, [rel g_dlg_bg_brush]
.ret:
    add rsp, 0x58
    ret

; 用当前预设或自定义频段初始化三段滑块
eq_dialog_init:
    sub rsp, 0x58
    mov [rsp+0x30], rcx
    lea rcx, [rel g_eq_dialog_pos]
    call eq_edit_positions
    mov dword [rsp+0x38], 0
.loop:
    mov eax, [rsp+0x38]
    cmp eax, 3
    jge .done
    lea rdx, [rel eq_track_ids]
    mov eax, [rdx+rax*4]
    mov [rsp+0x3C], eax
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x3C]
    mov r8d, TBM_SETRANGE
    mov r9d, 1
    mov qword [rsp+0x20], 0x00F00000
    call [__imp_SendDlgItemMessageW]
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x3C]
    mov r8d, TBM_SETTICFREQ
    mov r9d, 60
    mov qword [rsp+0x20], 0
    call [__imp_SendDlgItemMessageW]
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x3C]
    mov r8d, TBM_SETPOS
    mov r9d, 1
    mov eax, [rsp+0x38]
    lea r10, [rel g_eq_dialog_pos]
    mov eax, [r10+rax*4]
    mov [rsp+0x20], rax
    call [__imp_SendDlgItemMessageW]
    inc dword [rsp+0x38]
    jmp .loop
.done:
    mov rcx, [rsp+0x30]
    call eq_dialog_update_labels
    add rsp, 0x58
    ret

; 根据三个 slider 的当前位置刷新 dB 标签
eq_dialog_update_labels:
    sub rsp, 0x58
    mov [rsp+0x30], rcx
    mov dword [rsp+0x38], 0
.loop:
    cmp dword [rsp+0x38], 3
    jge .done
    lea rdx, [rel eq_track_ids]
    mov eax, [rsp+0x38]
    mov eax, [rdx+rax*4]
    mov [rsp+0x3C], eax
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x3C]
    mov r8d, TBM_GETPOS
    xor r9d, r9d
    xor eax, eax
    mov [rsp+0x20], rax
    call [__imp_SendDlgItemMessageW]
    sub eax, 120
    test eax, eax
    jns .positive
    neg eax
    lea rdx, [rel s_eq_minus]
    jmp .sign_ready
.positive:
    lea rdx, [rel s_eq_plus]
.sign_ready:
    mov [rsp+0x50], rdx
    xor edx, edx
    mov ecx, 10
    div ecx
    mov [rsp+0x44], eax
    mov [rsp+0x48], edx
    lea rdx, [rel eq_label_ids]
    mov eax, [rsp+0x38]
    mov eax, [rdx+rax*4]
    mov [rsp+0x40], eax
    lea rdx, [rel eq_band_names]
    mov eax, [rsp+0x38]
    mov r8, [rdx+rax*8]
    lea rcx, [rel g_eq_label_buf]
    lea rdx, [rel s_eq_value_fmt]
    mov r9, [rsp+0x50]
    mov eax, [rsp+0x44]
    mov [rsp+0x20], rax
    mov eax, [rsp+0x48]
    mov [rsp+0x28], rax
    call [__imp_wsprintfW]
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x40]
    lea r8, [rel g_eq_label_buf]
    call [__imp_SetDlgItemTextW]
    inc dword [rsp+0x38]
    jmp .loop
.done:
    add rsp, 0x58
    ret

; 读取滑块位置并设为自定义预设
eq_dialog_apply:
    sub rsp, 0x48
    mov [rsp+0x30], rcx
    mov dword [rsp+0x38], 0
.loop:
    cmp dword [rsp+0x38], 3
    jge .done
    lea rdx, [rel eq_track_ids]
    mov eax, [rsp+0x38]
    mov eax, [rdx+rax*4]
    mov [rsp+0x3C], eax
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x3C]
    mov r8d, TBM_GETPOS
    xor r9d, r9d
    xor eax, eax
    mov [rsp+0x20], rax
    call [__imp_SendDlgItemMessageW]
    lea rdx, [rel g_eq_custom_pos]
    mov ecx, [rsp+0x38]
    mov [rdx+rcx*4], eax
    inc dword [rsp+0x38]
    jmp .loop
.done:
    mov dword [rel g_eq_preset], 5
    call effects_apply
    call settings_save
    add rsp, 0x48
    ret

dialog_edit_eq:
    sub rsp, 0x38
    mov dword [rel g_dlg_kind], DIALOG_EQ
    mov rcx, [rel g_hInst]
    mov edx, IDD_EQ
    mov r8, [rel g_hwnd]
    lea r9, [rel dialog_proc]
    mov qword [rsp+0x20], 0
    call [__imp_DialogBoxParamW]
    add rsp, 0x38
    ret

; ecx = 曲目索引
dialog_edit_metadata:
    sub rsp, 0x38
    mov dword [rel g_dlg_kind], DIALOG_META
    mov [rel g_dlg_track], ecx
    mov rcx, [rel g_hInst]
    mov edx, IDD_META
    mov r8, [rel g_hwnd]
    lea r9, [rel dialog_proc]
    mov qword [rsp+0x20], 0
    call [__imp_DialogBoxParamW]
    test eax, eax
    jz .done
    call metadata_save
    call metadata_apply
    call search_refresh
.done:
    add rsp, 0x38
    ret

; ecx = 曲目索引
dialog_edit_lyrics:
    sub rsp, 0x38
    mov dword [rel g_dlg_kind], DIALOG_LYRICS
    mov [rel g_dlg_track], ecx
    mov rcx, [rel g_hInst]
    mov edx, IDD_LYRICS
    mov r8, [rel g_hwnd]
    lea r9, [rel dialog_proc]
    mov qword [rsp+0x20], 0
    call [__imp_DialogBoxParamW]
    test eax, eax
    jz .done
    call lyrics_save
    call lyrics_mark_dirty
    call invalidate_window
.done:
    add rsp, 0x38
    ret

; ecx = 0 新建/1 重命名，edx = 歌单索引；返回值 eax
dialog_prompt_playlist_name:
    sub rsp, 0x38
    mov dword [rel g_dlg_kind], DIALOG_PROMPT
    mov [rel g_prompt_mode], ecx
    mov [rel g_prompt_index], edx
    mov rcx, [rel g_hInst]
    mov edx, IDD_PROMPT
    mov r8, [rel g_hwnd]
    lea r9, [rel dialog_proc]
    mov qword [rsp+0x20], 0
    call [__imp_DialogBoxParamW]
    add rsp, 0x38
    ret
