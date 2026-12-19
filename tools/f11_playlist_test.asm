; F-11 stage-6 isolated playlist reference fixture.
; All paths come from argv[1] under build\verify; no library/window operation runs.
bits 64
default rel

%include "playlist_identity_constants.inc"
%include "track_identity_constants.inc"

PLAYLIST_COVER_BYTES equ 520
MEDIA_PATH_CAPACITY_CHARS equ 520

extern identity_runtime_init, identity_runtime_tidy, identity_runtime_assign
extern identity_runtime_prepare_clear, identity_runtime_clear_slots
extern playlists_load, playlists_save, playlists_drop_removed_tracks
extern g_path_buf, g_track_count
extern g_user_playlist_count, g_user_playlist_counts, g_user_playlist_tracks
extern g_user_playlist_names, g_user_playlist_covers
extern g_playlist_identity_load_status, g_playlist_identity_save_status
extern g_playlist_identity_save_blocked, g_playlist_identity_dirty
extern __imp_GetCommandLineW, __imp_CommandLineToArgvW
extern __imp_RemoveDirectoryW, __imp_ExitProcess

section .bss
alignb 8
fail_count      resd 1
first_fail      resd 1
expected_status resd 1
argv_ptr        resq 1
work_path       resb MEDIA_PATH_CAPACITY_CHARS*2
identity_path   resb TRACK_IDENTITY_PATH_CHARS*2
temp_path       resb MEDIA_PATH_CAPACITY_CHARS*2

section .data
s_identity_file:
    dw 't','r','a','c','k','_','i','d','s','_','v','1','.','d','a','t',0
s_side_tmp:
    dw 'p','l','a','y','l','i','s','t','_','i','d','s','_','v','1','.','d','a','t','.','t','m','p',0
path_a: dw 'C',':','\','M','u','s','i','c','\','A','.','m','p','3',0
path_b: dw 'C',':','\','M','u','s','i','c','\','B','.','f','l','a','c',0
path_c: dw 'C',':','\','M','u','s','i','c','\','C','.','w','a','v',0
path_d: dw 'C',':','\','M','u','s','i','c','\','D','.','o','g','g',0
name_p0:  dw 'P','0',' ',0x6B4C,0x5355,0
name_p1:  dw 'P','1',' ',0x6B4C,0x5355,0
name_zz:  dw 'Z','Z',0
cover_old: dw 'c','o','v','e','r','_','o','l','d',0
cover_xx:  dw 'c','o','v','e','r','_','x','x',0

%assign check_site 0
%macro EXPECT_EAX 1
    %assign check_site check_site + 1
    cmp eax, %1
    je %%ok
    inc dword [rel fail_count]
    cmp dword [rel first_fail], 0
    jne %%ok
    mov dword [rel first_fail], check_site
%%ok:
%endmacro

%macro EXPECT_DWORD 2
    %assign check_site check_site + 1
    cmp dword [rel %1], %2
    je %%ok
    inc dword [rel fail_count]
    cmp dword [rel first_fail], 0
    jne %%ok
    mov dword [rel first_fail], check_site
%%ok:
%endmacro

%macro ASSIGN_SLOT 2
    mov ecx, %1
    lea rdx, [rel %2]
    call identity_runtime_assign
    cmp eax, TRACK_IDENTITY_NO_MATCH
    jb %%ok
    inc dword [rel fail_count]
    cmp dword [rel first_fail], 0
    jne %%ok
    mov dword [rel first_fail], check_site
%%ok:
%endmacro

section .text
global f11_playlist_test_entry

copy_wide:
.loop:
    mov ax, [rdx]
    mov [rcx], ax
    add rdx, 2
    add rcx, 2
    test ax, ax
    jnz .loop
    ret

append_wide:
.seek:
    cmp word [rcx], 0
    je .copy
    add rcx, 2
    jmp .seek
.copy:
    mov ax, [rdx]
    mov [rcx], ax
    add rdx, 2
    add rcx, 2
    test ax, ax
    jnz .copy
    ret

