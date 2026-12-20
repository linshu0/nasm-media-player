bits 64
default rel

%include "track_identity_constants.inc"

IDENTITY_CAPACITY_FEEDBACK_NONE      equ 0
IDENTITY_CAPACITY_FEEDBACK_FULL      equ 1
IDENTITY_CAPACITY_FEEDBACK_EXHAUSTED equ 2
IDENTITY_CAPACITY_FEEDBACK_BOTH      equ 3

extern identity_init, identity_register_path, identity_remove_id
extern identity_serialize, identity_save
extern identity_runtime_init, identity_runtime_assign, identity_runtime_flush
extern identity_capacity_feedback_classify, identity_capacity_feedback_message
extern identity_capacity_feedback_record_batch, identity_capacity_feedback_clear_batch
extern identity_capacity_feedback_batch_kind
extern g_import_identity_capacity_full_count, g_import_identity_capacity_exhausted_count
extern __imp_ExitProcess

global v24_bug08_feedback_entry
global v24_bug08_full_storage_entry
global v24_bug08_exhausted_storage_entry

%macro EXPECT_EAX 1
    cmp eax, %1
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

%macro EXPECT_STATUS 1
    cmp eax, %1
    je %%ok
    inc dword [rel fail_count]
%%ok:
%endmacro

section .bss
align 8
state             resb TRACK_IDENTITY_FILE_SIZE
snapshot          resb TRACK_IDENTITY_FILE_SIZE
id_out            resq 1
generated         resw 32
fail_count        resd 1

section .data
path_full_actual:  dw 'f','u','l','l','_','a','c','t','u','a','l','.','d','a','t',0
path_full_expect:  dw 'f','u','l','l','_','e','x','p','e','c','t','.','d','a','t',0
path_full_new:     dw 'o','v','e','r','f','l','o','w','.','w','a','v',0
path_exh_actual:   dw 'e','x','h','_','a','c','t','u','a','l','.','d','a','t',0
path_exh_expect:   dw 'e','x','h','_','e','x','p','e','c','t','.','d','a','t',0
path_exh_record:   dw 'g','e','n','e','r','a','t','i','o','n','.','w','a','v',0

section .text

hex_char:
    cmp eax, 9
    ja .letter
    add eax, '0'
    ret
.letter:
    add eax, 'a' - 10
    ret

; rcx=输出，edx=序号；生成彼此不同的短路径，避免测试依赖用户目录。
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

; 固定尺寸字节比较；相同返回 1。
buffers_equal:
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

; 配合 identity_register_path 的 generation 耗尽夹具，重算 v1 头部摘要。
test_rehash:
    mov r10, rcx
    lea rdx, [rcx + TRACK_IDENTITY_HEADER_SIZE]
    mov ecx, TRACK_IDENTITY_RECORD_BYTES
    mov rax, 0xCBF29CE484222325
    mov r11, 0x00000100000001B3
.loop:
    test ecx, ecx
    jz .done
    movzx r9d, byte [rdx]
    xor rax, r9
    imul rax, r11
    inc rdx
    dec ecx
    jmp .loop
.done:
    mov [r10 + TRACK_IDENTITY_HDR_CHECKSUM], rax
    ret

; 只调用纯分类/消息选择与无界面的批计数函数，不调用任何 UI 入口。
v24_bug08_feedback_entry:
    sub rsp, 0x38
    mov dword [rel fail_count], 0

    xor ebx, ebx
.status_loop:
    xor edx, edx
    cmp ebx, TRACK_IDENTITY_FULL
    jne .not_full
    mov edx, 1
    jmp .classify
.not_full:
    cmp ebx, TRACK_IDENTITY_EXHAUSTED
    jne .classify
    mov edx, 2
.classify:
    mov ecx, ebx
    call identity_capacity_feedback_classify
    cmp eax, edx
    je .status_ok
    inc dword [rel fail_count]
.status_ok:
    inc ebx
    cmp ebx, 10
    jl .status_loop
    cmp dword [rel fail_count], 0
    je .status_group_ok
    mov ecx, 11
    call [__imp_ExitProcess]
.status_group_ok:

    mov ecx, IDENTITY_CAPACITY_FEEDBACK_FULL
    call identity_capacity_feedback_message
    test rax, rax
    jnz .full_message_ok
    inc dword [rel fail_count]
.full_message_ok:
    mov [rsp + 0x20], rax
    mov ecx, IDENTITY_CAPACITY_FEEDBACK_EXHAUSTED
    call identity_capacity_feedback_message
    test rax, rax
    jz .exhausted_message_bad
    cmp rax, [rsp + 0x20]
    jne .exhausted_message_ok
.exhausted_message_bad:
    inc dword [rel fail_count]
.exhausted_message_ok:
    mov ecx, IDENTITY_CAPACITY_FEEDBACK_BOTH
    call identity_capacity_feedback_message
    test rax, rax
    jnz .both_message_ok
    inc dword [rel fail_count]
.both_message_ok:
    mov ecx, IDENTITY_CAPACITY_FEEDBACK_NONE
    call identity_capacity_feedback_message
    test rax, rax
    jz .none_message_ok
    inc dword [rel fail_count]
