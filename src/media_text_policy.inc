; ============================================================
; ：文本/路径容量与转换结果（除 *_BYTES 外，容量均含末尾 UT NUL）
; ============================================================
; 运行期完整媒体路径和既有磁盘路径字段是两套契约；不得用扩大磁盘字段来
; 解决运行期路径问题。以下数值只命名现状，不改变任何持久化格式/版本。
MEDIA_PATH_CAPACITY_CHARS equ 520
MEDIA_STORED_PATH_CAPACITY_CHARS equ 260
TAG_TITLE_CAPACITY_CHARS equ 260
TAG_ARTIST_CAPACITY_CHARS equ 260
TAG_ALBUM_CAPACITY_CHARS equ 260
SEARCH_TERM_CAPACITY_CHARS equ 64
SEARCH_HISTORY_TERM_CAPACITY_CHARS equ 64
LYRIC_DISPLAY_LINE_CAPACITY_CHARS equ 256
LYRIC_PERSISTENT_SLOT_BYTES equ 4096

; 标签转换返回值。成功和“已截断但仍以 NUL 终止”是两种结果，调用者必须
; 显式判断；非法编码、嵌入 NUL 与参数错误均将目标置为空串。
TAG_CONVERT_OK equ 0
TAG_CONVERT_EMPTY equ 1
TAG_CONVERT_TRUNCATED equ 2
TAG_CONVERT_INVALID_ENCODING equ 3
TAG_CONVERT_EMBEDDED_NUL equ 4
TAG_CONVERT_BAD_ARGUMENT equ 5

; ：UT 路径校验和比较/哈希投影的单一契约。长度均以 UT
; 码元计且不含终止 NUL；路径允许的最大内容长度为 519。FNV 常量只定义在
; 这里，所有路径身份哈希必须继续逐 UT 码元执行 FNV-1a 64。
MEDIA_PATH_MAX_CONTENT_CHARS equ MEDIA_PATH_CAPACITY_CHARS - 1
MEDIA_TEXT_OK equ 0
MEDIA_TEXT_EMPTY equ 1
MEDIA_TEXT_TOO_LONG equ 2
MEDIA_TEXT_EMBEDDED_NUL equ 3
MEDIA_TEXT_INVALID_UTF16 equ 4
MEDIA_TEXT_BAD_ARGUMENT equ 5
MEDIA_PATH_FNV64_OFFSET equ 0xCBF29CE484222325
MEDIA_PATH_FNV64_PRIME equ 0x00000100000001B3

section .text

; rcx=UT 文本，edx=显式码元数（不含终止 NUL），r8d=允许的最大码元数。
; 返回 MEDIA_TEXT_*。这是唯一做长度、嵌入 NUL 与代理对校验的入口；
; 空文本和无结束符的裸跨度均须显式传入长度，不能靠截断掩盖错误。
media_utf16_validate_span:
    test rcx, rcx
    jz .bad
    test edx, edx
    js .bad
    test r8d, r8d
    js .bad
    cmp edx, r8d
    ja .too_long
    test edx, edx
    jz .empty
    xor r11d, r11d
.loop:
    movzx eax, word [rcx+r11*2]
    test eax, eax
    jz .embedded_nul
    cmp eax, 0xD800
    jb .regular
    cmp eax, 0xDBFF
    jbe .high
    cmp eax, 0xDFFF
    jbe .invalid
.regular:
    inc r11d
    cmp r11d, edx
    jb .loop
    mov eax, MEDIA_TEXT_OK
    ret
.high:
    lea r10d, [r11d+1]
    cmp r10d, edx
    jae .invalid
    movzx eax, word [rcx+r10*2]
    cmp eax, 0xDC00
    jb .invalid
    cmp eax, 0xDFFF
    ja .invalid
    add r11d, 2
    cmp r11d, edx
    jb .loop
    mov eax, MEDIA_TEXT_OK
    ret
.too_long:
    mov eax, MEDIA_TEXT_TOO_LONG
    ret
.embedded_nul:
    mov eax, MEDIA_TEXT_EMBEDDED_NUL
    ret
.invalid:
    mov eax, MEDIA_TEXT_INVALID_UTF16
    ret
.empty:
    mov eax, MEDIA_TEXT_EMPTY
    ret
.bad:
    mov eax, MEDIA_TEXT_BAD_ARGUMENT
    ret

