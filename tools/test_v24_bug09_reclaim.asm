bits 64
default rel

%include "track_identity_constants.inc"

extern identity_init, identity_validate, identity_register_path
extern identity_remove_id, identity_find_path, identity_save
extern identity_runtime_init, identity_runtime_assign
extern identity_runtime_resolve_id
extern __imp_ExitProcess

global v24_bug09_reclaim_entry

%macro EXPECT_STATUS 1
    cmp eax, %1
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

section .bss
align 8
state               resb TRACK_IDENTITY_FILE_SIZE
snapshot            resb TRACK_IDENTITY_FILE_SIZE
path_buf            resw TRACK_IDENTITY_PATH_CHARS
path_base           resw TRACK_IDENTITY_PATH_CHARS
path_retained       resw TRACK_IDENTITY_PATH_CHARS
path_new            resw TRACK_IDENTITY_PATH_CHARS
id_out              resq 1
found_id            resq 1
slot_out            resd 1
sidecar_old_data    resq 1
fail_count          resd 1
expected_next_id    resq 1
header_generation   resq 1

section .data
book_file: db 'v24_bug09_book.dat',0

section .text

hex_char:
    cmp eax, 9
    ja .letter
    add eax, '0'
    ret
.letter:
    add eax, 'a' - 10
    ret

; rcx=输出，edx=序号；生成彼此不同的规范 ASCII 路径。
make_generated_path:
    mov word [rcx + 0], 'c'
    mov word [rcx + 2], ':'
    mov word [rcx + 4], '/'
    mov word [rcx + 6], 'x'
    mov eax, edx
    shr eax, 12
    and eax, 15
    call hex_char
    mov word [rcx + 8], ax
    mov eax, edx
    shr eax, 8
    and eax, 15
    call hex_char
    mov word [rcx + 10], ax
    mov eax, edx
    shr eax, 4
    and eax, 15
    call hex_char
    mov word [rcx + 12], ax
    mov eax, edx
    and eax, 15
    call hex_char
    mov word [rcx + 14], ax
    mov word [rcx + 16], 0
    ret

; rcx=目的，rdx=来源；只复制已清零的固定册长度。
copy_book:
    push rsi
    push rdi
    mov rsi, rdx
    mov rdi, rcx
    mov ecx, TRACK_IDENTITY_FILE_SIZE / 8
    cld
    rep movsq
    pop rdi
    pop rsi
    ret

; rcx=第一册，rdx=第二册；相同返回 1。
books_equal:
    mov r8, rcx
    mov r9, rdx
    mov ecx, TRACK_IDENTITY_FILE_SIZE / 8
.loop:
    test ecx, ecx
    jz .yes
    mov rax, [r8]
    cmp rax, [r9]
    jne .no
    add r8, 8
    add r9, 8
    dec ecx
    jmp .loop
.yes:
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

v24_bug09_reclaim_entry:
    sub rsp, 0x38
    mov dword [rel fail_count], 0

    lea rcx, [rel state]
    call identity_init
    EXPECT_STATUS TRACK_IDENTITY_OK

    ; 正常填满 256 个活动槽，ID 应为 1..256。
    xor ebx, ebx
.fill_loop:
    cmp ebx, TRACK_IDENTITY_CAPACITY
    jae .fill_done
    lea rcx, [rel path_buf]
    mov edx, ebx
    call make_generated_path
    lea rcx, [rel state]
    lea rdx, [rel path_buf]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_CREATED
    lea eax, [ebx + 1]
    cdqe
    cmp [rel id_out], rax
    je .fill_id_ok
    inc dword [rel fail_count]
.fill_id_ok:
    inc ebx
    jmp .fill_loop
.fill_done:
    lea rcx, [rel path_base]
    mov edx, 5
    call make_generated_path
    lea rcx, [rel path_retained]
    mov edx, 129
    call make_generated_path
    lea rcx, [rel state]
    call identity_validate
    EXPECT_STATUS TRACK_IDENTITY_OK
    cmp dword [rel state + TRACK_IDENTITY_HDR_COUNT], TRACK_IDENTITY_CAPACITY
    je .full_count_ok
    inc dword [rel fail_count]
.full_count_ok:
    cmp qword [rel state + TRACK_IDENTITY_HDR_NEXT_ID], 257
    je .full_next_ok
    inc dword [rel fail_count]
.full_next_ok:

    ; 全 ACTIVE 满册的 257 项仍为 FULL，且册和输出均不变。
    lea rcx, [rel snapshot]
    lea rdx, [rel state]
    call copy_book
    lea rcx, [rel path_new]
    mov edx, 0xE000
    call make_generated_path
    mov qword [rel id_out], 0x1122334455667788
    lea rcx, [rel state]
    lea rdx, [rel path_new]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_FULL
    lea rcx, [rel snapshot]
    lea rdx, [rel state]
    call books_equal
    cmp eax, 1
    je .full_unchanged
    inc dword [rel fail_count]