wide_equal:
.loop:
    mov ax, [rcx]
    cmp ax, [rdx]
    jne .no
    test ax, ax
    jz .yes
    add rcx, 2
    add rdx, 2
    jmp .loop
.yes:
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

build_identity_path:
    lea rcx, [rel identity_path]
    lea rdx, [rel g_path_buf]
    call copy_wide
    lea rcx, [rel identity_path]
.scan:
    cmp word [rcx], 0
    je .slash
    add rcx, 2
    jmp .scan
.slash:
    mov word [rcx], '\'
    mov word [rcx+2], 0
    lea rcx, [rel identity_path]
    lea rdx, [rel s_identity_file]
    jmp append_wide

build_temp_path:
    lea rcx, [rel temp_path]
    lea rdx, [rel work_path]
    call copy_wide
    lea rcx, [rel temp_path]
.scan:
    cmp word [rcx], 0
    je .slash
    add rcx, 2
    jmp .scan
.slash:
    mov word [rcx], '\'
    mov word [rcx+2], 0
    lea rcx, [rel temp_path]
    lea rdx, [rel s_side_tmp]
    jmp append_wide

parse_number:
    xor eax, eax
.loop:
    movzx ecx, word [rdx]
    sub ecx, '0'
    cmp ecx, 9
    ja .done
    imul eax, eax, 10
    add eax, ecx
    add rdx, 2
    jmp .loop
.done:
    ret

init_identity:
    sub rsp, 0x28
    call build_identity_path
    lea rcx, [rel identity_path]
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_OK
    add rsp, 0x28
    ret

restore_work_path:
    lea rcx, [rel g_path_buf]
    lea rdx, [rel work_path]
    jmp copy_wide

map_canonical:
    sub rsp, 0x28
    mov dword [rel g_track_count], 4
    ASSIGN_SLOT 0, path_a
    ASSIGN_SLOT 1, path_b
    ASSIGN_SLOT 2, path_c
    ASSIGN_SLOT 3, path_d
    call restore_work_path
    add rsp, 0x28
    ret

map_shuffled:
    sub rsp, 0x28
    mov dword [rel g_track_count], 4
    ASSIGN_SLOT 0, path_d
    ASSIGN_SLOT 1, path_c
    ASSIGN_SLOT 2, path_a
    ASSIGN_SLOT 3, path_b
    call restore_work_path
    add rsp, 0x28
    ret

map_legacy16:
    sub rsp, 0x28
    mov dword [rel g_track_count], 16
    ASSIGN_SLOT 0, path_a
    ASSIGN_SLOT 1, path_b
    ASSIGN_SLOT 2, path_c
    ASSIGN_SLOT 3, path_d
    call restore_work_path
    add rsp, 0x28
    ret

set_base_lists:
    sub rsp, 0x28
    mov dword [rel g_user_playlist_count], 2
    mov dword [rel g_user_playlist_counts], 3
    mov dword [rel g_user_playlist_counts+4], 2
    mov dword [rel g_user_playlist_tracks], 0
    mov dword [rel g_user_playlist_tracks+4], 1
    mov dword [rel g_user_playlist_tracks+8], 2
    mov dword [rel g_user_playlist_tracks+256], 1
    mov dword [rel g_user_playlist_tracks+260], 3
    lea rcx, [rel g_user_playlist_names]
    lea rdx, [rel name_p0]
    call copy_wide
    lea rcx, [rel g_user_playlist_names+128]
    lea rdx, [rel name_p1]
    call copy_wide
    lea rcx, [rel g_user_playlist_covers]
    lea rdx, [rel cover_old]
    call copy_wide
    lea rcx, [rel g_user_playlist_covers+PLAYLIST_COVER_BYTES]
    lea rdx, [rel cover_old]
    call copy_wide
    add rsp, 0x28
    ret

check_base_names_covers:
    lea rcx, [rel g_user_playlist_names]
    lea rdx, [rel name_p0]
    call wide_equal
    EXPECT_EAX 1
    lea rcx, [rel g_user_playlist_covers]
    lea rdx, [rel cover_old]
    call wide_equal
    EXPECT_EAX 1
    ret

