; F-19 隔离回归：直接包含生产转换函数和路径判定函数。
bits 64
default rel

extern __imp_MultiByteToWideChar
extern __imp_IsDBCSLeadByteEx
extern __imp_lstrlenW
extern __imp_lstrcmpiW
extern __imp_GlobalAlloc
extern __imp_GlobalFree
extern __imp_ExitProcess

%include "media_text_policy.inc"
%include "tags.inc"

section .data
; audio_format_label 仅被链接解析，本测试不调用；满足 tags.inc 的静态引用。
g_pBASS_ChannelGetTags: dq 0
s_ext_mp3:  dw 0
s_ext_wav:  dw 0
s_ext_flac: dw 0
s_ext_ogg:  dw 0
s_ext_m4a:  dw 0
s_ext_aac:  dw 0
s_ext_wma:  dw 0
s_ext_ape:  dw 0
s_ext_opus: dw 0
s_ext_aiff: dw 0
s_ext_aif:  dw 0
s_fmt_mp3:  dw 0
s_fmt_wav:  dw 0
s_fmt_flac: dw 0
s_fmt_ogg:  dw 0
s_fmt_m4a:  dw 0
s_fmt_aac:  dw 0
s_fmt_wma:  dw 0
s_fmt_ape:  dw 0
s_fmt_opus: dw 0
s_fmt_aiff: dw 0

bad_utf8:      db 0xC3, 0x28
embedded_utf8: db 'A', 0, 'B'
exact_utf8:    times 259 db 'A'
long_utf8:     times 260 db 'A'
long_bad_tail: times 259 db 'A'
               db 0xC3, 0x28
nul_text:      db 'A', 0
utf16_orphan:  dw 0x0041, 0xD800
utf16_empty:   dw 0x0041, 0
utf16_embedded: dw 'A', 0, 'B'
utf16_pair:    dw 0x0041, 0xD83D, 0xDE00
utf16_odd:     dw 0x0041
               db 0
path_max:      times MEDIA_PATH_CAPACITY_CHARS-1 dw 'A'
               dw 0
path_over:     times MEDIA_PATH_CAPACITY_CHARS dw 'A'
               dw 0
empty_path:    dw 0

section .bss
dest: resb 2048