.full_unchanged:
    cmp qword [rel id_out], 0x1122334455667788
    je .full_output_unchanged
    inc dword [rel fail_count]
.full_output_unchanged:

    mov rax, [rel state + TRACK_IDENTITY_HDR_GENERATION]
    mov [rel header_generation], rax
    mov rax, [rel state + TRACK_IDENTITY_HDR_NEXT_ID]
    mov [rel expected_next_id], rax

    ; 按降序转墓碑，随后必须选择最低索引 5，而非最先回收的 129。
    lea rcx, [rel state]
    mov edx, 130
    call identity_remove_id
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state]
    mov edx, 18
    call identity_remove_id
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state]
    mov edx, 6
    call identity_remove_id
    EXPECT_STATUS TRACK_IDENTITY_OK

    lea rcx, [rel path_new]
    mov edx, 0xF000
    call make_generated_path
    lea rcx, [rel state]
    lea rdx, [rel path_new]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_CREATED
    cmp qword [rel id_out], 257
    je .reclaim_id_ok
    inc dword [rel fail_count]
.reclaim_id_ok:
    cmp dword [rel state + TRACK_IDENTITY_HDR_COUNT], TRACK_IDENTITY_CAPACITY
    je .reclaim_count_ok
    inc dword [rel fail_count]
.reclaim_count_ok:
    cmp qword [rel state + TRACK_IDENTITY_HDR_NEXT_ID], 258
    je .reclaim_next_ok
    inc dword [rel fail_count]
.reclaim_next_ok:
    mov rax, [rel state + TRACK_IDENTITY_HDR_GENERATION]
    cmp rax, [rel header_generation]
    je .reclaim_generation_ok
    inc dword [rel fail_count]
.reclaim_generation_ok:
    mov eax, 5 * TRACK_IDENTITY_RECORD_SIZE
    lea r8, [rel state + TRACK_IDENTITY_HEADER_SIZE]
    add r8, rax
    cmp qword [r8 + TRACK_IDENTITY_REC_ID], 257
    je .reclaim_slot_id_ok
    inc dword [rel fail_count]
.reclaim_slot_id_ok:
    cmp dword [r8 + TRACK_IDENTITY_REC_FLAGS], TRACK_IDENTITY_FLAG_ACTIVE
    je .reclaim_slot_state_ok
    inc dword [rel fail_count]
.reclaim_slot_state_ok:
    lea rcx, [rel path_new]
    lea rdx, [r8 + TRACK_IDENTITY_REC_PATH]
    call path_exact_equal
    cmp eax, 1
    je .reclaim_slot_path_ok
    inc dword [rel fail_count]
.reclaim_slot_path_ok:
    lea rcx, [rel state]
    call identity_validate
    EXPECT_STATUS TRACK_IDENTITY_OK

    ; 被回收路径已无活动映射，旧 ID 不再能定位任何槽。
    mov qword [rel found_id], 0xFFFFFFFFFFFFFFFF
    lea rcx, [rel state]
    lea rdx, [rel path_base]
    lea r8, [rel found_id]
    call identity_find_path
    EXPECT_STATUS TRACK_IDENTITY_NO_MATCH
    cmp qword [rel found_id], 0xFFFFFFFFFFFFFFFF
    je .find_old_unchanged
    inc dword [rel fail_count]
.find_old_unchanged:

    ; 让现有运行时 loader 加载回收后的册，并建立当前槽位映射。
    ; 原侧存中的旧 ID/数据只是数据，不写回；resolve 必须 UNRESOLVED。
    lea rcx, [rel state]
    lea rdx, [rel book_file]
    call identity_save
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel book_file]
    call identity_runtime_init
    EXPECT_STATUS TRACK_IDENTITY_OK
    xor ecx, ecx
    lea rdx, [rel path_new]
    call identity_runtime_assign
    EXPECT_STATUS TRACK_IDENTITY_FOUND
    mov dword [rel slot_out], 0xFFFFFFFF
    mov qword [rel sidecar_old_data], 0x5A5A5A5A12345678
    mov ecx, 6
    lea rdx, [rel slot_out]
    call identity_runtime_resolve_id
    EXPECT_STATUS TRACK_IDENTITY_NO_MATCH
    cmp dword [rel slot_out], 0xFFFFFFFF
    je .old_slot_unchanged
    inc dword [rel fail_count]
.old_slot_unchanged:
    cmp qword [rel sidecar_old_data], 0x5A5A5A5A12345678
    je .old_data_unchanged
    inc dword [rel fail_count]
.old_data_unchanged:
    mov ecx, 257
    lea rdx, [rel slot_out]
    call identity_runtime_resolve_id
    EXPECT_STATUS TRACK_IDENTITY_OK
    cmp dword [rel slot_out], 0
    je .new_id_resolves
    inc dword [rel fail_count]
