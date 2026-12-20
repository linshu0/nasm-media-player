; ============================================================
; 文本策略：文本/路径容量与转换结果（除 *_BYTES 外，容量均含末尾 UTF-16 NUL）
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

section .text

; rcx=NUL 结尾 UTF-16 路径。返回 eax=1 表示非空且可完整存入运行期路径槽；
; 0 表示空、无效或过长。路径策略不提供截断前缀。
media_path_fits_storage:
    sub rsp, 0x28
    test rcx, rcx
    jz .no
    cmp word [rcx], 0
    je .no
    call [__imp_lstrlenW]
    test eax, eax
    jle .no
    cmp eax, MEDIA_PATH_CAPACITY_CHARS
    jae .no
    mov eax, 1
    add rsp, 0x28
    ret
.no:
    xor eax, eax
    add rsp, 0x28
    ret