action_base:
    sub rsp, 0x28
    call map_canonical
    call set_base_lists
    call playlists_save
    EXPECT_EAX 1
    EXPECT_DWORD g_playlist_identity_save_status, PLAYLIST_IDS_SAVE_SAVED
    EXPECT_DWORD g_playlist_identity_dirty, 0
    add rsp, 0x28
    ret

load_base_applied:
    sub rsp, 0x28
    call map_canonical
    call playlists_load
    EXPECT_DWORD g_playlist_identity_load_status, PLAYLIST_IDS_LOAD_APPLIED
    EXPECT_DWORD g_user_playlist_count, 2
    EXPECT_DWORD g_user_playlist_counts, 3
    EXPECT_DWORD g_user_playlist_counts+4, 2
    EXPECT_DWORD g_user_playlist_tracks, 0
    EXPECT_DWORD g_user_playlist_tracks+4, 1
    EXPECT_DWORD g_user_playlist_tracks+8, 2
    EXPECT_DWORD g_user_playlist_tracks+256, 1
    EXPECT_DWORD g_user_playlist_tracks+260, 3
    add rsp, 0x28
    ret

check_fallback_base:
    sub rsp, 0x28
    call map_shuffled
    call playlists_load
    mov eax, [rel g_playlist_identity_load_status]
    EXPECT_EAX [rel expected_status]
    EXPECT_DWORD g_user_playlist_count, 2
    EXPECT_DWORD g_user_playlist_counts, 3
    EXPECT_DWORD g_user_playlist_counts+4, 2
    EXPECT_DWORD g_user_playlist_tracks, 0
    EXPECT_DWORD g_user_playlist_tracks+4, 1
    EXPECT_DWORD g_user_playlist_tracks+8, 2
    EXPECT_DWORD g_user_playlist_tracks+256, 1
    EXPECT_DWORD g_user_playlist_tracks+260, 3
    add rsp, 0x28
    ret

action_load_reorder:
    sub rsp, 0x28
    call map_shuffled
    call playlists_load
    EXPECT_DWORD g_playlist_identity_load_status, PLAYLIST_IDS_LOAD_APPLIED
    EXPECT_DWORD g_user_playlist_count, 2
    EXPECT_DWORD g_user_playlist_counts, 3
    EXPECT_DWORD g_user_playlist_counts+4, 2
    EXPECT_DWORD g_user_playlist_tracks, 2
    EXPECT_DWORD g_user_playlist_tracks+4, 3
    EXPECT_DWORD g_user_playlist_tracks+8, 1
    EXPECT_DWORD g_user_playlist_tracks+256, 3
    EXPECT_DWORD g_user_playlist_tracks+260, 0
    call check_base_names_covers
    add rsp, 0x28
    ret

action_legacy_absent:
    sub rsp, 0x28
    call map_shuffled
    call playlists_load
    EXPECT_DWORD g_playlist_identity_load_status, PLAYLIST_IDS_LOAD_ABSENT
    EXPECT_DWORD g_user_playlist_counts, 3
    EXPECT_DWORD g_user_playlist_counts+4, 2
    EXPECT_DWORD g_user_playlist_tracks, 0
    EXPECT_DWORD g_user_playlist_tracks+4, 1
    EXPECT_DWORD g_user_playlist_tracks+8, 2
    EXPECT_DWORD g_user_playlist_tracks+256, 1
    EXPECT_DWORD g_user_playlist_tracks+260, 3
    add rsp, 0x28
    ret

action_legacy_v1:
    sub rsp, 0x28
    call map_legacy16
    call playlists_load
    EXPECT_DWORD g_playlist_identity_load_status, PLAYLIST_IDS_LOAD_ABSENT
    EXPECT_DWORD g_user_playlist_count, 1
    EXPECT_DWORD g_user_playlist_counts, 3
    EXPECT_DWORD g_user_playlist_tracks, 0
    EXPECT_DWORD g_user_playlist_tracks+4, 2
    EXPECT_DWORD g_user_playlist_tracks+8, 1
    lea rcx, [rel g_user_playlist_names]
    lea rdx, [rel name_p0]
    call wide_equal
    EXPECT_EAX 1
    add rsp, 0x28
    ret

