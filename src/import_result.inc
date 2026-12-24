; ============================================================
; : explicit import outcomes and batch classification
; ============================================================
; These values are the return contract of import_audio_path.  They do not
; replace the older IMPORT_TASK_RESULT_* values returned by the tracked batch
; wrapper, which remain 0/1/2/3 for  compatibility.

IMPORT_RESULT_SUCCESS            equ 0
IMPORT_RESULT_DUPLICATE          equ 1
IMPORT_RESULT_LIBRARY_FULL       equ 2
IMPORT_RESULT_PATH_INVALID       equ 3
IMPORT_RESULT_PATH_TOO_LONG      equ 4
IMPORT_RESULT_FILE_MISSING       equ 5
IMPORT_RESULT_FILE_UNREADABLE    equ 6
IMPORT_RESULT_FORMAT_UNSUPPORTED equ 7
IMPORT_RESULT_DECODE_FAILED      equ 8
IMPORT_RESULT_BASS_UNAVAILABLE   equ 9
IMPORT_RESULT_IO_ERROR           equ 10
IMPORT_RESULT_UNKNOWN            equ 11
IMPORT_RESULT_COUNT              equ 12

global import_result_from_path_status
global import_result_from_bass_open
global import_result_reset_batch, import_result_record_batch
global import_result_batch_count, import_result_last

section .bss align=4
g_import_result_batch_counts resd IMPORT_RESULT_COUNT
g_import_result_last          resd 1

section .text

; ecx = MEDIA_TEXT_* returned while validating a NUL-terminated path.
import_result_from_path_status:
    cmp ecx, MEDIA_TEXT_OK
    je .success
    cmp ecx, MEDIA_TEXT_TOO_LONG
    je .too_long
    mov eax, IMPORT_RESULT_PATH_INVALID
    ret
.too_long:
    mov eax, IMPORT_RESULT_PATH_TOO_LONG
    ret
.success:
    mov eax, IMPORT_RESULT_SUCCESS
    ret

; ecx = BASS_ErrorGetCode after a failed StreamCreateFile.
; edx = GetFileAttributesW result for the same path (-1 when unavailable).
; r8d = GetLastError immediately after that attribute query.
; BASS exposes one aggregate FILEOPEN code, so this function reports only the
; distinctions supported by the BASS code plus Win32's path query.  Other
; native codes stay UNKNOWN rather than guessing at decoder internals.
import_result_from_bass_open:
    cmp ecx, 2                      ; BASS_ERROR_FILEOPEN
    je .file_open
    cmp ecx, 27                     ; BASS_ERROR_NOTFILE
    je .unsupported
    cmp ecx, 41                     ; BASS_ERROR_FILEFORM
    je .unsupported
    cmp ecx, 44                     ; BASS_ERROR_CODEC
    je .unsupported
    cmp ecx, 38                     ; BASS_ERROR_DECODE
    je .decode
    mov eax, IMPORT_RESULT_UNKNOWN
    ret
.unsupported:
    mov eax, IMPORT_RESULT_FORMAT_UNSUPPORTED
    ret
.decode:
    mov eax, IMPORT_RESULT_DECODE_FAILED
    ret
.file_open:
    cmp edx, -1
    jne .unreadable
    cmp r8d, 2                      ; ERROR_FILE_NOT_FOUND
    je .missing
    cmp r8d, 3                      ; ERROR_PATH_NOT_FOUND
    je .missing
    cmp r8d, 123                    ; ERROR_INVALID_NAME
    je .invalid_path
    cmp r8d, 161                    ; ERROR_BAD_PATHNAME
    je .invalid_path
    cmp r8d, 206                    ; ERROR_FILENAME_EXCED_RANGE
    je .too_long
    cmp r8d, 5                      ; ERROR_ACCESS_DENIED
    je .unreadable
    cmp r8d, 32                     ; ERROR_SHARING_VIOLATION
    je .unreadable
    cmp r8d, 33                     ; ERROR_LOCK_VIOLATION
    je .unreadable
    mov eax, IMPORT_RESULT_IO_ERROR
    ret
.missing:
    mov eax, IMPORT_RESULT_FILE_MISSING
    ret
.invalid_path:
    mov eax, IMPORT_RESULT_PATH_INVALID
    ret
.too_long:
    mov eax, IMPORT_RESULT_PATH_TOO_LONG
    ret
.unreadable:
    mov eax, IMPORT_RESULT_FILE_UNREADABLE
    ret

; Batch counters are separate from 's unchanged 32-byte snapshot.  The
; caller resets them at the same boundary as import_task_reset.
import_result_reset_batch:
    mov dword [rel g_import_result_last], IMPORT_RESULT_UNKNOWN
    xor eax, eax
.loop:
    cmp eax, IMPORT_RESULT_COUNT
    jge .done
    lea rdx, [rel g_import_result_batch_counts]
    mov dword [rdx+rax*4], 0
    inc eax
    jmp .loop
.done:
    ret

; ecx = IMPORT_RESULT_*. Invalid values are ignored.
import_result_record_batch:
    cmp ecx, IMPORT_RESULT_COUNT
    jae .done
    mov [rel g_import_result_last], ecx
    lea rdx, [rel g_import_result_batch_counts]
    inc dword [rdx+rcx*4]
.done:
    ret

; Return the detailed result most recently consumed by the batch wrapper.
; This does not alter the wrapper's legacy 0/1/2/3 return value.
import_result_last:
    mov eax, [rel g_import_result_last]
    ret

; ecx = IMPORT_RESULT_*. Return the current batch count, or zero if invalid.
import_result_batch_count:
    xor eax, eax
    cmp ecx, IMPORT_RESULT_COUNT
    jae .done
    lea rdx, [rel g_import_result_batch_counts]
    mov eax, [rdx+rcx*4]
.done:
    ret