.new_id_resolves:

    ; 被回收旧路径重新登记得到新 ID；未回收的索引 129 仍可原 ID 复活。
    lea rcx, [rel state]
    lea rdx, [rel path_base]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_CREATED
    cmp qword [rel id_out], 258
    je .reregister_new_id
    inc dword [rel fail_count]
.reregister_new_id:
    cmp qword [rel id_out], 6
    jne .reregister_not_old
    inc dword [rel fail_count]
.reregister_not_old:
    cmp dword [rel state + TRACK_IDENTITY_HDR_COUNT], TRACK_IDENTITY_CAPACITY
    je .reregister_count_ok
    inc dword [rel fail_count]
.reregister_count_ok:

    lea rcx, [rel state]
    lea rdx, [rel path_retained]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_REVIVED
    cmp qword [rel id_out], 130
    je .retained_revived_ok
    inc dword [rel fail_count]
.retained_revived_ok:
    cmp qword [rel state + TRACK_IDENTITY_HDR_NEXT_ID], 259
    je .revive_next_unchanged
    inc dword [rel fail_count]
.revive_next_unchanged:

    ; 数千轮滚动：每轮填唯一新路径、使用新 ID、移除成墓碑，下一轮再回收。
    lea rcx, [rel state]
    mov edx, 1
    call identity_remove_id
    EXPECT_STATUS TRACK_IDENTITY_OK
    mov qword [rel expected_next_id], 259
    xor ebx, ebx
.round_loop:
    cmp ebx, 3000
    jae .round_done
    lea rcx, [rel path_buf]
    lea edx, [ebx + 0x1000]
    call make_generated_path
    lea rcx, [rel state]
    lea rdx, [rel path_buf]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_CREATED
    mov rax, [rel expected_next_id]
    cmp [rel id_out], rax
    je .round_monotonic
    inc dword [rel fail_count]
.round_monotonic:
    cmp dword [rel state + TRACK_IDENTITY_HDR_COUNT], TRACK_IDENTITY_CAPACITY
    je .round_count_ok
    inc dword [rel fail_count]
.round_count_ok:
    inc qword [rel expected_next_id]
    mov rax, [rel expected_next_id]
    cmp [rel state + TRACK_IDENTITY_HDR_NEXT_ID], rax
    je .round_next_ok
    inc dword [rel fail_count]
.round_next_ok:
    lea rcx, [rel state]
    mov rdx, [rel id_out]
    call identity_remove_id
    EXPECT_STATUS TRACK_IDENTITY_OK
    inc ebx
    jmp .round_loop
.round_done:
    lea rcx, [rel state]
    call identity_validate
    EXPECT_STATUS TRACK_IDENTITY_OK
    cmp dword [rel state + TRACK_IDENTITY_HDR_COUNT], TRACK_IDENTITY_CAPACITY
    je .round_final_count_ok
    inc dword [rel fail_count]
.round_final_count_ok:
    mov rax, [rel expected_next_id]
    cmp [rel state + TRACK_IDENTITY_HDR_NEXT_ID], rax
    je .round_final_next_ok
    inc dword [rel fail_count]
.round_final_next_ok:
    cmp qword [rel state + TRACK_IDENTITY_HDR_NEXT_ID], 3259
    je .round_expected_next_ok
    inc dword [rel fail_count]
.round_expected_next_ok:

    ; 下一 ID 已耗尽时，即使满册有可回收墓碑也必须先返回 EXHAUSTED，
    ; 不得清槽、写路径、改 count 或递增 next_id。
    mov rax, -1
    mov [rel state + TRACK_IDENTITY_HDR_NEXT_ID], rax
    lea rcx, [rel snapshot]
    lea rdx, [rel state]
    call copy_book
    lea rcx, [rel path_new]
    mov edx, 0x2000
    call make_generated_path
    mov qword [rel id_out], 0x8877665544332211
    lea rcx, [rel state]
    lea rdx, [rel path_new]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_EXHAUSTED
    lea rcx, [rel snapshot]
    lea rdx, [rel state]
    call books_equal
    cmp eax, 1
    je .next_id_exhausted_unchanged
    inc dword [rel fail_count]
.next_id_exhausted_unchanged:
    cmp qword [rel id_out], 0x8877665544332211
    je .next_id_exhausted_output
    inc dword [rel fail_count]
.next_id_exhausted_output:

    mov ecx, [rel fail_count]
    call [__imp_ExitProcess]
    hlt

; rcx=规范输入，rdx=已存 UTF-16 路径；逐码元精确比较，返回 1/0。
path_exact_equal:
.loop:
    movzx eax, word [rcx]
    movzx r8d, word [rdx]
    cmp eax, r8d
    jne .no
    test eax, eax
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