action_legacy_v2:
    sub rsp, 0x28
    call map_legacy16
    call playlists_load
    EXPECT_DWORD g_playlist_identity_load_status, PLAYLIST_IDS_LOAD_ABSENT
    EXPECT_DWORD g_user_playlist_count, 1
    EXPECT_DWORD g_user_playlist_counts, 2
    EXPECT_DWORD g_user_playlist_tracks, 0
    EXPECT_DWORD g_user_playlist_tracks+4, 2
    lea rcx, [rel g_user_playlist_names]
    lea rdx, [rel name_p0]
    call wide_equal
    EXPECT_EAX 1
    lea rcx, [rel g_user_playlist_covers]
    lea rdx, [rel cover_old]
    call wide_equal
    EXPECT_EAX 1
    add rsp, 0x28
    ret

action_duplicate_save:
    sub rsp, 0x28
    call map_canonical
    call set_base_lists
    mov dword [rel g_user_playlist_counts], 2
    mov dword [rel g_user_playlist_tracks+4], 0
    call playlists_save
    EXPECT_EAX 1
    EXPECT_DWORD g_playlist_identity_save_status, PLAYLIST_IDS_SAVE_NO_ID
    EXPECT_DWORD g_playlist_identity_dirty, 0
    add rsp, 0x28
    ret

action_duplicate_reload:
    sub rsp, 0x28
    call map_shuffled
    call playlists_load
    EXPECT_DWORD g_playlist_identity_load_status, PLAYLIST_IDS_LOAD_NO_ID
    EXPECT_DWORD g_user_playlist_counts, 2
    EXPECT_DWORD g_user_playlist_tracks, 0
    EXPECT_DWORD g_user_playlist_tracks+4, 0
    EXPECT_DWORD g_user_playlist_counts+4, 2
    EXPECT_DWORD g_user_playlist_tracks+256, 1
    EXPECT_DWORD g_user_playlist_tracks+260, 3
    add rsp, 0x28
    ret

mutate_zero_for_failure:
    mov dword [rel g_user_playlist_counts], 1
    ret

action_fail_leave:
    sub rsp, 0x28
    call load_base_applied
    call mutate_zero_for_failure
    call playlists_save
    EXPECT_EAX 0
    EXPECT_DWORD g_playlist_identity_save_status, PLAYLIST_IDS_SAVE_IO
    EXPECT_DWORD g_playlist_identity_dirty, 1
    EXPECT_DWORD g_user_playlist_counts, 1
    EXPECT_DWORD g_user_playlist_counts+4, 2
    EXPECT_DWORD g_user_playlist_tracks, 0
    EXPECT_DWORD g_user_playlist_tracks+256, 1
    add rsp, 0x28
    ret

action_fail_retry:
    sub rsp, 0x28
    call action_fail_leave
    call build_temp_path
    lea rcx, [rel temp_path]
    call [__imp_RemoveDirectoryW]
    EXPECT_EAX 1
    call playlists_save
    EXPECT_EAX 1
    EXPECT_DWORD g_playlist_identity_save_status, PLAYLIST_IDS_SAVE_SAVED
    EXPECT_DWORD g_playlist_identity_dirty, 0
    EXPECT_DWORD g_user_playlist_counts, 1
    EXPECT_DWORD g_user_playlist_tracks+256, 1
    add rsp, 0x28
    ret

action_failed_reload:
    sub rsp, 0x28
    call map_shuffled
    call playlists_load
    EXPECT_DWORD g_playlist_identity_load_status, PLAYLIST_IDS_LOAD_DIGEST_MISMATCH
    EXPECT_DWORD g_user_playlist_count, 2
    EXPECT_DWORD g_user_playlist_counts, 1
    EXPECT_DWORD g_user_playlist_tracks, 0
    EXPECT_DWORD g_user_playlist_counts+4, 2
    EXPECT_DWORD g_user_playlist_tracks+256, 1
    EXPECT_DWORD g_user_playlist_tracks+260, 3
    add rsp, 0x28
    ret

