; BUG-01/V24-01 隔离故障注入夹具。
; 只在 argv[1] 指定目录读写文件；通过本进程 IAT 的一次性 ReadFile wrapper
; 注入 TRUE+少报一个字节与 FALSE/EOF，退出前恢复 IAT。
bits 64
default rel

MAX_TRACKS equ 256
%include "queue_identity_constants.inc"
%include "track_identity_constants.inc"

extern identity_runtime_init, identity_runtime_assign, identity_runtime_clear_slots
extern identity_runtime_tidy
extern queue_load_file, queue_build_path, write_file_atomic
extern queue_identity_build_path, queue_identity_save_to_file, queue_identity_load
extern g_path_buf, g_track_count, g_queue_count, g_queue_order
extern g_queue_buf, g_queue_path
extern g_queue_identity_path, g_queue_identity_load_status
extern g_queue_identity_save_blocked, g_queue_identity_buf, g_queue_identity_output
extern __imp_GetCommandLineW, __imp_CommandLineToArgvW, __imp_LocalFree
extern __imp_ExitProcess, __imp_ReadFile, __imp_VirtualProtect

TRACK_IDENTITY_OK      equ 0
TRACK_IDENTITY_CREATED equ 1
TRACK_IDENTITY_FOUND   equ 2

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

section .bss
alignb 8
fail_count          resd 1
first_fail          resd 1
argv_ptr            resq 1
readfile_original   resq 1
old_protect         resd 1
hook_installed      resd 1
fault_mode          resd 1              ; 1=TRUE 少报1字节；2=FALSE/EOF
identity_read_calls resd 1
identity_path       resb TRACK_IDENTITY_PATH_CHARS*2
over_buf            resb QUEUE_IDS_MAX_FILE_SIZE + 1

section .data
s_identity_file: dw 't','r','a','c','k','_','i','d','s','_','v','1','.','d','a','t',0
path_a: dw 'C',':','\','M','u','s','i','c','\','A','.','m','p','3',0
path_b: dw 'C',':','\','M','u','s','i','c','\','B','.','f','l','a','c',0
path_c: dw 'C',':','\','M','u','s','i','c','\','C','.','w','a','v',0

section .text
global v24_bug01_shortread_entry

; rcx=目标，rdx=源；复制宽字符 NUL。
copy_wide:
.loop:
    mov ax, [rdx]
    mov [rcx], ax
    add rdx, 2
    add rcx, 2
    test ax, ax
    jnz .loop
    ret

; rcx=目标 NUL 结尾串，rdx=追加 NUL 结尾串。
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

; rcx=argv[1] 宽字符串；配置 g_path_buf 与身份册路径。
configure_base:
    lea rcx, [rel g_path_buf]
    call copy_wide
    lea rcx, [rel g_path_buf]
.end:
    cmp word [rcx], 0
    je .slash
    add rcx, 2
    jmp .end
.slash:
    mov word [rcx], '\'
    mov word [rcx+2], 0
    lea rcx, [rel identity_path]
    lea rdx, [rel g_path_buf]
    call copy_wide
    lea rcx, [rel identity_path]
    lea rdx, [rel s_identity_file]
    call append_wide
    ret

; 写入供摘要绑定的 v3 旧队列：count=2，旧槽号 2,1。
write_legacy:
    sub rsp, 0x28
    lea rdx, [rel g_queue_buf]
    mov dword [rdx], 0x55455551
    mov dword [rdx+4], 3
    mov dword [rdx+8], 2
    mov dword [rdx+12], 2
    mov dword [rdx+16], 2
    mov dword [rdx+20], 1
    lea rcx, [rel g_queue_path]
    mov r8d, 24
    call write_file_atomic
    add rsp, 0x28
    ret

; 设置候选输出哨兵；count 在 MAX_TRACKS*4。
fill_output_sentinel:
    mov dword [rel g_queue_identity_output], 0x11111111
    mov dword [rel g_queue_identity_output+4], 0x22222222
    mov dword [rel g_queue_identity_output+8], 0x33333333
    mov dword [rel g_queue_identity_output+MAX_TRACKS*4], 0x44444444
    ret