section .text
global test_entry
test_entry:
    sub rsp, 0x28

    ; 1：零长度源是 EMPTY，目标必须终止。
    mov word [rel dest], 0x41
    mov ecx, CP_UTF8
    lea rdx, [rel bad_utf8]
    xor r8d, r8d
    lea r9, [rel dest]
    mov r10d, TAG_TITLE_CAPACITY_CHARS
    call tag_mb_to_wide_len
    cmp eax, TAG_CONVERT_EMPTY
    jne .fail1
    cmp word [rel dest], 0
    jne .fail1

    ; 2：非法 UTF-8 是编码错误，不能由替换字符掩盖。
    mov word [rel dest], 0x41
    mov ecx, CP_UTF8
    lea rdx, [rel bad_utf8]
    mov r8d, 2
    lea r9, [rel dest]
    mov r10d, TAG_TITLE_CAPACITY_CHARS
    call tag_mb_to_wide_len
    cmp eax, TAG_CONVERT_INVALID_ENCODING
    jne .fail2
    cmp word [rel dest], 0
    jne .fail2

    ; 3：字节 NUL 后有内容表示嵌入 NUL。
    mov ecx, CP_UTF8
    lea rdx, [rel embedded_utf8]
    mov r8d, 3
    lea r9, [rel dest]
    mov r10d, TAG_TITLE_CAPACITY_CHARS
    call tag_mb_to_wide_len
    cmp eax, TAG_CONVERT_EMBEDDED_NUL
    jne .fail3
    cmp word [rel dest], 0
    jne .fail3

    ; 4：恰好 259 个 ASCII 可完整存入 260 WCHAR 槽。
    mov ecx, CP_UTF8
    lea rdx, [rel exact_utf8]
    mov r8d, 259
    lea r9, [rel dest]
    mov r10d, TAG_TITLE_CAPACITY_CHARS
    call tag_mb_to_wide_len
    cmp eax, TAG_CONVERT_OK
    jne .fail4
    cmp word [rel dest+518], 0
    jne .fail4

    ; 5：第 260 个字符触发显式截断，仍保留 NUL 终止。
    mov ecx, CP_UTF8
    lea rdx, [rel long_utf8]
    mov r8d, 260
    lea r9, [rel dest]
    mov r10d, TAG_TITLE_CAPACITY_CHARS
    call tag_mb_to_wide_len
    cmp eax, TAG_CONVERT_TRUNCATED
    jne .fail5
    cmp word [rel dest+518], 0
    jne .fail5

    ; 6：孤立高代理项不是合法 UTF-16。
    mov ecx, 0
    lea rcx, [rel utf16_orphan]
    mov edx, 4
    lea r8, [rel dest]
    mov r9d, 1
    mov r10d, TAG_TITLE_CAPACITY_CHARS
    call tag_utf16_to_wide
    cmp eax, TAG_CONVERT_INVALID_ENCODING
    jne .fail6
    cmp word [rel dest], 0
    jne .fail6

    ; 7：UTF-16 的 NUL 后跟实质内容同样拒绝。
    lea rcx, [rel utf16_empty]
    mov edx, 4
    lea r8, [rel dest]
    mov r9d, 1
    mov r10d, TAG_TITLE_CAPACITY_CHARS
    call tag_utf16_to_wide
    cmp eax, TAG_CONVERT_OK
    jne .fail7
    ; 上面是普通终止情形；再用 A,NUL,B 验证嵌入情形。
    mov word [rel dest], 0x41
    lea rcx, [rel utf16_embedded]
    mov edx, 6
    lea r8, [rel dest]
    mov r9d, 1
    mov r10d, TAG_TITLE_CAPACITY_CHARS
    call tag_utf16_to_wide
    cmp eax, TAG_CONVERT_EMBEDDED_NUL
    jne .fail7
    cmp word [rel dest], 0
    jne .fail7

    ; 8：合法代理对完整复制。
    lea rcx, [rel utf16_pair]
    mov edx, 6
    lea r8, [rel dest]
    mov r9d, 1
    mov r10d, TAG_TITLE_CAPACITY_CHARS
    call tag_utf16_to_wide
    cmp eax, TAG_CONVERT_OK
    jne .fail8
    cmp word [rel dest+2], 0xD83D
    jne .fail8
    cmp word [rel dest+4], 0xDE00
    jne .fail8

    ; 9：只容 1 WCHAR 时不能留下半个代理对。
    lea rcx, [rel utf16_pair+2]
    mov edx, 4
    lea r8, [rel dest]
    mov r9d, 1
    mov r10d, 2
    call tag_utf16_to_wide
    cmp eax, TAG_CONVERT_TRUNCATED
    jne .fail9
    cmp word [rel dest], 0
    jne .fail9

    ; 10：奇数字节 UTF-16 是编码错误。
    lea rcx, [rel utf16_odd]
    mov edx, 3
    lea r8, [rel dest]
    mov r9d, 1
    mov r10d, TAG_TITLE_CAPACITY_CHARS
    call tag_utf16_to_wide
    cmp eax, TAG_CONVERT_INVALID_ENCODING
    jne .fail10

    ; 11：旧的 NUL 结尾入口同样返回状态并终止。
    mov ecx, CP_UTF8
    lea rdx, [rel nul_text]
    lea r8, [rel dest]
    mov r9d, TAG_TITLE_CAPACITY_CHARS
    call tag_mb_to_wide
    cmp eax, TAG_CONVERT_OK
    jne .fail11
    cmp word [rel dest], 'A'
    jne .fail11
    cmp word [rel dest+2], 0
    jne .fail11

    ; 12：运行期路径容量含 NUL，519 个字符可完整保存。
    lea rcx, [rel path_max]
    call media_path_fits_storage
    cmp eax, 1
    jne .fail12

    ; 13：520 个字符必须拒绝，不能截成字符串去打开。
    lea rcx, [rel path_over]
    call media_path_fits_storage
    test eax, eax
    jnz .fail13

    ; 14：空路径也拒绝。
    lea rcx, [rel empty_path]
    call media_path_fits_storage
    test eax, eax
    jnz .fail14

    ; 15：传统代码页超过显示容量时同样显式截断。
    mov ecx, CP_ACP
    lea rdx, [rel long_utf8]
    mov r8d, 260
    lea r9, [rel dest]
    mov r10d, TAG_TITLE_CAPACITY_CHARS
    call tag_mb_to_wide_len
    cmp eax, TAG_CONVERT_TRUNCATED
    jne .fail15
    cmp word [rel dest+518], 0
    jne .fail15

    ; 16：非法 UTF-8 位于容量边界之后也必须报编码错误，不能先截断后掩盖。
    mov ecx, CP_UTF8
    lea rdx, [rel long_bad_tail]
    mov r8d, 261
    lea r9, [rel dest]
    mov r10d, TAG_TITLE_CAPACITY_CHARS
    call tag_mb_to_wide_len
    cmp eax, TAG_CONVERT_INVALID_ENCODING
    jne .fail16
    cmp word [rel dest], 0
    jne .fail16

    xor ecx, ecx
    call [__imp_ExitProcess]
.fail1:  mov ecx, 1
          jmp .exit
.fail2:  mov ecx, 2
          jmp .exit
.fail3:  mov ecx, 3
          jmp .exit
.fail4:  mov ecx, 4
          jmp .exit
.fail5:  mov ecx, 5
          jmp .exit
.fail6:  mov ecx, 6
          jmp .exit
.fail7:  mov ecx, 7
          jmp .exit
.fail8:  mov ecx, 8
          jmp .exit
.fail9:  mov ecx, 9
          jmp .exit
.fail10: mov ecx, 10
          jmp .exit
.fail11: mov ecx, 11
          jmp .exit
.fail12: mov ecx, 12
          jmp .exit
.fail13: mov ecx, 13
          jmp .exit
.fail14: mov ecx, 14
          jmp .exit
.fail15: mov ecx, 15
          jmp .exit
.fail16: mov ecx, 16
.exit:
    call [__imp_ExitProcess]