clear_identity_only:
    sub rsp, 0x28
    call load_base_applied
    call identity_runtime_prepare_clear
    EXPECT_EAX 0
    call identity_runtime_clear_slots
    mov dword [rel g_track_count], 0
    add rsp, 0x28
    ret

action_clear_drop:
    sub rsp, 0x28
    call clear_identity_only
    call playlists_drop_removed_tracks
    EXPECT_EAX 1
    EXPECT_DWORD g_playlist_identity_save_status, PLAYLIST_IDS_SAVE_SAVED
    EXPECT_DWORD g_playlist_identity_dirty, 0
    EXPECT_DWORD g_user_playlist_counts, 0
    EXPECT_DWORD g_user_playlist_counts+4, 0
    add rsp, 0x28
    ret

action_rename_cover:
    sub rsp, 0x28
    call load_base_applied
    lea rcx, [rel g_user_playlist_names]
    lea rdx, [rel name_zz]
    call copy_wide
    lea rcx, [rel g_user_playlist_covers]
    lea rdx, [rel cover_xx]
    call copy_wide
    call playlists_save
    EXPECT_EAX 1
    EXPECT_DWORD g_playlist_identity_save_status, PLAYLIST_IDS_SAVE_SAVED
    add rsp, 0x28
    ret

action_check_rename:
    sub rsp, 0x28
    call map_shuffled
    call playlists_load
    EXPECT_DWORD g_playlist_identity_load_status, PLAYLIST_IDS_LOAD_APPLIED
    EXPECT_DWORD g_user_playlist_counts, 3
    EXPECT_DWORD g_user_playlist_counts+4, 2
    EXPECT_DWORD g_user_playlist_tracks, 2
    EXPECT_DWORD g_user_playlist_tracks+4, 3
    EXPECT_DWORD g_user_playlist_tracks+8, 1
    EXPECT_DWORD g_user_playlist_tracks+256, 3
    EXPECT_DWORD g_user_playlist_tracks+260, 0
    lea rcx, [rel g_user_playlist_names]
    lea rdx, [rel name_zz]
    call wide_equal
    EXPECT_EAX 1
    lea rcx, [rel g_user_playlist_covers]
    lea rdx, [rel cover_xx]
    call wide_equal
    EXPECT_EAX 1
    add rsp, 0x28
    ret

action_add:
    sub rsp, 0x28
    call load_base_applied
    mov dword [rel g_user_playlist_counts], 4
    mov dword [rel g_user_playlist_tracks+12], 3
    call playlists_save
    EXPECT_EAX 1
    EXPECT_DWORD g_playlist_identity_save_status, PLAYLIST_IDS_SAVE_SAVED
    add rsp, 0x28
    ret

action_check_add:
    sub rsp, 0x28
    call map_shuffled
    call playlists_load
    EXPECT_DWORD g_playlist_identity_load_status, PLAYLIST_IDS_LOAD_APPLIED
    EXPECT_DWORD g_user_playlist_counts, 4
    EXPECT_DWORD g_user_playlist_tracks, 2
    EXPECT_DWORD g_user_playlist_tracks+4, 3
    EXPECT_DWORD g_user_playlist_tracks+8, 1
    EXPECT_DWORD g_user_playlist_tracks+12, 0
    add rsp, 0x28
    ret

action_remove:
    sub rsp, 0x28
    call load_base_applied
    mov dword [rel g_user_playlist_counts], 2
    call playlists_save
    EXPECT_EAX 1
    EXPECT_DWORD g_playlist_identity_save_status, PLAYLIST_IDS_SAVE_SAVED
    add rsp, 0x28
    ret