; Win64 ReadFile wrapper：透传调用原函数。仅当目标缓冲是身份侧存缓冲时
; 按 fault_mode 改写本调用的报告结果，然后自动解除注入。
shortread_wrapper:
    sub rsp, 0x58
    mov [rsp+0x38], r9
    mov [rsp+0x40], rdx
    mov rax, [rsp+0x80]                ; 第 5 参数 lpOverlapped
    mov [rsp+0x20], rax
    call qword [rel readfile_original]
    test eax, eax
    jz .passthrough
    lea r10, [rel g_queue_identity_buf]
    cmp [rsp+0x40], r10
    jne .passthrough
    inc dword [rel identity_read_calls]
    mov ecx, [rel fault_mode]
    test ecx, ecx
    jz .passthrough
    mov dword [rel fault_mode], 0
    mov r9, [rsp+0x38]
    cmp ecx, 1
    jne .force_eof
    dec dword [r9]                     ; ReadFile TRUE，但少报一个字节
    mov eax, 1
    jmp .done
.force_eof:
    mov dword [r9], 0                  ; ReadFile FALSE，模拟正常 EOF 失败
    xor eax, eax
    jmp .done
.passthrough:
.done:
    add rsp, 0x58
    ret

; 将本进程 IAT 的 ReadFile 槽临时改为可写并装入 wrapper。
install_hook:
    sub rsp, 0x38
    mov rax, [rel __imp_ReadFile]
    mov [rel readfile_original], rax
    lea rcx, [rel __imp_ReadFile]
    mov edx, 8
    mov r8d, 4                         ; PAGE_READWRITE
    lea r9, [rel old_protect]
    call [__imp_VirtualProtect]
    test eax, eax
    jz .fail
    lea rdx, [rel __imp_ReadFile]
    lea rax, [rel shortread_wrapper]
    mov [rdx], rax
    mov dword [rel hook_installed], 1
    mov eax, 1
    jmp .done
.fail:
    xor eax, eax
.done:
    add rsp, 0x38
    ret

; 无条件尝试恢复原 IAT 指针与原页保护，并返回是否完成。
restore_hook:
    sub rsp, 0x38
    cmp dword [rel hook_installed], 0
    jne .restore
    mov eax, 1
    jmp .done
.restore:
    lea rcx, [rel __imp_ReadFile]
    mov edx, 8
    mov r8d, 4
    lea r9, [rsp+0x30]
    call [__imp_VirtualProtect]
    test eax, eax
    jz .fail
    mov rax, [rel readfile_original]
    mov [rel __imp_ReadFile], rax
    lea rcx, [rel __imp_ReadFile]
    mov edx, 8
    mov r8d, [rel old_protect]
    lea r9, [rsp+0x30]
    call [__imp_VirtualProtect]
    test eax, eax
    jz .fail
    mov dword [rel hook_installed], 0
    mov eax, 1
    jmp .done
.fail:
    xor eax, eax
.done:
    add rsp, 0x38
    ret