.none_message_ok:
    cmp dword [rel fail_count], 0
    je .message_group_ok
    mov ecx, 12
    call [__imp_ExitProcess]
.message_group_ok:

    call identity_capacity_feedback_clear_batch
    mov ecx, TRACK_IDENTITY_CORRUPT
    call identity_capacity_feedback_record_batch
    EXPECT_EAX 0
    call identity_capacity_feedback_batch_kind
    EXPECT_EAX 0
    mov ecx, TRACK_IDENTITY_FULL
    call identity_capacity_feedback_record_batch
    EXPECT_EAX 1
    call identity_capacity_feedback_record_batch
    EXPECT_EAX 1
    mov ecx, TRACK_IDENTITY_EXHAUSTED
    call identity_capacity_feedback_record_batch
    EXPECT_EAX 2
    cmp dword [rel g_import_identity_capacity_full_count], 2
    je .full_count_ok
    inc dword [rel fail_count]
.full_count_ok:
    cmp dword [rel g_import_identity_capacity_exhausted_count], 1
    je .exhausted_count_ok
    inc dword [rel fail_count]
.exhausted_count_ok:
    call identity_capacity_feedback_batch_kind
    EXPECT_EAX 3
    call identity_capacity_feedback_clear_batch
    call identity_capacity_feedback_batch_kind
    EXPECT_EAX 0
    cmp dword [rel fail_count], 0
    je .batch_group_ok
    mov ecx, 13
    call [__imp_ExitProcess]
.batch_group_ok:

    jmp exit_with_fail_count

; FULL(5) 必须原样返回；内存册、落盘旧字节和 runtime 旧文件均不得被改写。
v24_bug08_full_storage_entry:
    sub rsp, 0x38
    mov dword [rel fail_count], 0
    lea rcx, [rel state]
    call identity_init
    EXPECT_STATUS TRACK_IDENTITY_OK

    mov ebx, 1
.fill:
    cmp ebx, TRACK_IDENTITY_CAPACITY
    ja .filled
    lea rcx, [rel generated]
    mov edx, ebx
    call make_generated_path
    lea rcx, [rel state]
    lea rdx, [rel generated]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_CREATED
    inc ebx
    jmp .fill
.filled:
    lea rcx, [rel state]
    lea rdx, [rel snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_serialize
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state]
    lea rdx, [rel path_full_actual]
    call identity_save
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state]
    lea rdx, [rel path_full_expect]
    call identity_save
    EXPECT_STATUS TRACK_IDENTITY_OK

    lea rcx, [rel state]
    lea rdx, [rel path_full_new]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_FULL
    lea rcx, [rel snapshot]
    lea rdx, [rel state]
    call buffers_equal
    EXPECT_EAX 1

    lea rcx, [rel path_full_actual]
    call identity_runtime_init
    EXPECT_STATUS TRACK_IDENTITY_OK
    xor ecx, ecx
    lea rdx, [rel path_full_new]
    call identity_runtime_assign
    EXPECT_STATUS TRACK_IDENTITY_FULL
    call identity_runtime_flush
    EXPECT_STATUS TRACK_IDENTITY_OK
    jmp exit_with_fail_count

; 墓碑记录代次耗尽必须原样返回 EXHAUSTED(9)，且不改册或旧文件。
v24_bug08_exhausted_storage_entry:
    sub rsp, 0x38
    mov dword [rel fail_count], 0
    lea rcx, [rel state]
    call identity_init
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state]
    lea rdx, [rel path_exh_record]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_CREATED
    lea rcx, [rel state]
    mov rdx, [rel id_out]
    call identity_remove_id
    EXPECT_STATUS TRACK_IDENTITY_OK

    mov qword [rel state + TRACK_IDENTITY_HEADER_SIZE + TRACK_IDENTITY_REC_GENERATION], -1
    lea rcx, [rel state]
    call test_rehash
    lea rcx, [rel state]
    lea rdx, [rel snapshot]
    mov r8d, TRACK_IDENTITY_FILE_SIZE
    call identity_serialize
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state]
    lea rdx, [rel path_exh_actual]
    call identity_save
    EXPECT_STATUS TRACK_IDENTITY_OK
    lea rcx, [rel state]
    lea rdx, [rel path_exh_expect]
    call identity_save
    EXPECT_STATUS TRACK_IDENTITY_OK

    lea rcx, [rel state]
    lea rdx, [rel path_exh_record]
    lea r8, [rel id_out]
    call identity_register_path
    EXPECT_STATUS TRACK_IDENTITY_EXHAUSTED
    lea rcx, [rel snapshot]
    lea rdx, [rel state]
    call buffers_equal
    EXPECT_EAX 1

    lea rcx, [rel path_exh_actual]
    call identity_runtime_init
    EXPECT_STATUS TRACK_IDENTITY_OK
    xor ecx, ecx
    lea rdx, [rel path_exh_record]
    call identity_runtime_assign
    EXPECT_STATUS TRACK_IDENTITY_EXHAUSTED
    call identity_runtime_flush
    EXPECT_STATUS TRACK_IDENTITY_OK

exit_with_fail_count:
    mov ecx, [rel fail_count]
    call [__imp_ExitProcess]
    hlt