action_check_remove:
    sub rsp, 0x28
    call map_shuffled
    call playlists_load
    EXPECT_DWORD g_playlist_identity_load_status, PLAYLIST_IDS_LOAD_APPLIED
    EXPECT_DWORD g_user_playlist_counts, 2
    EXPECT_DWORD g_user_playlist_tracks, 2
    EXPECT_DWORD g_user_playlist_tracks+4, 3
    EXPECT_DWORD g_user_playlist_tracks+256, 3
    EXPECT_DWORD g_user_playlist_tracks+260, 0
    add rsp, 0x28
    ret

action_delete_playlist:
    sub rsp, 0x28
    call load_base_applied
    lea rcx, [rel g_user_playlist_names]
    lea rdx, [rel name_p1]
    call copy_wide
    lea rcx, [rel g_user_playlist_covers]
    lea rdx, [rel cover_old]
    call copy_wide
    mov dword [rel g_user_playlist_count], 1
    mov dword [rel g_user_playlist_counts], 2
    mov dword [rel g_user_playlist_tracks], 1
    mov dword [rel g_user_playlist_tracks+4], 3
    call playlists_save
    EXPECT_EAX 1
    EXPECT_DWORD g_playlist_identity_save_status, PLAYLIST_IDS_SAVE_SAVED
    add rsp, 0x28
    ret

action_check_delete:
    sub rsp, 0x28
    call map_shuffled
    call playlists_load
    EXPECT_DWORD g_playlist_identity_load_status, PLAYLIST_IDS_LOAD_APPLIED
    EXPECT_DWORD g_user_playlist_count, 1
    EXPECT_DWORD g_user_playlist_counts, 2
    EXPECT_DWORD g_user_playlist_tracks, 3
    EXPECT_DWORD g_user_playlist_tracks+4, 0
    add rsp, 0x28
    ret

action_blocked_save:
    sub rsp, 0x28
    call map_shuffled
    call playlists_load
    mov eax, [rel g_playlist_identity_load_status]
    EXPECT_EAX [rel expected_status]
    EXPECT_DWORD g_playlist_identity_save_blocked, 1
    mov dword [rel g_user_playlist_counts], 1
    call playlists_save
    EXPECT_EAX 0
    EXPECT_DWORD g_playlist_identity_save_status, PLAYLIST_IDS_SAVE_BLOCKED
    EXPECT_DWORD g_playlist_identity_dirty, 1
    EXPECT_DWORD g_user_playlist_counts, 1
    add rsp, 0x28
    ret

; 完整侧存中的部分 ID 因真实曲目缺失而不可解析：整单回退旧槽号原位，
; 不清零、不压缩、不按其余 ID 重排。
action_missing_track:
    sub rsp, 0x28
    mov dword [rel g_track_count], 2
    ASSIGN_SLOT 0, path_a
    ASSIGN_SLOT 1, path_d
    call restore_work_path
    call playlists_load
    EXPECT_DWORD g_playlist_identity_load_status, PLAYLIST_IDS_LOAD_UNRESOLVED
    EXPECT_DWORD g_user_playlist_counts, 3
    EXPECT_DWORD g_user_playlist_counts+4, 2
    EXPECT_DWORD g_user_playlist_tracks, 0
    EXPECT_DWORD g_user_playlist_tracks+4, 1
    EXPECT_DWORD g_user_playlist_tracks+8, 2
    EXPECT_DWORD g_user_playlist_tracks+256, 1
    EXPECT_DWORD g_user_playlist_tracks+260, 3
    add rsp, 0x28
    ret

; 清库后同路径以墓碑原 ID 复活，但空歌单成员和旧库节点不得跨代恢复。
action_revive_after_clear:
    sub rsp, 0x28
    mov dword [rel g_track_count], 1
    ASSIGN_SLOT 0, path_a
    call restore_work_path
    call playlists_load
    EXPECT_DWORD g_playlist_identity_load_status, PLAYLIST_IDS_LOAD_APPLIED
    EXPECT_DWORD g_user_playlist_count, 2
    EXPECT_DWORD g_user_playlist_counts, 0
    EXPECT_DWORD g_user_playlist_counts+4, 0
    add rsp, 0x28
    ret