v24_bug01_shortread_entry:
    sub rsp, 0x48
    mov dword [rel fail_count], 0
    mov dword [rel first_fail], 0
    mov dword [rel fault_mode], 0
    mov dword [rel identity_read_calls], 0
    call [__imp_GetCommandLineW]
    mov rcx, rax
    lea rdx, [rsp+0x20]
    call [__imp_CommandLineToArgvW]
    test rax, rax
    jz .no_argv
    mov [rel argv_ptr], rax
    cmp dword [rsp+0x20], 2
    jl .bad_argv
    mov rax, [rel argv_ptr]
    mov rcx, [rax+8]
    mov rdx, rcx
    call configure_base
    call queue_build_path
    EXPECT_EAX 1
    call queue_identity_build_path
    EXPECT_EAX 1

    ; 身份册先按 A/B/C 建 ID，再保存与旧槽 2,1 配对的侧存。
    lea rcx, [rel identity_path]
    call identity_runtime_init
    EXPECT_EAX TRACK_IDENTITY_OK
    xor ecx, ecx
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_CREATED
    mov ecx, 1
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_CREATED
    mov ecx, 2
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_CREATED
    mov dword [rel g_track_count], 3
    call write_legacy
    EXPECT_EAX 1
    lea rcx, [rel g_queue_identity_path]
    lea rdx, [rel g_queue_buf]
    mov r8d, 24
    call queue_identity_save_to_file
    EXPECT_EAX 1

    ; 清槽后把 C/B/A 重新放到 0/1/2。同代 ID 不变，但完整侧存应把旧槽
    ; 2,1 改成新槽 0,1；任何拒绝路径都应保留旧槽 2,1。
    call identity_runtime_clear_slots
    xor ecx, ecx
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 1
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 2
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND

    call install_hook
    EXPECT_EAX 1

    ; 对照组：同一侧存、同一旧文件，在无故障时应真实重排为 0,1。
    call fill_output_sentinel
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_APPLIED
    EXPECT_DWORD g_queue_count, 2
    EXPECT_DWORD g_queue_order, 0
    EXPECT_DWORD g_queue_order+4, 1
    EXPECT_DWORD g_queue_identity_output, 0
    EXPECT_DWORD g_queue_identity_output+4, 1
    EXPECT_DWORD g_queue_identity_output+MAX_TRACKS*4, 2

    ; ReadFile 返回 TRUE，但把实际字节数从文件长度减 1：拒绝为损坏，
    ; 候选输出保持哨兵，旧槽号仍为 2,1，保存封锁且后续不再请求身份读。
    mov dword [rel identity_read_calls], 0
    mov dword [rel fault_mode], 1
    call fill_output_sentinel
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_CORRUPT
    EXPECT_DWORD g_queue_identity_save_blocked, 1
    EXPECT_DWORD g_queue_count, 2
    EXPECT_DWORD g_queue_order, 2
    EXPECT_DWORD g_queue_order+4, 1
    EXPECT_DWORD g_queue_identity_output, 0x11111111
    EXPECT_DWORD g_queue_identity_output+4, 0x22222222
    EXPECT_DWORD g_queue_identity_output+MAX_TRACKS*4, 0x44444444
    EXPECT_DWORD identity_read_calls, 1
    EXPECT_DWORD fault_mode, 0

    ; ReadFile 明确返回 FALSE（正常 EOF 失败语义）：IO 回退，仍不发布
    ; 候选、不重排旧槽，且不把 IO 错误误记成结构损坏。
    mov dword [rel fault_mode], 2
    call fill_output_sentinel
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_IO
    EXPECT_DWORD g_queue_identity_save_blocked, 0
    EXPECT_DWORD g_queue_order, 2
    EXPECT_DWORD g_queue_order+4, 1
    EXPECT_DWORD g_queue_identity_output, 0x11111111
    EXPECT_DWORD g_queue_identity_output+MAX_TRACKS*4, 0x44444444

    ; 先正常读回以填满产品缓冲，再破坏一个 item 字节并原长度落盘。
    ; 校验失败必须整体拒绝，而不能凭部分旧缓冲或可用 ID 提交。
    call queue_load_file
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_APPLIED
    xor byte [rel g_queue_identity_buf+QUEUE_IDS_HEADER_SIZE], 1
    lea rcx, [rel g_queue_identity_path]
    lea rdx, [rel g_queue_identity_buf]
    mov r8d, QUEUE_IDS_HEADER_SIZE + 2*QUEUE_IDS_ITEM_SIZE
    call write_file_atomic
    EXPECT_EAX 1
    call fill_output_sentinel
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_CORRUPT
    EXPECT_DWORD g_queue_identity_save_blocked, 1
    EXPECT_DWORD g_queue_order, 2
    EXPECT_DWORD g_queue_order+4, 1
    EXPECT_DWORD g_queue_identity_output, 0x11111111
    EXPECT_DWORD g_queue_identity_output+MAX_TRACKS*4, 0x44444444

    ; MAX+1 长的文件在 GetFileSize 后即拒绝；直接调用加载器并核对没有发起
    ; ReadFile（wrapper 计数仍为 0），候选与调用方旧槽均不动。
    lea rcx, [rel g_queue_identity_path]
    lea rdx, [rel over_buf]
    mov r8d, QUEUE_IDS_MAX_FILE_SIZE + 1
    call write_file_atomic
    EXPECT_EAX 1
    mov dword [rel identity_read_calls], 0
    call fill_output_sentinel
    mov dword [rel g_queue_order], 2
    mov dword [rel g_queue_order+4], 1
    lea rcx, [rel g_queue_identity_path]
    lea rdx, [rel g_queue_buf]
    mov r8d, 24
    lea r9, [rel g_queue_identity_output]
    call queue_identity_load
    EXPECT_EAX 0
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_CORRUPT
    EXPECT_DWORD g_queue_identity_save_blocked, 1
    EXPECT_DWORD identity_read_calls, 0
    EXPECT_DWORD g_queue_identity_output, 0x11111111
    EXPECT_DWORD g_queue_identity_output+MAX_TRACKS*4, 0x44444444
    EXPECT_DWORD g_queue_order, 2
    EXPECT_DWORD g_queue_order+4, 1

    ; 恢复 IAT，校验槽指针，并再次经过真实 ReadFile 完整加载，证明清理
    ; 成功且未留下一次性故障状态。
    call restore_hook
    EXPECT_EAX 1
    mov rax, [rel readfile_original]
    cmp rax, [rel __imp_ReadFile]
    je .iat_restored
    inc dword [rel fail_count]
    cmp dword [rel first_fail], 0
    jne .iat_restored
    mov dword [rel first_fail], check_site + 1