; rcx=NUL 结尾 UT 文本，edx=允许的最大码元数，r8=长度输出（可为空）。
; 在 max+1 个码元窗口内查找结束符，再交由上面的显式跨度入口校验。
; NUL 结尾接口以首个 NUL 为结束符；调用方若还持有原始字节长度，必须先调用
; media_utf16_validate_span，才能发现 NUL 后的实质内容。
media_utf16_measure_bounded:
    push rbx
    sub rsp, 0x30
    mov rbx, r8
    test rcx, rcx
    jz .bad
    test edx, edx
    js .bad
    mov [rsp+0x20], rcx
    mov [rsp+0x28], edx
    xor r9d, r9d
.scan:
    cmp r9d, edx
    ja .too_long
    mov r10, [rsp+0x20]
    cmp word [r10+r9*2], 0
    je .found
    cmp r9d, edx
    jae .too_long
    inc r9d
    jmp .scan
.found:
    mov [rsp+0x24], r9d
    mov rcx, r10
    mov edx, r9d
    mov r8d, [rsp+0x28]
    call media_utf16_validate_span
    test rbx, rbx
    jz .status
    mov r11d, [rsp+0x24]
    mov [rbx], r11d
.status:
    cmp eax, MEDIA_TEXT_OK
    jne .ret
.ret:
    add rsp, 0x30
    pop rbx
    ret
.too_long:
    mov eax, MEDIA_TEXT_TOO_LONG
    add rsp, 0x30
    pop rbx
    ret
.bad:
    mov eax, MEDIA_TEXT_BAD_ARGUMENT
    add rsp, 0x30
    pop rbx
    ret

; ecx=一个 UT 码元，eax=比较/哈希投影。只改变 eax；唯一投影规则是
; 反斜杠改为斜杠、仅 ASCII A..Z 改为小写。非 ASCII 大小写和代理项保持原值。
media_path_project_unit:
    mov eax, ecx
    cmp eax, 0x5C
    jne .slash_done
    mov eax, 0x2F
.slash_done:
    cmp eax, 'A'
    jb .done
    cmp eax, 'Z'
    ja .done
    add eax, 0x20
.done:
    ret

; rcx/a、rdx/b=NUL 结尾路径，r8d=最大码元数。两侧先经同一长度/UT
; 校验，再逐码元投影比较。任一无效或超长均不相等；返回 1/0。
media_path_compare_bounded:
    push rbx
    push rsi
    push rdi
    sub rsp, 0x30
    mov rsi, rcx
    mov rdi, rdx
    mov ebx, r8d
    mov edx, ebx
    lea r8, [rsp+0x20]
    call media_utf16_measure_bounded
    cmp eax, MEDIA_TEXT_OK
    jne .no
    mov rcx, rdi
    mov edx, ebx
    lea r8, [rsp+0x24]
    call media_utf16_measure_bounded
    cmp eax, MEDIA_TEXT_OK
    jne .no
    mov ebx, [rsp+0x20]
    cmp ebx, [rsp+0x24]
    jne .no
    xor r10d, r10d
.loop:
    cmp r10d, ebx
    jae .yes
    movzx ecx, word [rsi+r10*2]
    call media_path_project_unit
    mov r11d, eax
    movzx ecx, word [rdi+r10*2]
    call media_path_project_unit
    cmp r11d, eax
    jne .no
    inc r10d
    jmp .loop
.yes:
    mov eax, 1
    jmp .ret
.no:
    xor eax, eax
.ret:
    add rsp, 0x30
    pop rdi
    pop rsi
    pop rbx
    ret

; rcx=当前 FNV-1a 64 值，edx=原始 UT 码元，rax=吸收后的值。
; 路径比较和身份哈希都调用 media_path_project_unit；FNV 仍按原算法逐码元。
media_path_hash_fnv1a64_unit:
    sub rsp, 0x28
    mov r8, rcx
    mov ecx, edx
    call media_path_project_unit
    xor rax, r8
    mov rcx, MEDIA_PATH_FNV64_PRIME
    imul rax, rcx
    add rsp, 0x28
    ret

; rcx=NUL 结尾 UT 路径。返回 eax=1 表示非空且可完整存入运行期路径槽；
; 0 表示空、无效或过长。路径策略不提供截断前缀。
media_path_fits_storage:
    sub rsp, 0x28
    test rcx, rcx
    jz .no
    mov edx, MEDIA_PATH_MAX_CONTENT_CHARS
    xor r8d, r8d
    call media_utf16_measure_bounded
    cmp eax, MEDIA_TEXT_OK
    jne .no
    mov eax, 1
    add rsp, 0x28
    ret
.no:
    xor eax, eax
    add rsp, 0x28
    ret