; argv: program <isolated-work-dir> <action> [expected-load-status]
f11_playlist_test_entry:
    sub rsp, 0x48
    mov dword [rel fail_count], 0
    mov dword [rel first_fail], 0
    mov dword [rel expected_status], 0
    call [__imp_GetCommandLineW]
    mov rcx, rax
    lea rdx, [rsp+0x20]
    call [__imp_CommandLineToArgvW]
    test rax, rax
    jz .early_fail
    mov [rel argv_ptr], rax
    cmp dword [rsp+0x20], 3
    jl .early_fail
    mov rax, [rel argv_ptr]
    mov rdx, [rax+8]
    lea rcx, [rel g_path_buf]
    call copy_wide
    lea rcx, [rel work_path]
    lea rdx, [rel g_path_buf]
    call copy_wide
    mov rax, [rel argv_ptr]
    mov rdx, [rax+16]
    call parse_number
    mov [rsp+0x38], eax
    mov rax, [rel argv_ptr]
    cmp dword [rsp+0x20], 4
    jl .args_ok
    mov rdx, [rax+24]
    call parse_number
    mov [rel expected_status], eax
.args_ok:
    call init_identity
    call restore_work_path
    mov eax, [rsp+0x38]
    cmp eax, 1
    je .base
    cmp eax, 2
    je .reorder
    cmp eax, 3
    je .fallback
    cmp eax, 4
    je .failed_reload
    cmp eax, 5
    je .legacy
    cmp eax, 6
    je .v1
    cmp eax, 7
    je .v2
    cmp eax, 8
    je .duplicate_save
    cmp eax, 9
    je .duplicate_reload
    cmp eax, 10
    je .fail_leave
    cmp eax, 11
    je .fail_retry
    cmp eax, 12
    je .clear_only
    cmp eax, 13
    je .clear_drop
    cmp eax, 14
    je .rename_cover
    cmp eax, 15
    je .check_rename
    cmp eax, 16
    je .add
    cmp eax, 17
    je .check_add
    cmp eax, 18
    je .remove
    cmp eax, 19
    je .check_remove
    cmp eax, 20
    je .delete_playlist
    cmp eax, 21
    je .check_delete
    cmp eax, 22
    je .blocked
    cmp eax, 23
    je .missing_track
    cmp eax, 24
    je .revive_after_clear
    jmp .finish
.base:
    call action_base
    jmp .finish
.reorder:
    call action_load_reorder
    jmp .finish
.fallback:
    call check_fallback_base
    jmp .finish
.failed_reload:
    call action_failed_reload
    jmp .finish
.legacy:
    call action_legacy_absent
    jmp .finish
.v1:
    call action_legacy_v1
    jmp .finish
.v2:
    call action_legacy_v2
    jmp .finish
.duplicate_save:
    call action_duplicate_save
    jmp .finish
.duplicate_reload:
    call action_duplicate_reload
    jmp .finish
.fail_leave:
    call action_fail_leave
    jmp .finish
.fail_retry:
    call action_fail_retry
    jmp .finish
.clear_only:
    call clear_identity_only
    jmp .finish
.clear_drop:
    call action_clear_drop
    jmp .finish
.rename_cover:
    call action_rename_cover
    jmp .finish
.check_rename:
    call action_check_rename
    jmp .finish
.add:
    call action_add
    jmp .finish
.check_add:
    call action_check_add
    jmp .finish
.remove:
    call action_remove
    jmp .finish
.check_remove:
    call action_check_remove
    jmp .finish
.delete_playlist:
    call action_delete_playlist
    jmp .finish
.check_delete:
    call action_check_delete
    jmp .finish
.blocked:
    call action_blocked_save
    jmp .finish
.missing_track:
    call action_missing_track
    jmp .finish
.revive_after_clear:
    call action_revive_after_clear
.finish:
    call identity_runtime_tidy
    mov eax, [rel fail_count]
    test eax, eax
    jz .success
    mov eax, [rel first_fail]
    add eax, 10
    jmp .exit
.success:
    xor eax, eax
    jmp .exit
.early_fail:
    mov eax, 9
.exit:
    mov ecx, eax
    call [__imp_ExitProcess]