.iat_restored:
    ; 最终文件要再次代表“原槽 2,1 是 C,B，之后 C/B 被移到 0,1”的场景。
    ; 临时回放原 A/B/C 槽映射生成侧存，再恢复 C/B/A 的新映射。
    call identity_runtime_clear_slots
    xor ecx, ecx
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 1
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 2
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    lea rcx, [rel g_queue_identity_path]
    lea rdx, [rel g_queue_buf]
    mov r8d, 24
    call queue_identity_save_to_file
    EXPECT_EAX 1
    call identity_runtime_clear_slots
    xor ecx, ecx
    lea rdx, [rel path_c]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 1
    lea rdx, [rel path_b]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    mov ecx, 2
    lea rdx, [rel path_a]
    call identity_runtime_assign
    EXPECT_EAX TRACK_IDENTITY_FOUND
    call fill_output_sentinel
    call queue_load_file
    EXPECT_EAX 1
    EXPECT_DWORD g_queue_identity_load_status, QUEUE_IDS_STATUS_APPLIED
    EXPECT_DWORD g_queue_order, 0
    EXPECT_DWORD g_queue_order+4, 1
    EXPECT_DWORD hook_installed, 0
    jmp .finish

.bad_argv:
    mov dword [rel fail_count], 1001
    mov dword [rel first_fail], 1001
    jmp .free_finish
.no_argv:
    mov dword [rel fail_count], 1000
    mov dword [rel first_fail], 1000
    jmp .exit
.finish:
    call identity_runtime_tidy
.free_finish:
    mov rcx, [rel argv_ptr]
    test rcx, rcx
    jz .exit
    call [__imp_LocalFree]
.exit:
    ; 进程窗口子系统无控制台；用首个失败检查点作为退出码便于脚本定位。
    mov ecx, [rel first_fail]
    test ecx, ecx
    jnz .have_code
    mov ecx, [rel fail_count]
.have_code:
    call [__imp_ExitProcess]
    int3
