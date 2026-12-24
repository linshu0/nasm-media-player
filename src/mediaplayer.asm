; ============================================================
; 媒体播放器 · 纯 NASM x64 / Win32 原生界面
; M0：自定义标题栏、系统主题、HarmonyOS 字体、Fluent 图标
; 仅使用 Windows 系统库，不依赖 .NET / WinUI 运行时
; ============================================================
bits 64
default rel

; 功能开关：桌面歌词模块已完成基础实现，但按要求暂不启用；
; 代码和接口保留在 desktollyrics.inc，后续把该值改为 1 即可重新接入。
%define ENABLE_DESKTOP_LYRICS 0

%macro IMPORT 1
    extern __imp_%1
%endmacro

; kernel32
IMPORT ExitProcess
IMPORT GetModuleHandleW
IMPORT GetModuleFileNameW
IMPORT lstrcpyW
IMPORT lstrcatW
IMPORT lstrlenW
IMPORT lstrcmpiW
IMPORT lstrcpynW
IMPORT CompareStringOrdinal
IMPORT MultiByteToWideChar
IMPORT IsDBCSLeadByteEx
IMPORT LoadLibraryW
IMPORT FreeLibrary
IMPORT GetProcAddress
IMPORT GetCommandLineW
IMPORT CommandLineToArgvW
IMPORT LocalFree
IMPORT CreateMutexW
IMPORT GetLastError
IMPORT Sleep
IMPORT GetTickCount64
IMPORT GetLocalTime
IMPORT GetCurrentProcessId
; user32
; 修复 10F：SetProcessDpiAwarenessContext / GetDpiForWindow / GetDpiForSystem
; 不再静态导入，改为启动时 GetProcAddress 动态解析并提供旧系统回退
IMPORT GetDC
IMPORT ReleaseDC
IMPORT GetDeviceCaps
IMPORT RegisterClassExW
IMPORT CreateWindowExW
IMPORT ShowWindow
IMPORT UpdateWindow
IMPORT GetMessageW
IMPORT TranslateMessage
IMPORT DispatchMessageW
IMPORT DefWindowProcW
IMPORT ImmGetContext
IMPORT ImmReleaseContext
IMPORT ImmGetCompositionStringW
IMPORT ImmSetCompositionWindow
IMPORT RoInitialize
IMPORT RoUninitialize
IMPORT RoGetActivationFactory
IMPORT WindowsCreateString
IMPORT WindowsDeleteString
IMPORT GetEnvironmentVariableW
IMPORT SetMapMode
IMPORT SetWindowExtEx
IMPORT SetViewportExtEx
IMPORT InitCommonControlsEx
IMPORT PostQuitMessage
IMPORT BeginPaint
IMPORT EndPaint
IMPORT InvalidateRect
IMPORT IntersectClipRect
IMPORT SelectClipRgn
IMPORT GetClientRect
IMPORT SystemParametersInfoW
IMPORT SetWindowPos
IMPORT GetWindowRect
IMPORT IsIconic
IMPORT LoadCursorW
IMPORT LoadIconW
IMPORT ScreenToClient
IMPORT IsZoomed
IMPORT IsWindowEnabled
IMPORT GetCapture
IMPORT SetForegroundWindow
IMPORT MessageBoxW
IMPORT TrackMouseEvent
IMPORT SetTimer
IMPORT KillTimer
IMPORT PostMessageW
IMPORT SetFocus
IMPORT OpenClipboard
IMPORT GetClipboardData
IMPORT GlobalLock
IMPORT GlobalUnlock
IMPORT GlobalAlloc
IMPORT GlobalFree
IMPORT VirtualAlloc
IMPORT VirtualFree
IMPORT CloseClipboard
IMPORT GetKeyState
IMPORT GetAsyncKeyState
IMPORT PeekMessageW
IMPORT SetCapture
IMPORT ReleaseCapture
IMPORT RegisterHotKey
IMPORT UnregisterHotKey
IMPORT DrawTextW
IMPORT DestroyWindow
IMPORT GetSystemMetrics
IMPORT MonitorFromRect
IMPORT GetMonitorInfoW
IMPORT wsprintfW
IMPORT GetOpenFileNameW
IMPORT GetSaveFileNameW
IMPORT CreateFileW
IMPORT ReadFile
IMPORT SetFilePointer
IMPORT WriteFile
IMPORT FlushFileBuffers
IMPORT CloseHandle
IMPORT DeleteFileW
IMPORT MoveFileExW
IMPORT FindFirstFileW
IMPORT FindNextFileW
IMPORT FindClose
IMPORT GetFileAttributesW
IMPORT GetFullPathNameW
IMPORT GetFileSize
IMPORT GetFileSizeEx
IMPORT DragAcceptFiles
IMPORT DragQueryFileW
IMPORT DragFinish
; dialogs / text controls
IMPORT DialogBoxParamW
IMPORT EndDialog
IMPORT GetDlgItem
IMPORT GetDlgItemTextW
IMPORT SetDlgItemTextW
IMPORT SetWindowTextW
IMPORT SendDlgItemMessageW
; gdi32
IMPORT AddFontResourceExW
IMPORT RemoveFontResourceExW
IMPORT GetFontResourceInfoW
IMPORT GetTextFaceW
IMPORT GetGlyphIndicesW
IMPORT CreateFontW
IMPORT DeleteObject
IMPORT SelectObject
IMPORT CreateCompatibleDC
IMPORT CreateCompatibleBitmap
IMPORT DeleteDC
IMPORT BitBlt
IMPORT SetTextColor
IMPORT SetBkMode
IMPORT CreateSolidBrush
IMPORT CreatePen
IMPORT FillRect
IMPORT RoundRect
IMPORT Ellipse
IMPORT GetStockObject
IMPORT SetBkColor
IMPORT CreateRoundRectRgn
; user32 extra
IMPORT CreatePopupMenu
IMPORT AppendMenuW
IMPORT TrackPopupMenuEx
IMPORT DestroyMenu
IMPORT GetCursorPos
; shell32 / ole32
IMPORT SHBrowseForFolderW
IMPORT SHGetPathFromIDListW
IMPORT Shell_NotifyIconW
IMPORT CreateStreamOnHGlobal
IMPORT SHCreateMemStream
IMPORT CoTaskMemFree
IMPORT CoInitializeEx
IMPORT CoUninitialize
; advapi32
IMPORT RegOpenKeyExW
IMPORT RegQueryValueExW
IMPORT RegCloseKey
; dwmapi
IMPORT DwmSetWindowAttribute
; gdiplus
IMPORT GdiplusStartup
IMPORT GdiplusShutdown
IMPORT GdipCreateBitmapFromFile
IMPORT GdipGetImageHeight
IMPORT GdipGetImageWidth
IMPORT GdipGetImageThumbnail
IMPORT GdipCreateBitmapFromStream
IMPORT GdipDisposeImage
IMPORT GdipCreateFromHDC
IMPORT GdipDeleteGraphics
IMPORT GdipSetInterpolationMode
IMPORT GdipDrawImageRectI
IMPORT GdipFillEllipseI
IMPORT GdipCreateSolidFill
IMPORT GdipDeleteBrush
IMPORT GdipSetSmoothingMode
IMPORT GdipSetPixelOffsetMode
IMPORT GdipSetClipHrgn
IMPORT GdipResetClip

%include "media_text_policy.inc"
%include "dialog_defaults.inc"

; ---------- Win32 常量 ----------
TITLEBAR_H      equ 42
SIDEBAR_W       equ 240
TOOLBAR_H       equ 48
TABLE_HEAD_H    equ 32
ROW_H           equ 42
PLAYER_H        equ 68
CAPTION_BTN_W   equ 46
MIN_WIN_W       equ 1100
MIN_WIN_H       equ 700
MAX_USER_PLAYLISTS equ 8
VIEW_USER_BASE  equ 8
VIEW_MAX        equ 16
VIEW_SETTINGS   equ 16
PLAYLIST_TRACK_STRIDE equ 256
SET_SEG_W       equ 72
SET_SEG_H       equ 30
SET_SEG_GAP     equ 2
SET_SEG_TOTAL   equ SET_SEG_W*3+SET_SEG_GAP*4

WM_NCCALCSIZE   equ 0x0083
WM_NCHITTEST    equ 0x0084
WM_GETMINMAXINFO equ 0x0024
WM_ERASEBKGND   equ 0x0014
WM_SIZE         equ 0x0005
WM_PAINT        equ 0x000F
WM_MOUSEMOVE    equ 0x0200
WM_MOUSEWHEEL   equ 0x020A
WM_MOUSELEAVE   equ 0x02A3
WM_KILLFOCUS    equ 0x0008
WM_CANCELMODE   equ 0x001F
WM_CAPTURECHANGED equ 0x0215
WM_COMMAND      equ 0x0111
WM_CONTEXTMENU  equ 0x007B
WM_LBUTTONDOWN  equ 0x0201
WM_LBUTTONDBLCLK equ 0x0203
WM_RBUTTONUP    equ 0x0205
WM_TIMER        equ 0x0113
WM_SETTINGCHANGE equ 0x001A
WM_KEYDOWN      equ 0x0100
WM_SYSKEYDOWN   equ 0x0104
VK_RETURN       equ 0x0D
VK_CONTROL      equ 0x11
VK_MENU         equ 0x12
VK_SHIFT        equ 0x10
VK_ESCAPE       equ 0x1B
VK_SPACE        equ 0x20
VK_UP           equ 0x26
VK_DOWN         equ 0x28
VK_A            equ 0x41
VK_Z            equ 0x5A
VK_F            equ 0x46
VK_V            equ 0x56
VK_F5           equ 0x74
VK_DELETE       equ 0x2E
WM_CHAR         equ 0x0102
WM_IME_CHAR     equ 0x0286
WM_IME_STARTCOMPOSITION equ 0x010D
WM_IME_ENDCOMPOSITION   equ 0x010E
WM_IME_COMPOSITION      equ 0x010F
WM_IME_SETCONTEXT       equ 0x0281
WM_SMTC_BUTTON          equ 0x8011
WM_APP_FILE_STATE_SCAN  equ 0x8001
WM_DPICHANGED           equ 0x02E0
WM_HOTKEY       equ 0x0312
WM_APPCOMMAND   equ 0x0319
WM_PASTE        equ 0x0302
WM_LBUTTONUP    equ 0x0202
WM_RBUTTONDOWN  equ 0x0204
WM_DROPFILES    equ 0x0233
WM_CLOSE        equ 0x0010
WM_DESTROY      equ 0x0002
WM_QUERYENDSESSION equ 0x0011
WM_ENDSESSION   equ 0x0016
TRAY_CALLBACK   equ 0x8010
NIN_SELECT      equ 0x0400
NIN_KEYSELECT   equ 0x0401
NIN_BALLOONSHOW equ 0x0402
NIN_BALLOONHIDE equ 0x0403
NIN_BALLOONTIMEOUT equ 0x0404
NIN_BALLOONUSERCLICK equ 0x0405
NIN_POPUPOPEN   equ 0x0406
NIN_POPUPCLOSE  equ 0x0407
NOTIFYICON_VERSION_4 equ 4
NIM_SETVERSION  equ 4
TPM_RIGHTBUTTON equ 0x0002

SW_SHOW         equ 5
SW_MINIMIZE     equ 6
SW_MAXIMIZE     equ 3
SW_RESTORE      equ 9
SRCCOPY         equ 0x00CC0020
TRANSPARENT     equ 1
DT_SINGLELINE   equ 0x00000020
DT_VCENTER      equ 0x00000004
DT_CENTER       equ 0x00000001
DT_RIGHT        equ 0x00000002
DT_NOPREFIX     equ 0x00000800
DT_END_ELLIPSIS equ 0x00008000
FLAG_LEFT       equ DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS
FLAG_CENTER     equ FLAG_LEFT | DT_CENTER
FLAG_RIGHT      equ FLAG_LEFT | DT_RIGHT
CLEARTYPE_QUALITY equ 5
HKEY_CURRENT_USER equ 0x80000001
KEY_READ        equ 0x20019
DWMWA_USE_IMMERSIVE_DARK_MODE equ 20
DWMWA_WINDOW_CORNER_PREFERENCE equ 33
DWMWCP_ROUND    equ 2
DWMSBT_MAINWINDOW equ 2
DWMWA_SYSTEMBACKDROP_TYPE equ 38

TME_LEAVE       equ 0x00000002

%macro SET_TEXT 4
    mov rax, [rel %1]
    mov [rel g_txt_font], rax
    mov eax, [rel %2]
    mov [rel g_txt_color], eax
    mov dword [rel g_txt_flags], %3
    mov dword [rel g_txt_h], %4
%endmacro

%macro TXT 4
    lea rcx, [rel %1]
    mov edx, %2
    mov r8d, %3
    mov r9d, %4
    call text_line
%endmacro

; ---------- 全局变量 ----------
section .data
; 单实例互斥体名：Local\MediaPlayer_<数据目录哈希>
s_mutex_fmt:
    dw 'L','o','c','a','l',0x005C,'M','e','d','i','a','P','l','a','y','e','r','_','%','0','8','X',0

s_app_path_error:
    dw 0x7A0B, 0x5E8F, 0x8DEF, 0x5F84, 0x65E0, 0x6548, 0x6216, 0x8FC7
    dw 0x957F, 0xFF0C, 0x65E0, 0x6CD5, 0x5B89, 0x5168, 0x542F, 0x52A8, 0x3002, 0

s_file_state_missing:
    dw 0x6587, 0x4EF6, 0x4E0D, 0x5B58, 0x5728, 0x0000
s_file_state_unavailable:
    dw 0x4E0D, 0x53EF, 0x8BBF, 0x95EE, 0x0000
s_file_state_permission:
    dw 0x65E0, 0x8BBF, 0x95EE, 0x6743, 0x9650, 0x0000
s_file_state_unknown:
    dw 0x72B6, 0x6001, 0x672A, 0x77E5, 0x0000

%define ICON_GLYPH_MAP_COUNT 36
; 左列=Fluent/原始码位，右列=MDL2 码位。36 个必需图标逐项审计；
; 除时钟 E917→E121 外均为语义一致的 identity 映射。首项由运行时更新时钟字串。
icon_glyph_map:
    dw 0xE917, 0xE121
    dw 0xE70D, 0xE70D, 0xE70F, 0xE70F, 0xE710, 0xE710
    dw 0xE712, 0xE712, 0xE713, 0xE713, 0xE714, 0xE714
    dw 0xE721, 0xE721, 0xE72B, 0xE72B, 0xE73E, 0xE73E
    dw 0xE740, 0xE740, 0xE74F, 0xE74F, 0xE767, 0xE767
    dw 0xE768, 0xE768, 0xE769, 0xE769, 0xE81C, 0xE81C
    dw 0xE892, 0xE892, 0xE893, 0xE893, 0xE898, 0xE898
    dw 0xE8A0, 0xE8A0, 0xE8A9, 0xE8A9, 0xE8B1, 0xE8B1
    dw 0xE8B7, 0xE8B7, 0xE8BB, 0xE8BB, 0xE8CB, 0xE8CB
    dw 0xE8ED, 0xE8ED, 0xE8EE, 0xE8EE, 0xE8F1, 0xE8F1
    dw 0xE921, 0xE921, 0xE922, 0xE922, 0xE923, 0xE923
    dw 0xEA37, 0xEA37, 0xEB51, 0xEB51, 0xEB52, 0xEB52
    dw 0xEC4F, 0xEC4F, 0xED1E, 0xED1E

section .bss

g_mutex         resq 1
g_mutex_name    resb 128
g_hInst         resq 1
g_hwnd          resq 1
g_window_dc     resq 1
g_draw_dc       resq 1
g_mem_dc        resq 1
g_mem_bmp       resq 1
g_old_bmp       resq 1
g_buf_w         resd 1
g_buf_h         resd 1
g_paint_full    resd 1
g_disp_track    resd 1
g_disp_sec      resd 1
g_disp_px       resd 1
g_force_exit    resd 1
g_txt_sel_font  resq 1
g_txt_sel_color resd 1
g_txt_sel_bk    resd 1
g_brush_cache_count resd 1
g_brush_cache_col   resd 64
g_brush_cache_hnd   resq 64
g_brush_hash_col    resd 64
g_brush_hash_slot   resd 64
g_pen_cache_count   resd 1
g_pen_cache_col     resd 32
g_pen_cache_hnd     resq 32
g_pen_hash_col      resd 32
g_pen_hash_slot     resd 32
g_stock_null_pen    resq 1
g_stock_null_brush  resq 1
g_last_lrc_line     resd 1
g_col_index_x       resd 1
g_col_title_x       resd 1
g_col_title_w       resd 1
g_ps            resb 80
g_rc            resb 16
g_msg           resb 64
g_wc            resb 80
g_tme           resb 24
g_clientW       resd 1
g_clientH       resd 1
g_theme_dark    resd 1
g_hover_btn     resd 1
g_hover_row     resd 1
g_mouse_tracked resd 1
g_playing       resd 1
g_timer_interval resd 1
g_timer_elapsed resd 1
g_timer_shutdown resd 1
g_timer_desktop_track resd 1
g_timer_desktop_pos resd 1
g_current       resd 1
g_selected      resd 1
g_pos_tenths    resd 1
g_panel_tab     resd 1
g_rightW        resd 1
g_centerX       resd 1
g_centerW       resd 1
g_rightX        resd 1
g_playerY       resd 1
g_sidebarBottom resd 1
g_toolbarY      resd 1
g_tableHeadY    resd 1
g_rowStartY     resd 1
g_row_h         resd 1
g_row_pad       resd 1

; 字体
g_font_11       resq 1
g_font_12       resq 1
g_font_13       resq 1
g_font_14       resq 1
g_font_16       resq 1
g_font_20       resq 1
g_font_med_13   resq 1
g_font_med_14   resq 1
g_font_med_16   resq 1
g_font_bold_13  resq 1
g_font_bold_16  resq 1
g_font_bold_20  resq 1
g_font_icon_14  resq 1
g_font_icon_16  resq 1
g_font_icon_18  resq 1
g_font_icon_20  resq 1
g_builtin_font_regular_loaded resb 1
g_builtin_font_medium_loaded  resb 1
g_builtin_font_bold_loaded    resb 1
g_icon_face     resq 1
g_font_probe_face resw 64
g_ui_face       resb 128
g_custom_font_loaded resb MEDIA_STORED_PATH_CAPACITY_CHARS*2

; 文本绘制状态
g_txt_font      resq 1
g_txt_color     resd 1
g_txt_flags     resd 1
g_txt_h         resd 1

; 主题颜色（COLORREF）
g_clr_window    resd 1
g_clr_titlebar  resd 1
g_clr_sidebar   resd 1
g_clr_content   resd 1
g_clr_panel     resd 1
g_clr_card      resd 1
g_clr_card_border resd 1
g_clr_border    resd 1
g_clr_rowborder resd 1
g_clr_divider   resd 1
g_clr_text      resd 1
g_clr_text2     resd 1
g_clr_text3     resd 1
g_clr_accent    resd 1
g_clr_accent_soft resd 1
g_clr_hover     resd 1
g_clr_selected  resd 1
g_clr_playing   resd 1
g_clr_input     resd 1
g_clr_white     resd 1
g_clr_heart     resd 1
g_clr_caption_hover resd 1
g_clr_close_hover resd 1
g_clr_btn_hover resd 1

; 路径与临时缓冲
g_app_path_valid resd 1
g_path_buf      resb MEDIA_PATH_CAPACITY_CHARS*2
; 启动时冻结的应用数据根目录；后续对话框不能读取可被路径拼接覆盖的 g_path_buf。
global g_app_data_dir
g_app_data_dir  resb MEDIA_PATH_CAPACITY_CHARS*2
g_font_path     resb MEDIA_PATH_CAPACITY_CHARS*2
g_time_buf      resb 32
g_hkey          resq 1

; ---------- 代码 ----------
section .text
global Entry
global g_current
global file_state_scan_tracks
global file_state_scan_request

Entry:
    sub rsp, 0x28
    call dpi_enable_awareness
    call dpi_init

    xor ecx, ecx
    call [__imp_GetModuleHandleW]
    mov [rel g_hInst], rax
    ; 应用目录是所有磁盘与字体路径的共同根；无效时在初始化其它状态前退出。
    call init_app_path
    test eax, eax
    jz .path_fail
    ; 已移除内置演示曲目：曲库初始为空，仅给播放栏写入占位文本
    mov dword [rel g_track_count], 0
    lea rax, [rel g_tracks]
    lea rdx, [rel s_pb_idle]
    mov [rax+0], rdx
    lea rdx, [rel s_empty]
    mov [rax+8], rdx
    mov [rax+16], rdx
    mov [rax+24], rdx
    mov dword [rax+32], 0
    mov dword [rax+36], 0
    mov qword [rax+40], 0
    mov dword [rax+48], 0x00F7590A
    mov dword [rax+52], 0x00FFB626
    mov dword [rax+56], 0x00AE3F0B
    mov byte [rax+60], 0
    mov qword [rax+64], 0
    mov dword [rel g_scroll_top], 0
    mov dword [rel g_view], 0
    mov dword [rel g_right_hidden], 0
    call rebuild_queue_order
    call rebuild_view
    call history_init
    mov dword [rel g_current], 0
    mov dword [rel g_selected], 0
    mov dword [rel g_pos_tenths], 0
    xor ecx, ecx
    call playback_state_set_backend
    mov dword [rel g_hover_row], -1
    mov dword [rel g_hover_btn], -1
    mov dword [rel g_panel_tab], 0
    mov dword [rel g_cover_track], -1
    mov dword [rel g_disp_track], -1
    mov dword [rel g_disp_sec], -1
    mov dword [rel g_disp_px], -1
    mov dword [rel g_force_exit], 0
    mov dword [rel g_lrc_loaded], -1
    mov dword [rel g_ab_a], -1
    mov dword [rel g_ab_b], -1
    mov dword [rel g_ab_track], -1

    call ensure_single_instance
    test eax, eax
    jz .single_exit
    ;  阶段2：身份册先于旧 library.dat 初始化；加载/新建失败不阻断旧曲库启动。
    xor ecx, ecx
    call identity_runtime_init
    call settings_load
    call history_stats_integration_init
    call load_fonts
    call theme_apply
    call gdiplus_init
    lea rcx, [rel init_common_controls_ex]
    call [__imp_InitCommonControlsEx]

    call register_class
    test eax, eax
    jz .fail
%if ENABLE_DESKTOP_LYRICS
    call desktop_lyrics_register
%endif

    call create_main_window
    test rax, rax
    jz .fail
    mov [rel g_hwnd], rax
    call dpi_refresh_window
    mov rcx, [rel g_hwnd]
    mov edx, 1
    call [__imp_DragAcceptFiles]
    call settings_restore_window
    call media_hotkeys_init

    call theme_apply

    mov rcx, [rel g_hwnd]
    mov edx, SW_SHOW
    cmp dword [rel g_start_maximized], 0
    je .show_normal
    mov edx, SW_MAXIMIZE
.show_normal:
    call [__imp_ShowWindow]
    mov rcx, [rel g_hwnd]
    call [__imp_UpdateWindow]
    mov rcx, [rel g_hwnd]
    call [__imp_SetForegroundWindow]
    call tray_init
    call bass_init
    call load_library
    call batch_favorites_load
    call metadata_load
    call lyrics_load
    call rebuild_view
    ; First paint uses the already-loaded library cache.  File-state probes
    ; may touch slow/removable media and must not hold the first track frame.
    ; Queue the required startup scan after this content frame. Its first
    ; self-message is handled only after startup work and message dispatch are
    ; ready; completion rebuilds the view and applies the markers.
    call layout_update
    call cover_dispose
    call invalidate_window
    mov rcx, [rel g_hwnd]
    call [__imp_UpdateWindow]
    call file_state_scan_request
    call rebuild_view
    cmp dword [rel g_track_count], TRACK_COUNT
    jle .first_import_done
    cmp dword [rel g_current], TRACK_COUNT
    jae .first_import_done
    mov dword [rel g_current], TRACK_COUNT
    mov dword [rel g_selected], TRACK_COUNT
    mov dword [rel g_pos_tenths], 0
.first_import_done:
    call layout_update
    call cover_dispose
    call invalidate_window
    mov rcx, [rel g_hwnd]
    call [__imp_UpdateWindow]
    call playlists_load
    call history_load_file
    call search_history_load
    call settings_restore_playback
    ; ：启动数据都落内存且槽映射已就绪后，静默补写失配的派生侧存。
    ; 函数只重建缺册/摘要或代际失配项，损坏/未来版及读失败保持封锁。
    call metadata_identity_flush
    call lyrics_identity_flush
    call settings_identity_flush
    call sleep_timer_reset
    call parse_cmdline_import
    call smtc_init
%if ENABLE_DESKTOP_LYRICS
    call desktop_lyrics_sync
%endif
    ; ：启动状态确定后只做一次调度核算，由唯一 Timer owner 决定启停。
    call timer_sync

.message_loop:
    lea rcx, [rel g_msg]
    xor edx, edx
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_GetMessageW]
    test eax, eax
    jle .done
    lea rcx, [rel g_msg]
    call [__imp_TranslateMessage]
    lea rcx, [rel g_msg]
    call [__imp_DispatchMessageW]
    jmp .message_loop

.done:
    call font_shutdown
    call identity_runtime_tidy
    xor ecx, ecx
    call [__imp_ExitProcess]

.single_exit:
    call font_shutdown
    call identity_runtime_tidy
    xor ecx, ecx
    call [__imp_ExitProcess]

.path_fail:
    xor ecx, ecx
    lea rdx, [rel s_app_path_error]
    lea r8, [rel s_app_name]
    mov r9d, 0x10
    call [__imp_MessageBoxW]
    mov ecx, 2
    call [__imp_ExitProcess]

.fail:
    call font_shutdown
    call identity_runtime_tidy
    xor ecx, ecx
    lea rdx, [rel s_error_start]
    lea r8, [rel s_app_name]
    xor r9d, r9d
    call [__imp_MessageBoxW]
    mov ecx, 1
    call [__imp_ExitProcess]

; Synchronous compatibility entry used by windowless probes and callers that
; must finish before continuing. Resetting first advances the file-state
; generation, so a queued incremental scan cannot later overwrite this pass.
file_state_scan_tracks:
    push rbx
    sub rsp, 0x20
    call file_state_reset
    xor ebx, ebx
.loop:
    cmp ebx, [rel g_track_count]
    jge .done
    cmp ebx, FILE_STATE_SLOT_COUNT
    jae .done
    mov ecx, ebx
    call file_state_refresh_slot
    inc ebx
    jmp .loop
.done:
    add rsp, 0x20
    pop rbx
    ret

; Windowed full-library refresh entry. Begin/reset happens here, then a single
; self-message drives fixed-size slices through the normal message loop. F5,
; startup and the menu all use this entry; timers and repaint remain cache-only.
file_state_scan_request:
    sub rsp, 0x28
    call file_state_scan_begin
    mov [rsp + 0x20], eax
    mov rcx, [rel g_hwnd]
    test rcx, rcx
    jz .failed
    mov edx, WM_APP_FILE_STATE_SCAN
    mov r8d, [rsp + 0x20]
    xor r9d, r9d
    call [rel __imp_PostMessageW]
    test eax, eax
    jz .failed
    add rsp, 0x28
    ret
.failed:
    call file_state_scan_cancel
    xor eax, eax
    add rsp, 0x28
    ret

; ============================================================
; 注册窗口类 / 创建窗口
; ============================================================
register_class:
    sub rsp, 0x28
    mov rcx, [rel g_hInst]
    mov edx, 101
    call [__imp_LoadIconW]
    test rax, rax
    jnz .have_icon
    xor ecx, ecx
    mov edx, 32512
    call [__imp_LoadIconW]
.have_icon:
    mov [rel g_wc+32], rax
    mov [rel g_wc+72], rax
    xor ecx, ecx
    mov edx, 32512
    call [__imp_LoadCursorW]
    mov [rel g_wc+40], rax
    mov dword [rel g_wc], 80
    mov dword [rel g_wc+4], 0x000B
    lea rax, [rel WndProc]
    mov [rel g_wc+8], rax
    mov dword [rel g_wc+16], 0
    mov dword [rel g_wc+20], 0
    mov rax, [rel g_hInst]
    mov [rel g_wc+24], rax
    mov qword [rel g_wc+48], 0
    mov qword [rel g_wc+56], 0
    lea rax, [rel s_class_name]
    mov [rel g_wc+64], rax
    lea rcx, [rel g_wc]
    call [__imp_RegisterClassExW]
    add rsp, 0x28
    ret

create_main_window:
    sub rsp, 0x88
    lea rax, [rel s_class_name]
    mov dword [rsp+0x20], 0x80000000
    mov dword [rsp+0x28], 0x80000000
    mov dword [rsp+0x30], 1440
    mov dword [rsp+0x38], 900
    mov dword [rsp+0x60], 0
    mov dword [rsp+0x64], 0
    mov dword [rsp+0x68], 0
    mov dword [rsp+0x6C], 0
    mov ecx, 0x30
    xor edx, edx
    lea r8, [rsp+0x60]
    xor r9d, r9d
    call [__imp_SystemParametersInfoW]
    test eax, eax
    jnz .have_rect
    mov dword [rsp+0x60], 0
    mov dword [rsp+0x64], 0
    xor ecx, ecx
    call [__imp_GetSystemMetrics]
    mov [rsp+0x68], eax
    mov ecx, 1
    call [__imp_GetSystemMetrics]
    mov [rsp+0x6C], eax
.have_rect:
    mov eax, [rsp+0x68]
    sub eax, [rsp+0x60]
    mov [rsp+0x70], eax
    mov eax, [rsp+0x6C]
    sub eax, [rsp+0x64]
    mov [rsp+0x74], eax
    mov ecx, 1440
    call dpi_scale_value
    mov ecx, eax
    mov eax, [rsp+0x70]
    sub eax, 40
    cmp ecx, eax
    jle .w_ok
    mov ecx, eax
.w_ok:
    mov [rsp+0x30], ecx
    mov ecx, MIN_WIN_W
    call dpi_scale_value
    cmp [rsp+0x30], eax
    jge .w_ok2
    mov [rsp+0x30], eax
.w_ok2:
    mov ecx, 900
    call dpi_scale_value
    mov ecx, eax
    mov eax, [rsp+0x74]
    sub eax, 40
    cmp ecx, eax
    jle .h_ok
    mov ecx, eax
.h_ok:
    mov [rsp+0x38], ecx
    mov ecx, MIN_WIN_H
    call dpi_scale_value
    cmp [rsp+0x38], eax
    jge .h_ok2
    mov [rsp+0x38], eax
.h_ok2:
    mov eax, [rsp+0x70]
    sub eax, [rsp+0x30]
    sar eax, 1
    add eax, [rsp+0x60]
    mov [rsp+0x20], eax
    mov eax, [rsp+0x74]
    sub eax, [rsp+0x38]
    sar eax, 1
    add eax, [rsp+0x64]
    mov [rsp+0x28], eax
    mov qword [rsp+0x40], 0
    mov qword [rsp+0x48], 0
    mov rax, [rel g_hInst]
    mov [rsp+0x50], rax
    mov qword [rsp+0x58], 0
    xor ecx, ecx
    lea rdx, [rel s_class_name]
    lea r8, [rel s_app_name]
    mov r9d, 0x02CF0000
    call [__imp_CreateWindowExW]
    add rsp, 0x88
    ret

; ============================================================
; 主题读取：系统明暗 + 系统强调色
; ============================================================
read_reg_dword:
    ; rcx = subkey, rdx = value name, r8d = default
    sub rsp, 0x68
    mov [rsp+0x40], rcx
    mov [rsp+0x48], rdx
    mov [rsp+0x50], r8d
    mov qword [rel g_hkey], 0
    mov dword [rsp+0x30], 4
    mov dword [rsp+0x38], 0
    mov eax, [rsp+0x50]
    mov [rsp+0x34], eax
    lea rax, [rel g_hkey]
    mov [rsp+0x20], rax
    mov rcx, HKEY_CURRENT_USER
    mov rdx, [rsp+0x40]
    xor r8d, r8d
    mov r9d, KEY_READ
    call [__imp_RegOpenKeyExW]
    test eax, eax
    jnz .default
    lea rax, [rsp+0x34]
    mov [rsp+0x20], rax
    lea rax, [rsp+0x30]
    mov [rsp+0x28], rax
    mov rcx, [rel g_hkey]
    mov rdx, [rsp+0x48]
    xor r8d, r8d
    lea r9, [rsp+0x38]
    call [__imp_RegQueryValueExW]
    mov [rsp+0x54], eax
    mov rcx, [rel g_hkey]
    call [__imp_RegCloseKey]
    cmp dword [rsp+0x54], 0
    jnz .default
    mov eax, [rsp+0x34]
    add rsp, 0x68
    ret
.default:
    mov eax, [rsp+0x50]
    add rsp, 0x68
    ret

blend_color:
    ; ecx = A, edx = B, r8d = weight of B (0..255); eax = mixed
    ; 逐通道： (A*(255-w) + B*w) >> 8
    ; 使用 eax/ebx 作为临时寄存器（rbx 需保存）
    push rbx
    mov r9d, 255
    sub r9d, r8d
    ; red
    mov eax, ecx
    and eax, 0xFF
    imul eax, r9d
    mov ebx, edx
    and ebx, 0xFF
    imul ebx, r8d
    add eax, ebx
    shr eax, 8
    mov r10d, eax
    ; green
    mov eax, ecx
    shr eax, 8
    and eax, 0xFF
    imul eax, r9d
    mov ebx, edx
    shr ebx, 8
    and ebx, 0xFF
    imul ebx, r8d
    add eax, ebx
    shr eax, 8
    mov ebx, eax
    shl ebx, 8
    or r10d, ebx
    ; blue
    mov eax, ecx
    shr eax, 16
    and eax, 0xFF
    imul eax, r9d
    mov ebx, edx
    shr ebx, 16
    and ebx, 0xFF
    imul ebx, r8d
    add eax, ebx
    shr eax, 8
    shl eax, 16
    or r10d, eax
    mov eax, r10d
    pop rbx
    ret

theme_apply:
    sub rsp, 0x38
    ; 明暗
    lea rcx, [rel s_reg_personalize]
    lea rdx, [rel s_reg_apps_light]
    mov r8d, 1
    call read_reg_dword
    xor edx, edx
    test eax, eax
    setz dl
    mov [rel g_theme_dark], edx
    mov eax, [rel g_settings_theme]
    cmp eax, 1
    jne .theme_not_light
    mov dword [rel g_theme_dark], 0
    jmp .theme_override_done
.theme_not_light:
    cmp eax, 2
    jne .theme_override_done
    mov dword [rel g_theme_dark], 1
.theme_override_done:
    ; 强调色
    lea rcx, [rel s_reg_dwm]
    lea rdx, [rel s_reg_accent]
    mov r8d, 0x00D47800
    call read_reg_dword
    and eax, 0x00FFFFFF
    test eax, eax
    jnz .accent_ok
    mov eax, 0x00D47800
.accent_ok:
    mov [rel g_clr_accent], eax
    ; 固定颜色
    cmp dword [rel g_theme_dark], 0
    jne .dark
    mov dword [rel g_clr_window], 0x00F3F3F3
    mov dword [rel g_clr_titlebar], 0x00F3F3F3
    mov dword [rel g_clr_sidebar], 0x00F7F7F7
    mov dword [rel g_clr_content], 0x00FFFFFF
    mov dword [rel g_clr_panel], 0x00FFFFFF
    mov dword [rel g_clr_card], 0x00FFFFFF
    mov dword [rel g_clr_card_border], 0x00E5E5E5
    mov dword [rel g_clr_border], 0x00E2E2E2
    mov dword [rel g_clr_rowborder], 0x00EFEFEF
    mov dword [rel g_clr_divider], 0x00E2E2E2
    mov dword [rel g_clr_text], 0x001B1B1B
    mov dword [rel g_clr_text2], 0x005F5F5F
    mov dword [rel g_clr_text3], 0x008A8A8A
    mov dword [rel g_clr_hover], 0x00F2F2F2
    mov dword [rel g_clr_input], 0x00FFFFFF
    mov dword [rel g_clr_caption_hover], 0x00E5E5E5
    mov dword [rel g_clr_btn_hover], 0x00F0F0F0
    ; 淡色强调色混合
    mov ecx, [rel g_clr_content]
    mov edx, [rel g_clr_accent]
    mov r8d, 32
    call blend_color
    mov [rel g_clr_accent_soft], eax
    mov ecx, [rel g_clr_content]
    mov edx, [rel g_clr_accent]
    mov r8d, 38
    call blend_color
    mov [rel g_clr_selected], eax
    mov ecx, [rel g_clr_content]
    mov edx, [rel g_clr_accent]
    mov r8d, 24
    call blend_color
    mov [rel g_clr_playing], eax
    jmp .finish
.dark:
    mov dword [rel g_clr_window], 0x00202020
    mov dword [rel g_clr_titlebar], 0x00202020
    mov dword [rel g_clr_sidebar], 0x00262626
    mov dword [rel g_clr_content], 0x001F1F1F
    mov dword [rel g_clr_panel], 0x001F1F1F
    mov dword [rel g_clr_card], 0x002B2B2B
    mov dword [rel g_clr_card_border], 0x003F3F3F
    mov dword [rel g_clr_border], 0x003A3A3A
    mov dword [rel g_clr_rowborder], 0x002C2C2C
    mov dword [rel g_clr_divider], 0x003A3A3A
    mov dword [rel g_clr_text], 0x00FFFFFF
    mov dword [rel g_clr_text2], 0x00C7C7C7
    mov dword [rel g_clr_text3], 0x00969696
    mov dword [rel g_clr_hover], 0x002A2A2A
    mov dword [rel g_clr_input], 0x002D2D2D
    mov dword [rel g_clr_caption_hover], 0x00303030
    mov dword [rel g_clr_btn_hover], 0x00323232
    mov ecx, [rel g_clr_content]
    mov edx, [rel g_clr_accent]
    mov r8d, 50
    call blend_color
    mov [rel g_clr_accent_soft], eax
    mov ecx, [rel g_clr_content]
    mov edx, [rel g_clr_accent]
    mov r8d, 65
    call blend_color
    mov [rel g_clr_selected], eax
    mov ecx, [rel g_clr_content]
    mov edx, [rel g_clr_accent]
    mov r8d, 36
    call blend_color
    mov [rel g_clr_playing], eax
.finish:
    mov dword [rel g_clr_white], 0x00FFFFFF
    mov dword [rel g_clr_heart], 0x006C4FE8
    mov dword [rel g_clr_close_hover], 0x002311E8
    ; DWM：暗色标题栏 / 圆角 / 尝试系统背景
    mov rcx, [rel g_hwnd]
    test rcx, rcx
    jz .no_dwm
    lea rax, [rel g_theme_dark]
    mov rdx, DWMWA_USE_IMMERSIVE_DARK_MODE
    mov r8, rax
    mov r9d, 4
    call [__imp_DwmSetWindowAttribute]
    mov dword [rsp+0x20], DWMWCP_ROUND
    mov rcx, [rel g_hwnd]
    mov edx, DWMWA_WINDOW_CORNER_PREFERENCE
    lea r8, [rsp+0x20]
    mov r9d, 4
    call [__imp_DwmSetWindowAttribute]
.no_dwm:
%if ENABLE_DESKTOP_LYRICS
    call desktop_lyrics_refresh
%endif
    add rsp, 0x38
    ret

; ============================================================
; 字体：HarmonyOS Sans SC + Segoe Fluent Icons
; ============================================================
; 纯验证函数：rcx=模块名缓冲，edx=GetModuleFileNameW 返回值，r8d=字符容量。
; eax=1 仅表示返回长度完整、终止符在界内且末尾确有文件名；不读取界外内存。
module_path_validate:
    test rcx, rcx
    jz .invalid
    test edx, edx
    jz .invalid
    test r8d, r8d
    jz .invalid
    cmp edx, r8d
    jae .invalid
    mov r9d, -1
    xor eax, eax
.scan_name:
    cmp eax, edx
    jae .check_terminator
    movzx r10d, word [rcx+rax*2]
    test r10d, r10d
    jz .invalid
    cmp r10d, 0x5C
    je .record_separator
    cmp r10d, 0x2F
    jne .next_char
.record_separator:
    mov r9d, eax
.next_char:
    inc eax
    jmp .scan_name
.check_terminator:
    cmp word [rcx+rdx*2], 0
    jne .invalid
    cmp r9d, -1
    je .invalid
    inc r9d
    cmp r9d, edx
    jae .invalid
    mov eax, 1
    ret
.invalid:
    xor eax, eax
    ret

; 返回值约定：eax=1 表示已验证目录已写入 g_path_buf；0 表示路径不完整或无效。
init_app_path:
    sub rsp, 0x38
    mov dword [rel g_app_path_valid], 0
    mov word [rel g_app_data_dir], 0
    xor ecx, ecx
    lea rdx, [rel g_path_buf]
    mov r8d, MEDIA_PATH_CAPACITY_CHARS
    call [__imp_GetModuleFileNameW]
    mov [rsp+0x20], eax
    lea rcx, [rel g_path_buf]
    mov edx, eax
    mov r8d, MEDIA_PATH_CAPACITY_CHARS
    call module_path_validate
    test eax, eax
    jz .fail
    lea rdx, [rel g_path_buf]
    mov eax, [rsp+0x20]
    lea rax, [rdx+rax*2]
.scan_back:
    cmp rax, rdx
    jbe .fail
    sub rax, 2
    cmp word [rax], 0x5C
    je .have_slash
    cmp word [rax], 0x2F
    jne .scan_back
.have_slash:
    add rax, 2
    mov word [rax], 0
    lea rcx, [rel g_app_data_dir]
    lea rdx, [rel g_path_buf]
    mov r8d, MEDIA_PATH_CAPACITY_CHARS
    call [__imp_lstrcpynW]
    mov dword [rel g_app_path_valid], 1
    mov eax, 1
    add rsp, 0x38
    ret
.fail:
    mov word [rel g_path_buf], 0
    xor eax, eax
    add rsp, 0x38
    ret

; ============================================================
; 安全路径拼接：目标缓冲区至少 MEDIA_PATH_CAPACITY_CHARS 个 UT 字符
; ============================================================
PATH_BUF_CHARS equ MEDIA_PATH_CAPACITY_CHARS
; rcx=目标, rdx=源；返回 eax=1 完整复制，0 源为空/超长（目标置空串）
; 修复 //：不再静默截断，调用方可判断失败
path_copy:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    mov [rsp+0x28], rdx
    test rcx, rcx
    jz .fail
    test rdx, rdx
    jz .fail_zero
    mov rcx, rdx
    mov edx, MEDIA_PATH_MAX_CONTENT_CHARS
    lea r8, [rsp+0x30]
    call media_utf16_measure_bounded
    cmp eax, MEDIA_TEXT_OK
    jne .fail_zero
    mov eax, [rsp+0x30]
    mov r8d, eax
    inc r8d
    mov rcx, [rsp+0x20]
    mov rdx, [rsp+0x28]
    call [__imp_lstrcpynW]
    mov eax, 1
    add rsp, 0x38
    ret
.fail_zero:
    mov rcx, [rsp+0x20]
    mov word [rcx], 0
.fail:
    xor eax, eax
    add rsp, 0x38
    ret

; rcx=目标, rdx=后缀；返回 eax=1 完整追加，0 空间不足/无效（目标保持不变）
; 修复 //：不再静默截断
path_append:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    mov [rsp+0x28], rdx
    test rcx, rcx
    jz .fail
    test rdx, rdx
    jz .fail
    mov edx, MEDIA_PATH_MAX_CONTENT_CHARS
    lea r8, [rsp+0x30]
    call media_utf16_measure_bounded
    cmp eax, MEDIA_TEXT_OK
    je .dest_ok
    cmp eax, MEDIA_TEXT_EMPTY
    jne .fail
.dest_ok:
    mov rcx, [rsp+0x28]
    mov edx, MEDIA_PATH_MAX_CONTENT_CHARS
    lea r8, [rsp+0x34]
    call media_utf16_measure_bounded
    cmp eax, MEDIA_TEXT_OK
    je .suffix_ok
    cmp eax, MEDIA_TEXT_EMPTY
    jne .fail
.suffix_ok:
    mov eax, [rsp+0x34]
    add eax, [rsp+0x30]
    cmp eax, PATH_BUF_CHARS-1
    ja .fail
    mov rcx, [rsp+0x20]
    mov edx, [rsp+0x30]
    lea rcx, [rcx+rdx*2]
    mov rdx, [rsp+0x28]
    mov r8d, [rsp+0x34]
    inc r8d
    call [__imp_lstrcpynW]
    mov eax, 1
    add rsp, 0x38
    ret
.fail:
    xor eax, eax
    add rsp, 0x38
    ret

; ============================================================
; 单实例：按程序所在目录创建命名互斥体；已在运行时激活已有窗口并返回 0
; 返回 eax=1 继续启动
; ============================================================
ensure_single_instance:
    sub rsp, 0x48
    ; FNV-1a 哈希 g_path_buf（UT 目录路径）
    lea rcx, [rel g_path_buf]
    mov eax, 0x811C9DC5
.hash_loop:
    movzx edx, word [rcx]
    test edx, edx
    jz .hash_done
    xor eax, edx
    imul eax, eax, 0x01000193
    add rcx, 2
    jmp .hash_loop
.hash_done:
    mov [rsp+0x20], eax
    lea rcx, [rel g_mutex_name]
    lea rdx, [rel s_mutex_fmt]
    mov r8d, eax
    call [__imp_wsprintfW]
    xor ecx, ecx
    xor edx, edx
    lea r8, [rel g_mutex_name]
    call [__imp_CreateMutexW]
    test rax, rax
    jz .first
    mov [rel g_mutex], rax
    call [__imp_GetLastError]
    cmp eax, 183                  ; ERROR_ALREADY_EXISTS
    jne .first
    ; 已有同目录实例：直接退出，避免并发写同一份数据文件
.second_exit:
    xor eax, eax
    add rsp, 0x48
    ret
.first:
    mov eax, 1
    add rsp, 0x48
    ret

font_remove_custom_loaded:
    sub rsp, 0x28
    cmp word [rel g_custom_font_loaded], 0
    je .done
    lea rcx, [rel g_custom_font_loaded]
    mov edx, 0x10
    xor r8d, r8d
    call [__imp_RemoveFontResourceExW]
    mov word [rel g_custom_font_loaded], 0
.done:
    add rsp, 0x28
    ret

; rcx=字体文件路径；注册并读取字体族名写入 g_ui_face，成功返回 eax=1
font_try_custom_path:
    sub rsp, 0x48
    mov [rsp+0x20], rcx
    call font_remove_custom_loaded
    mov rcx, [rsp+0x20]
    mov edx, 0x10
    xor r8d, r8d
    call [__imp_AddFontResourceExW]
    test eax, eax
    jz .fail
    lea rcx, [rel g_custom_font_loaded]
    mov rdx, [rsp+0x20]
    mov r8d, MEDIA_STORED_PATH_CAPACITY_CHARS
    call [__imp_lstrcpynW]
    mov rcx, [rsp+0x20]
    mov dword [rsp+0x30], 128
    lea rdx, [rsp+0x30]
    lea r8, [rel g_ui_face]
    mov r9d, 1
    call [__imp_GetFontResourceInfoW]
    test eax, eax
    jz .fail_clean
    cmp dword [rsp+0x30], 0
    jle .fail_clean
    lea rax, [rel g_ui_face]
    mov word [rax+126], 0
    mov eax, 1
    add rsp, 0x48
    ret
.fail_clean:
    call font_remove_custom_loaded
.fail:
    xor eax, eax
    add rsp, 0x48
    ret

font_apply_face:
    sub rsp, 0x28
    mov eax, [rel g_settings_font_mode]
    cmp eax, 2
    je .custom
    cmp eax, 1
    je .system
    call font_remove_custom_loaded
    lea rcx, [rel g_ui_face]
    lea rdx, [rel s_font_harmony]
    mov r8d, 64
    call [__imp_lstrcpynW]
    jmp .done
.system:
    call font_remove_custom_loaded
    lea rcx, [rel g_ui_face]
    lea rdx, [rel s_font_system_face]
    mov r8d, 64
    call [__imp_lstrcpynW]
    jmp .done
.custom:
    cmp word [rel g_custom_font_path], 0
    je .fallback
    lea rcx, [rel g_custom_font_path]
    call font_try_custom_path
    test eax, eax
    jnz .done
.fallback:
    lea rcx, [rel g_ui_face]
    lea rdx, [rel s_font_harmony]
    mov r8d, 64
    call [__imp_lstrcpynW]
.done:
    add rsp, 0x28
    ret

font_selection_changed:
    sub rsp, 0x28
    call reload_ui_fonts
    call invalidate_window
    call settings_save
    add rsp, 0x28
    ret

font_pick_custom:
    sub rsp, 0x38
    call open_font_dialog
    test eax, eax
    jz .done
    ; 字体路径受既有磁盘字段容量约束，超限时明确拒绝
    lea rcx, [rel g_open_path]
    call [__imp_lstrlenW]
    cmp eax, MEDIA_STORED_PATH_CAPACITY_CHARS-1
    jg .too_long
    lea rcx, [rel g_open_path]
    call font_try_custom_path
    test eax, eax
    jz .fail
    lea rcx, [rel g_custom_font_path]
    lea rdx, [rel g_open_path]
    mov r8d, MEDIA_STORED_PATH_CAPACITY_CHARS
    call [__imp_lstrcpynW]
    mov dword [rel g_settings_font_mode], 2
    call font_selection_changed
    jmp .done
.fail:
    call reload_ui_fonts
    call invalidate_window
    xor ecx, ecx
    lea rdx, [rel s_font_load_fail]
    lea r8, [rel s_app_name]
    mov r9d, 0x30
    call [__imp_MessageBoxW]
    jmp .done
.too_long:
    xor ecx, ecx
    lea rdx, [rel s_path_too_long]
    lea r8, [rel s_app_name]
    mov r9d, 0x30
    call [__imp_MessageBoxW]
.done:
    add rsp, 0x38
    ret

; ============================================================
; 图标字体探测与回退（修复 /R2 Win10 缺失 Segoe Fluent Icons）
; ============================================================
; rcx=字体族名，edx=映射列（0=Fluent/原始，1=MDL2）；返回 eax=1
; 仅在 GDI 实际选中该字体且所需 glyph 全部存在时接受。
icon_face_available:
    sub rsp, 0xC8
    mov [rsp+0x70], rcx
    mov dword [rsp+0xA4], edx
    mov qword [rsp+0x20], 400
    mov qword [rsp+0x28], 0
    mov qword [rsp+0x30], 0
    mov qword [rsp+0x38], 0
    mov qword [rsp+0x40], 1
    mov qword [rsp+0x48], 0
    mov qword [rsp+0x50], 0
    mov qword [rsp+0x58], 0
    mov qword [rsp+0x60], 0
    mov qword [rsp+0x68], rcx
    mov ecx, -16
    xor edx, edx
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_CreateFontW]
    test rax, rax
    jz .no
    mov [rsp+0x78], rax
    xor ecx, ecx
    call [__imp_CreateCompatibleDC]
    test rax, rax
    jz .del_font
    mov [rsp+0x80], rax
    mov rcx, rax
    mov rdx, [rsp+0x78]
    call [__imp_SelectObject]
    test rax, rax
    jz .del_dc_font
    cmp rax, -1
    je .del_dc_font
    mov [rsp+0x88], rax
    mov dword [rsp+0x98], 0
    mov rcx, [rsp+0x80]
    mov edx, 64
    lea r8, [rel g_font_probe_face]
    call [__imp_GetTextFaceW]
    test eax, eax
    jz .restore
    lea rcx, [rel g_font_probe_face]
    mov rdx, [rsp+0x70]
    call [__imp_lstrcmpiW]
    test eax, eax
    jnz .restore
    mov dword [rsp+0xA0], 0
.glyph_loop:
    mov eax, [rsp+0xA0]
    cmp eax, ICON_GLYPH_MAP_COUNT
    jge .glyphs_ok
    mov ecx, [rsp+0xA4]
    lea rdx, [rel icon_glyph_map]
    lea rdx, [rdx+rcx*2]
    movzx eax, word [rdx+rax*4]
    mov word [rsp+0x90], ax
    mov rcx, [rsp+0x80]
    lea rdx, [rsp+0x90]
    mov r8d, 1
    lea r9, [rsp+0x92]
    mov dword [rsp+0x20], 1
    call [__imp_GetGlyphIndicesW]
    cmp eax, 1
    jne .restore
    cmp word [rsp+0x92], 0xFFFF
    je .restore
    inc dword [rsp+0xA0]
    jmp .glyph_loop
.glyphs_ok:
    mov dword [rsp+0x98], 1
.restore:
    mov rcx, [rsp+0x80]
    mov rdx, [rsp+0x88]
    call [__imp_SelectObject]
    mov rcx, [rsp+0x80]
    call [__imp_DeleteDC]
    mov rcx, [rsp+0x78]
    call [__imp_DeleteObject]
    mov eax, [rsp+0x98]
    add rsp, 0xC8
    ret
.del_dc_font:
    mov rcx, [rsp+0x80]
    call [__imp_DeleteDC]
.del_font:
    mov rcx, [rsp+0x78]
    call [__imp_DeleteObject]
.no:
    xor eax, eax
    add rsp, 0xC8
    ret

; ecx=映射列；表首项即唯一非 identity 的时钟映射。
icon_map_clock:
    lea rax, [rel icon_glyph_map]
    movzx edx, word [rax+rcx*2]
    mov word [rel s_ico_clock], dx
    ret

; 选择并验证图标字体：Fluent (Win11) → MDL2 (Win10)；均失败则禁用图标绘制。
resolve_icon_face:
    sub rsp, 0x28
    mov qword [rel g_icon_face], 0
    xor ecx, ecx
    call icon_map_clock
    lea rcx, [rel s_font_icons]
    xor edx, edx
    call icon_face_available
    test eax, eax
    jz .try_mdl2
    lea rax, [rel s_font_icons]
    mov [rel g_icon_face], rax
    jmp .done
.try_mdl2:
    lea rcx, [rel s_font_icons_mdl2]
    mov edx, 1
    call icon_face_available
    test eax, eax
    jz .done
    lea rax, [rel s_font_icons_mdl2]
    mov [rel g_icon_face], rax
    mov ecx, 1
    call icon_map_clock
.done:
    add rsp, 0x28
    ret

; rcx=字体相对路径，rdx=该字重的 BSS 状态。
; 已成功注册时直接返回；Add 成功才置位，失败保持 0 以便后续重试。
font_register_builtin:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    mov [rsp+0x28], rdx
    cmp byte [rdx], 0
    jne .already_loaded
    lea rcx, [rel g_font_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .failed
    lea rcx, [rel g_font_path]
    mov rdx, [rsp+0x20]
    call path_append
    test eax, eax
    jz .failed
    lea rcx, [rel g_font_path]
    mov edx, 0x10
    xor r8d, r8d
    call [__imp_AddFontResourceExW]
    test eax, eax
    jz .failed
    mov rdx, [rsp+0x28]
    mov byte [rdx], 1
.already_loaded:
    mov eax, 1
    add rsp, 0x38
    ret
.failed:
    xor eax, eax
    add rsp, 0x38
    ret

; rcx=字体相对路径，rdx=该字重的 BSS 状态。Remove 成功才清位；
; 失败保留状态，后续清理仍会重试，不会在已成功注册时再次 Add。
font_remove_builtin_one:
    sub rsp, 0x38
    mov [rsp+0x20], rcx
    mov [rsp+0x28], rdx
    cmp byte [rdx], 0
    je .nothing_loaded
    lea rcx, [rel g_font_path]
    lea rdx, [rel g_path_buf]
    call path_copy
    test eax, eax
    jz .remove_failed
    lea rcx, [rel g_font_path]
    mov rdx, [rsp+0x20]
    call path_append
    test eax, eax
    jz .remove_failed
    lea rcx, [rel g_font_path]
    mov edx, 0x10
    xor r8d, r8d
    call [__imp_RemoveFontResourceExW]
    test eax, eax
    jz .remove_failed
    mov rdx, [rsp+0x28]
    mov byte [rdx], 0
.nothing_loaded:
    mov eax, 1
    add rsp, 0x38
    ret
.remove_failed:
    xor eax, eax
    add rsp, 0x38
    ret

; 三个字重互不影响；某一路失败不会阻止其余资源卸载或下次重试。
font_remove_builtin_loaded:
    sub rsp, 0x28
    lea rcx, [rel s_font_file_regular]
    lea rdx, [rel g_builtin_font_regular_loaded]
    call font_remove_builtin_one
    lea rcx, [rel s_font_file_medium]
    lea rdx, [rel g_builtin_font_medium_loaded]
    call font_remove_builtin_one
    lea rcx, [rel s_font_file_bold]
    lea rdx, [rel g_builtin_font_bold_loaded]
    call font_remove_builtin_one
    add rsp, 0x28
    ret

load_fonts:
    sub rsp, 0x28
    ; 直接重入时也先释放旧对象与旧注册，避免覆盖 HFONT 槽或累计资源引用。
    call font_delete_ui_objects
    test eax, eax
    jz .failed
    call font_remove_builtin_loaded
    call resolve_icon_face
    ; 每个字重独立注册；缺失或 Add 失败时继续走既有字体回退。
    lea rcx, [rel s_font_file_regular]
    lea rdx, [rel g_builtin_font_regular_loaded]
    call font_register_builtin
    lea rcx, [rel s_font_file_medium]
    lea rdx, [rel g_builtin_font_medium_loaded]
    call font_register_builtin
    lea rcx, [rel s_font_file_bold]
    lea rdx, [rel g_builtin_font_bold_loaded]
    call font_register_builtin
    call font_apply_face
    ; 创建界面字体
    mov ecx, -12
    mov edx, 400
    xor r8d, r8d
    call make_font
    mov [rel g_font_11], rax
    mov ecx, -13
    mov edx, 400
    xor r8d, r8d
    call make_font
    mov [rel g_font_12], rax
    mov ecx, -14
    mov edx, 400
    xor r8d, r8d
    call make_font
    mov [rel g_font_13], rax
    mov ecx, -15
    mov edx, 400
    xor r8d, r8d
    call make_font
    mov [rel g_font_14], rax
    mov ecx, -17
    mov edx, 400
    xor r8d, r8d
    call make_font
    mov [rel g_font_16], rax
    mov ecx, -22
    mov edx, 400
    xor r8d, r8d
    call make_font
    mov [rel g_font_20], rax
    mov ecx, -14
    mov edx, 500
    xor r8d, r8d
    call make_font
    mov [rel g_font_med_13], rax
    mov ecx, -15
    mov edx, 500
    xor r8d, r8d
    call make_font
    mov [rel g_font_med_14], rax
    mov ecx, -17
    mov edx, 500
    xor r8d, r8d
    call make_font
    mov [rel g_font_med_16], rax
    mov ecx, -14
    mov edx, 700
    xor r8d, r8d
    call make_font
    mov [rel g_font_bold_13], rax
    mov ecx, -17
    mov edx, 700
    xor r8d, r8d
    call make_font
    mov [rel g_font_bold_16], rax
    mov ecx, -22
    mov edx, 700
    xor r8d, r8d
    call make_font
    mov [rel g_font_bold_20], rax
    mov ecx, -14
    mov edx, 400
    mov r8d, 1
    call make_font
    mov [rel g_font_icon_14], rax
    mov ecx, -16
    mov edx, 400
    mov r8d, 1
    call make_font
    mov [rel g_font_icon_16], rax
    mov ecx, -18
    mov edx, 400
    mov r8d, 1
    call make_font
    mov [rel g_font_icon_18], rax
    mov ecx, -20
    mov edx, 400
    mov r8d, 1
    call make_font
    mov [rel g_font_icon_20], rax
    mov eax, 1
    add rsp, 0x28
    ret
.failed:
    xor eax, eax
    add rsp, 0x28
    ret


make_font:
    ; rcx = height (negative), edx = weight, r8d = icon flag
    sub rsp, 0x78
    mov [rsp+0x20], rdx          ; weight
    mov qword [rsp+0x28], 0      ; italic
    mov qword [rsp+0x30], 0      ; underline
    mov qword [rsp+0x38], 0      ; strikeout
    mov qword [rsp+0x40], 1      ; DEFAULT_CHARSET
    mov qword [rsp+0x48], 0      ; out precision
    mov qword [rsp+0x50], 0      ; clip precision
    mov qword [rsp+0x58], CLEARTYPE_QUALITY
    mov qword [rsp+0x60], 0      ; pitch
    test r8d, r8d
    jz .font_ok
    cmp qword [rel g_icon_face], 0
    je .unavailable
.font_ok:
    test r8d, r8d
    jnz .no_scale
    mov eax, ecx
    imul eax, [rel g_settings_ui_scale]
    cdq
    mov ecx, 100
    idiv ecx
    mov ecx, eax
.no_scale:
    lea rax, [rel g_ui_face]
    test r8d, r8d
    jz .face
    mov rax, [rel g_icon_face]
.face:
    mov [rsp+0x68], rax
    mov ecx, ecx
    xor edx, edx
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_CreateFontW]
    add rsp, 0x78
    ret
.unavailable:
    xor eax, eax
    add rsp, 0x78
    ret

; 解除 DC 对界面的字体选择并删除全部 HFONT。只有全部删除成功才允许卸载字体资源；
; 中途失败会保留未成功对象的槽位，下一次重载/退出可继续重试。
font_delete_ui_objects:
    sub rsp, 0x38
    cmp qword [rel g_mem_dc], 0
    je .deselected
    mov ecx, 17                         ; DEFAULT_GUI_FONT：解除绘制 DC 对旧字体的选择
    call [__imp_GetStockObject]
    test rax, rax
    jz .reload_failed
    mov [rsp+0x20], rax
    mov rcx, [rel g_mem_dc]
    mov rdx, rax
    call [__imp_SelectObject]
    test rax, rax
    jz .reload_failed
    cmp rax, -1
    je .reload_failed
.deselected:
    mov qword [rel g_txt_sel_font], 0
    lea rax, [rel font_slots]
    mov [rsp+0x20], rax
.delete_loop:
    mov rdx, [rsp+0x20]
    mov rax, [rdx]
    test rax, rax
    jz .deleted
    mov rcx, [rax]
    test rcx, rcx
    jz .next
    call [__imp_DeleteObject]
    test eax, eax
    jz .reload_failed
    mov rdx, [rsp+0x20]
    mov rax, [rdx]
    mov qword [rax], 0
.next:
    add qword [rsp+0x20], 8
    jmp .delete_loop
.deleted:
    mov eax, 1
    add rsp, 0x38
    ret
.reload_failed:
    xor eax, eax
    add rsp, 0x38
    ret

reload_ui_fonts:
    sub rsp, 0x28
    call font_delete_ui_objects
    test eax, eax
    jz .reload_failed
    ; 对象已脱离并删除，之后再移除三个内置字体注册，随后重新注册/创建。
    call font_remove_builtin_loaded
    call load_fonts
    test eax, eax
    jz .reload_failed
%if ENABLE_DESKTOP_LYRICS
    call desktop_lyrics_refresh
%endif
    mov eax, 1
    add rsp, 0x28
    ret
.reload_failed:
    xor eax, eax
    add rsp, 0x28
    ret

; 退出时由主窗口 WM_DESTROY 调用；函数可重复调用。
font_shutdown:
    sub rsp, 0x28
    call font_delete_ui_objects
    test eax, eax
    jz .done
    call font_remove_custom_loaded
    call font_remove_builtin_loaded
.done:
    add rsp, 0x28
    ret

; ============================================================
; 基础绘制
; ============================================================
; 实心刷缓存：ecx=颜色，返回 rax=HBRUSH（同色复用，最多缓存 64 种）
; 实心刷缓存：ecx=颜色，返回 rax=HBRUSH；哈希直达 + 线性探测，最多缓存 64 种
get_solid_brush:
    sub rsp, 0x48
    mov [rsp+0x20], ecx
    mov eax, ecx
    mov edx, ecx
    shr edx, 11
    xor eax, edx
    and eax, 63
    mov [rsp+0x24], eax
    lea r8, [rel g_brush_hash_col]
    lea r9, [rel g_brush_hash_slot]
    mov r10d, 64
.probe:
    mov edx, [r8+rax*4]
    test edx, edx
    jz .create
    dec edx
    cmp edx, ecx
    je .hit
    inc eax
    and eax, 63
    dec r10d
    jnz .probe
    jmp .create
.hit:
    mov edx, [r9+rax*4]
    lea r8, [rel g_brush_cache_hnd]
    mov rax, [r8+rdx*8]
    add rsp, 0x48
    ret
.create:
    mov [rsp+0x28], eax          ; 实际探测到的空槽（修复 ）
    mov ecx, [rsp+0x20]
    call [__imp_CreateSolidBrush]
    mov [rsp+0x30], rax
    mov edx, [rel g_brush_cache_count]
    cmp edx, 64
    jl .insert
    ; 缓存满：释放旧句柄并重置哈希表，避免无管理对象泄漏（）
    mov dword [rsp+0x38], 0
.clear_loop:
    mov eax, [rsp+0x38]
    cmp eax, 64
    jge .clear_arrays
    lea r8, [rel g_brush_cache_hnd]
    mov rcx, [r8+rax*8]
    test rcx, rcx
    jz .clear_next
    call [__imp_DeleteObject]
.clear_next:
    inc dword [rsp+0x38]
    jmp .clear_loop
.clear_arrays:
    mov dword [rsp+0x38], 0
.zero_loop:
    mov eax, [rsp+0x38]
    cmp eax, 64
    jge .reset_done
    lea r8, [rel g_brush_cache_hnd]
    mov qword [r8+rax*8], 0
    lea r8, [rel g_brush_hash_col]
    mov dword [r8+rax*4], 0
    lea r8, [rel g_brush_hash_slot]
    mov dword [r8+rax*4], 0
    inc dword [rsp+0x38]
    jmp .zero_loop
.reset_done:
    mov dword [rel g_brush_cache_count], 0
    mov eax, [rsp+0x24]
    mov [rsp+0x28], eax
.insert:
    mov edx, [rel g_brush_cache_count]
    lea r8, [rel g_brush_cache_col]
    mov ecx, [rsp+0x20]
    mov [r8+rdx*4], ecx
    lea r9, [rel g_brush_cache_hnd]
    mov r10, [rsp+0x30]
    mov [r9+rdx*8], r10
    mov r10d, [rsp+0x20]
    inc r10d
    mov ecx, [rsp+0x28]
    lea r8, [rel g_brush_hash_col]
    mov [r8+rcx*4], r10d
    lea r9, [rel g_brush_hash_slot]
    mov [r9+rcx*4], edx
    inc dword [rel g_brush_cache_count]
    mov rax, [rsp+0x30]
.done:
    add rsp, 0x48
    ret

; 实线笔缓存：ecx=颜色，返回 rax=HPEN（1px，最多缓存 32 种）
get_solid_pen:
    sub rsp, 0x48
    mov [rsp+0x20], ecx
    mov eax, ecx
    mov edx, ecx
    shr edx, 11
    xor eax, edx
    and eax, 31
    mov [rsp+0x24], eax
    lea r8, [rel g_pen_hash_col]
    lea r9, [rel g_pen_hash_slot]
    mov r10d, 32
.probe:
    mov edx, [r8+rax*4]
    test edx, edx
    jz .create
    dec edx
    cmp edx, ecx
    je .hit
    inc eax
    and eax, 31
    dec r10d
    jnz .probe
    jmp .create
.hit:
    mov edx, [r9+rax*4]
    lea r8, [rel g_pen_cache_hnd]
    mov rax, [r8+rdx*8]
    add rsp, 0x48
    ret
.create:
    mov [rsp+0x28], eax          ; 实际探测到的空槽（修复 ）
    xor ecx, ecx
    mov edx, 1
    mov r8d, [rsp+0x20]
    call [__imp_CreatePen]
    mov [rsp+0x30], rax
    mov edx, [rel g_pen_cache_count]
    cmp edx, 32
    jl .insert
    ; 缓存满：释放并重置（）
    mov dword [rsp+0x38], 0
.clear_loop:
    mov eax, [rsp+0x38]
    cmp eax, 32
    jge .clear_arrays
    lea r8, [rel g_pen_cache_hnd]
    mov rcx, [r8+rax*8]
    test rcx, rcx
    jz .clear_next
    call [__imp_DeleteObject]
.clear_next:
    inc dword [rsp+0x38]
    jmp .clear_loop
.clear_arrays:
    mov dword [rsp+0x38], 0
.zero_loop:
    mov eax, [rsp+0x38]
    cmp eax, 32
    jge .reset_done
    lea r8, [rel g_pen_cache_hnd]
    mov qword [r8+rax*8], 0
    lea r8, [rel g_pen_hash_col]
    mov dword [r8+rax*4], 0
    lea r8, [rel g_pen_hash_slot]
    mov dword [r8+rax*4], 0
    inc dword [rsp+0x38]
    jmp .zero_loop
.reset_done:
    mov dword [rel g_pen_cache_count], 0
    mov eax, [rsp+0x24]
    mov [rsp+0x28], eax
.insert:
    mov edx, [rel g_pen_cache_count]
    lea r8, [rel g_pen_cache_col]
    mov ecx, [rsp+0x20]
    mov [r8+rdx*4], ecx
    lea r9, [rel g_pen_cache_hnd]
    mov r10, [rsp+0x30]
    mov [r9+rdx*8], r10
    mov r10d, [rsp+0x20]
    inc r10d
    mov ecx, [rsp+0x28]
    lea r8, [rel g_pen_hash_col]
    mov [r8+rcx*4], r10d
    lea r9, [rel g_pen_hash_slot]
    mov [r9+rcx*4], edx
    inc dword [rel g_pen_cache_count]
    mov rax, [rsp+0x30]
.done:
    add rsp, 0x48
    ret

fill_rect:
    ; rcx=x, edx=y, r8d=w, r9d=h, r10d=color
    sub rsp, 0x48
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    add ecx, r8d
    mov [rsp+0x28], ecx
    add edx, r9d
    mov [rsp+0x2C], edx
    mov [rsp+0x30], r10d
    mov rax, [rel g_draw_dc]
    mov [rsp+0x38], rax
    mov ecx, [rsp+0x30]
    call get_solid_brush
    mov rcx, [rsp+0x38]
    lea rdx, [rsp+0x20]
    mov r8, rax
    call [__imp_FillRect]
    add rsp, 0x48
    ret


text_line:
    ; rcx = text, edx = x, r8d = y, r9d = w; style in globals
    sub rsp, 0x58
    cmp qword [rel g_txt_font], 0
    je .done
    cmp qword [rel g_draw_dc], 0
    je .done
    mov [rsp+0x48], rcx
    mov rax, [rel g_draw_dc]
    mov [rsp+0x28], rax
    mov [rsp+0x38], edx
    mov [rsp+0x3C], r8d
    add edx, r9d
    add r8d, [rel g_txt_h]
    mov [rsp+0x40], edx
    mov [rsp+0x44], r8d
    mov eax, [rel g_txt_flags]
    mov [rsp+0x20], eax
    mov rdx, [rel g_txt_font]
    cmp rdx, [rel g_txt_sel_font]
    je .font_ok
    mov rcx, [rsp+0x28]
    call [__imp_SelectObject]
    test rax, rax
    jz .done
    cmp rax, -1
    je .done
    mov rax, [rel g_txt_font]
    mov [rel g_txt_sel_font], rax
.font_ok:
    mov eax, [rel g_txt_color]
    cmp eax, [rel g_txt_sel_color]
    je .color_ok
    mov rcx, [rsp+0x28]
    mov edx, eax
    call [__imp_SetTextColor]
    mov eax, [rel g_txt_color]
    mov [rel g_txt_sel_color], eax
.color_ok:
    cmp dword [rel g_txt_sel_bk], TRANSPARENT
    je .bk_ok
    mov rcx, [rsp+0x28]
    mov edx, TRANSPARENT
    call [__imp_SetBkMode]
    mov dword [rel g_txt_sel_bk], TRANSPARENT
.bk_ok:
    mov rcx, [rsp+0x28]
    mov rdx, [rsp+0x48]
    mov r8d, -1
    lea r9, [rsp+0x38]
    mov eax, [rsp+0x20]
    mov [rsp+0x20], eax
    call [__imp_DrawTextW]
.done:
    add rsp, 0x58
    ret

; ============================================================
; 窗口过程
; ============================================================
format_time:
    ; ecx = tenths, rdx = UT output buffer
    push rbx
    mov r8, rdx
    mov eax, ecx
    xor edx, edx
    mov ebx, 10
    div ebx
    xor edx, edx
    mov ebx, 60
    div ebx
    mov r9d, edx
    xor edx, edx
    mov ebx, 10
    div ebx
    test eax, eax
    jz .min_ones
    add al, '0'
    mov [r8], ax
    add r8, 2
.min_ones:
    add dl, '0'
    mov [r8], dx
    add r8, 2
    mov word [r8], ':'
    add r8, 2
    mov eax, r9d
    xor edx, edx
    mov ebx, 10
    div ebx
    add al, '0'
    mov [r8], ax
    add r8, 2
    add dl, '0'
    mov [r8], dx
    add r8, 2
    mov word [r8], 0
    pop rbx
    ret

current_track:
    mov eax, [rel g_current]
    imul eax, eax, TRACK_SIZE
    cdqe
    lea rdx, [rel g_tracks]
    add rax, rdx
    ret

; eax = g_selected 在当前 g_view_order 中的 0 起位置；不在当前视图返回 -1。
keyboard_selected_view_index:
    sub rsp, 0x38
    mov dword [rsp+0x20], 0
    mov eax, [rel g_selected]
    mov [rsp+0x24], eax
    mov eax, [rel g_view_count]
    test eax, eax
    jle .not_found
    cmp eax, MAX_TRACKS
    jbe .count_ok
    mov eax, MAX_TRACKS
.count_ok:
    mov [rsp+0x28], eax
.find:
    mov ecx, [rsp+0x20]
    cmp ecx, [rsp+0x28]
    jge .not_found
    call view_index_to_track
    cmp eax, [rsp+0x24]
    je .found
    inc dword [rsp+0x20]
    jmp .find
.found:
    mov eax, [rsp+0x20]
    add rsp, 0x38
    ret
.not_found:
    mov eax, -1
    add rsp, 0x38
    ret

; ecx = -1（上）/ +1（下）。只移动列表焦点并按需滚动，不启动或切换播放。
keyboard_move_selection:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    call keyboard_selected_view_index
    mov [rsp+0x24], eax
    mov edx, [rel g_view_count]
    test edx, edx
    jle .done
    cmp edx, MAX_TRACKS
    jbe .count_ok
    mov edx, MAX_TRACKS
.count_ok:
    mov [rsp+0x28], edx
    mov eax, [rsp+0x24]
    test eax, eax
    jns .clamp
    cmp dword [rsp+0x20], 0
    jg .pick_first
    mov eax, edx
    dec eax
    jmp .index_ready
.pick_first:
    xor eax, eax
    jmp .index_ready
.clamp:
    add eax, [rsp+0x20]
    test eax, eax
    jns .upper
    xor eax, eax
.upper:
    cmp eax, edx
    jl .index_ready
    mov eax, edx
    dec eax
.index_ready:
    mov [rsp+0x2C], eax
    mov ecx, eax
    call view_index_to_track
    test eax, eax
    js .done
    cmp eax, [rel g_selected]
    je .done
    mov [rel g_selected], eax

    mov ecx, [rel g_view_count]
    mov edx, [rel g_visible_rows]
    mov r8d, [rel g_scroll_top]
    mov r9d, [rsp+0x2C]
    call view_ensure_visible
    mov [rel g_scroll_top], eax
.redraw:
    call invalidate_rows_region
.done:
    add rsp, 0x38
    ret

; Enter：g_selected 必须仍在当前列表；成功启动时设为当前曲目并置播放态。
keyboard_play_selected:
    sub rsp, 0x28
    call keyboard_selected_view_index
    test eax, eax
    js .done
    mov eax, [rel g_selected]
    mov [rel g_current], eax
    mov dword [rel g_pos_tenths], 0
    mov ecx, PLAYBACK_INTENT_PLAY
    call playback_state_set_intent
    call track_selected
    call invalidate_window
.done:
    add rsp, 0x28
    ret

keyboard_focus_search:
    sub rsp, 0x28
    mov dword [rel g_search_active], 1
    mov rcx, [rel g_hwnd]
    call [__imp_SetFocus]
    call invalidate_window
    add rsp, 0x28
    ret

; 主窗口非编辑态的基础键。ecx=VK；edx=1 Ctrl/2 Alt/4 Shift；r8d=lParam。
; eax=1 表示消费消息；0 返回 DefWindowProc。
main_keydown:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    test edx, edx
    jnz .with_modifiers
    cmp ecx, VK_DELETE
    jne .no_delete_key
    call library_remove_ui_delete_gate
    test eax, eax
    jz .unhandled
    xor ecx, ecx
    call library_remove_ui_request
    jmp .handled
.no_delete_key:
    cmp ecx, VK_UP
    je .up
    cmp ecx, VK_DOWN
    je .down
    cmp ecx, VK_A
    je .bare_a
    cmp ecx, VK_RETURN
    je .enter
    cmp ecx, VK_SPACE
    je .space
    cmp ecx, VK_ESCAPE
    je .escape
    jmp .unhandled
.with_modifiers:
    cmp edx, 1
    jne .unhandled
    cmp ecx, VK_Z
    je .ctrl_z
    cmp ecx, VK_F
    je .ctrl_f
    cmp ecx, VK_A
    jne .unhandled
    test r8d, 0x40000000
    jnz .handled
    cmp dword [rel g_multi_select], 0
    je .unhandled
    call batch_select_all
    jmp .handled
.ctrl_z:
    test r8d, 0x40000000
    jnz .handled
    cmp dword [rel g_multi_select], 0
    je .unhandled
    cmp dword [rel g_batch_undo_available], 0
    je .unhandled
    call batch_undo_last
    jmp .handled
.ctrl_f:
    test r8d, 0x40000000
    jnz .handled
    call keyboard_focus_search
    jmp .handled
.bare_a:
    ; 保留批量模式既有的 A 全选行为，规则与新 Ctrl+A 一致。
    test r8d, 0x40000000
    jnz .handled
    cmp dword [rel g_multi_select], 0
    je .unhandled
    call batch_select_all
    jmp .handled
.up:
    mov ecx, -1
    call keyboard_move_selection
    jmp .handled
.down:
    mov ecx, 1
    call keyboard_move_selection
    jmp .handled
.enter:
    test r8d, 0x40000000
    jnz .handled
    call keyboard_play_selected
    jmp .handled
.space:
    test r8d, 0x40000000
    jnz .handled
    call toggle_play_sim
    call invalidate_window
    jmp .handled
.escape:
    cmp dword [rel g_multi_select], 0
    je .escape_normal
    call batch_exit_mode
    jmp .handled
.escape_normal:
    cmp dword [rel g_view], VIEW_SETTINGS
    jne .unhandled
    call close_settings_page
.handled:
    mov eax, 1
    add rsp, 0x38
    ret
.unhandled:
    xor eax, eax
    add rsp, 0x38
    ret


WndProc:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x40
    mov r12, rcx
    mov r13d, edx
    mov r14, r8
    mov r15, r9

    cmp r13d, WM_NCCALCSIZE
    je .nccalc
    cmp r13d, WM_NCHITTEST
    je .nchit
    cmp r13d, WM_GETMINMAXINFO
    je .minmax
    cmp r13d, WM_DPICHANGED
    je .dpichanged
    cmp r13d, WM_ERASEBKGND
    je .erase
    cmp r13d, WM_SIZE
    je .size
    cmp r13d, WM_KILLFOCUS
    je .killfocus
    cmp r13d, WM_CANCELMODE
    je .cancelmode
    cmp r13d, WM_CAPTURECHANGED
    je .capturechanged
    cmp r13d, WM_PAINT
    je .paint
    cmp r13d, WM_MOUSEMOVE
    je .mousemove
    cmp r13d, WM_MOUSEWHEEL
    je .mousewheel
    cmp r13d, WM_COMMAND
    je .command
    cmp r13d, WM_MOUSELEAVE
    je .mouseleave
    cmp r13d, WM_LBUTTONDOWN
    je .lclick
    cmp r13d, WM_LBUTTONUP
    je .lbuttonup
    cmp r13d, WM_RBUTTONDOWN
    je .rclick
    cmp r13d, WM_LBUTTONDBLCLK
    je .ldblclick
    cmp r13d, WM_TIMER
    je .timer
    cmp r13d, WM_APP_FILE_STATE_SCAN
    je .file_state_scan
    cmp r13d, WM_SETTINGCHANGE
    je .settingchange
    cmp r13d, WM_CHAR
    je .char
    cmp r13d, WM_PASTE
    je .paste
    cmp r13d, WM_DROPFILES
    je .dropfiles
    cmp r13d, WM_IME_CHAR
    je .char
    cmp r13d, WM_IME_STARTCOMPOSITION
    je .ime_start
    cmp r13d, WM_IME_COMPOSITION
    je .ime_comp
    cmp r13d, WM_IME_ENDCOMPOSITION
    je .ime_end
    cmp r13d, WM_IME_SETCONTEXT
    je .ime_setcontext
    cmp r13d, WM_KEYDOWN
    je .keydown
    cmp r13d, WM_SYSKEYDOWN
    je .syskeydown
    cmp r13d, WM_APPCOMMAND
    je .appcommand
    cmp r13d, WM_HOTKEY
    je .hotkey
    cmp r13d, TRAY_CALLBACK
    je .tray_msg
    cmp r13d, WM_SMTC_BUTTON
    je .smtc_button
    cmp r13d, WM_QUERYENDSESSION
    je .queryendsession
    cmp r13d, WM_ENDSESSION
    je .endsession
    cmp r13d, WM_CLOSE
    je .close
    cmp r13d, WM_DESTROY
    je .destroy
    jmp .def

.nccalc:
    test r14d, r14d
    jz .nccalc_zero
    mov rcx, r12
    call [__imp_IsZoomed]
    test eax, eax
    jz .nccalc_zero
    mov ecx, 32
    call [__imp_GetSystemMetrics]
    mov ebx, eax
    mov ecx, 92
    call [__imp_GetSystemMetrics]
    add ebx, eax
    add dword [r15], ebx
    add dword [r15+4], ebx
    sub dword [r15+8], ebx
    sub dword [r15+12], ebx
.nccalc_zero:
    xor eax, eax
    jmp .ret
.nchit:
    call hit_test
    jmp .ret
.minmax:
    mov ecx, MIN_WIN_W
    call dpi_scale_value
    mov r10d, eax
    mov ecx, MIN_WIN_H
    call dpi_scale_value
    mov r11d, eax
    mov rax, r15
    mov [rax+24], r10d
    mov [rax+28], r11d
    xor eax, eax
    jmp .ret
.dpichanged:
    cmp dword [rel g_dpi_override], 0
    jne .dpichanged_done
    ; 修复 /R8：wParam 低字=新 DPI X、高字=新 DPI Y；校验两方向，优先取有效 X，否则取有效 Y
    mov eax, r14d
    and eax, 0xFFFF
    mov edx, r14d
    shr edx, 16
    and edx, 0xFFFF
    cmp eax, 48
    jb .dpi_try_y
    cmp eax, 480
    ja .dpi_try_y
    mov [rel g_dpi], eax
    jmp .dpichanged_rect
.dpi_try_y:
    cmp edx, 48
    jb .dpichanged_rect
    cmp edx, 480
    ja .dpichanged_rect
    mov [rel g_dpi], edx
.dpichanged_rect:
    test r15, r15
    jz .dpichanged_done
    mov eax, [r15+8]
    cmp eax, [r15]
    jle .dpichanged_done
    mov eax, [r15+12]
    cmp eax, [r15+4]
    jle .dpichanged_done
    mov rcx, r12
    xor edx, edx
    mov r8d, [r15]
    mov r9d, [r15+4]
    mov eax, [r15+8]
    sub eax, [r15]
    mov [rsp+0x20], eax
    mov eax, [r15+12]
    sub eax, [r15+4]
    mov [rsp+0x28], eax
    mov qword [rsp+0x30], 0x14
    call [__imp_SetWindowPos]
.dpichanged_done:
    call client_metrics_refresh
    call layout_update
    mov rcx, r12
    xor edx, edx
    xor r8d, r8d
    call [__imp_InvalidateRect]
    xor eax, eax
    jmp .ret
.erase:
    mov eax, 1
    jmp .ret
.size:
    cmp r14d, 1
    jne .size_layout
    call paint_buffer_free
    xor eax, eax
    jmp .ret
.size_layout:
    call client_metrics_refresh
    call layout_update
    mov rcx, r12
    xor edx, edx
    xor r8d, r8d
    call [__imp_InvalidateRect]
    xor eax, eax
    jmp .ret
.killfocus:
.cancelmode:
    call drag_reorder_ui_cancel
    xor eax, eax
    jmp .ret
.capturechanged:
    call drag_reorder_ui_capture_lost
    xor eax, eax
    jmp .ret
.paint:
    call paint_root
    xor eax, eax
    jmp .ret
.mousemove:
    call mouse_move
    xor eax, eax
    jmp .ret
.mousewheel:
    cmp dword [rel g_drag_reorder_ui], 0
    je .mousewheel_normal
    call drag_reorder_ui_cancel
    xor eax, eax
    jmp .ret
.mousewheel_normal:
    call layout_update
    call mouse_wheel
    xor eax, eax
    jmp .ret
.command:
    movzx ecx, r14w
    call handle_menu_command
    xor eax, eax
    jmp .ret
.mouseleave:
    cmp dword [rel g_hover_btn], -1
    je .ml_rows
    xor ecx, ecx
    xor edx, edx
    mov r8d, [rel g_clientW]
    mov r9d, TITLEBAR_H
    call invalidate_rect
.ml_rows:
    mov ecx, [rel g_hover_row]
    call invalidate_track_row
    mov dword [rel g_hover_btn], -1
    mov dword [rel g_hover_row], -1
    mov dword [rel g_mouse_tracked], 0
    xor eax, eax
    jmp .ret
.lclick:
    call left_click
    xor eax, eax
    jmp .ret
.lbuttonup:
    cmp dword [rel g_drag_reorder_ui], 0
    je .lbu_col_check
    call drag_reorder_ui_mouse_up
    jmp .lbu_done
.lbu_col_check:
    cmp dword [rel g_col_drag], 0
    je .lbu_volume_check
    mov dword [rel g_col_drag], 0
    call [__imp_ReleaseCapture]
    call settings_save
    call invalidate_window
    jmp .lbu_done
.lbu_volume_check:
    cmp dword [rel g_volume_drag], 0
    je .lbu_seek_check
    mov dword [rel g_volume_drag], 0
    call [__imp_ReleaseCapture]
    call invalidate_volume_region
    jmp .lbu_done
.lbu_seek_check:
    cmp dword [rel g_seek_drag], 0
    je .lbu_done
    mov dword [rel g_seek_drag], 0
    mov ecx, [rel g_bass_stream]
    test ecx, ecx
    jz .lbu_seek_release
    call bass_seek_handle_to_tenths
.lbu_seek_release:
    call [__imp_ReleaseCapture]
    call invalidate_window
.lbu_done:
    xor eax, eax
    jmp .ret
.rclick:
    cmp dword [rel g_drag_reorder_ui], 0
    je .rclick_normal
    call drag_reorder_ui_cancel
    xor eax, eax
    jmp .ret
.rclick_normal:
    movsx ecx, r15w
    call dpi_unscale_value
    mov r10d, eax
    mov eax, r15d
    sar eax, 16
    movsx ecx, ax
    call dpi_unscale_value
    mov edx, eax
    mov ecx, r10d
    call right_click
    xor eax, eax
    jmp .ret
.ldblclick:
    call left_dblclick
    xor eax, eax
    jmp .ret
.file_state_scan:
    ; One self-message owns one 8-slot slice. A reset or newer request changes
    ; the token and makes this queued message inert.
    mov ecx, r14d
    call file_state_scan_step
    test eax, eax
    js .file_state_scan_done
    jnz .file_state_scan_complete
    mov rcx, [rel g_hwnd]
    mov edx, WM_APP_FILE_STATE_SCAN
    mov r8d, r14d
    xor r9d, r9d
    call [rel __imp_PostMessageW]
    test eax, eax
    jnz .file_state_scan_done
    call file_state_scan_cancel
    call rebuild_view
    call invalidate_window
    jmp .file_state_scan_done
.file_state_scan_complete:
    call rebuild_view
    call invalidate_window
.file_state_scan_done:
    xor eax, eax
    jmp .ret
.timer:
    cmp r14d, 1
    jne .timer_ignored
    call on_timer_tick
.timer_ignored:
    xor eax, eax
    jmp .ret
.settingchange:
    call theme_apply
    mov rcx, r12
    xor edx, edx
    xor r8d, r8d
    call [__imp_InvalidateRect]
    xor eax, eax
    jmp .ret
.keydown:
    cmp r14d, VK_ESCAPE
    jne .keydown_capture
    cmp dword [rel g_drag_reorder_ui], 0
    je .keydown_capture
    call drag_reorder_ui_cancel
    xor eax, eax
    jmp .ret
.keydown_capture:
    mov ecx, r14d
    mov edx, r15d
    call hotkey_capture_handle_window_key
    test eax, eax
    jz .keydown_normal
    call invalidate_window
    xor eax, eax
    jmp .ret
.keydown_normal:
    cmp r14d, VK_F5
    je .key_refresh
.key_paste:
    cmp r14d, VK_V
    jne .key_main_gate
    cmp dword [rel g_search_active], 0
    je .key_main_gate
    mov rcx, r12
    call [__imp_IsWindowEnabled]
    test eax, eax
    jz .def
    mov ecx, VK_CONTROL
    call [__imp_GetKeyState]
    test eax, 0x8000
    jz .def
    call search_paste
    xor eax, eax
    jmp .ret
.syskeydown:
    mov ecx, r14d
    mov edx, r15d
    call hotkey_capture_handle_window_key
    test eax, eax
    jz .def
    call invalidate_window
    xor eax, eax
    jmp .ret
.key_main_gate:
    mov rcx, r12
    call [__imp_IsWindowEnabled]
    test eax, eax
    jz .def
    cmp dword [rel g_search_active], 0
    je .key_main_modifiers
    cmp r14d, VK_ESCAPE
    jne .def
    call search_clear_state
    call search_refresh
    xor eax, eax
    jmp .ret
.key_main_modifiers:
    xor ebx, ebx
    mov ecx, VK_CONTROL
    call [__imp_GetKeyState]
    test eax, 0x8000
    jz .key_mod_alt
    or ebx, 1
.key_mod_alt:
    mov ecx, VK_MENU
    call [__imp_GetKeyState]
    test eax, 0x8000
    jz .key_mod_shift
    or ebx, 2
.key_mod_shift:
    mov ecx, VK_SHIFT
    call [__imp_GetKeyState]
    test eax, 0x8000
    jz .key_dispatch
    or ebx, 4
.key_dispatch:
    mov ecx, r14d
    mov edx, ebx
    mov r8d, r15d
    call main_keydown
    test eax, eax
    jz .def
    xor eax, eax
    jmp .ret
.key_refresh:
    ; /F5: only an enabled, non-editing main window may refresh cached
    ; file state.  Ignore auto-repeat and preserve all navigation/playback data.
    cmp r14d, VK_F5
    jne .def
    test r15d, 0x40000000
    jnz .key_refresh_done
    cmp dword [rel g_search_active], 0
    jne .key_refresh_done
    mov rcx, r12
    call [__imp_IsWindowEnabled]
    test eax, eax
    jz .key_refresh_done
    call file_state_scan_request
.key_refresh_done:
    xor eax, eax
    jmp .ret
.char:
    cmp r13d, WM_IME_CHAR
    jne .char_call
    mov word [rel g_ime_comp], 0
.char_call:
    mov ecx, r14d
    call search_char
    xor eax, eax
    jmp .ret
.paste:
    call search_paste
    xor eax, eax
    jmp .ret
.dropfiles:
    mov rcx, r14
    call handle_dropfiles
    xor eax, eax
    jmp .ret
.ime_start:
    call ime_composition_start
    jmp .def
.ime_comp:
    mov ecx, r15d
    call ime_composition_update
    jmp .def
.ime_end:
    call ime_composition_end
    jmp .def
.ime_setcontext:
    and r15d, 0x7FFFFFFF
    jmp .def
.appcommand:
    mov eax, r15d
    shr eax, 16
    and eax, 0x0FFF
    mov [rel g_dbg_last_appcommand], eax
    inc dword [rel g_dbg_appcommand_count]
    cmp eax, 49
    je .ac_handle
    cmp eax, 50
    je .ac_handle
    cmp eax, 46
    je .ac_handle
    cmp eax, 47
    je .ac_handle
    cmp eax, 11
    jb .def
    cmp eax, 14
    ja .def
    cmp dword [rel g_media_hotkeys_ok], 0
    jne .ac_ignore
.ac_handle:
    mov ecx, eax
    call media_execute
    mov eax, 1
    jmp .ret
.ac_ignore:
    xor eax, eax
    jmp .ret
.tray_msg:
    ; 同时传入 wParam/lParam；tray_callback 负责屏蔽高位并识别两种通知格式。
    mov ecx, r14d
    mov edx, r15d
    call tray_callback
    xor eax, eax
    jmp .ret
.smtc_button:
    mov ecx, r14d
    call smtc_handle_button
    xor eax, eax
    jmp .ret
.hotkey:
    mov eax, r14d
    mov [rel g_dbg_last_hotkey], eax
    inc dword [rel g_dbg_hotkey_count]
    cmp eax, 1
    je .hk_prev
    cmp eax, 2
    je .hk_toggle
    cmp eax, 3
    je .hk_next
    cmp eax, 4
    je .hk_stop
    jmp .def
.hk_toggle:
    mov ecx, 14
    jmp .hk_run
.hk_next:
    mov ecx, 11
    jmp .hk_run
.hk_prev:
    mov ecx, 12
    jmp .hk_run
.hk_stop:
    mov ecx, 13
.hk_run:
    call media_execute
    xor eax, eax
    jmp .ret
.queryendsession:
    mov eax, 1
    jmp .ret
.endsession:
    cmp r14d, 0
    je .endsession_done
    ; 系统注销/关机：走正常销毁流程，确保设置/队列/历史落盘
    mov dword [rel g_force_exit], 1
    mov rcx, r12
    call [__imp_DestroyWindow]
.endsession_done:
    xor eax, eax
    jmp .ret
.close:
    cmp dword [rel g_force_exit], 0
    jne .do_close
    cmp dword [rel g_settings_close_to_tray], 0
    je .do_close
    cmp dword [rel g_tray_added], 0
    je .do_close
    call hide_to_tray
    xor eax, eax
    jmp .ret
.do_close:
    mov rcx, r12
    call [__imp_DestroyWindow]
    xor eax, eax
    jmp .ret
.destroy:
    call file_state_scan_cancel
    call drag_reorder_ui_capture_lost
    call history_stats_integration_shutdown
    call timer_shutdown
%if ENABLE_DESKTOP_LYRICS
    call desktop_lyrics_shutdown
%endif
    call smtc_shutdown
    call settings_capture_window
    call settings_capture_playback
    call queue_flush_dirty
    call custom_flush_dirty
    call settings_save
    ; 退出时只重放已随主文件提交失败的精确候选；失败的 dirty/状态保留。
    call metadata_identity_flush
    call lyrics_identity_flush
    call settings_identity_flush
    call history_save_file
    call identity_runtime_tidy
    call bass_shutdown
    call gdiplus_shutdown
    call tray_shutdown
    call paint_buffer_free
    call font_shutdown
    call media_hotkeys_shutdown
    xor ecx, ecx
    call [__imp_PostQuitMessage]
    xor eax, eax
    jmp .ret
.def:
    mov rcx, r12
    mov edx, r13d
    mov r8, r14
    mov r9, r15
    call [__imp_DefWindowProcW]
.ret:
    ; 所有主线窗口消息都先按实际状态核算调度；无需求或状态未变时不触碰 Timer。
    ; RBX 已由本过程保存且 timer_sync 遵守 Win64 非易失寄存器约定，用它保留返回值。
    mov rbx, rax
    call timer_sync
    mov rax, rbx
    add rsp, 0x40
    pop r15
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

; ============================================================
; 布局
; ============================================================
layout_update:
    sub rsp, 0x28
    mov eax, [rel g_clientW]
    mov ecx, [rel g_clientH]
    mov edx, 300
    cmp eax, 1340
    jge .have_panel
    xor edx, edx
.have_panel:
    cmp dword [rel g_right_hidden], 0
    je .panel_visible
    xor edx, edx
.panel_visible:
    mov [rel g_rightW], edx
    mov r9d, SIDEBAR_W
    cmp dword [rel g_sidebar_hidden], 0
    je .side_width_ok
    xor r9d, r9d
.side_width_ok:
    mov [rel g_centerX], r9d
    mov r8d, eax
    sub r8d, r9d
    sub r8d, edx
    mov [rel g_centerW], r8d
    mov r8d, eax
    sub r8d, edx
    mov [rel g_rightX], r8d
    mov r8d, ecx
    sub r8d, PLAYER_H
    mov [rel g_playerY], r8d
    mov [rel g_sidebarBottom], r8d
    mov dword [rel g_toolbarY], TITLEBAR_H
    mov dword [rel g_tableHeadY], TITLEBAR_H + TOOLBAR_H
    mov dword [rel g_rowStartY], TITLEBAR_H + TOOLBAR_H + TABLE_HEAD_H
    mov eax, [rel g_playerY]
    sub eax, [rel g_rowStartY]
    xor edx, edx
    mov ecx, [rel g_row_h]
    div ecx
    test eax, eax
    jns .visible_rows_nonnegative
    xor eax, eax
.visible_rows_nonnegative:
    mov [rel g_visible_rows], eax

    ; 所有列表消费者共享同一组容量边界；只保留可映射到有效曲目的前缀。
    mov ecx, [rel g_view_count]
    test ecx, ecx
    jns .view_count_nonnegative
    xor ecx, ecx
.view_count_nonnegative:
    cmp ecx, MAX_TRACKS
    jbe .view_count_capped
    mov ecx, MAX_TRACKS
.view_count_capped:
    mov r8d, [rel g_track_count]
    test r8d, r8d
    jns .track_count_nonnegative
    xor r8d, r8d
.track_count_nonnegative:
    cmp r8d, MAX_TRACKS
    jbe .track_count_capped
    mov r8d, MAX_TRACKS
.track_count_capped:
    xor r9d, r9d
    lea r10, [rel g_view_order]
.validate_view_order:
    cmp r9d, ecx
    jge .view_order_valid
    mov edx, [r10+r9*4]
    cmp edx, r8d
    jae .invalid_view_order
    inc r9d
    jmp .validate_view_order
.invalid_view_order:
    mov ecx, r9d
.view_order_valid:
    mov [rel g_view_count], ecx
    mov ecx, [rel g_view_count]
    mov edx, [rel g_visible_rows]
    mov r8d, [rel g_scroll_top]
    call view_clamp_scroll
    mov [rel g_scroll_top], eax
    mov eax, [rel g_centerX]
    add eax, [rel g_centerW]
    sub eax, 14
    sub eax, 54
    mov [rel g_btn_import_x], eax
    sub eax, 62
    mov [rel g_btn_random_x], eax
    sub eax, 94
    mov [rel g_btn_playall_x], eax
    sub eax, 72
    sub eax, 140
    mov [rel g_btn_sort_x], eax
    sub eax, 66
    mov [rel g_btn_multi_x], eax
    ; 批量模式工具栏按钮位置（右对齐）
    mov eax, [rel g_centerX]
    add eax, [rel g_centerW]
    sub eax, 14
    sub eax, 58
    mov [rel g_batch_done_x], eax
    sub eax, 62
    mov [rel g_batch_fav_x], eax
    sub eax, 72
    mov [rel g_batch_queue_x], eax
    sub eax, 86
    mov [rel g_batch_playlist_x], eax
    sub eax, 86
    mov [rel g_batch_all_x], eax
    add rsp, 0x28
    ret

; ============================================================
; 鼠标 / 计时器
; ============================================================
hit_test:
    sub rsp, 0x38
    movsx eax, r15w
    mov [rsp+0x20], eax
    mov eax, r15d
    sar eax, 16
    movsx eax, ax
    mov [rsp+0x24], eax
    mov rcx, [rel g_hwnd]
    lea rdx, [rsp+0x20]
    call [__imp_ScreenToClient]
    mov ecx, [rsp+0x20]
    call dpi_unscale_value
    mov [rsp+0x20], eax
    mov ecx, [rsp+0x24]
    call dpi_unscale_value
    mov [rsp+0x24], eax
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x24]
    mov [rsp+0x28], eax
    mov [rsp+0x2C], ecx
    mov rcx, [rel g_hwnd]
    call [__imp_IsZoomed]
    test eax, eax
    jnz .not_resize
    mov eax, [rsp+0x28]
    mov ecx, [rsp+0x2C]
    mov r9d, [rel g_clientW]
    mov r10d, [rel g_clientH]
    ; 顶部
    cmp ecx, 6
    jae .edge_side
    cmp eax, 6
    jb .ht_topleft
    mov r11d, r9d
    sub r11d, 6
    cmp eax, r11d
    jge .ht_topright
    mov eax, 12
    jmp .done
.ht_topleft:
    mov eax, 13
    jmp .done
.ht_topright:
    mov eax, 14
    jmp .done
.edge_side:
    ; 底部
    mov r11d, r10d
    sub r11d, 6
    cmp ecx, r11d
    jl .edge_lr
    cmp eax, 6
    jb .ht_bottomleft
    mov r11d, r9d
    sub r11d, 6
    cmp eax, r11d
    jge .ht_bottomright
    mov eax, 15
    jmp .done
.ht_bottomleft:
    mov eax, 16
    jmp .done
.ht_bottomright:
    mov eax, 17
    jmp .done
.edge_lr:
    cmp eax, 6
    jb .ht_left
    mov r11d, r9d
    sub r11d, 6
    cmp eax, r11d
    jge .ht_right
    jmp .not_resize
.ht_left:
    mov eax, 10
    jmp .done
.ht_right:
    mov eax, 11
    jmp .done
.not_resize:
    mov eax, [rsp+0x28]
    mov ecx, [rsp+0x2C]
    mov r9d, [rel g_clientW]
    cmp ecx, TITLEBAR_H
    jae .client
    ; 关闭 / 最大化 / 最小化按钮
    mov r10d, r9d
    sub r10d, CAPTION_BTN_W*3
    cmp eax, r10d
    jge .client
    ; 搜索框
    mov r10d, r9d
    shr r10d, 1
    sub r10d, 180
    cmp eax, r10d
    jl .menu
    add r10d, 360
    cmp eax, r10d
    jle .client
.menu:
    cmp eax, 124
    jl .caption
    cmp eax, 362
    jle .client
.caption:
    mov eax, 2
    jmp .done
.client:
    mov eax, 1
.done:
    add rsp, 0x38
    ret


; ecx=x, edx=y；命中表头列分隔线时开始拖动并返回 1
col_resize_begin:
    sub rsp, 0x28
    cmp dword [rel g_view], VIEW_SETTINGS
    je .no
    cmp edx, [rel g_tableHeadY]
    jl .no
    mov r8d, [rel g_tableHeadY]
    add r8d, TABLE_HEAD_H
    cmp edx, r8d
    jge .no
    cmp ecx, [rel g_centerX]
    jl .no
    mov r8d, [rel g_centerX]
    add r8d, [rel g_centerW]
    cmp ecx, r8d
    jge .no
    mov r8d, [rel g_col_album_x]
    mov r9d, ecx
    sub r9d, r8d
    cmp r9d, -4
    jl .try_album
    cmp r9d, 4
    jg .try_album
    mov dword [rel g_col_drag], 1
    mov eax, [rel g_col_artist_x]
    mov [rel g_col_drag_left], eax
    jmp .begin
.try_album:
    mov r8d, [rel g_col_duration_x]
    mov r9d, ecx
    sub r9d, r8d
    cmp r9d, -4
    jl .try_duration
    cmp r9d, 4
    jg .try_duration
    mov dword [rel g_col_drag], 2
    mov eax, [rel g_col_album_x]
    mov [rel g_col_drag_left], eax
    jmp .begin
.try_duration:
    mov r8d, [rel g_col_format_x]
    mov r9d, ecx
    sub r9d, r8d
    cmp r9d, -4
    jl .no
    cmp r9d, 4
    jg .no
    mov dword [rel g_col_drag], 3
    mov eax, [rel g_col_duration_x]
    mov [rel g_col_drag_left], eax
    jmp .begin
.begin:
    mov rcx, [rel g_hwnd]
    call [__imp_SetCapture]
    mov eax, 1
    add rsp, 0x28
    ret
.no:
    xor eax, eax
    add rsp, 0x28
    ret

; ecx=鼠标当前 x；更新正在拖动的列宽
col_drag_update:
    sub rsp, 0x58
    mov eax, [rel g_col_drag]
    test eax, eax
    jz .done
    mov edx, ecx
    sub edx, [rel g_col_drag_left]
    mov [rsp+0x20], edx
    cmp eax, 1
    je .pair1
    cmp eax, 2
    je .pair2
    cmp eax, 3
    je .pair3
    jmp .done
.pair1:
    lea r9, [rel g_col_artist_w]
    lea r10, [rel g_col_album_w]
    mov r8d, [r9]
    add r8d, [r10]
    mov eax, 80
    mov ecx, r8d
    sub ecx, 320
    cmp ecx, eax
    jle .pair1_lower
    mov eax, ecx
.pair1_lower:
    mov ecx, 320
    mov edx, r8d
    sub edx, 80
    cmp edx, ecx
    jge .pair1_upper
    mov ecx, edx
.pair1_upper:
    jmp .set
.pair2:
    lea r9, [rel g_col_album_w]
    lea r10, [rel g_col_duration_w]
    mov r8d, [r9]
    add r8d, [r10]
    mov eax, 80
    mov ecx, r8d
    sub ecx, 120
    cmp ecx, eax
    jle .pair2_lower
    mov eax, ecx
.pair2_lower:
    mov ecx, 320
    mov edx, r8d
    sub edx, 40
    cmp edx, ecx
    jge .pair2_upper
    mov ecx, edx
.pair2_upper:
    jmp .set
.pair3:
    lea r9, [rel g_col_duration_w]
    lea r10, [rel g_col_format_w]
    mov r8d, [r9]
    add r8d, [r10]
    mov eax, 40
    mov ecx, r8d
    sub ecx, 180
    cmp ecx, eax
    jle .pair3_lower
    mov eax, ecx
.pair3_lower:
    mov ecx, 120
    mov edx, r8d
    sub edx, 50
    cmp edx, ecx
    jge .pair3_upper
    mov ecx, edx
.pair3_upper:
    jmp .set
.set:
    mov [rsp+0x24], r8d
    mov [rsp+0x28], r9
    mov [rsp+0x30], r10
    mov [rsp+0x38], eax
    mov [rsp+0x3C], ecx
.apply:
    mov eax, [rsp+0x38]
    mov ecx, [rsp+0x3C]
    cmp eax, ecx
    jg .done
    mov edx, [rsp+0x20]
    cmp edx, eax
    jge .lower_ok
    mov edx, eax
.lower_ok:
    cmp edx, ecx
    jle .upper_ok
    mov edx, ecx
.upper_ok:
    mov r9, [rsp+0x28]
    mov [r9], edx
    mov eax, [rsp+0x24]
    sub eax, edx
    mov r10, [rsp+0x30]
    mov [r10], eax
    call invalidate_columns_region
.done:
    add rsp, 0x58
    ret

; ============================================================
;  拖动排序窗口协调（纯顺序模型见 drag_reorder.inc）
; ============================================================

drag_reorder_clear_failure:
    sub rsp, 0x28
    cmp dword [rel g_drag_reorder_failed], 0
    je .done
    mov dword [rel g_drag_reorder_failed], 0
    call invalidate_window
.done:
    add rsp, 0x28
    ret

; ecx=按下 x，edx=按下 y，r8d=源视图槽位；eax=1 已进入按下态。
; 只有底层数组与未筛选/未排序视图逐槽一致时才启用，避免移动错行。
drag_reorder_ui_begin:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    mov [rsp+0x28], r8d
    cmp dword [rel g_drag_reorder_ui], 0
    jne .no
    cmp dword [rel g_multi_select], 0
    jne .no
    cmp dword [rel g_sort_mode], 0
    jne .no
    cmp dword [rel g_search_len], 0
    jne .no
    cmp dword [rel g_col_drag], 0
    jne .no
    cmp dword [rel g_volume_drag], 0
    jne .no
    cmp dword [rel g_seek_drag], 0
    jne .no
    mov ecx, [rel g_view]
    mov [rsp+0x2C], ecx
    cmp ecx, VIEW_QUEUE
    jne .check_playlist
    mov edx, [rel g_queue_count]
    cmp edx, [rel g_view_count]
    jne .no
    jmp .count_ready
.check_playlist:
    mov eax, ecx
    sub eax, VIEW_USER_BASE
    test eax, eax
    js .no
    cmp eax, MAX_USER_PLAYLISTS
    jae .no
    cmp eax, [rel g_user_playlist_count]
    jae .no
    lea r9, [rel g_user_playlist_counts]
    mov edx, [r9+rax*4]
    cmp edx, [rel g_view_count]
    jne .no
.count_ready:
    test edx, edx
    jle .no
    mov [rsp+0x30], edx
    cmp dword [rel g_view], VIEW_QUEUE
    jne .duplicate_checked
    lea rcx, [rel g_queue_order]
    call drag_reorder_has_duplicate
    test eax, eax
    jnz .no
.duplicate_checked:
    mov ecx, [rsp+0x28]
    test ecx, ecx
    js .no
    cmp ecx, [rsp+0x30]
    jae .no
    mov ecx, [rel g_view]
    mov edx, [rsp+0x28]
    mov r8d, [rsp+0x30]
    call drag_reorder_start
    test eax, eax
    jz .no
    lea rdx, [rel g_view_order]
    mov ecx, [rsp+0x28]
    mov eax, [rdx+rcx*4]
    mov [rel g_drag_reorder_source_track], eax
    mov eax, [rsp+0x20]
    mov [rel g_drag_reorder_start_x], eax
    mov eax, [rsp+0x24]
    mov [rel g_drag_reorder_start_y], eax
    mov dword [rel g_drag_reorder_failed], 0
    mov dword [rel g_drag_reorder_ui], 1
    mov rcx, [rel g_hwnd]
    call [__imp_SetCapture]
    mov eax, 1
    jmp .done
.no:
    xor eax, eax
.done:
    add rsp, 0x38
    ret

; edx=当前未缩放的鼠标 y；eax=可见行带内最接近的原始列表插入边界。
drag_reorder_pointer_slot:
    mov r8d, [rel g_visible_rows]
    test r8d, r8d
    jle .use_scroll
    mov r9d, [rel g_row_h]
    test r9d, r9d
    jle .use_scroll
    mov r10d, r8d
    imul r10d, r9d
    mov eax, edx
    sub eax, [rel g_rowStartY]
    test eax, eax
    jns .above_ok
    xor eax, eax
.above_ok:
    cmp eax, r10d
    jle .below_ok
    mov eax, r10d
.below_ok:
    xor edx, edx
    div r9d
    mov r8d, eax
    shr r9d, 1
    cmp edx, r9d
    jl .row_ready
    inc r8d
.row_ready:
    mov eax, [rel g_scroll_top]
    add eax, r8d
    jmp .clamp
.use_scroll:
    mov eax, [rel g_scroll_top]
.clamp:
    test eax, eax
    jns .lower_ok
    xor eax, eax
.lower_ok:
    cmp eax, [rel g_drag_reorder_row_count]
    jle .done
    mov eax, [rel g_drag_reorder_row_count]
.done:
    ret

; ecx=x，edx=y。移动超过系统拖动阈值后把指针位置映射成插入边界并重绘。
drag_reorder_ui_mouse_move:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    mov [rsp+0x24], edx
    cmp dword [rel g_drag_reorder_ui], 1
    jne .dragging
    mov eax, ecx
    sub eax, [rel g_drag_reorder_start_x]
    test eax, eax
    jns .dx_ok
    neg eax
.dx_ok:
    mov r8d, edx
    sub r8d, [rel g_drag_reorder_start_y]
    test r8d, r8d
    jns .dy_ok
    neg r8d
.dy_ok:
    cmp eax, 4
    jae .activate
    cmp r8d, 4
    jb .done
.activate:
    mov dword [rel g_drag_reorder_ui], 2
.dragging:
    cmp dword [rel g_drag_reorder_ui], 2
    jne .done
    mov edx, [rsp+0x24]
    call drag_reorder_pointer_slot
    mov [rsp+0x28], eax
    mov ecx, eax
    mov r8d, [rel g_drag_reorder_insert]
    mov [rsp+0x2C], r8d
    call drag_reorder_update
    test eax, eax
    js .done
    cmp eax, [rsp+0x2C]
    je .done
    call invalidate_rows_region
.done:
    add rsp, 0x38
    ret

; 用户取消/失焦：清模型、释放本特征持有的捕获并清除指示线。
drag_reorder_ui_cancel:
    sub rsp, 0x28
    cmp dword [rel g_drag_reorder_ui], 0
    je .inactive
    call drag_reorder_cancel
    mov dword [rel g_drag_reorder_ui], 0
    call [__imp_ReleaseCapture]
    call invalidate_rows_region
    mov eax, 1
    jmp .done
.inactive:
    xor eax, eax
.done:
    add rsp, 0x28
    ret

; WM_CAPTURECHANGED 表示捕获已被别的组件取得，此时绝不反向 ReleaseCapture。
drag_reorder_ui_capture_lost:
    sub rsp, 0x28
    cmp dword [rel g_drag_reorder_ui], 0
    je .done
    call drag_reorder_cancel
    mov dword [rel g_drag_reorder_ui], 0
    call invalidate_rows_region
.done:
    add rsp, 0x28
    ret

; 抬起：未越过阈值按普通单击激活该行；真正拖动才提交；其它情况均不保存。
drag_reorder_ui_mouse_up:
    sub rsp, 0x38
    mov eax, [rel g_drag_reorder_ui]
    test eax, eax
    jz .done
    cmp eax, 1
    je .plain_click
    call drag_reorder_commit
    mov [rsp+0x20], eax
    mov [rsp+0x24], edx
    mov dword [rel g_drag_reorder_ui], 0
    call [__imp_ReleaseCapture]
    call invalidate_rows_region
    cmp dword [rsp+0x24], 0
    je .done
    mov ecx, [rsp+0x20]
    call drag_reorder_ui_apply
    jmp .done
.plain_click:
    call drag_reorder_cancel
    mov dword [rel g_drag_reorder_ui], 0
    call [__imp_ReleaseCapture]
    call invalidate_rows_region
    mov eax, [rel g_drag_reorder_source_track]
    test eax, eax
    js .done
    cmp eax, [rel g_track_count]
    jae .done
    mov [rel g_current], eax
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    call track_selected
    call invalidate_window
.done:
    add rsp, 0x38
    ret

; ecx=纯模型提交的最终槽位；先备份，再移动并事务落盘。
; 失败恢复顺序/当前 ID/选择 ID/滚动位置，返回 eax=0 并保留应用内提示。
drag_reorder_ui_apply:
    sub rsp, 0x68
    mov [rsp+0x20], ecx
    mov eax, [rel g_drag_reorder_view]
    mov [rsp+0x28], eax
    cmp eax, [rel g_view]
    jne .reject
    mov ecx, [rel g_drag_reorder_source]
    mov [rsp+0x2C], ecx
    mov edx, [rel g_drag_reorder_row_count]
    mov [rsp+0x24], edx
    cmp eax, VIEW_QUEUE
    jne .playlist_array
    cmp edx, [rel g_queue_count]
    jne .reject
    lea rax, [rel g_queue_order]
    mov [rsp+0x48], rax
    jmp .array_ready
.playlist_array:
    sub eax, VIEW_USER_BASE
    test eax, eax
    js .reject
    cmp eax, MAX_USER_PLAYLISTS
    jae .reject
    cmp eax, [rel g_user_playlist_count]
    jae .reject
    lea r9, [rel g_user_playlist_counts]
    cmp edx, [r9+rax*4]
    jne .reject
    shl eax, 8
    lea rax, [rel g_user_playlist_tracks]
    mov r9d, [rel g_drag_reorder_view]
    sub r9d, VIEW_USER_BASE
    shl r9d, 8
    add rax, r9
    mov [rsp+0x48], rax
.array_ready:
    mov r10, [rsp+0x48]
    xor r8d, r8d
.backup_loop:
    cmp r8d, [rsp+0x24]
    jge .snapshot
    mov r9d, [r10+r8*4]
    lea rax, [rel g_drag_reorder_backup]
    mov [rax+r8*4], r9d
    inc r8d
    jmp .backup_loop
.snapshot:
    mov eax, [rel g_current]
    mov [rel g_drag_reorder_old_current], eax
    mov eax, [rel g_selected]
    mov [rel g_drag_reorder_old_selected], eax
    mov eax, [rel g_scroll_top]
    mov [rel g_drag_reorder_old_scroll], eax
    mov eax, [rel g_queue_dirty]
    mov [rel g_drag_reorder_old_qdirty], eax
    cmp dword [rsp+0x28], VIEW_QUEUE
    jne .move
    mov dword [rel g_queue_dirty], 1
.move:
    mov rcx, [rsp+0x48]
    mov edx, [rsp+0x24]
    mov r8d, [rsp+0x2C]
    mov r9d, [rsp+0x20]
    call drag_reorder_move_range
    test eax, eax
    jz .reject_after_dirty
    cmp dword [rsp+0x28], VIEW_QUEUE
    jne .save_playlist
    call queue_save_file_no_notify
    jmp .saved
.save_playlist:
    call playlists_save_no_notify
.saved:
    test eax, eax
    jz .restore
    call rebuild_view
    call layout_update
    call invalidate_window
    mov eax, 1
    jmp .done
.reject_after_dirty:
    cmp dword [rsp+0x28], VIEW_QUEUE
    jne .reject
    mov eax, [rel g_drag_reorder_old_qdirty]
    mov [rel g_queue_dirty], eax
.reject:
    xor eax, eax
    jmp .done
.restore:
    mov r10, [rsp+0x48]
    xor r8d, r8d
.restore_loop:
    cmp r8d, [rsp+0x24]
    jge .restore_ids
    lea rax, [rel g_drag_reorder_backup]
    mov r9d, [rax+r8*4]
    mov [r10+r8*4], r9d
    inc r8d
    jmp .restore_loop
.restore_ids:
    mov eax, [rel g_drag_reorder_old_current]
    mov [rel g_current], eax
    mov eax, [rel g_drag_reorder_old_selected]
    mov [rel g_selected], eax
    mov eax, [rel g_drag_reorder_old_scroll]
    mov [rel g_scroll_top], eax
    cmp dword [rsp+0x28], VIEW_QUEUE
    jne .failed_view
    mov eax, [rel g_drag_reorder_old_qdirty]
    mov [rel g_queue_dirty], eax
.failed_view:
    mov eax, [rsp+0x28]
    mov [rel g_drag_reorder_failed_view], eax
    mov dword [rel g_drag_reorder_failed], 1
    call rebuild_view
    call layout_update
    call invalidate_window
    xor eax, eax
.done:
    add rsp, 0x68
    ret

; 在列表行之后覆盖绘制：拖动时显示插入线，保存失败时显示非模态提示。
drag_reorder_draw_overlay:
    sub rsp, 0x28
    cmp dword [rel g_drag_reorder_ui], 2
    jne .failure
    cmp dword [rel g_drag_reorder_active], 0
    je .failure
    cmp dword [rel g_drag_reorder_changed], 0
    je .failure
    mov eax, [rel g_drag_reorder_insert]
    cmp eax, [rel g_scroll_top]
    jl .failure
    mov ecx, [rel g_scroll_top]
    add ecx, [rel g_visible_rows]
    cmp eax, ecx
    jg .failure
    sub eax, [rel g_scroll_top]
    imul eax, [rel g_row_h]
    add eax, [rel g_rowStartY]
    dec eax
    mov rcx, [rel g_centerX]
    add ecx, 6
    mov edx, eax
    mov r8d, [rel g_centerW]
    sub r8d, 12
    mov r9d, 2
    mov r10d, [rel g_clr_accent]
    call fill_rect
.failure:
    cmp dword [rel g_drag_reorder_failed], 0
    je .done
    mov eax, [rel g_drag_reorder_failed_view]
    cmp eax, [rel g_view]
    jne .done
    mov ecx, [rel g_centerX]
    add ecx, [rel g_centerW]
    sub ecx, 286
    mov edx, [rel g_tableHeadY]
    add edx, 2
    mov r8d, 270
    mov r9d, 28
    mov r10d, [rel g_clr_accent_soft]
    mov r11d, 5
    call round_fill
    SET_TEXT g_font_11, g_clr_accent, FLAG_CENTER, 22
    lea rcx, [rel s_drag_reorder_failed]
    mov edx, [rel g_centerX]
    add edx, [rel g_centerW]
    sub edx, 286
    mov r8d, [rel g_tableHeadY]
    add r8d, 4
    mov r9d, 270
    call text_line
.done:
    add rsp, 0x28
    ret

mouse_move:
    sub rsp, 0x38
    movsx eax, r15w
    mov [rsp+0x20], eax
    mov eax, r15d
    sar eax, 16
    movsx eax, ax
    mov [rsp+0x24], eax
    mov ecx, [rsp+0x20]
    call dpi_unscale_value
    mov [rsp+0x20], eax
    mov ecx, [rsp+0x24]
    call dpi_unscale_value
    mov [rsp+0x24], eax
    cmp dword [rel g_drag_reorder_ui], 0
    je .drag_check_done
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    call drag_reorder_ui_mouse_move
    jmp .done
.drag_check_done:
    cmp dword [rel g_col_drag], 0
    je .check_volume_drag
    mov ecx, [rsp+0x20]
    call col_drag_update
    jmp .done
.check_volume_drag:
    cmp dword [rel g_volume_drag], 0
    je .check_seek_drag
    mov ecx, [rsp+0x20]
    call volume_set_from_x
    jmp .done
.check_seek_drag:
    cmp dword [rel g_seek_drag], 0
    je .normal_hover
    mov ecx, [rsp+0x20]
    call seek_preview_from_x
    jmp .done
.normal_hover:
    mov dword [rsp+0x28], -1      ; new hover button
    mov dword [rsp+0x2C], -1      ; new hover row
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x24]
    cmp ecx, TITLEBAR_H
    jae .check_rows
    mov r8d, [rel g_clientW]
    sub r8d, eax
    cmp r8d, CAPTION_BTN_W*3
    jg .hover_done
    mov edx, 2
    cmp r8d, CAPTION_BTN_W
    jle .btn_set
    mov edx, 1
    cmp r8d, CAPTION_BTN_W*2
    jle .btn_set
    xor edx, edx
.btn_set:
    mov [rsp+0x28], edx
    jmp .hover_done
.check_rows:
    cmp eax, [rel g_centerX]
    jl .hover_done
    mov r8d, [rel g_centerX]
    add r8d, [rel g_centerW]
    cmp eax, r8d
    jge .hover_done
    cmp ecx, [rel g_rowStartY]
    jl .hover_done
    mov eax, ecx
    sub eax, [rel g_rowStartY]
    xor edx, edx
    mov r8d, [rel g_row_h]
    div r8d
    mov r9d, eax
    mov ecx, [rel g_view_count]
    mov edx, [rel g_visible_rows]
    mov r8d, [rel g_scroll_top]
    call view_hit_slot
    cmp eax, -1
    je .hover_done
    mov ecx, eax
    call view_index_to_track
    test eax, eax
    js .hover_done
    mov [rsp+0x2C], eax
.hover_done:
    mov eax, [rsp+0x28]
    cmp eax, [rel g_hover_btn]
    jne .changed
    mov eax, [rsp+0x2C]
    cmp eax, [rel g_hover_row]
    je .no_change
.changed:
    mov edx, [rsp+0x28]
    cmp edx, [rel g_hover_btn]
    je .chk_row
    test edx, edx
    jns .invalidate_titlebar
    mov eax, [rel g_hover_btn]
    test eax, eax
    js .chk_row
.invalidate_titlebar:
    xor ecx, ecx
    xor edx, edx
    mov r8d, [rel g_clientW]
    mov r9d, TITLEBAR_H
    call invalidate_rect
.chk_row:
    mov eax, [rsp+0x2C]
    cmp eax, [rel g_hover_row]
    je .apply_hover
    mov ecx, [rel g_hover_row]
    call invalidate_track_row
    mov ecx, [rsp+0x2C]
    call invalidate_track_row
.apply_hover:
    mov eax, [rsp+0x28]
    mov [rel g_hover_btn], eax
    mov eax, [rsp+0x2C]
    mov [rel g_hover_row], eax
.no_change:
    cmp dword [rel g_mouse_tracked], 0
    jne .done
    mov dword [rel g_tme], 24
    mov dword [rel g_tme+4], TME_LEAVE
    mov rax, [rel g_hwnd]
    mov [rel g_tme+8], rax
    mov dword [rel g_tme+16], -1
    lea rcx, [rel g_tme]
    call [__imp_TrackMouseEvent]
    mov dword [rel g_mouse_tracked], 1
.done:
    add rsp, 0x38
    ret


left_click:
    sub rsp, 0x48
    movsx eax, r15w
    mov [rsp+0x20], eax
    mov eax, r15d
    sar eax, 16
    movsx eax, ax
    mov [rsp+0x24], eax
    mov ecx, [rsp+0x20]
    call dpi_unscale_value
    mov [rsp+0x20], eax
    mov ecx, [rsp+0x24]
    call dpi_unscale_value
    mov [rsp+0x24], eax
    call drag_reorder_clear_failure
    mov dword [rel g_search_active], 0
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    call col_resize_begin
    test eax, eax
    jnz .done
    ; 标题栏按钮
    mov ecx, [rsp+0x24]
    cmp ecx, TITLEBAR_H
    jae .not_titlebar
    mov eax, [rsp+0x20]
    mov edx, [rel g_clientW]
    shr edx, 1
    sub edx, 180
    cmp eax, edx
    jl .not_search_hit
    add edx, 360
    cmp eax, edx
    jge .not_search_hit
    cmp ecx, 7
    jl .not_search_hit
    cmp ecx, 35
    jg .not_search_hit
    mov edx, [rel g_clientW]
    shr edx, 1
    add edx, 180
    sub edx, 64
    cmp eax, edx
    jl .search_clear_check
    add edx, 28
    cmp eax, edx
    jl .search_history_click
.search_clear_check:
    mov edx, [rel g_clientW]
    shr edx, 1
    add edx, 180
    sub edx, 32
    cmp eax, edx
    jl .search_focus
    add edx, 28
    cmp eax, edx
    jge .search_focus
    cmp dword [rel g_search_len], 0
    je .search_focus
    call search_clear_state
    call search_refresh
    jmp .done
.search_history_click:
    call show_search_history_menu
    jmp .done
.search_focus:
    call keyboard_focus_search
    jmp .done
.not_search_hit:
    mov eax, [rsp+0x20]
    cmp eax, 130
    jl .top_buttons
    cmp eax, 174
    jl .menu_file
    cmp eax, 210
    jl .menu_play
    cmp eax, 246
    jl .menu_view
    cmp eax, 282
    jl .menu_help
    cmp eax, 322
    jl .menu_speed
    cmp eax, 362
    jl .menu_eq
.top_buttons:
    mov eax, [rsp+0x20]
    mov edx, [rel g_clientW]
    sub edx, eax
    cmp edx, CAPTION_BTN_W
    jle .close
    cmp edx, CAPTION_BTN_W*2
    jle .maximize
    cmp edx, CAPTION_BTN_W*3
    jle .minimize
    jmp .done
.close:
    mov rcx, [rel g_hwnd]
    mov edx, WM_CLOSE
    xor r8d, r8d
    xor r9d, r9d
    call [__imp_PostMessageW]
    jmp .done
.maximize:
    mov rcx, [rel g_hwnd]
    call [__imp_IsZoomed]
    test eax, eax
    jnz .restore
    mov rcx, [rel g_hwnd]
    mov edx, SW_MAXIMIZE
    call [__imp_ShowWindow]
    jmp .done
.restore:
    mov rcx, [rel g_hwnd]
    mov edx, SW_RESTORE
    call [__imp_ShowWindow]
    jmp .done
.minimize:
    mov rcx, [rel g_hwnd]
    mov edx, SW_MINIMIZE
    call [__imp_ShowWindow]
    jmp .done
.menu_file:
    xor ecx, ecx
    call show_title_menu
    jmp .done
.menu_play:
    mov ecx, 1
    call show_title_menu
    jmp .done
.menu_view:
    mov ecx, 2
    call show_title_menu
    jmp .done
.menu_help:
    mov ecx, 3
    call show_title_menu
    jmp .done
.menu_speed:
    mov ecx, 4
    call show_title_menu
    jmp .done
.menu_eq:
    mov ecx, 5
    call show_title_menu
    jmp .done

.not_titlebar:
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x24]
    cmp dword [rel g_view], VIEW_SETTINGS
    jne .not_settings_view
    cmp dword [rel g_sidebar_hidden], 0
    jne .settings_page_click
    cmp eax, SIDEBAR_W
    jl .not_settings_view
.settings_page_click:
    cmp ecx, [rel g_playerY]
    jge .not_settings_view
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    call settings_click
    jmp .done
.not_settings_view:
    cmp dword [rel g_sidebar_hidden], 0
    jne .check_right_panel
    ; 侧栏
    cmp eax, SIDEBAR_W
    jge .check_right_panel
    cmp ecx, 69
    jl .side_done
    cmp ecx, 101
    jl .side_all
    cmp ecx, 102
    jl .side_all
    cmp ecx, 135
    jl .side_recent
    cmp ecx, 168
    jl .side_fav
    cmp ecx, 201
    jl .side_queue
    cmp ecx, 234
    jl .side_history
    jmp .side_done
.side_all:
    xor ecx, ecx
    jmp .side_set
.side_recent:
    mov ecx, 1
    jmp .side_set
.side_fav:
    mov ecx, 2
    jmp .side_set
.side_queue:
    mov ecx, 3
    jmp .side_set
.side_history:
    mov ecx, 4
.side_set:
    call set_view
    jmp .done
.side_done:
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x24]
    cmp eax, SIDEBAR_W
    jge .check_right_panel
    cmp ecx, 279
    jl .side_check_header_plus
    cmp ecx, 310
    jl .side_new_playlist
    mov edx, [rel g_user_playlist_count]
    test edx, edx
    jz .side_check_settings
    mov eax, edx
    imul eax, 31
    add eax, 310
    cmp ecx, eax
    jge .side_check_settings
    mov eax, ecx
    sub eax, 310
    xor edx, edx
    mov ecx, 31
    div ecx
    add eax, VIEW_USER_BASE
    mov ecx, eax
    call set_view
    jmp .done
.side_new_playlist:
    call new_user_playlist
    jmp .done
.side_check_header_plus:
    cmp ecx, 248
    jl .side_check_settings
    cmp ecx, 278
    jg .side_check_settings
    cmp eax, 190
    jl .side_check_settings
    call new_user_playlist
    jmp .done
.side_check_settings:
    mov ecx, [rsp+0x24]
    mov edx, [rel g_sidebarBottom]
    sub edx, 46
    cmp ecx, edx
    jl .check_right_panel
    add edx, 42
    cmp ecx, edx
    jg .check_right_panel
    call open_settings_page
    jmp .done
    ; 右侧面板标签
.check_right_panel:
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x24]
    cmp dword [rel g_rightW], 0
    je .right_done
    cmp eax, [rel g_rightX]
    jl .right_done
    cmp ecx, TITLEBAR_H + 4
    jl .right_done
    cmp ecx, TITLEBAR_H + 34
    jg .right_body
    mov edx, [rel g_rightX]
    add edx, [rel g_rightW]
    sub edx, 36
    cmp eax, edx
    jge .right_close
    mov edx, [rel g_rightX]
    sub eax, edx
    cmp eax, 14
    jl .right_done
    cmp eax, 54
    jl .right_lyrics
    cmp eax, 58
    jl .right_done
    cmp eax, 98
    jl .right_queue
    cmp eax, 102
    jl .right_done
    cmp eax, 142
    jl .right_info
    jmp .right_done
.right_lyrics:
    mov dword [rel g_panel_tab], 0
    call invalidate_right_panel_region
    jmp .done
.right_queue:
    mov dword [rel g_panel_tab], 1
    call invalidate_right_panel_region
    jmp .done
.right_info:
    mov dword [rel g_panel_tab], 2
    call invalidate_right_panel_region
    jmp .done
.right_close:
    call toggle_right_panel
    jmp .done
.right_body:
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x24]
    cmp ecx, [rel g_playerY]
    jge .right_done
    cmp dword [rel g_panel_tab], 0
    je .right_lyrics_body
    cmp dword [rel g_panel_tab], 1
    je .right_queue_body
    ; 信息标签页按钮
    mov edx, [rel g_playerY]
    sub edx, 46
    cmp ecx, edx
    jl .right_done
    add edx, 30
    cmp ecx, edx
    jge .right_done
    mov eax, [rel g_rightW]
    sub eax, 40
    shr eax, 1
    mov edx, [rel g_rightX]
    add edx, 12
    mov r8d, edx
    add r8d, eax
    mov eax, [rsp+0x20]
    cmp eax, edx
    jl .right_done
    cmp eax, r8d
    jl .info_edit_click
    add r8d, 8
    cmp eax, r8d
    jl .right_done
    mov eax, [rel g_rightW]
    sub eax, 40
    shr eax, 1
    add r8d, eax
    mov eax, [rsp+0x20]
    cmp eax, r8d
    jl .info_cover_click
    jmp .right_done
.info_edit_click:
    mov ecx, [rel g_current]
    call dialog_edit_metadata
    jmp .done
.info_cover_click:
    mov ecx, [rel g_current]
    call pick_cover_for_track
    jmp .done
.right_lyrics_body:
    mov eax, [rsp+0x20]
    mov edx, [rel g_rightX]
    add edx, [rel g_rightW]
    sub edx, 36
    cmp eax, edx
    jl .right_done
    add edx, 28
    cmp eax, edx
    jge .right_done
    mov eax, [rsp+0x24]
    cmp eax, TITLEBAR_H + 42
    jl .right_done
    cmp eax, TITLEBAR_H + 66
    jg .right_done
    mov ecx, [rel g_current]
    call dialog_edit_lyrics
    jmp .done
.right_queue_body:
    mov eax, [rsp+0x24]
    sub eax, TITLEBAR_H + 98
    test eax, eax
    js .right_done
    xor edx, edx
    mov ecx, 40
    div ecx
    mov r8d, eax
    mov ecx, [rel g_playerY]
    sub ecx, 8
    sub ecx, TITLEBAR_H + 98
    xor edx, edx
    mov eax, ecx
    mov ecx, 40
    div ecx
    cmp r8d, eax
    jae .right_done
    mov ecx, [rel g_queue_count]
    sub ecx, eax
    jns .q_start_ok
    xor ecx, ecx
.q_start_ok:
    mov eax, r8d
    add eax, ecx
    cmp eax, [rel g_queue_count]
    jae .right_done
    lea rdx, [rel g_queue_order]
    mov eax, [rdx+rax*4]
    mov [rel g_current], eax
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    mov ecx, PLAYBACK_INTENT_PLAY
    call playback_state_set_intent
    call track_selected
    call invalidate_window
    jmp .done
.right_done:
    ; 空库引导按钮
    cmp dword [rel g_view_count], 0
    jne .empty_click_done
    cmp dword [rel g_view], VIEW_USER_BASE
    jae .empty_click_done
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_empty_import_rect]
    call settings_point_in_rect
    test eax, eax
    jz .empty_folder_check
    mov ecx, CMD_OPEN
    call handle_menu_command
    jmp .done
.empty_folder_check:
    mov ecx, [rsp+0x20]
    mov edx, [rsp+0x24]
    lea r8, [rel g_empty_folder_rect]
    call settings_point_in_rect
    test eax, eax
    jz .empty_click_done
    mov ecx, CMD_IMPORT_FOLDER
    call handle_menu_command
    jmp .done
.empty_click_done:
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x24]
    ; 工具栏动作
    cmp ecx, [rel g_toolbarY]
    jl .tb_check_done
    mov edx, [rel g_toolbarY]
    add edx, TOOLBAR_H
    cmp ecx, edx
    jge .tb_check_done
    cmp dword [rel g_multi_select], 0
    jne .tb_batch_click
    mov edx, [rel g_btn_import_x]
    cmp eax, edx
    jl .tb_playall_check
    add edx, 54
    cmp eax, edx
    jl .tb_open
.tb_playall_check:
    mov edx, [rel g_btn_random_x]
    cmp eax, edx
    jl .tb_playall_check2
    add edx, 54
    cmp eax, edx
    jl .tb_random
.tb_playall_check2:
    mov edx, [rel g_btn_playall_x]
    cmp eax, edx
    jl .tb_sort_check
    add edx, 86
    cmp eax, edx
    jl .tb_playall
    jmp .tb_check_done
.tb_open:
    call show_import_menu
    jmp .done
.tb_playall:
    call play_view_all
    jmp .done
.tb_random:
    call play_random
    jmp .done
.tb_sort_check:
    mov eax, [rsp+0x20]
    mov edx, [rel g_btn_sort_x]
    cmp eax, edx
    jl .tb_multi_check
    add edx, 140
    cmp eax, edx
    jge .tb_multi_check
    call show_sort_menu
    jmp .done
.tb_multi_check:
    mov eax, [rsp+0x20]
    mov edx, [rel g_btn_multi_x]
    cmp eax, edx
    jl .tb_check_done
    add edx, 58
    cmp eax, edx
    jge .tb_check_done
    call batch_toggle_mode
    jmp .done
.tb_batch_click:
    mov eax, [rsp+0x20]
    mov edx, [rel g_batch_all_x]
    cmp eax, edx
    jl .tb_batch_playlist_check
    add edx, 78
    cmp eax, edx
    jl .tb_batch_all
.tb_batch_playlist_check:
    mov edx, [rel g_batch_playlist_x]
    cmp eax, edx
    jl .tb_batch_queue_check
    add edx, 78
    cmp eax, edx
    jl .tb_batch_playlist
.tb_batch_queue_check:
    mov edx, [rel g_batch_queue_x]
    cmp eax, edx
    jl .tb_batch_fav_check
    add edx, 64
    cmp eax, edx
    jl .tb_batch_queue
.tb_batch_fav_check:
    mov edx, [rel g_batch_fav_x]
    cmp eax, edx
    jl .tb_batch_done_check
    add edx, 54
    cmp eax, edx
    jl .tb_batch_fav
.tb_batch_done_check:
    mov edx, [rel g_batch_done_x]
    cmp eax, edx
    jl .tb_check_done
    add edx, 58
    cmp eax, edx
    jge .tb_check_done
    call batch_exit_mode
    jmp .done
.tb_batch_all:
    call batch_toggle_all
    jmp .done
.tb_batch_playlist:
    mov eax, [rel g_view]
    sub eax, VIEW_USER_BASE
    js .tb_batch_playlist_add
    cmp eax, [rel g_user_playlist_count]
    jae .tb_batch_playlist_add
    call batch_remove_from_playlist
    jmp .done
.tb_batch_playlist_add:
    call show_batch_playlist_menu
    jmp .done
.tb_batch_queue:
    cmp dword [rel g_view], VIEW_QUEUE
    jne .tb_batch_queue_add
    call batch_remove_from_queue
    jmp .done
.tb_batch_queue_add:
    call batch_add_queue
    jmp .done
.tb_batch_fav:
    call batch_add_favorites
    jmp .done
.tb_check_done:
    ; 播放栏
    cmp ecx, [rel g_playerY]
    jge .player
    ; 列表行
    mov r8d, [rel g_centerX]
    cmp eax, r8d
    jl .done
    add r8d, [rel g_centerW]
    cmp eax, r8d
    jge .done
    cmp ecx, [rel g_rowStartY]
    jl .done
    mov r9d, [rel g_rowStartY]
    mov eax, ecx
    sub eax, r9d
    xor edx, edx
    mov r8d, [rel g_row_h]
    div r8d
    mov r9d, eax
    mov ecx, [rel g_view_count]
    mov edx, [rel g_visible_rows]
    mov r8d, [rel g_scroll_top]
    call view_hit_slot
    cmp eax, -1
    je .done
    mov [rsp+0x2C], eax
    mov ecx, eax
    call view_index_to_track
    test eax, eax
    js .done
    mov [rsp+0x28], eax
    mov edx, [rel g_col_heart_x]
    mov eax, [rsp+0x20]
    cmp eax, edx
    jl .row_check_more
    add edx, 30
    cmp eax, edx
    jge .row_check_more
    mov ecx, [rsp+0x28]
    call toggle_favorite_index
    call invalidate_window
    jmp .done
.row_check_more:
    mov edx, [rel g_col_more_x]
    mov eax, [rsp+0x20]
    cmp eax, edx
    jl .row_select
    add edx, 30
    cmp eax, edx
    jge .row_select
    mov eax, [rsp+0x28]
    mov [rel g_ctx_track], eax
    call show_track_menu
    jmp .done
.row_select:
    mov eax, [rsp+0x28]
    cmp dword [rel g_multi_select], 0
    jne .row_select_toggle
    mov ecx, [rel g_view]
    mov edx, [rsp+0x2C]
    mov r8d, [rsp+0x20]
    mov r9d, [rsp+0x24]
    call drag_reorder_ui_begin
    test eax, eax
    jnz .done
    mov eax, [rsp+0x28]
    jmp .row_play_track
.row_select_toggle:
    lea r8, [rel g_checked_tracks]
    xor byte [r8+rax], 1
    mov ecx, eax
    call invalidate_track_row
    jmp .done
.row_play_track:
    mov [rel g_current], eax
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    call track_selected
    call invalidate_window
    jmp .done

.player:
    ; 播放条右侧图标
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x24]
    mov r8d, [rel g_playerY]
    add r8d, 8
    cmp ecx, r8d
    jl .player_controls
    add r8d, 48
    cmp ecx, r8d
    jg .player_controls
    mov edx, [rel g_clientW]
    sub edx, eax
    cmp edx, 37
    jl .player_expand_click
    cmp edx, 69
    jl .player_sidebar_click
    cmp edx, 101
    jl .player_lyrics_click
    cmp edx, 133
    jl .player_volume_click
    cmp edx, 150
    jl .player_controls
    cmp edx, 242
    jge .player_controls
    mov ecx, [rsp+0x20]
    call volume_set_from_x
    mov dword [rel g_volume_drag], 1
    mov rcx, [rel g_hwnd]
    call [__imp_SetCapture]
    call invalidate_window
    jmp .done
.player_expand_click:
    call toggle_maximize
    jmp .done
.player_lyrics_click:
    call toggle_right_panel
    jmp .done
.player_sidebar_click:
    call toggle_sidebar
    jmp .done
.player_volume_click:
    call toggle_mute
    call invalidate_window
    jmp .done
.player_controls:
    ; 进度条点击跳转
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x24]
    mov edx, [rel g_clientW]
    shr edx, 1
    sub edx, 210
    cmp eax, edx
    jl .player_shuffle_check
    add edx, 420
    cmp eax, edx
    jge .player_shuffle_check
    mov edx, [rel g_playerY]
    add edx, 40
    cmp ecx, edx
    jl .player_shuffle_check
    add edx, 20
    cmp ecx, edx
    jg .player_shuffle_check
    mov ecx, [rsp+0x20]
    call seek_preview_from_x
    mov dword [rel g_seek_drag], 1
    mov rcx, [rel g_hwnd]
    call [__imp_SetCapture]
    call invalidate_window
    jmp .done
.player_shuffle_check:
    ; 随机播放图标
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x24]
    mov edx, [rel g_clientW]
    shr edx, 1
    sub edx, 110
    cmp eax, edx
    jl .player_repeat_check
    add edx, 28
    cmp eax, edx
    jge .player_repeat_check
    mov edx, [rel g_playerY]
    add edx, 10
    cmp ecx, edx
    jl .player_repeat_check
    add edx, 28
    cmp ecx, edx
    jg .player_repeat_check
    call play_random
    jmp .done
.player_repeat_check:
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x24]
    mov edx, [rel g_clientW]
    shr edx, 1
    add edx, 82
    cmp eax, edx
    jl .player_play_check
    add edx, 28
    cmp eax, edx
    jge .player_play_check
    mov edx, [rel g_playerY]
    add edx, 10
    cmp ecx, edx
    jl .player_play_check
    add edx, 28
    cmp ecx, edx
    jg .player_play_check
    call toggle_repeat_mode
    jmp .done
.player_play_check:
    ; 播放按钮
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x24]
    mov edx, [rel g_clientW]
    shr edx, 1
    mov r8d, edx
    mov r9d, [rel g_playerY]
    add r9d, 24
    ; 收藏（左）
    cmp eax, 240
    jl .chk_play
    cmp eax, 266
    jg .chk_play
    cmp ecx, [rel g_playerY]
    jl .chk_play
    mov r10d, [rel g_playerY]
    add r10d, 45
    cmp ecx, r10d
    jg .chk_play
    call toggle_current_favorite
    call invalidate_window
    jmp .done
.chk_play:
    sub eax, edx
    cmp eax, -20
    jl .chk_prev
    cmp eax, 20
    jg .chk_prev
    sub ecx, r9d
    cmp ecx, -20
    jl .chk_prev
    cmp ecx, 20
    jg .chk_prev
    call toggle_play_sim
    call invalidate_window
    jmp .done
.chk_prev:
    ; 上一首 / 下一首
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x24]
    mov edx, [rel g_clientW]
    shr edx, 1
    mov r8d, edx
    sub r8d, 54
    mov r9d, [rel g_playerY]
    add r9d, 24
    sub eax, r8d
    cmp eax, -16
    jl .chk_next
    cmp eax, 16
    jg .chk_next
    sub ecx, r9d
    cmp ecx, -16
    jl .chk_next
    cmp ecx, 16
    jg .chk_next
    dec dword [rel g_current]
    mov eax, [rel g_current]
    cmp eax, TRACK_COUNT
    jge .prev_ok
    mov eax, [rel g_track_count]
    dec eax
    cmp eax, TRACK_COUNT
    jge .prev_store
    xor eax, eax
.prev_store:
    mov [rel g_current], eax
.prev_ok:
    mov eax, [rel g_current]
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    call track_selected
    call invalidate_window
    jmp .done
.chk_next:
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x24]
    mov edx, [rel g_clientW]
    shr edx, 1
    mov r8d, edx
    add r8d, 54
    mov r9d, [rel g_playerY]
    add r9d, 24
    sub eax, r8d
    cmp eax, -16
    jl .done
    cmp eax, 16
    jg .done
    sub ecx, r9d
    cmp ecx, -16
    jl .done
    cmp ecx, 16
    jg .done
    inc dword [rel g_current]
    mov eax, [rel g_track_count]
    cmp dword [rel g_current], eax
    jl .next_ok
    mov dword [rel g_current], TRACK_COUNT
    cmp eax, TRACK_COUNT
    jg .next_ok
    mov dword [rel g_current], 0
.next_ok:
    mov eax, [rel g_current]
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    call track_selected
    call invalidate_window
.done:
    add rsp, 0x48
    ret

left_dblclick:
    sub rsp, 0x38
    cmp dword [rel g_multi_select], 0
    jne .done
    movsx eax, r15w
    mov [rsp+0x20], eax
    mov eax, r15d
    sar eax, 16
    movsx eax, ax
    mov [rsp+0x24], eax
    mov ecx, [rsp+0x20]
    call dpi_unscale_value
    mov [rsp+0x20], eax
    mov ecx, [rsp+0x24]
    call dpi_unscale_value
    mov [rsp+0x24], eax
    mov eax, [rsp+0x20]
    mov ecx, [rsp+0x24]
    mov r8d, [rel g_centerX]
    cmp eax, r8d
    jl .done
    add r8d, [rel g_centerW]
    cmp eax, r8d
    jge .done
    cmp ecx, [rel g_rowStartY]
    jl .done
    mov r9d, [rel g_rowStartY]
    mov eax, ecx
    sub eax, r9d
    xor edx, edx
    mov r8d, [rel g_row_h]
    div r8d
    mov r9d, eax
    mov ecx, [rel g_view_count]
    mov edx, [rel g_visible_rows]
    mov r8d, [rel g_scroll_top]
    call view_hit_slot
    cmp eax, -1
    je .done
    mov ecx, eax
    call view_index_to_track
    test eax, eax
    js .done
    mov [rel g_current], eax
    mov [rel g_selected], eax
    mov dword [rel g_pos_tenths], 0
    mov ecx, PLAYBACK_INTENT_PLAY
    call playback_state_set_intent
    call track_selected
    call invalidate_window
.done:
    add rsp, 0x38
    ret

toggle_current_favorite:
    sub rsp, 0x28
    mov ecx, [rel g_current]
    call toggle_favorite_index
    add rsp, 0x28
    ret


toggle_play_sim:
    sub rsp, 0x28
    cmp dword [rel g_track_count], 0
    jg .has_tracks
    add rsp, 0x28
    ret
.has_tracks:
    call playback_state_reconcile
    mov [rsp+0x20], eax
    call playback_state_read
    test eax, eax
    je .play
    xor ecx, ecx
    call playback_state_set_intent
    call bass_apply_playing
    add rsp, 0x28
    ret
.play:
    cmp dword [rsp+0x20], PLAYBACK_ACTIVE_STOPPED
    jne .request_play
    call history_stats_integration_finish
    call bass_release_stream
.request_play:
    call current_track
    mov ecx, [rax+32]
    imul ecx, ecx, 10
    cmp dword [rel g_pos_tenths], ecx
    jl .start
    mov dword [rel g_pos_tenths], 0
.start:
    mov ecx, PLAYBACK_INTENT_PLAY
    call playback_state_set_intent
    call bass_apply_playing
    add rsp, 0x28
    ret

; ============================================================
; ：唯一窗口 Timer owner。
; 状态是唯一依据：淡入淡出 20 ms；播放、队列延迟保存或 SMTC 待同步
; 为 200 ms；桌面歌词可见且其余任务空闲时降到 1 s；否则停用。
; ============================================================
timer_smtc_pending:
    sub rsp, 0x28
    cmp dword [rel g_smtc_inited], 0
    je .no
    cmp qword [rel g_smtc_controls], 0
    je .no
    call current_track
    mov rdx, rax
    mov ecx, [rel g_current]
    cmp ecx, [rel g_smtc_sig_track]
    jne .yes
    mov rcx, [rdx]
    cmp rcx, [rel g_smtc_sig_title]
    jne .yes
    mov rcx, [rdx+8]
    cmp rcx, [rel g_smtc_sig_artist]
    jne .yes
    mov rcx, [rdx+16]
    cmp rcx, [rel g_smtc_sig_album]
    jne .yes
    call playback_state_read
    cmp eax, [rel g_smtc_last_playing]
    jne .yes
.no:
    xor eax, eax
    add rsp, 0x28
    ret
.yes:
    mov eax, 1
    add rsp, 0x28
    ret

timer_desired_interval:
    sub rsp, 0x28
    mov dword [rsp+0x20], 0
    cmp dword [rel g_timer_shutdown], 0
    jne .off
    cmp qword [rel g_hwnd], 0
    je .off
    call [__imp_GetTickCount64]
    mov rdx, rax
    call sleep_timer_interval_at_now
    mov [rsp+0x20], eax
    cmp dword [rel g_fade_active], 0
    jne .fast
    call playback_state_read
    test eax, eax
    jnz .work
    call playback_state_needs_reconcile
    test eax, eax
    jnz .work
    cmp dword [rel g_queue_dirty], 0
    jne .work
    call timer_smtc_pending
    test eax, eax
    jnz .work
%if ENABLE_DESKTOP_LYRICS
    cmp dword [rel g_desktop_lyrics_enabled], 0
    je .off
    cmp qword [rel g_lyrics_hwnd], 0
    je .off
    ; 暂停时曲目或位置变化仍走原有的 200 ms 响应；1 s 仅作歌词内容变更的低频兜底。
    mov eax, [rel g_current]
    cmp eax, [rel g_timer_desktop_track]
    jne .work
    mov eax, [rel g_pos_tenths]
    cmp eax, [rel g_timer_desktop_pos]
    jne .work
    jmp .low
%endif
.off:
    xor eax, eax
    jmp .bounded
.fast:
    mov eax, 20
    jmp .bounded
.work:
    mov eax, 200
    jmp .bounded
.low:
    mov eax, 1000
.bounded:
    mov edx, [rsp+0x20]
    test edx, edx
    jz .done
    test eax, eax
    jz .use_sleep
    cmp edx, eax
    jae .done
.use_sleep:
    mov eax, edx
.done:
    add rsp, 0x28
    ret

timer_sync:
    sub rsp, 0x38
    call timer_desired_interval
    mov [rsp+0x20], eax
    mov eax, [rel g_timer_interval]
    mov [rsp+0x24], eax
    cmp eax, [rsp+0x20]
    je .done
    cmp dword [rsp+0x20], 0
    je .turn_off
    mov rcx, [rel g_hwnd]
    test rcx, rcx
    jz .force_off
    mov edx, 1
    mov r8d, [rsp+0x20]
    xor r9d, r9d
    call [__imp_SetTimer]
    test rax, rax
    jz .set_failed
    mov eax, [rsp+0x20]
    mov [rel g_timer_interval], eax
    cmp dword [rsp+0x24], 0
    jne .done
    mov dword [rel g_timer_elapsed], 0
    jmp .done
.set_failed:
    ; 不允许失败后保留旧频率并继续按新频率记账；后续消息会重新尝试设置。
    cmp dword [rsp+0x24], 0
    je .clear
    mov rcx, [rel g_hwnd]
    test rcx, rcx
    jz .clear
    mov edx, 1
    call [__imp_KillTimer]
    jmp .clear
.turn_off:
    mov rcx, [rel g_hwnd]
    test rcx, rcx
    jz .clear
    mov edx, 1
    call [__imp_KillTimer]
.clear:
    mov dword [rel g_timer_interval], 0
    mov dword [rel g_timer_elapsed], 0
    jmp .done
.force_off:
    mov dword [rel g_timer_interval], 0
    mov dword [rel g_timer_elapsed], 0
.done:
    add rsp, 0x38
    ret

timer_shutdown:
    sub rsp, 0x28
    call sleep_timer_cancel
    mov dword [rel g_timer_shutdown], 1
    cmp dword [rel g_timer_interval], 0
    je .clear
    mov rcx, [rel g_hwnd]
    test rcx, rcx
    jz .clear
    mov edx, 1
    call [__imp_KillTimer]
.clear:
    mov dword [rel g_timer_interval], 0
    mov dword [rel g_timer_elapsed], 0
    add rsp, 0x28
    ret

; UI commands arm against the same unsigned monotonic clock used by WM_TIMER.
; Successful state changes immediately ask the existing owner to reschedule.
sleep_timer_set_seconds:
    sub rsp, 0x38
    mov [rsp+0x20], ecx
    call [__imp_GetTickCount64]
    mov rdx, rax
    mov ecx, [rsp+0x20]
    call sleep_timer_arm_seconds
    test eax, eax
    jz .done
    call timer_sync
    mov eax, 1
.done:
    add rsp, 0x38
    ret

sleep_timer_cancel_runtime:
    sub rsp, 0x28
    call sleep_timer_cancel
    call timer_sync
    add rsp, 0x28
    ret

sleep_timer_arm_track_end:
    sub rsp, 0x28
    mov ecx, 1
    call sleep_timer_set_end_of_track
    call timer_sync
    add rsp, 0x28
    ret

on_timer_tick:
    sub rsp, 0x28
    ; WM_TIMER can be delayed or coalesced, so the sleep deadline is evaluated
    ; against the wall clock on every notification rather than accumulated.
    call [__imp_GetTickCount64]
    mov rdx, rax
    call sleep_timer_tick
    cmp eax, SLEEP_TIMER_ACTION_STOP_NOW
    jne .sleep_done
    call media_stop
.sleep_done:
    mov eax, [rel g_timer_interval]
    test eax, eax
    jz .sync
    add [rel g_timer_elapsed], eax
    cmp dword [rel g_fade_active], 0
    je .check_work
    call on_fade_tick
.check_work:
    cmp dword [rel g_timer_elapsed], 200
    jl .sync
    mov dword [rel g_timer_elapsed], 0
    call on_timer
.sync:
    call timer_sync
    add rsp, 0x28
    ret

on_timer:
    sub rsp, 0x38
    ; Reconcile once at the Timer boundary, then let every later branch use the
    ; same cached contract.  UNKNOWN/STALLED/pending PAUSED never look active.
    call playback_state_reconcile
    mov [rsp+0x2C], eax
    call playback_state_read
    test eax, eax
    jz .history_tick_done
    call history_stats_integration_tick
.history_tick_done:
    cmp dword [rel g_queue_dirty], 0
    je .queue_save_done
    inc dword [rel g_queue_dirty_ticks]
    cmp dword [rel g_queue_dirty_ticks], 5
    jl .queue_save_done
    mov dword [rel g_queue_dirty_ticks], 0
    call queue_save_file
.queue_save_done:
    call timer_smtc_pending
    test eax, eax
    jz .smtc_done
    call smtc_tick
.smtc_done:
%if ENABLE_DESKTOP_LYRICS
    call desktop_lyrics_update
    mov eax, [rel g_current]
    mov [rel g_timer_desktop_track], eax
    mov eax, [rel g_pos_tenths]
    mov [rel g_timer_desktop_pos], eax
%endif
    cmp dword [rsp+0x2C], PLAYBACK_ACTIVE_STOPPED
    je .query_stopped
    cmp dword [rel g_seek_drag], 0
    jne .done
    call playback_state_read
    test eax, eax
    je .done
    mov ecx, [rel g_bass_stream]
    xor edx, edx
    call [rel g_pBASS_ChannelGetPosition]
    cmp rax, -1
    je .done
    mov rdx, rax
    mov ecx, [rel g_bass_stream]
    call [rel g_pBASS_ChannelBytes2Seconds]
    movsd xmm1, [rel dbl_ten]
    mulsd xmm0, xmm1
    cvttsd2si eax, xmm0
.have_pos:
    mov [rsp+0x20], eax
    mov eax, [rel g_ab_track]
    cmp eax, [rel g_current]
    jne .ab_ok
    cmp dword [rel g_ab_a], 0
    jl .ab_ok
    mov edx, [rel g_ab_b]
    cmp edx, [rel g_ab_a]
    jle .ab_ok
    mov eax, [rsp+0x20]
    cmp eax, edx
    jl .ab_ok
    mov ecx, [rel g_ab_a]
    mov [rel g_pos_tenths], ecx
    mov ecx, [rel g_bass_stream]
    test ecx, ecx
    jz .ab_redraw
    call bass_seek_handle_to_tenths
.ab_redraw:
    call invalidate_window
    jmp .done
.ab_ok:
    mov eax, [rsp+0x20]
    mov edx, [rel g_current]
    imul edx, edx, TRACK_SIZE
    lea rcx, [rel g_tracks]
    add rcx, rdx
    mov edx, [rcx+32]
    imul edx, edx, 10
    ; Preserve the duration-tenths across the backend/timer/statistics calls.
    ; EDX is volatile and may be clobbered before the natural-stop path.
    mov [rsp+0x24], edx
    cmp eax, edx
    jl .setpos
    jmp .track_end

; ChannelIsActive returned STOPPED asynchronously (or at a natural end before
; the position sample).  Reconcile cleared intent but kept the valid handle so
; the history session and repeat policy finish through the normal terminal path.
.query_stopped:
    mov eax, [rel g_current]
    test eax, eax
    js .stopped_cleanup
    cmp eax, [rel g_track_count]
    jge .stopped_cleanup
    imul eax, eax, TRACK_SIZE
    lea rcx, [rel g_tracks]
    mov edx, [rcx+rax+32]
    imul edx, edx, 10
    mov [rsp+0x24], edx
    jmp .track_end
.stopped_cleanup:
    call bass_release_stream
    jmp .done
.track_end:
    call [__imp_GetTickCount64]
    mov rdx, rax
    call sleep_timer_on_track_end
    test eax, eax
    jnz .sleep_timer_stop
    call history_stats_integration_finish
    cmp dword [rel g_repeat_mode], 1
    je .repeat_one
    cmp dword [rel g_repeat_mode], 0
    je .repeat_all
    mov edx, [rsp+0x24]
    mov [rel g_pos_tenths], edx
    xor ecx, ecx
    call playback_state_set_intent
    call bass_release_stream
    call invalidate_window
    jmp .done
.repeat_one:
    mov dword [rel g_pos_tenths], 0
    mov ecx, PLAYBACK_INTENT_PLAY
    call playback_state_set_intent
    call bass_start_current_automatic
    call invalidate_window
    jmp .done
.repeat_all:
    mov ecx, PLAYBACK_INTENT_PLAY
    call playback_state_set_intent
    mov dword [rel g_bass_start_auto_request], 1
    call next_track
    mov dword [rel g_bass_start_auto_request], 0
    jmp .done
.sleep_timer_stop:
    call media_stop
    jmp .done
.setpos:
    mov [rel g_pos_tenths], eax
    call refresh_playback_display
.done:
    add rsp, 0x38
    ret

invalidate_window:
    sub rsp, 0x28
    mov rcx, [rel g_hwnd]
    test rcx, rcx
    jz .done
    call [__imp_IsIconic]
    test eax, eax
    jnz .done
    mov rcx, [rel g_hwnd]
    xor edx, edx
    xor r8d, r8d
    call [__imp_InvalidateRect]
.done:
    add rsp, 0x28
    ret

; 释放后台位图/内存 DC；最小化或隐藏到托盘时回收显存/私有内存
paint_buffer_free:
    sub rsp, 0x28
    mov qword [rel g_sel_brush], 0
    mov qword [rel g_sel_pen], 0
    cmp qword [rel g_mem_dc], 0
    je .clear
    cmp qword [rel g_mem_bmp], 0
    je .del_dc
    mov rcx, [rel g_mem_dc]
    mov rdx, [rel g_old_bmp]
    call [__imp_SelectObject]
    mov rcx, [rel g_mem_bmp]
    call [__imp_DeleteObject]
    mov qword [rel g_mem_bmp], 0
.del_dc:
    mov rcx, [rel g_mem_dc]
    call [__imp_DeleteDC]
    mov qword [rel g_mem_dc], 0
    mov qword [rel g_old_bmp], 0
.clear:
    mov dword [rel g_buf_w], 0
    mov dword [rel g_buf_h], 0
    add rsp, 0x28
    ret

; 只失效播放条进度/时间区域（用于计时刷新与进度拖动预览）

invalidate_right_panel_region:
    sub rsp, 0x28
    cmp dword [rel g_rightW], 0
    je .done
    mov ecx, [rel g_rightX]
    mov edx, TITLEBAR_H
    mov r8d, [rel g_rightW]
    mov r9d, [rel g_playerY]
    sub r9d, edx
    call invalidate_rect
.done:
    add rsp, 0x28
    ret

invalidate_progress_region:
    sub rsp, 0x28
    mov ecx, [rel g_clientW]
    shr ecx, 1
    sub ecx, 262
    mov edx, [rel g_playerY]
    add edx, 41
    mov r8d, 528
    mov r9d, PLAYER_H - 41
    call invalidate_rect
    add rsp, 0x28
    ret

invalidate_volume_region:
    sub rsp, 0x28
    mov ecx, [rel g_clientW]
    sub ecx, 246
    mov edx, [rel g_playerY]
    add edx, 17
    mov r8d, 146
    mov r9d, 29
    call invalidate_rect
    add rsp, 0x28
    ret

; 仅失效中心列表区（列宽拖动/排序等）
invalidate_columns_region:
    sub rsp, 0x28
    mov ecx, [rel g_centerX]
    mov edx, [rel g_tableHeadY]
    mov r8d, [rel g_centerW]
    mov r9d, [rel g_playerY]
    sub r9d, edx
    call invalidate_rect
    add rsp, 0x28
    ret

; ecx=x, edx=y, r8d=w, r9d=h（96 DPI 逻辑坐标）；最小化时跳过
invalidate_rect:
    sub rsp, 0x58
    test r8d, r8d
    jle .done
    test r9d, r9d
    jle .done
    mov [rsp+0x40], ecx
    mov [rsp+0x44], edx
    mov [rsp+0x48], r8d
    mov [rsp+0x4C], r9d
    mov rcx, [rel g_hwnd]
    test rcx, rcx
    jz .done
    call [__imp_IsIconic]
    test eax, eax
    jnz .done
    mov ecx, [rsp+0x40]
    call dpi_scale_value
    mov [rsp+0x30], eax
    mov ecx, [rsp+0x44]
    call dpi_scale_value
    mov [rsp+0x34], eax
    mov ecx, [rsp+0x40]
    add ecx, [rsp+0x48]
    call dpi_scale_value
    mov [rsp+0x38], eax
    mov ecx, [rsp+0x44]
    add ecx, [rsp+0x4C]
    call dpi_scale_value
    mov [rsp+0x3C], eax
    mov rcx, [rel g_hwnd]
    lea rdx, [rsp+0x30]
    xor r8d, r8d
    call [__imp_InvalidateRect]
.done:
    add rsp, 0x58
    ret

draw_state_reset:
    mov qword [rel g_txt_sel_font], 0
    mov dword [rel g_txt_sel_color], -1
    mov dword [rel g_txt_sel_bk], -1
    ret

; 播放位置/音量等变化只刷新播放条；歌词页当前行变化时同时刷新右侧面板
; 右栏歌词当前行变化时只刷新右侧面板
refresh_lyrics_highlight:
    sub rsp, 0x38
    cmp dword [rel g_rightW], 0
    je .done
    cmp dword [rel g_panel_tab], 0
    jne .done
    call lyrics_prepare_current
    call current_track
    mov ecx, [rax+36]
    mov [rsp+0x20], ecx
    mov rax, [rax+40]
    mov [rsp+0x28], rax
    cmp dword [rel g_lrc_custom], 0
    je .src_ready
    mov eax, [rel g_lrc_count]
    mov [rsp+0x20], eax
    lea rax, [rel g_lrc_lines]
    mov [rsp+0x28], rax
.src_ready:
    mov dword [rsp+0x30], -1
    xor ecx, ecx
.loop:
    cmp ecx, [rsp+0x20]
    jge .found
    mov rdx, [rsp+0x28]
    mov eax, ecx
    shl eax, 4
    add rdx, rax
    mov r8d, [rdx]
    cmp r8d, [rel g_pos_tenths]
    jg .found
    mov [rsp+0x30], ecx
    inc ecx
    jmp .loop
.found:
    mov eax, [rsp+0x30]
    cmp eax, [rel g_last_lrc_line]
    je .done
    mov [rel g_last_lrc_line], eax
    mov ecx, [rel g_rightX]
    mov edx, TITLEBAR_H
    mov r8d, [rel g_rightW]
    mov r9d, [rel g_clientH]
    sub r9d, edx
    call invalidate_rect
.done:
    add rsp, 0x38
    ret

; 播放位置变化时：只在显示秒数/进度像素变化时刷新进度区，并更新歌词高亮
refresh_playback_display:
    sub rsp, 0x48
    call refresh_lyrics_highlight
    mov eax, [rel g_current]
    cmp eax, [rel g_disp_track]
    jne .dirty
    mov eax, [rel g_pos_tenths]
    xor edx, edx
    mov ecx, 10
    div ecx
    cmp eax, [rel g_disp_sec]
    jne .dirty
    call current_track
    mov ecx, [rax+32]
    imul ecx, ecx, 10
    test ecx, ecx
    jz .px_zero
    mov eax, [rel g_pos_tenths]
    imul eax, eax, 420
    xor edx, edx
    div ecx
    cmp eax, 420
    jbe .px_ok
    mov eax, 420
.px_ok:
    cmp eax, [rel g_disp_px]
    jne .dirty
    jmp .done
.px_zero:
    cmp dword [rel g_disp_px], 0
    je .done
.dirty:
    mov eax, [rel g_current]
    mov [rel g_disp_track], eax
    mov eax, [rel g_pos_tenths]
    xor edx, edx
    mov ecx, 10
    div ecx
    mov [rel g_disp_sec], eax
    call current_track
    mov ecx, [rax+32]
    imul ecx, ecx, 10
    xor eax, eax
    test ecx, ecx
    jz .store_px
    mov eax, [rel g_pos_tenths]
    imul eax, eax, 420
    xor edx, edx
    div ecx
    cmp eax, 420
    jbe .store_px
    mov eax, 420
.store_px:
    mov [rel g_disp_px], eax
    call invalidate_progress_region
.done:
    add rsp, 0x48
    ret

; 播放位置/音量等变化只刷新播放条；歌词页当前行变化时同时刷新右侧面板
invalidate_playback_region:
    sub rsp, 0x28
    xor ecx, ecx
    mov edx, [rel g_playerY]
    mov r8d, [rel g_clientW]
    mov r9d, [rel g_clientH]
    sub r9d, edx
    call invalidate_rect
    call refresh_lyrics_highlight
    add rsp, 0x28
    ret

; 失效可见列表行区域（滚轮滚动后仅重绘列表行带）
invalidate_rows_region:
    sub rsp, 0x28
    cmp dword [rel g_view], VIEW_SETTINGS
    je .full
    cmp dword [rel g_visible_rows], 0
    jle .done
    mov r9d, [rel g_row_h]
    mov eax, [rel g_visible_rows]
    imul r9d, eax
    mov ecx, [rel g_centerX]
    mov edx, [rel g_rowStartY]
    mov r8d, [rel g_centerW]
    call invalidate_rect
    add rsp, 0x28
    ret
.full:
    call invalidate_window
.done:
    add rsp, 0x28
    ret

; ecx=曲目索引；命中当前视图的可见行时只失效该行
invalidate_track_row:
    sub rsp, 0x38
    cmp dword [rel g_view], VIEW_SETTINGS
    je .done
    test ecx, ecx
    js .done
    mov [rsp+0x20], ecx
    mov r9d, [rel g_view_count]
    test r9d, r9d
    jle .done
    cmp r9d, MAX_TRACKS
    jbe .view_bound_ok
    mov r9d, MAX_TRACKS
.view_bound_ok:
    xor edx, edx
.loop:
    cmp edx, r9d
    jae .done
    lea r8, [rel g_view_order]
    mov eax, [r8+rdx*4]
    cmp eax, [rsp+0x20]
    je .found
    inc edx
    jmp .loop
.found:
    mov eax, edx
    mov r10d, [rel g_scroll_top]
    test r10d, r10d
    js .done
    sub eax, r10d
    js .done
    cmp eax, [rel g_visible_rows]
    jge .done
    imul eax, dword [rel g_row_h]
    add eax, [rel g_rowStartY]
    mov r9d, [rel g_row_h]
    mov [rsp+0x24], r9d
    mov r8d, [rel g_centerW]
    mov edx, eax
    mov ecx, [rel g_centerX]
    call invalidate_rect
.done:
    add rsp, 0x38
    ret

; ============================================================
; 绘制入口
; ============================================================
paint_root:
    sub rsp, 0x98
    mov rcx, [rel g_hwnd]
    lea rdx, [rel g_ps]
    call [__imp_BeginPaint]
    mov [rel g_window_dc], rax
    test rax, rax
    jz .ret
    mov rcx, [rel g_hwnd]
    call [__imp_IsIconic]
    test eax, eax
    jnz .endpaint
    call client_metrics_refresh
    call layout_update
    ; 本次需要重绘的物理像素矩形（来自 PAINTSTRUCT.rcPaint）
    mov eax, [rel g_ps+12]
    mov [rsp+0x40], eax
    mov eax, [rel g_ps+16]
    mov [rsp+0x44], eax
    mov eax, [rel g_ps+20]
    mov [rsp+0x48], eax
    mov eax, [rel g_ps+24]
    mov [rsp+0x4C], eax
    mov eax, [rel g_client_phys_w]
    test eax, eax
    jz .endpaint
    mov eax, [rel g_client_phys_h]
    test eax, eax
    jz .endpaint
    ; 缓存后台 DC/位图；仅在客户区物理尺寸变化时重建
    cmp qword [rel g_mem_dc], 0
    je .recreate
    cmp qword [rel g_mem_bmp], 0
    je .recreate
    mov eax, [rel g_client_phys_w]
    cmp eax, [rel g_buf_w]
    jne .recreate
    mov eax, [rel g_client_phys_h]
    cmp eax, [rel g_buf_h]
    jne .recreate
    jmp .buffer_ready
.recreate:
    cmp qword [rel g_mem_dc], 0
    je .create_dc
    cmp qword [rel g_mem_bmp], 0
    je .create_bmp
    mov rcx, [rel g_mem_dc]
    mov rdx, [rel g_old_bmp]
    call [__imp_SelectObject]
    mov rcx, [rel g_mem_bmp]
    call [__imp_DeleteObject]
    mov qword [rel g_mem_bmp], 0
    jmp .create_bmp
.create_dc:
    mov rcx, [rel g_window_dc]
    call [__imp_CreateCompatibleDC]
    mov [rel g_mem_dc], rax
    test rax, rax
    jz .endpaint
.create_bmp:
    mov rcx, [rel g_window_dc]
    mov edx, [rel g_client_phys_w]
    mov r8d, [rel g_client_phys_h]
    call [__imp_CreateCompatibleBitmap]
    mov [rel g_mem_bmp], rax
    test rax, rax
    jz .endpaint
    mov rcx, [rel g_mem_dc]
    mov rdx, rax
    call [__imp_SelectObject]
    mov [rel g_old_bmp], rax
    mov eax, [rel g_client_phys_w]
    mov [rel g_buf_w], eax
    mov eax, [rel g_client_phys_h]
    mov [rel g_buf_h], eax
    mov dword [rsp+0x40], 0
    mov dword [rsp+0x44], 0
    mov eax, [rel g_client_phys_w]
    mov [rsp+0x48], eax
    mov eax, [rel g_client_phys_h]
    mov [rsp+0x4C], eax
.buffer_ready:
    mov eax, [rsp+0x40]
    cmp eax, [rsp+0x48]
    jge .endpaint
    mov eax, [rsp+0x44]
    cmp eax, [rsp+0x4C]
    jge .endpaint
    mov dword [rel g_paint_full], 0
    cmp dword [rsp+0x40], 0
    jg .not_full
    cmp dword [rsp+0x44], 0
    jg .not_full
    mov eax, [rel g_client_phys_w]
    cmp dword [rsp+0x48], eax
    jl .not_full
    mov eax, [rel g_client_phys_h]
    cmp dword [rsp+0x4C], eax
    jl .not_full
    mov dword [rel g_paint_full], 1
.not_full:
    call draw_state_reset
    mov rax, [rel g_mem_dc]
    mov [rel g_draw_dc], rax
    mov rcx, rax
    call dpi_mapping_apply
    cmp dword [rel g_paint_full], 0
    jne .draw_all
    ; 音量区完全包含在脏区内时只画音量区
    mov ecx, [rel g_clientW]
    sub ecx, 246
    call dpi_scale_value
    cmp dword [rsp+0x40], eax
    jl .check_progress_region
    mov ecx, [rel g_clientW]
    sub ecx, 100
    call dpi_scale_value
    cmp dword [rsp+0x48], eax
    jg .check_progress_region
    mov ecx, [rel g_playerY]
    add ecx, 17
    call dpi_scale_value
    cmp dword [rsp+0x44], eax
    jl .check_progress_region
    mov ecx, [rel g_playerY]
    add ecx, 46
    call dpi_scale_value
    cmp dword [rsp+0x4C], eax
    jg .check_progress_region
    call draw_volume_only
    jmp .after_draw
.check_progress_region:
    ; 进度/时间区域完全包含在脏区内时只画进度区，避开封面 GDI+
    mov ecx, [rel g_clientW]
    shr ecx, 1
    sub ecx, 262
    call dpi_scale_value
    cmp dword [rsp+0x40], eax
    jl .check_player_bar
    mov ecx, [rel g_clientW]
    shr ecx, 1
    add ecx, 266
    call dpi_scale_value
    cmp dword [rsp+0x48], eax
    jg .check_player_bar
    mov ecx, [rel g_playerY]
    add ecx, 41
    call dpi_scale_value
    cmp dword [rsp+0x44], eax
    jl .check_player_bar
    mov ecx, [rel g_playerY]
    add ecx, PLAYER_H
    call dpi_scale_value
    cmp dword [rsp+0x4C], eax
    jg .check_player_bar
    call draw_progress_only
    jmp .after_draw
.check_player_bar:
    mov ecx, [rel g_playerY]
    call dpi_scale_value
    cmp dword [rsp+0x44], eax
    jl .try_row_fast
    call draw_playback_only
    jmp .after_draw
.try_row_fast:
    ; 标题栏单独刷新
    mov ecx, TITLEBAR_H
    call dpi_scale_value
    cmp dword [rsp+0x4C], eax
    jle .draw_titlebar_path
    ; 侧栏单独刷新
    cmp dword [rel g_sidebar_hidden], 0
    jne .check_sidebar_skip
    xor ecx, ecx
    call dpi_scale_value
    cmp dword [rsp+0x40], eax
    jl .check_right_partial
    mov ecx, SIDEBAR_W
    call dpi_scale_value
    cmp dword [rsp+0x48], eax
    jg .check_right_partial
    mov ecx, TITLEBAR_H
    call dpi_scale_value
    cmp dword [rsp+0x44], eax
    jl .check_right_partial
    mov ecx, [rel g_playerY]
    call dpi_scale_value
    cmp dword [rsp+0x4C], eax
    jg .check_right_partial
    call draw_sidebar_only
    jmp .after_draw
.check_sidebar_skip:
.check_right_partial:
    cmp dword [rel g_view], VIEW_SETTINGS
    je .check_row_area
    cmp dword [rel g_rightW], 0
    je .check_row_area
    mov ecx, [rel g_rightX]
    call dpi_scale_value
    cmp dword [rsp+0x40], eax
    jl .check_row_area
    mov ecx, [rel g_clientW]
    call dpi_scale_value
    cmp dword [rsp+0x48], eax
    jg .check_row_area
    mov ecx, TITLEBAR_H
    call dpi_scale_value
    cmp dword [rsp+0x44], eax
    jl .check_row_area
    mov ecx, [rel g_playerY]
    call dpi_scale_value
    cmp dword [rsp+0x4C], eax
    jg .check_row_area
    call draw_right_panel_only
    jmp .after_draw
.draw_titlebar_path:
    call draw_titlebar_only
    jmp .after_draw
.check_row_area:
    cmp dword [rel g_view], VIEW_SETTINGS
    je .partial_clip
    cmp dword [rel g_view_count], 0
    jle .partial_clip
    mov ecx, [rel g_rowStartY]
    call dpi_scale_value
    cmp dword [rsp+0x44], eax
    jl .partial_clip
    mov eax, [rel g_visible_rows]
    mov ecx, [rel g_row_h]
    imul eax, ecx
    add eax, [rel g_rowStartY]
    mov ecx, eax
    call dpi_scale_value
    cmp dword [rsp+0x4C], eax
    jg .partial_clip
    mov ecx, [rel g_centerX]
    call dpi_scale_value
    cmp dword [rsp+0x40], eax
    jl .partial_clip
    mov ecx, [rel g_centerX]
    add ecx, [rel g_centerW]
    call dpi_scale_value
    cmp dword [rsp+0x48], eax
    jg .partial_clip
    mov ecx, [rsp+0x44]
    call dpi_unscale_value
    sub eax, [rel g_rowStartY]
    jns .row_top_ok
    xor eax, eax
.row_top_ok:
    xor edx, edx
    mov ecx, [rel g_row_h]
    div ecx
    mov [rsp+0x60], eax
    mov ecx, [rsp+0x4C]
    dec ecx
    call dpi_unscale_value
    sub eax, [rel g_rowStartY]
    jns .row_bot_ok
    xor eax, eax
.row_bot_ok:
    xor edx, edx
    mov ecx, [rel g_row_h]
    div ecx
    mov ecx, [rel g_visible_rows]
    dec ecx
    cmp eax, ecx
    jle .row_last_ok
    mov eax, ecx
.row_last_ok:
    mov [rsp+0x64], eax
    mov eax, [rsp+0x60]
.row_fast_loop:
    cmp eax, [rsp+0x64]
    jg .after_draw
    mov [rsp+0x68], eax
    mov ecx, eax
    call draw_list_row
    mov eax, [rsp+0x68]
    inc eax
    jmp .row_fast_loop
.partial_clip:
    mov ecx, [rsp+0x40]
    call dpi_unscale_value
    dec eax
    mov [rsp+0x50], eax
    mov ecx, [rsp+0x44]
    call dpi_unscale_value
    dec eax
    mov [rsp+0x54], eax
    mov ecx, [rsp+0x48]
    call dpi_unscale_value
    add eax, 2
    mov [rsp+0x58], eax
    mov ecx, [rsp+0x4C]
    call dpi_unscale_value
    add eax, 2
    mov [rsp+0x5C], eax
    mov rcx, [rel g_mem_dc]
    mov edx, [rsp+0x50]
    mov r8d, [rsp+0x54]
    mov r9d, [rsp+0x58]
    mov eax, [rsp+0x5C]
    mov [rsp+0x20], eax
    call [__imp_IntersectClipRect]
    ; 若脏区完全位于中心列表/表头区，只清底并重画中心区
    cmp dword [rel g_view], VIEW_SETTINGS
    je .partial_full_ui
    mov ecx, [rel g_centerX]
    call dpi_scale_value
    cmp dword [rsp+0x40], eax
    jl .partial_full_ui
    mov ecx, [rel g_centerX]
    add ecx, [rel g_centerW]
    call dpi_scale_value
    cmp dword [rsp+0x48], eax
    jg .partial_full_ui
    mov ecx, [rel g_tableHeadY]
    call dpi_scale_value
    cmp dword [rsp+0x44], eax
    jl .partial_full_ui
    mov ecx, [rel g_playerY]
    call dpi_scale_value
    cmp dword [rsp+0x4C], eax
    jg .partial_full_ui
    mov r10d, [rel g_clr_content]
    mov ecx, [rel g_centerX]
    mov edx, [rel g_tableHeadY]
    mov r8d, [rel g_centerW]
    mov r9d, [rel g_playerY]
    sub r9d, edx
    call fill_rect
    call draw_center
    jmp .after_draw
.partial_full_ui:
    call draw_ui
    jmp .after_draw
.draw_all:
    call draw_ui
.after_draw:
    ; 同步导入的临时进度覆盖在播放器艺术家/状态行之上；撤掉后由原绘制恢复。
    call import_progress_ui_draw
    mov rcx, [rel g_mem_dc]
    xor edx, edx
    call [__imp_SelectClipRgn]
    mov rcx, [rel g_mem_dc]
    call dpi_mapping_reset
    mov rcx, [rel g_window_dc]
    mov edx, [rsp+0x40]
    mov r8d, [rsp+0x44]
    mov r9d, [rsp+0x48]
    sub r9d, edx
    mov eax, [rsp+0x4C]
    mov r10d, [rsp+0x44]
    sub eax, r10d
    mov [rsp+0x20], eax
    mov rax, [rel g_mem_dc]
    mov [rsp+0x28], rax
    mov eax, [rsp+0x40]
    mov [rsp+0x30], eax
    mov eax, r10d
    mov [rsp+0x38], eax
    mov qword [rsp+0x40], SRCCOPY
    call [__imp_BitBlt]
    mov qword [rel g_draw_dc], 0
.endpaint:
    mov rcx, [rel g_hwnd]
    lea rdx, [rel g_ps]
    call [__imp_EndPaint]
.ret:
    add rsp, 0x98
    ret


; 标题栏区域（含标题栏背景、菜单、搜索框与窗口按钮）
draw_titlebar_area:
    sub rsp, 0x28
    ; 标题栏
    mov r10d, [rel g_clr_titlebar]
    xor ecx, ecx
    xor edx, edx
    mov r8d, [rel g_clientW]
    mov r9d, TITLEBAR_H
    call fill_rect
    ; 标志方块
    mov rcx, 12
    mov rdx, 10
    mov r8d, 22
    mov r9d, 22
    mov r10d, 5
    mov r11d, [rel g_clr_accent]
    call round_fill
    ; 标志图标
    SET_TEXT g_font_icon_14, g_clr_white, FLAG_CENTER, 22
    TXT s_ico_musicnote, 12, 10, 22
    ; 应用名
    SET_TEXT g_font_med_14, g_clr_text, FLAG_LEFT, 22
    TXT s_app_name, 42, 10, 110
    ; 菜单
    SET_TEXT g_font_12, g_clr_text2, FLAG_LEFT, 22
    TXT s_menu_file, 138, 10, 40
    TXT s_menu_play, 174, 10, 40
    TXT s_menu_view, 210, 10, 40
    TXT s_menu_help, 246, 10, 40
    TXT s_menu_speed, 286, 10, 36
    TXT s_menu_eq, 326, 10, 36
    ; 搜索框
    mov rax, [rel g_clientW]
    shr rax, 1
    sub rax, 182
    mov ecx, eax
    cmp dword [rel g_search_active], 0
    je .search_border_ready
    ; Visible focused-field outline (draw a slightly larger accent pill first).
    mov edx, 5
    mov r8d, 364
    mov r9d, 32
    mov r10d, 10
    mov r11d, [rel g_clr_accent]
    call round_fill
.search_border_ready:
    mov rax, [rel g_clientW]
    shr rax, 1
    sub rax, 180
    mov ecx, eax
    mov edx, 7
    mov r8d, 360
    mov r9d, 28
    mov r10d, 8
    mov r11d, [rel g_clr_input]
    call round_fill
    cmp dword [rel g_search_active], 0
    je .search_focus_underline_done
    mov rcx, [rel g_clientW]
    shr rcx, 1
    sub rcx, 180
    mov edx, 35
    mov r8d, 360
    mov r9d, 2
    mov r10d, [rel g_clr_accent]
    call fill_rect
.search_focus_underline_done:
    ; 搜索图标
    mov edx, [rel g_clientW]
    shr edx, 1
    sub edx, 172
    SET_TEXT g_font_icon_14, g_clr_text3, FLAG_CENTER, 28
    mov r8d, 7
    mov r9d, 24
    lea rcx, [rel s_ico_search]
    call text_line
    ; 搜索内容 / 占位
    cmp dword [rel g_search_active], 0
    je .search_normal
    cmp word [rel g_ime_comp], 0
    je .search_normal
    lea rcx, [rel g_search_display]
    lea rdx, [rel g_search_text]
    call [__imp_lstrcpyW]
    lea rcx, [rel g_search_display]
    lea rdx, [rel g_ime_comp]
    call [__imp_lstrcatW]
    SET_TEXT g_font_12, g_clr_text, FLAG_LEFT, 28
    lea rcx, [rel g_search_display]
    jmp .search_text_draw
.search_normal:
    cmp dword [rel g_search_len], 0
    je .search_placeholder
    SET_TEXT g_font_12, g_clr_text, FLAG_LEFT, 28
    lea rcx, [rel g_search_text]
    jmp .search_text_draw
.search_placeholder:
    SET_TEXT g_font_12, g_clr_text3, FLAG_LEFT, 28
    lea rcx, [rel s_search_placeholder]
    cmp dword [rel g_search_active], 0
    je .search_placeholder_ready
    lea rcx, [rel s_search_active_placeholder]
.search_placeholder_ready:
    cmp dword [rel g_view], VIEW_SETTINGS
    jne .search_text_draw
    lea rcx, [rel s_set_search_placeholder]
.search_text_draw:
    mov edx, [rel g_clientW]
    shr edx, 1
    sub edx, 148
    mov r8d, 7
    mov r9d, 256
    call text_line
    ; 搜索历史按钮
    SET_TEXT g_font_icon_14, g_clr_text3, FLAG_CENTER, 28
    mov edx, [rel g_clientW]
    shr edx, 1
    add edx, 118
    mov r8d, 7
    mov r9d, 20
    lea rcx, [rel s_ico_history]
    call text_line
    cmp dword [rel g_search_len], 0
    je .search_hidden
    SET_TEXT g_font_icon_14, g_clr_text3, FLAG_CENTER, 28
    mov edx, [rel g_clientW]
    shr edx, 1
    add edx, 150
    mov r8d, 7
    mov r9d, 20
    lea rcx, [rel s_ico_close]
    call text_line
.search_hidden:
    ; 窗口按钮
    mov eax, [rel g_hover_btn]
    cmp eax, -1
    je .cap_no_hover
    imul eax, eax, CAPTION_BTN_W
    mov ecx, [rel g_clientW]
    sub ecx, CAPTION_BTN_W*3
    add ecx, eax
    xor edx, edx
    mov r8d, CAPTION_BTN_W
    mov r9d, TITLEBAR_H
    mov r10d, [rel g_clr_caption_hover]
    cmp dword [rel g_hover_btn], 2
    jne .cap_bg
    mov r10d, [rel g_clr_close_hover]
.cap_bg:
    call fill_rect
.cap_no_hover:
    SET_TEXT g_font_icon_16, g_clr_text2, FLAG_CENTER, TITLEBAR_H
    mov edx, [rel g_clientW]
    sub edx, CAPTION_BTN_W*3
    lea rcx, [rel s_ico_minimize]
    mov r8d, 0
    mov r9d, CAPTION_BTN_W
    call text_line
    mov rcx, [rel g_hwnd]
    call [__imp_IsZoomed]
    lea rcx, [rel s_ico_maximize]
    test eax, eax
    jz .max_label
    lea rcx, [rel s_ico_restore]
.max_label:
    mov edx, [rel g_clientW]
    sub edx, CAPTION_BTN_W*2
    mov r8d, 0
    mov r9d, CAPTION_BTN_W
    call text_line
    mov eax, [rel g_clr_text2]
    cmp dword [rel g_hover_btn], 2
    jne .close_color
    mov eax, [rel g_clr_white]
.close_color:
    mov [rel g_txt_color], eax
    mov edx, [rel g_clientW]
    sub edx, CAPTION_BTN_W
    lea rcx, [rel s_ico_close]
    mov r8d, 0
    mov r9d, CAPTION_BTN_W
    call text_line
    add rsp, 0x28
    ret

draw_titlebar_only:
    sub rsp, 0x28
    call draw_titlebar_area
    add rsp, 0x28
    ret

draw_sidebar_only:
    sub rsp, 0x28
    mov r10d, [rel g_clr_sidebar]
    xor ecx, ecx
    mov edx, TITLEBAR_H
    mov r8d, SIDEBAR_W
    mov r9d, [rel g_playerY]
    sub r9d, edx
    call fill_rect
    mov r10d, [rel g_clr_border]
    mov ecx, SIDEBAR_W
    mov edx, TITLEBAR_H
    mov r8d, 1
    mov r9d, [rel g_playerY]
    sub r9d, edx
    call fill_rect
    call draw_sidebar
    add rsp, 0x28
    ret

draw_right_panel_only:
    sub rsp, 0x28
    cmp dword [rel g_view], VIEW_SETTINGS
    je .done
    cmp dword [rel g_rightW], 0
    je .done
    mov r10d, [rel g_clr_sidebar]
    mov ecx, [rel g_rightX]
    mov edx, TITLEBAR_H
    mov r8d, [rel g_rightW]
    mov r9d, [rel g_playerY]
    sub r9d, edx
    call fill_rect
    mov r10d, [rel g_clr_border]
    mov ecx, [rel g_rightX]
    mov edx, TITLEBAR_H
    mov r8d, 1
    mov r9d, [rel g_playerY]
    sub r9d, edx
    call fill_rect
    call draw_right_panel
.done:
    add rsp, 0x28
    ret

draw_ui:
    sub rsp, 0x28
    ; 背景
    mov r10d, [rel g_clr_window]
    xor ecx, ecx
    xor edx, edx
    mov r8d, [rel g_clientW]
    mov r9d, [rel g_clientH]
    call fill_rect
    call draw_titlebar_area
    cmp dword [rel g_sidebar_hidden], 0
    jne .skip_sidebar_bg
    ; 侧栏
    mov r10d, [rel g_clr_sidebar]
    xor ecx, ecx
    mov edx, TITLEBAR_H
    mov r8d, SIDEBAR_W
    mov r9d, [rel g_clientH]
    sub r9d, TITLEBAR_H
    call fill_rect
    mov r10d, [rel g_clr_border]
    mov ecx, SIDEBAR_W
    mov edx, TITLEBAR_H
    mov r8d, 1
    mov r9d, [rel g_clientH]
    sub r9d, TITLEBAR_H
    call fill_rect
.skip_sidebar_bg:
    ; 内容区
    mov r10d, [rel g_clr_content]
    mov ecx, [rel g_centerX]
    mov edx, TITLEBAR_H
    mov r8d, [rel g_centerW]
    mov r9d, [rel g_clientH]
    sub r9d, TITLEBAR_H
    call fill_rect
    ; 右侧面板
    cmp dword [rel g_rightW], 0
    je .no_right
    mov r10d, [rel g_clr_sidebar]
    mov ecx, [rel g_rightX]
    mov edx, TITLEBAR_H
    mov r8d, [rel g_rightW]
    mov r9d, [rel g_clientH]
    sub r9d, TITLEBAR_H
    call fill_rect
    mov r10d, [rel g_clr_border]
    mov ecx, [rel g_rightX]
    mov edx, TITLEBAR_H
    mov r8d, 1
    mov r9d, [rel g_clientH]
    sub r9d, TITLEBAR_H
    call fill_rect
.no_right:
    ; 底部播放栏
    mov r10d, [rel g_clr_content]
    xor ecx, ecx
    mov edx, [rel g_playerY]
    mov r8d, [rel g_clientW]
    mov r9d, PLAYER_H
    call fill_rect
    mov r10d, [rel g_clr_border]
    xor ecx, ecx
    mov edx, [rel g_playerY]
    mov r8d, [rel g_clientW]
    mov r9d, 1
    call fill_rect
    call draw_sidebar
    cmp dword [rel g_view], VIEW_SETTINGS
    je .draw_settings_page
    call draw_center
    call draw_right_panel
    jmp .after_center
.draw_settings_page:
    call draw_settings_page
.after_center:
    call draw_player_bar
    add rsp, 0x28
    ret


draw_center:
    sub rsp, 0x88
    lea rcx, [rel g_count_buf]
    lea rdx, [rel s_count_fmt]
    mov r8d, [rel g_view_count]
    xor eax, eax
    call [__imp_wsprintfW]
    ; 顶部标题
    SET_TEXT g_font_med_14, g_clr_text, FLAG_LEFT, 22
    mov edx, [rel g_centerX]
    add edx, 16
    mov r8d, [rel g_toolbarY]
    add r8d, 11
    mov rcx, [rel g_view_title]
    mov r9d, 140
    call text_line
    SET_TEXT g_font_12, g_clr_text3, FLAG_LEFT, 20
    mov edx, [rel g_centerX]
    add edx, 164
    mov r8d, [rel g_toolbarY]
    add r8d, 13
    lea rcx, [rel g_count_buf]
    mov r9d, 80
    call text_line
    ; 工具栏动作
    mov eax, [rel g_centerX]
    add eax, [rel g_centerW]
    sub eax, 14
    mov [rsp+0x20], eax          ; rightEdge
    sub eax, 54
    mov [rsp+0x24], eax          ; import
    sub eax, 8
    sub eax, 54
    mov [rsp+0x28], eax          ; random
    sub eax, 8
    sub eax, 86
    mov [rsp+0x2C], eax          ; play all
    sub eax, 8
    sub eax, 64
    mov [rsp+0x30], eax          ; view
    sub eax, 8
    sub eax, 132
    mov [rsp+0x34], eax          ; sort
    mov eax, [rel g_toolbarY]
    add eax, 11
    mov [rsp+0x38], eax
    cmp dword [rel g_multi_select], 0
    jne .toolbar_batch_draw
    ; 导入
    SET_TEXT g_font_icon_14, g_clr_text2, FLAG_CENTER, 26
    lea rcx, [rel s_ico_upload]
    mov edx, [rsp+0x24]
    mov r8d, [rsp+0x38]
    mov r9d, 18
    call text_line
    SET_TEXT g_font_12, g_clr_text2, FLAG_LEFT, 26
    lea rcx, [rel s_import]
    mov edx, [rsp+0x24]
    add edx, 22
    mov r8d, [rsp+0x38]
    mov r9d, 30
    call text_line
    ; 随机
    SET_TEXT g_font_icon_14, g_clr_text2, FLAG_CENTER, 26
    lea rcx, [rel s_ico_shuffle]
    mov edx, [rsp+0x28]
    mov r8d, [rsp+0x38]
    mov r9d, 18
    call text_line
    SET_TEXT g_font_12, g_clr_text2, FLAG_LEFT, 26
    lea rcx, [rel s_random]
    mov edx, [rsp+0x28]
    add edx, 22
    mov r8d, [rsp+0x38]
    mov r9d, 30
    call text_line
    ; 播放全部
    SET_TEXT g_font_icon_14, g_clr_text2, FLAG_CENTER, 26
    lea rcx, [rel s_ico_play]
    mov edx, [rsp+0x2C]
    mov r8d, [rsp+0x38]
    mov r9d, 18
    call text_line
    SET_TEXT g_font_12, g_clr_text2, FLAG_LEFT, 26
    lea rcx, [rel s_play_all]
    mov edx, [rsp+0x2C]
    add edx, 22
    mov r8d, [rsp+0x38]
    mov r9d, 60
    call text_line
    ; 视图切换：当前为列表视图（网格视图未实现，不绘制可点击假图标）
    mov rcx, [rsp+0x30]
    mov edx, [rel g_toolbarY]
    add edx, 10
    mov r8d, 28
    mov r9d, 28
    mov r10d, 5
    mov r11d, [rel g_clr_accent_soft]
    call round_fill
    SET_TEXT g_font_icon_14, g_clr_accent, FLAG_CENTER, 26
    lea rcx, [rel s_ico_list]
    mov edx, [rsp+0x30]
    mov r8d, [rsp+0x38]
    mov r9d, 28
    call text_line
    ; 排序
    SET_TEXT g_font_icon_14, g_clr_text2, FLAG_CENTER, 26
    lea rcx, [rel s_ico_sort]
    mov edx, [rsp+0x34]
    mov r8d, [rsp+0x38]
    mov r9d, 18
    call text_line
    SET_TEXT g_font_12, g_clr_text2, FLAG_LEFT, 26
    lea rdx, [rel sort_labels]
    mov eax, [rel g_sort_mode]
    mov rcx, [rdx+rax*8]
    mov edx, [rsp+0x34]
    add edx, 22
    mov r8d, [rsp+0x38]
    mov r9d, 110
    call text_line
    ; 多选入口
    SET_TEXT g_font_12, g_clr_text2, FLAG_CENTER, 26
    lea rcx, [rel s_ui_multi]
    mov edx, [rel g_btn_multi_x]
    mov r8d, [rel g_toolbarY]
    add r8d, 11
    mov r9d, 58
    call text_line
    jmp .toolbar_draw_done
.toolbar_batch_draw:
    call draw_batch_toolbar
.toolbar_draw_done:
    ; 表格列位置
    mov eax, [rel g_centerX]
    add eax, 14
    mov [rsp+0x3C], eax          ; xIndex
    add eax, 44
    mov [rsp+0x40], eax          ; xTitle
    mov eax, [rel g_centerW]
    sub eax, 654
    mov edx, [rel g_col_artist_w]
    sub edx, 160
    sub eax, edx
    mov edx, [rel g_col_album_w]
    sub edx, 170
    sub eax, edx
    mov edx, [rel g_col_duration_w]
    sub edx, 64
    sub eax, edx
    mov edx, [rel g_col_format_w]
    sub edx, 104
    sub eax, edx
    cmp eax, 60
    jge .title_ok
    mov eax, 60
.title_ok:
    mov [rsp+0x44], eax          ; titleW
    mov edx, [rsp+0x40]
    add edx, eax
    add edx, 10
    mov [rsp+0x48], edx          ; xArtist
    mov [rel g_col_artist_x], edx
    add edx, [rel g_col_artist_w]
    mov [rsp+0x4C], edx          ; xAlbum
    mov [rel g_col_album_x], edx
    add edx, [rel g_col_album_w]
    mov [rsp+0x50], edx          ; xDuration
    mov [rel g_col_duration_x], edx
    add edx, [rel g_col_duration_w]
    mov [rsp+0x54], edx          ; xFormat
    mov [rel g_col_format_x], edx
    add edx, [rel g_col_format_w]
    mov [rsp+0x58], edx          ; xHeart
    mov [rel g_col_heart_x], edx
    add edx, 42
    mov [rsp+0x5C], edx          ; xMore
    mov [rel g_col_more_x], edx
    mov eax, [rsp+0x3C]
    mov [rel g_col_index_x], eax
    mov eax, [rsp+0x40]
    mov [rel g_col_title_x], eax
    mov eax, [rsp+0x44]
    mov [rel g_col_title_w], eax
    ; 表头
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 22
    mov r8d, [rel g_tableHeadY]
    add r8d, 4
    lea rcx, [rel s_col_song]
    mov edx, [rsp+0x40]
    mov r9d, [rsp+0x44]
    call text_line
    mov r8d, [rel g_tableHeadY]
    add r8d, 4
    lea rcx, [rel s_col_artist]
    mov edx, [rsp+0x48]
    mov r9d, [rel g_col_artist_w]
    sub r9d, 20
    call text_line
    mov r8d, [rel g_tableHeadY]
    add r8d, 4
    lea rcx, [rel s_col_album]
    mov edx, [rsp+0x4C]
    mov r9d, [rel g_col_album_w]
    sub r9d, 20
    call text_line
    mov r8d, [rel g_tableHeadY]
    add r8d, 4
    lea rcx, [rel s_col_duration]
    mov edx, [rsp+0x50]
    mov r9d, [rel g_col_duration_w]
    sub r9d, 14
    call text_line
    mov r8d, [rel g_tableHeadY]
    add r8d, 4
    lea rcx, [rel s_col_format]
    mov edx, [rsp+0x54]
    mov r9d, [rel g_col_format_w]
    sub r9d, 14
    call text_line
    ; 表头下边线
    mov r10d, [rel g_clr_border]
    mov rcx, [rel g_centerX]
    mov rdx, [rel g_tableHeadY]
    add edx, TABLE_HEAD_H
    sub edx, 1
    mov r8d, [rel g_centerW]
    mov r9d, 1
    call fill_rect
    cmp dword [rel g_view_count], 0
    jne .has_rows
    SET_TEXT g_font_13, g_clr_text3, FLAG_CENTER, 30
    lea rcx, [rel s_no_tracks]
    cmp dword [rel g_view], VIEW_USER_BASE
    jb .empty_label
    lea rcx, [rel s_playlist_empty_hint]
.empty_label:
    mov edx, [rel g_centerX]
    mov r8d, [rel g_rowStartY]
    add r8d, 40
    mov r9d, [rel g_centerW]
    call text_line
    cmp dword [rel g_view], VIEW_USER_BASE
    jae .rows_done
    ; 空库引导：说明 + 导入文件 / 导入文件夹
    SET_TEXT g_font_12, g_clr_text3, FLAG_CENTER, 20
    lea rcx, [rel s_empty_import_hint]
    mov edx, [rel g_centerX]
    mov r8d, [rel g_rowStartY]
    add r8d, 68
    mov r9d, [rel g_centerW]
    call text_line
    mov eax, [rel g_centerW]
    sub eax, 252
    sar eax, 1
    add eax, [rel g_centerX]
    mov [rsp+0x78], eax
    mov ecx, eax
    mov edx, [rel g_rowStartY]
    add edx, 106
    mov [rsp+0x7C], edx
    mov r8d, 120
    mov r9d, 34
    lea r10, [rel s_empty_import_file]
    xor r11d, r11d
    call draw_set_button
    mov eax, [rsp+0x78]
    mov [rel g_empty_import_rect], eax
    mov edx, [rsp+0x7C]
    mov [rel g_empty_import_rect+4], edx
    add eax, 120
    mov [rel g_empty_import_rect+8], eax
    add edx, 34
    mov [rel g_empty_import_rect+12], edx
    mov eax, [rsp+0x78]
    add eax, 132
    mov ecx, eax
    mov edx, [rsp+0x7C]
    mov r8d, 120
    mov r9d, 34
    lea r10, [rel s_empty_import_folder]
    xor r11d, r11d
    call draw_set_button
    mov eax, [rsp+0x78]
    add eax, 132
    mov [rel g_empty_folder_rect], eax
    mov edx, [rsp+0x7C]
    mov [rel g_empty_folder_rect+4], edx
    add eax, 120
    mov [rel g_empty_folder_rect+8], eax
    add edx, 34
    mov [rel g_empty_folder_rect+12], edx
    jmp .rows_done
.has_rows:
    ; 行循环（逐行调用共享行绘制函数）
    mov ecx, [rel g_view_count]
    mov edx, [rel g_visible_rows]
    mov r8d, [rel g_scroll_top]
    call view_window_count
    mov [rsp+0x70], eax
    mov dword [rsp+0x60], 0
.row_loop:
    mov eax, [rsp+0x60]
    cmp eax, [rsp+0x70]
    jge .rows_done
    mov ecx, eax
    call draw_list_row
    inc dword [rsp+0x60]
    jmp .row_loop
.rows_done:
    call drag_reorder_draw_overlay
    add rsp, 0x88
    ret

; ecx = 可见行槽位（0 起，相对 g_scroll_top）；重绘单行背景/分隔线/内容
draw_list_row:
    sub rsp, 0x88
    mov [rsp+0x5C], ecx
    mov r9d, ecx
    mov ecx, [rel g_view_count]
    mov edx, [rel g_visible_rows]
    mov r8d, [rel g_scroll_top]
    call view_hit_slot
    cmp eax, -1
    je .done
    mov [rsp+0x20], eax
    mov ecx, eax
    call view_index_to_track
    test eax, eax
    js .done
    mov [rsp+0x24], eax
    mov ecx, eax
    call file_state_get
    mov [rsp+0x84], eax
    mov eax, [rsp+0x24]
    imul eax, TRACK_SIZE
    lea rdx, [rel g_tracks]
    add rax, rdx
    mov [rsp+0x30], rax
    mov eax, [rsp+0x5C]
    imul eax, dword [rel g_row_h]
    add eax, [rel g_rowStartY]
    mov [rsp+0x28], eax
    ; 整行背景（同时清除旧悬停/旧当前高亮）
    mov r10d, [rel g_clr_content]
    mov eax, [rsp+0x24]
    cmp eax, [rel g_current]
    je .bg_current
    cmp eax, [rel g_hover_row]
    je .bg_hover
    jmp .bg_draw
.bg_current:
    mov r10d, [rel g_clr_playing]
    jmp .bg_draw
.bg_hover:
    mov r10d, [rel g_clr_hover]
.bg_draw:
    mov rcx, [rel g_centerX]
    mov edx, [rsp+0x28]
    mov r8d, [rel g_centerW]
    mov r9d, [rel g_row_h]
    call fill_rect
    ; 分隔线
    mov r10d, [rel g_clr_rowborder]
    mov rcx, [rel g_centerX]
    mov edx, [rsp+0x28]
    add edx, [rel g_row_h]
    sub edx, 1
    mov r8d, [rel g_centerW]
    mov r9d, 1
    call fill_rect
    mov eax, [rel g_row_pad]
    add [rsp+0x28], eax
    mov eax, [rel g_col_index_x]
    mov [rsp+0x38], eax
    mov eax, [rel g_col_title_x]
    mov [rsp+0x3C], eax
    mov eax, [rel g_col_title_w]
    mov [rsp+0x40], eax
    mov eax, [rel g_col_artist_x]
    mov [rsp+0x44], eax
    mov eax, [rel g_col_album_x]
    mov [rsp+0x48], eax
    mov eax, [rel g_col_duration_x]
    mov [rsp+0x4C], eax
    mov eax, [rel g_col_format_x]
    mov [rsp+0x50], eax
    mov eax, [rel g_col_heart_x]
    mov [rsp+0x54], eax
    mov eax, [rel g_col_more_x]
    mov [rsp+0x58], eax
    ; 索引 / 当前曲目图标；多选模式下改为复选框
    cmp dword [rel g_multi_select], 0
    je .idx_normal
    ; 复选框与序号列中心对齐，并与行内容垂直中心对齐
    mov eax, [rsp+0x38]
    add eax, 10
    mov [rsp+0x64], eax
    mov eax, [rsp+0x28]
    add eax, 12
    mov [rsp+0x68], eax
    mov rcx, [rsp+0x64]
    mov edx, [rsp+0x68]
    mov r8d, 14
    mov r9d, 14
    mov r10d, 4
    mov r11d, [rel g_clr_input]
    call round_fill
    mov rcx, [rsp+0x64]
    mov edx, [rsp+0x68]
    mov r8d, 14
    mov r9d, 14
    mov r10d, 4
    mov r11d, [rel g_clr_text3]
    call round_outline
    mov eax, [rsp+0x24]
    lea r8, [rel g_checked_tracks]
    cmp byte [r8+rax], 0
    je .idx_done
    mov rcx, [rsp+0x64]
    mov edx, [rsp+0x68]
    mov r8d, 14
    mov r9d, 14
    mov r10d, 4
    mov r11d, [rel g_clr_accent]
    call round_fill
    SET_TEXT g_font_icon_14, g_clr_white, FLAG_CENTER, 18
    lea rcx, [rel s_ico_checkmark]
    mov edx, [rsp+0x64]
    mov r8d, [rsp+0x68]
    sub r8d, 2
    mov r9d, 14
    call text_line
    jmp .idx_done
.idx_normal:
    mov eax, [rsp+0x24]
    cmp eax, [rel g_current]
    je .idx_icon
    mov ecx, [rsp+0x20]
    inc ecx
    lea rdx, [rsp+0x70]
    mov r8d, 4
    call format_view_index
    test eax, eax
    jz .idx_done
    lea rcx, [rsp+0x70]
    SET_TEXT g_font_11, g_clr_text3, FLAG_CENTER, 24
    mov edx, [rsp+0x38]
    mov r8d, [rsp+0x28]
    add r8d, 7
    mov r9d, 34
    call text_line
    jmp .idx_done
.idx_icon:
    call playback_state_read
    lea rcx, [rel s_ico_play]
    test eax, eax
    jz .idx_glyph
    lea rcx, [rel s_ico_pause]
.idx_glyph:
    SET_TEXT g_font_icon_16, g_clr_accent, FLAG_CENTER, 24
    mov edx, [rsp+0x38]
    mov r8d, [rsp+0x28]
    add r8d, 7
    mov r9d, 34
    call text_line
.idx_done:
    ; 封面占位
    mov rax, [rsp+0x30]
    mov r11d, [rax+48]
    mov rcx, [rsp+0x3C]
    mov edx, [rsp+0x28]
    add edx, 7
    mov r8d, 24
    mov r9d, 24
    mov r10d, 5
    call round_fill
    mov rax, [rsp+0x30]
    mov r11d, [rax+52]
    mov rcx, [rsp+0x3C]
    add rcx, 6
    mov rdx, [rsp+0x28]
    add rdx, 13
    mov r8d, 10
    mov r9d, 10
    mov r10d, 5
    call round_fill
    ; 歌曲名
    mov eax, [rsp+0x84]
    cmp eax, FILE_STATE_MISSING
    je .title_unavailable
    cmp eax, FILE_STATE_UNAVAILABLE
    je .title_unavailable
    cmp eax, FILE_STATE_PERMISSION_DENIED
    je .title_unavailable
    cmp eax, FILE_STATE_UNKNOWN
    jne .title_state_normal
    mov ecx, eax
    call file_state_was_checked
    test eax, eax
    jnz .title_unavailable
.title_state_normal:
    mov eax, [rsp+0x24]
    cmp eax, [rel g_current]
    je .title_accent
    SET_TEXT g_font_13, g_clr_text, FLAG_LEFT, 26
    jmp .title_draw
.title_unavailable:
    SET_TEXT g_font_13, g_clr_text3, FLAG_LEFT, 26
    jmp .title_draw
.title_accent:
    SET_TEXT g_font_med_13, g_clr_accent, FLAG_LEFT, 26
.title_draw:
    mov rax, [rsp+0x30]
    mov rcx, [rax]
    mov edx, [rsp+0x3C]
    add edx, 32
    mov r8d, [rsp+0x28]
    add r8d, 6
    mov r9d, [rsp+0x40]
    sub r9d, 32
    call text_line
    ; 艺术家
    SET_TEXT g_font_12, g_clr_text2, FLAG_LEFT, 22
    mov ecx, [rsp+0x84]
    call file_state_was_checked
    mov r9d, eax
    mov ecx, [rsp+0x84]
    mov edx, [rel g_clr_text2]
    mov r8d, [rel g_clr_text3]
    call file_state_row_text_color_checked
    mov [rel g_txt_color], eax
    mov rax, [rsp+0x30]
    mov rcx, [rax+8]
    mov edx, [rsp+0x44]
    mov r8d, [rsp+0x28]
    add r8d, 8
    mov r9d, [rel g_col_artist_w]
    sub r9d, 10
    call text_line
    ; 专辑
    SET_TEXT g_font_12, g_clr_text2, FLAG_LEFT, 22
    mov ecx, [rsp+0x84]
    call file_state_was_checked
    mov r9d, eax
    mov ecx, [rsp+0x84]
    mov edx, [rel g_clr_text2]
    mov r8d, [rel g_clr_text3]
    call file_state_row_text_color_checked
    mov [rel g_txt_color], eax
    mov rax, [rsp+0x30]
    mov rcx, [rax+16]
    mov edx, [rsp+0x48]
    mov r8d, [rsp+0x28]
    add r8d, 8
    mov r9d, [rel g_col_album_w]
    sub r9d, 10
    call text_line
    ; 时长
    mov rax, [rsp+0x30]
    mov ecx, [rax+32]
    imul ecx, ecx, 10
    lea rdx, [rel g_time_buf]
    call format_time
    SET_TEXT g_font_12, g_clr_text2, FLAG_LEFT, 22
    mov ecx, [rsp+0x84]
    call file_state_was_checked
    mov r9d, eax
    mov ecx, [rsp+0x84]
    mov edx, [rel g_clr_text2]
    mov r8d, [rel g_clr_text3]
    call file_state_row_text_color_checked
    mov [rel g_txt_color], eax
    lea rcx, [rel g_time_buf]
    mov edx, [rsp+0x4C]
    mov r8d, [rsp+0x28]
    add r8d, 8
    mov r9d, [rel g_col_duration_w]
    sub r9d, 14
    call text_line
    ; 格式
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 22
    mov eax, [rsp+0x84]
    cmp eax, FILE_STATE_MISSING
    je .format_missing
    cmp eax, FILE_STATE_UNAVAILABLE
    je .format_unavailable
    cmp eax, FILE_STATE_PERMISSION_DENIED
    je .format_permission
    cmp eax, FILE_STATE_UNKNOWN
    jne .format_normal
    mov ecx, eax
    call file_state_was_checked
    test eax, eax
    jnz .format_unknown
.format_normal:
    mov rax, [rsp+0x30]
    mov rcx, [rax+24]
    jmp .format_draw
.format_missing:
    lea rcx, [rel s_file_state_missing]
    jmp .format_draw
.format_unavailable:
    lea rcx, [rel s_file_state_unavailable]
    jmp .format_draw
.format_permission:
    lea rcx, [rel s_file_state_permission]
    jmp .format_draw
.format_unknown:
    lea rcx, [rel s_file_state_unknown]
.format_draw:
    mov edx, [rsp+0x50]
    mov r8d, [rsp+0x28]
    add r8d, 8
    mov r9d, [rel g_col_format_w]
    sub r9d, 12
    call text_line
    ; 收藏
    mov rax, [rsp+0x30]
    mov eax, [rax+60]
    mov rdx, [rel g_font_icon_16]
    mov [rel g_txt_font], rdx
    test eax, eax
    jz .heart_empty
    lea rcx, [rel s_ico_heart_fill]
    mov edx, [rel g_clr_heart]
    jmp .heart_draw
.heart_empty:
    lea rcx, [rel s_ico_heart]
    mov edx, [rel g_clr_text3]
.heart_draw:
    mov [rel g_txt_color], edx
    mov dword [rel g_txt_flags], FLAG_CENTER
    mov dword [rel g_txt_h], 24
    mov edx, [rsp+0x54]
    mov r8d, [rsp+0x28]
    add r8d, 7
    mov r9d, 30
    call text_line
    ; 更多
    SET_TEXT g_font_icon_16, g_clr_text3, FLAG_CENTER, 24
    lea rcx, [rel s_ico_more]
    mov edx, [rsp+0x58]
    mov r8d, [rsp+0x28]
    add r8d, 7
    mov r9d, 30
    call text_line
.done:
    add rsp, 0x88
    ret

; ecx=基于当前视图的 0 起位置；eax=有效曲目索引，失败返回 -1。
; 先验证视图计数/映射容量及曲目有效计数/容量，再返回供调用者计算地址。
view_index_to_track:
    test ecx, ecx
    js .fail
    mov eax, [rel g_view_count]
    test eax, eax
    jle .fail
    cmp eax, MAX_TRACKS
    jbe .view_count_ok
    mov eax, MAX_TRACKS
.view_count_ok:
    cmp ecx, eax
    jae .fail
    lea rdx, [rel g_view_order]
    mov eax, [rdx+rcx*4]
    mov edx, [rel g_track_count]
    test edx, edx
    jle .fail
    cmp edx, MAX_TRACKS
    jbe .track_count_ok
    mov edx, MAX_TRACKS
.track_count_ok:
    cmp eax, edx
    jae .fail
    ret
.fail:
    mov eax, -1
    ret

; ecx=从 1 起的无符号序号；rdx=UT 目标；r8d=目标容量（含终止符）。
; eax=1 成功，0 失败；失败时不写目标。
format_view_index:
    test ecx, ecx
    jz .fail
    test rdx, rdx
    jz .fail
    test r8d, r8d
    jle .fail
    mov r9, rdx
    mov r10d, ecx
    mov eax, ecx
    xor r11d, r11d
.count_digits:
    xor edx, edx
    mov ecx, 10
    div ecx
    inc r11d
    test eax, eax
    jnz .count_digits
    lea eax, [r11d+1]
    cmp eax, r8d
    ja .fail
    mov word [r9+r11*2], 0
    mov ecx, r10d
    mov r10d, r11d
    mov r8d, 10
.write_digits:
    mov eax, ecx
    xor edx, edx
    div r8d
    add dl, '0'
    dec r10d
    mov [r9+r10*2], dx
    mov ecx, eax
    test ecx, ecx
    jnz .write_digits
    mov eax, 1
    ret
.fail:
    xor eax, eax
    ret

draw_right_panel:
    sub rsp, 0x78
    mov eax, [rel g_rightW]
    test eax, eax
    jz .done
    ; tabs
    mov edx, [rel g_rightX]
    add edx, 14
    cmp dword [rel g_panel_tab], 0
    jne .tab_lyrics_off
    SET_TEXT g_font_med_13, g_clr_accent, FLAG_LEFT, 22
    jmp .tab_lyrics_style
.tab_lyrics_off:
    SET_TEXT g_font_12, g_clr_text3, FLAG_LEFT, 22
.tab_lyrics_style:
    mov r8d, TITLEBAR_H
    add r8d, 7
    lea rcx, [rel s_tab_lyrics]
    mov r9d, 40
    call text_line
    mov edx, [rel g_rightX]
    add edx, 58
    cmp dword [rel g_panel_tab], 1
    jne .tab_queue_off
    SET_TEXT g_font_med_13, g_clr_accent, FLAG_LEFT, 22
    jmp .tab_queue_style
.tab_queue_off:
    SET_TEXT g_font_12, g_clr_text3, FLAG_LEFT, 22
.tab_queue_style:
    mov r8d, TITLEBAR_H
    add r8d, 7
    lea rcx, [rel s_tab_queue]
    mov r9d, 40
    call text_line
    mov edx, [rel g_rightX]
    add edx, 102
    cmp dword [rel g_panel_tab], 2
    jne .tab_info_off
    SET_TEXT g_font_med_13, g_clr_accent, FLAG_LEFT, 22
    jmp .tab_info_style
.tab_info_off:
    SET_TEXT g_font_12, g_clr_text3, FLAG_LEFT, 22
.tab_info_style:
    mov r8d, TITLEBAR_H
    add r8d, 7
    lea rcx, [rel s_tab_info]
    mov r9d, 40
    call text_line
    ; active underline
    mov r10d, [rel g_clr_accent]
    mov ecx, [rel g_rightX]
    add ecx, 16
    mov eax, [rel g_panel_tab]
    imul eax, eax, 44
    add ecx, eax
    mov edx, TITLEBAR_H
    add edx, 33
    mov r8d, 24
    mov r9d, 2
    call fill_rect
    ; bottom border
    mov r10d, [rel g_clr_border]
    mov rcx, [rel g_rightX]
    mov edx, TITLEBAR_H
    add edx, 36
    sub edx, 1
    mov r8d, [rel g_rightW]
    mov r9d, 1
    call fill_rect
    ; close icon
    SET_TEXT g_font_icon_14, g_clr_text3, FLAG_CENTER, 22
    lea rcx, [rel s_ico_close]
    mov edx, [rel g_rightX]
    add edx, [rel g_rightW]
    sub edx, 32
    mov r8d, TITLEBAR_H
    add r8d, 7
    mov r9d, 20
    call text_line

    ; track data
    call current_track
    mov [rsp+0x38], rax
    ; title
    mov rax, [rsp+0x38]
    mov rcx, [rax]
    SET_TEXT g_font_med_13, g_clr_text, FLAG_LEFT, 22
    mov edx, [rel g_rightX]
    add edx, 14
    mov r8d, TITLEBAR_H
    add r8d, 46
    mov r9d, [rel g_rightW]
    sub r9d, 52
    call text_line
    ; artist
    mov rax, [rsp+0x38]
    mov rcx, [rax+8]
    SET_TEXT g_font_11, g_clr_text2, FLAG_LEFT, 18
    mov edx, [rel g_rightX]
    add edx, 14
    mov r8d, TITLEBAR_H
    add r8d, 66
    mov r9d, [rel g_rightW]
    sub r9d, 32
    call text_line
    ; edit icon（仅歌词标签页）
    cmp dword [rel g_panel_tab], 0
    jne .skip_edit
    SET_TEXT g_font_icon_14, g_clr_text3, FLAG_CENTER, 22
    lea rcx, [rel s_ico_edit]
    mov edx, [rel g_rightX]
    add edx, [rel g_rightW]
    sub edx, 32
    mov r8d, TITLEBAR_H
    add r8d, 46
    mov r9d, 20
    call text_line
.skip_edit:

    cmp dword [rel g_panel_tab], 1
    je .queue_body
    cmp dword [rel g_panel_tab], 2
    je .info_body
    ; lyrics data
    call lyrics_prepare_current
    mov rax, [rsp+0x38]
    mov ecx, [rax+36]
    mov [rsp+0x2C], ecx
    mov rax, [rax+40]
    mov [rsp+0x30], rax
    cmp dword [rel g_lrc_custom], 0
    je .lyrics_source_ready
    mov ecx, [rel g_lrc_count]
    mov [rsp+0x2C], ecx
    lea rax, [rel g_lrc_lines]
    mov [rsp+0x30], rax
.lyrics_source_ready:
    mov dword [rsp+0x20], -1
    test ecx, ecx
    jz .no_lyrics
    xor ecx, ecx
.find_loop:
    mov eax, ecx
    cmp eax, [rsp+0x2C]
    jge .find_done
    mov rdx, [rsp+0x30]
    mov r8d, eax
    shl r8d, 4
    add rdx, r8
    mov r8d, [rdx]
    cmp r8d, [rel g_pos_tenths]
    jg .find_done
    mov [rsp+0x20], eax
    inc ecx
    jmp .find_loop
.find_done:
    mov eax, [rsp+0x20]
    cmp eax, 0
    jl .lyrics_start_zero
    sub eax, 5
    jns .lyrics_start_set
    xor eax, eax
    jmp .lyrics_start_set
.lyrics_start_zero:
    xor eax, eax
.lyrics_start_set:
    mov [rsp+0x28], eax
    mov dword [rsp+0x24], TITLEBAR_H + 36 + 62
.lyric_loop:
    mov eax, [rsp+0x24]
    mov edx, [rel g_playerY]
    sub edx, 24
    cmp eax, edx
    jge .done
    mov eax, [rsp+0x28]
    cmp eax, [rsp+0x2C]
    jge .done
    mov dword [rsp+0x48], 32
    cmp eax, [rsp+0x20]
    jne .not_current
    mov dword [rsp+0x48], 38
    ; current highlight
    mov rcx, [rel g_rightX]
    add ecx, 10
    mov edx, [rsp+0x24]
    add edx, 2
    mov r8d, [rel g_rightW]
    sub r8d, 20
    mov r9d, 34
    mov r10d, 5
    mov r11d, [rel g_clr_accent_soft]
    call round_fill
    SET_TEXT g_font_med_16, g_clr_accent, FLAG_LEFT, 34
    jmp .draw_lyric
.not_current:
    SET_TEXT g_font_12, g_clr_text3, FLAG_LEFT, 30
.draw_lyric:
    mov edx, [rsp+0x28]
    mov rax, rdx
    shl rax, 4
    add rax, [rsp+0x30]
    mov rcx, [rax+8]
    mov edx, [rel g_rightX]
    add edx, 14
    mov r8d, [rsp+0x24]
    add r8d, 2
    mov r9d, [rel g_rightW]
    sub r9d, 28
    call text_line
    mov eax, [rsp+0x48]
    add [rsp+0x24], eax
    inc dword [rsp+0x28]
    jmp .lyric_loop
.no_lyrics:
    SET_TEXT g_font_12, g_clr_text3, FLAG_LEFT, 26
    lea rcx, [rel s_now_unknown]
    mov edx, [rel g_rightX]
    add edx, 14
    mov r8d, TITLEBAR_H
    add r8d, 96
    mov r9d, [rel g_rightW]
    sub r9d, 28
    call text_line
.queue_body:
    cmp dword [rel g_panel_tab], 1
    jne .info_body
    call draw_right_queue
    jmp .done
.info_body:
    cmp dword [rel g_panel_tab], 2
    jne .done
    call draw_right_info
.done:
    add rsp, 0x78
    ret


; 绘制音量滑条、滑块与音量/静音图标
draw_player_volume:
    sub rsp, 0x38
    mov eax, [rel g_playerY]
    mov [rsp+0x24], eax
    mov eax, [rel g_clientW]
    sub eax, 240
    mov [rsp+0x20], eax
    mov rcx, rax
    mov edx, [rsp+0x24]
    add edx, 30
    mov r8d, 88
    mov r9d, 4
    mov r10d, 2
    mov r11d, [rel g_clr_divider]
    call round_fill
    mov eax, [rel g_volume]
    imul eax, eax, 88
    xor edx, edx
    mov ecx, 100
    div ecx
    mov [rsp+0x28], eax
    test eax, eax
    jz .no_fill
    mov rcx, [rsp+0x20]
    mov edx, [rsp+0x24]
    add edx, 30
    mov r8d, eax
    mov r9d, 4
    mov r10d, 2
    mov r11d, [rel g_clr_accent]
    call round_fill
.no_fill:
    mov eax, [rsp+0x28]
    add eax, [rsp+0x20]
    sub eax, 5
    mov rcx, rax
    mov edx, [rsp+0x24]
    add edx, 27
    mov r8d, 10
    mov r9d, 10
    mov r10d, 5
    mov r11d, [rel g_clr_accent]
    call round_fill
    SET_TEXT g_font_icon_16, g_clr_text2, FLAG_CENTER, 28
    lea rcx, [rel s_ico_volume]
    cmp dword [rel g_muted], 0
    je .icon
    lea rcx, [rel s_ico_mute]
.icon:
    mov edx, [rel g_clientW]
    sub edx, 130
    mov r8d, [rsp+0x24]
    add r8d, 18
    mov r9d, 26
    call text_line
    add rsp, 0x38
    ret

; 高频刷新快速路径：只重绘底部播放条区域
; 音量区局部刷新
draw_volume_only:
    sub rsp, 0x28
    mov r10d, [rel g_clr_content]
    mov ecx, [rel g_clientW]
    sub ecx, 246
    mov edx, [rel g_playerY]
    add edx, 17
    mov r8d, 146
    mov r9d, 29
    call fill_rect
    call draw_player_volume
    add rsp, 0x28
    ret

draw_progress_only:
    sub rsp, 0x28
    mov r10d, [rel g_clr_content]
    mov ecx, [rel g_clientW]
    shr ecx, 1
    sub ecx, 262
    mov edx, [rel g_playerY]
    add edx, 41
    mov r8d, 528
    mov r9d, PLAYER_H - 41
    call fill_rect
    call draw_player_progress
    add rsp, 0x28
    ret

; 只绘制播放进度条、AB 标记与时间文本
draw_player_progress:
    sub rsp, 0x68
    call current_track
    mov [rsp+0x20], rax
    mov eax, [rel g_clientW]
    shr eax, 1
    mov [rsp+0x28], eax
    mov eax, [rel g_playerY]
    mov [rsp+0x2C], eax
    mov eax, [rsp+0x28]
    sub eax, 210
    mov [rsp+0x30], eax
    mov eax, [rsp+0x2C]
    add eax, 48
    mov [rsp+0x34], eax
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x34]
    mov r8d, 420
    mov r9d, 4
    mov r10d, 2
    mov r11d, [rel g_clr_divider]
    call round_fill
    mov rax, [rsp+0x20]
    mov ecx, [rax+32]
    imul ecx, ecx, 10
    mov [rsp+0x38], ecx
    test ecx, ecx
    jz .no_fill
    mov edx, [rel g_pos_tenths]
    mov eax, 420
    imul eax, edx
    xor edx, edx
    div ecx
    cmp eax, 420
    jbe .width_ok
    mov eax, 420
.width_ok:
    test eax, eax
    jz .no_fill
    mov rcx, [rsp+0x30]
    mov edx, [rsp+0x34]
    mov r8d, eax
    mov r9d, 4
    mov r10d, 2
    mov r11d, [rel g_clr_accent]
    call round_fill
.no_fill:
    mov ecx, [rsp+0x38]
    test ecx, ecx
    jz .no_ab
    mov eax, [rel g_ab_track]
    cmp eax, [rel g_current]
    jne .no_ab
    mov edx, [rel g_ab_a]
    cmp edx, 0
    jl .ab_b
    mov eax, edx
    imul eax, 420
    xor edx, edx
    div ecx
    add eax, [rsp+0x30]
    mov rcx, rax
    mov edx, [rsp+0x34]
    sub edx, 3
    mov r8d, 2
    mov r9d, 10
    mov r10d, [rel g_clr_accent]
    call fill_rect
.ab_b:
    mov edx, [rel g_ab_b]
    cmp edx, 0
    jl .no_ab
    mov ecx, [rsp+0x38]
    mov eax, edx
    imul eax, 420
    xor edx, edx
    div ecx
    add eax, [rsp+0x30]
    mov rcx, rax
    mov edx, [rsp+0x34]
    sub edx, 3
    mov r8d, 2
    mov r9d, 10
    mov r10d, [rel g_clr_heart]
    call fill_rect
.no_ab:
    mov ecx, [rel g_pos_tenths]
    lea rdx, [rel g_time_buf]
    call format_time
    SET_TEXT g_font_11, g_clr_text3, FLAG_RIGHT, 20
    lea rcx, [rel g_time_buf]
    mov edx, [rsp+0x30]
    sub edx, 44
    mov r8d, [rsp+0x2C]
    add r8d, 38
    mov r9d, 38
    call text_line
    mov rax, [rsp+0x20]
    mov ecx, [rax+32]
    imul ecx, ecx, 10
    lea rdx, [rel g_time_buf]
    call format_time
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 20
    lea rcx, [rel g_time_buf]
    mov edx, [rsp+0x30]
    add edx, 426
    mov r8d, [rsp+0x2C]
    add r8d, 38
    mov r9d, 44
    call text_line
    add rsp, 0x68
    ret

draw_playback_only:
    sub rsp, 0x28
    mov r10d, [rel g_clr_content]
    xor ecx, ecx
    mov edx, [rel g_playerY]
    mov r8d, [rel g_clientW]
    mov r9d, PLAYER_H
    call fill_rect
    mov r10d, [rel g_clr_border]
    xor ecx, ecx
    mov edx, [rel g_playerY]
    mov r8d, [rel g_clientW]
    mov r9d, 1
    call fill_rect
    call draw_player_bar
    add rsp, 0x28
    ret

draw_player_bar:
    sub rsp, 0x78
    call current_track
    mov [rsp+0x20], rax
    mov eax, [rel g_clientW]
    shr eax, 1
    mov [rsp+0x28], eax
    mov eax, [rel g_playerY]
    mov [rsp+0x2C], eax
    ; 封面
    mov rcx, 14
    mov edx, [rsp+0x2C]
    add edx, 13
    mov r8d, 42
    mov r9d, 42
    call cover_draw_current
    test eax, eax
    jnz .pb_cover_ready
    mov rax, [rsp+0x20]
    mov r11d, [rax+48]
    mov rcx, 14
    mov edx, [rsp+0x2C]
    add edx, 13
    mov r8d, 42
    mov r9d, 42
    mov r10d, 7
    call round_fill
    mov rax, [rsp+0x20]
    mov r11d, [rax+52]
    mov rcx, 28
    mov edx, [rsp+0x2C]
    add edx, 25
    mov r8d, 18
    mov r9d, 18
    mov r10d, 9
    call round_fill
.pb_cover_ready:
    ; 歌名
    SET_TEXT g_font_med_13, g_clr_text, FLAG_LEFT, 20
    mov rax, [rsp+0x20]
    mov rcx, [rax]
    mov edx, 68
    mov r8d, [rsp+0x2C]
    add r8d, 10
    mov r9d, 155
    call text_line
    ;  feedback is an in-app, non-modal status line.  A summary exists
    ; only after a real failure; the next normal attempt begins a new cycle and
    ; restores the artist row automatically.
    cmp dword [rel g_playback_skip_cycle_failures], 0
    je .pb_artist
    cmp dword [rel g_playback_skip_summary_status], PLAYBACK_SKIP_STATUS_SUCCESS
    je .pb_playback_skip_status
    cmp dword [rel g_playback_skip_summary_status], PLAYBACK_SKIP_STATUS_STOPPED
    jne .pb_artist
.pb_playback_skip_status:
    call playback_skip_status_text
    mov rcx, rax
    SET_TEXT g_font_11, g_clr_text2, FLAG_LEFT, 18
    mov edx, 68
    mov r8d, [rsp+0x2C]
    add r8d, 30
    mov r9d, 155
    call text_line
    jmp .pb_status_done
    ; 艺术家
.pb_artist:
    SET_TEXT g_font_11, g_clr_text2, FLAG_LEFT, 18
    mov rax, [rsp+0x20]
    mov rcx, [rax+8]
    mov edx, 68
    mov r8d, [rsp+0x2C]
    add r8d, 30
    mov r9d, 155
    call text_line
.pb_status_done:
    ; 收藏按钮
    mov rax, [rsp+0x20]
    movzx eax, byte [rax+60]
    mov rdx, [rel g_font_icon_16]
    mov [rel g_txt_font], rdx
    test eax, eax
    jz .pb_heart_empty
    lea rcx, [rel s_ico_heart_fill]
    mov edx, [rel g_clr_heart]
    jmp .pb_heart_color
.pb_heart_empty:
    lea rcx, [rel s_ico_heart]
    mov edx, [rel g_clr_text3]
.pb_heart_color:
    mov [rel g_txt_color], edx
    mov dword [rel g_txt_flags], FLAG_CENTER
    mov dword [rel g_txt_h], 26
    mov edx, 240
    mov r8d, [rsp+0x2C]
    add r8d, 19
    mov r9d, 26
    call text_line

    ; 控制区
    mov eax, [rsp+0x28]
    mov [rsp+0x30], eax
    SET_TEXT g_font_icon_16, g_clr_text2, FLAG_CENTER, 28
    lea rcx, [rel s_ico_shuffle]
    mov edx, [rsp+0x28]
    sub edx, 110
    mov r8d, [rsp+0x2C]
    add r8d, 10
    mov r9d, 28
    call text_line
    lea rcx, [rel s_ico_prev]
    mov edx, [rsp+0x28]
    sub edx, 68
    mov r8d, [rsp+0x2C]
    add r8d, 10
    mov r9d, 28
    call text_line
    ; 播放按钮：抗锯齿圆形
    mov rcx, [rsp+0x28]
    sub ecx, 16
    mov edx, [rsp+0x2C]
    add edx, 8
    mov r8d, 32
    mov r9d, 32
    mov r10d, 16
    mov r11d, [rel g_clr_accent]
    call fill_circle_aa
    ; 播放图标
    SET_TEXT g_font_icon_16, g_clr_white, FLAG_CENTER, 32
    lea rcx, [rel s_ico_play]
    call playback_state_read
    test eax, eax
    je .pb_play_icon
    lea rcx, [rel s_ico_pause]
.pb_play_icon:
    mov edx, [rsp+0x28]
    sub edx, 16
    mov r8d, [rsp+0x2C]
    add r8d, 8
    mov r9d, 32
    call text_line
    ; 下一首 / 循环
    SET_TEXT g_font_icon_16, g_clr_text2, FLAG_CENTER, 28
    lea rcx, [rel s_ico_next]
    mov edx, [rsp+0x28]
    add edx, 40
    mov r8d, [rsp+0x2C]
    add r8d, 10
    mov r9d, 28
    call text_line
    cmp dword [rel g_repeat_mode], 0
    je .pb_repeat_all
    cmp dword [rel g_repeat_mode], 1
    je .pb_repeat_one
    SET_TEXT g_font_icon_16, g_clr_text2, FLAG_CENTER, 28
    lea rcx, [rel s_ico_repeat_all]
    jmp .pb_repeat_draw
.pb_repeat_all:
    SET_TEXT g_font_icon_16, g_clr_accent, FLAG_CENTER, 28
    lea rcx, [rel s_ico_repeat_all]
    jmp .pb_repeat_draw
.pb_repeat_one:
    SET_TEXT g_font_icon_16, g_clr_accent, FLAG_CENTER, 28
    lea rcx, [rel s_ico_repeat_one]
.pb_repeat_draw:
    mov edx, [rsp+0x28]
    add edx, 82
    mov r8d, [rsp+0x2C]
    add r8d, 10
    mov r9d, 28
    call text_line

    ; 进度条
    mov eax, [rsp+0x28]
    sub eax, 210
    mov [rsp+0x34], eax
    mov eax, [rsp+0x2C]
    add eax, 48
    mov [rsp+0x38], eax
    mov rcx, [rsp+0x34]
    mov edx, [rsp+0x38]
    mov r8d, 420
    mov r9d, 4
    mov r10d, 2
    mov r11d, [rel g_clr_divider]
    call round_fill
    ; 已播放宽度
    mov rax, [rsp+0x20]
    mov ecx, [rax+32]
    imul ecx, ecx, 10
    mov [rsp+0x3C], ecx
    mov edx, [rel g_pos_tenths]
    mov eax, 420
    imul eax, edx
    xor edx, edx
    mov ecx, [rsp+0x3C]
    test ecx, ecx
    jz .pb_no_progress
    div ecx
    mov [rsp+0x40], eax
    test eax, eax
    jz .pb_no_progress
    mov rcx, [rsp+0x34]
    mov edx, [rsp+0x38]
    mov r8d, eax
    mov r9d, 4
    mov r10d, 2
    mov r11d, [rel g_clr_accent]
    call round_fill
.pb_no_progress:
    mov ecx, [rsp+0x3C]
    test ecx, ecx
    jz .pb_no_ab_markers
    mov eax, [rel g_ab_track]
    cmp eax, [rel g_current]
    jne .pb_no_ab_markers
    mov edx, [rel g_ab_a]
    cmp edx, 0
    jl .pb_ab_b_marker
    mov eax, edx
    imul eax, 420
    xor edx, edx
    div ecx
    add eax, [rsp+0x34]
    mov rcx, rax
    mov edx, [rsp+0x38]
    sub edx, 3
    mov r8d, 2
    mov r9d, 10
    mov r10d, [rel g_clr_accent]
    call fill_rect
.pb_ab_b_marker:
    mov edx, [rel g_ab_b]
    cmp edx, 0
    jl .pb_no_ab_markers
    mov ecx, [rsp+0x3C]
    mov eax, edx
    imul eax, 420
    xor edx, edx
    div ecx
    add eax, [rsp+0x34]
    mov rcx, rax
    mov edx, [rsp+0x38]
    sub edx, 3
    mov r8d, 2
    mov r9d, 10
    mov r10d, [rel g_clr_heart]
    call fill_rect
.pb_no_ab_markers:
    ; 当前时间
    mov ecx, [rel g_pos_tenths]
    lea rdx, [rel g_time_buf]
    call format_time
    SET_TEXT g_font_11, g_clr_text3, FLAG_RIGHT, 20
    lea rcx, [rel g_time_buf]
    mov edx, [rsp+0x34]
    sub edx, 44
    mov r8d, [rsp+0x2C]
    add r8d, 38
    mov r9d, 38
    call text_line
    ; 总时长
    mov rax, [rsp+0x20]
    mov ecx, [rax+32]
    imul ecx, ecx, 10
    lea rdx, [rel g_time_buf]
    call format_time
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 20
    lea rcx, [rel g_time_buf]
    mov edx, [rsp+0x34]
    add edx, 426
    mov r8d, [rsp+0x2C]
    add r8d, 38
    mov r9d, 44
    call text_line

    call draw_player_volume

    ; 歌词按钮：右侧面板打开时突出
    mov eax, [rel g_rightW]
    test eax, eax
    jz .pb_lyrics_off
    mov eax, [rel g_clr_accent]
    jmp .pb_lyrics_color
.pb_lyrics_off:
    mov eax, [rel g_clr_text2]
.pb_lyrics_color:
    mov rdx, [rel g_font_icon_16]
    mov [rel g_txt_font], rdx
    mov [rel g_txt_color], eax
    mov dword [rel g_txt_flags], FLAG_CENTER
    mov dword [rel g_txt_h], 28
    lea rcx, [rel s_ico_lyrics]
    mov edx, [rel g_clientW]
    sub edx, 98
    mov r8d, [rsp+0x2C]
    add r8d, 18
    mov r9d, 26
    call text_line
    SET_TEXT g_font_icon_16, g_clr_text2, FLAG_CENTER, 28
    lea rcx, [rel s_ico_panel]
    mov edx, [rel g_clientW]
    sub edx, 66
    mov r8d, [rsp+0x2C]
    add r8d, 18
    mov r9d, 26
    call text_line
    lea rcx, [rel s_ico_expand]
    mov edx, [rel g_clientW]
    sub edx, 34
    mov r8d, [rsp+0x2C]
    add r8d, 18
    mov r9d, 26
    call text_line
    add rsp, 0x78
    ret


draw_sidebar:
    cmp dword [rel g_sidebar_hidden], 0
    jne .sidebar_hidden
    sub rsp, 0x28
    ; 标题
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 22
    TXT s_sidebar_heading, 16, 44, 140
    lea rcx, [rel s_ico_panel]
    mov edx, 202
    mov r8d, 44
    mov r9d, 22
    SET_TEXT g_font_icon_14, g_clr_text3, FLAG_CENTER, 22
    call text_line

    ; 导航项
    lea rcx, [rel s_ico_library]
    lea rdx, [rel s_nav_all]
    mov r8d, 73
    mov r9d, 0
    call draw_nav_item
    lea rcx, [rel s_ico_add]
    lea rdx, [rel s_nav_recent]
    mov r8d, 106
    mov r9d, 1
    call draw_nav_item
    lea rcx, [rel s_ico_heart]
    lea rdx, [rel s_nav_fav]
    mov r8d, 139
    mov r9d, 2
    call draw_nav_item
    lea rcx, [rel s_ico_list]
    lea rdx, [rel s_nav_queue]
    mov r8d, 172
    mov r9d, 3
    call draw_nav_item
    lea rcx, [rel s_ico_history]
    lea rdx, [rel s_nav_history]
    mov r8d, 205
    mov r9d, 4
    call draw_nav_item

    ; 分隔线
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 22
    mov r10d, [rel g_clr_divider]
    mov rcx, 14
    mov rdx, 243
    mov r8d, 196
    mov r9d, 1
    call fill_rect

    ; 歌单标题
    SET_TEXT g_font_11, g_clr_text3, FLAG_LEFT, 22
    TXT s_playlists_heading, 16, 253, 120
    SET_TEXT g_font_icon_14, g_clr_text3, FLAG_CENTER, 22
    lea rcx, [rel s_ico_add]
    mov edx, 204
    mov r8d, 253
    mov r9d, 22
    call text_line

    ; 歌单：仅显示用户自定义歌单（类似快速访问）
    ; 新建歌单
    SET_TEXT g_font_icon_16, g_clr_text3, FLAG_CENTER, 22
    lea rcx, [rel s_ico_add]
    mov edx, 18
    mov r8d, 282
    mov r9d, 20
    call text_line
    SET_TEXT g_font_13, g_clr_text2, FLAG_LEFT, 22
    TXT s_new_playlist, 42, 282, 130
    ; 用户歌单
    mov dword [rsp+0x20], 0
.user_playlist_loop:
    mov eax, [rsp+0x20]
    cmp eax, [rel g_user_playlist_count]
    jge .user_playlist_done
    mov edx, eax
    shl edx, 7
    lea r10, [rel g_user_playlist_names]
    add r10, rdx
    mov rdx, r10
    mov ecx, eax
    shl ecx, 2
    lea r10, [rel user_playlist_colors]
    add r10, rcx
    mov ecx, [r10]
    mov r8d, eax
    imul r8d, r8d, 31
    add r8d, 313
    mov r9d, eax
    add r9d, VIEW_USER_BASE
    call draw_playlist_item
    inc dword [rsp+0x20]
    jmp .user_playlist_loop
.user_playlist_done:

    ; 底部设置
    mov eax, [rel g_sidebarBottom]
    sub eax, 41
    mov [rsp+0x20], eax
    cmp dword [rel g_view], VIEW_SETTINGS
    jne .settings_inactive
    mov rcx, 8
    mov rdx, [rsp+0x20]
    mov r8d, 224
    mov r9d, 29
    mov r10d, 5
    mov r11d, [rel g_clr_accent_soft]
    call round_fill
    mov rcx, 8
    mov rdx, [rsp+0x20]
    add rdx, 4
    mov r8d, 2
    mov r9d, 17
    mov r10d, [rel g_clr_accent]
    call fill_rect
    SET_TEXT g_font_icon_16, g_clr_accent, FLAG_CENTER, 22
    jmp .settings_icon_draw
.settings_inactive:
    SET_TEXT g_font_icon_16, g_clr_text3, FLAG_CENTER, 22
.settings_icon_draw:
    lea rcx, [rel s_ico_settings]
    mov edx, 18
    mov r8d, [rsp+0x20]
    add r8d, 2
    mov r9d, 20
    call text_line
    cmp dword [rel g_view], VIEW_SETTINGS
    jne .settings_label_inactive
    SET_TEXT g_font_med_13, g_clr_accent, FLAG_LEFT, 22
    jmp .settings_label_draw
.settings_label_inactive:
    SET_TEXT g_font_13, g_clr_text2, FLAG_LEFT, 22
.settings_label_draw:
    lea rcx, [rel s_settings]
    mov edx, 42
    mov r8d, [rsp+0x20]
    add r8d, 2
    mov r9d, 130
    call text_line
    add rsp, 0x28
    ret
.sidebar_hidden:
    ret


; 抗锯齿实心圆/椭圆；参数与 round_fill 一致（r10d=radius 忽略，r11d=COLORREF）
fill_circle_aa:
    sub rsp, 0x88
    mov [rsp+0x30], ecx
    mov [rsp+0x34], edx
    mov [rsp+0x38], r8d
    mov [rsp+0x3C], r9d
    mov [rsp+0x40], r11d
    cmp dword [rel g_gdiplus_ok], 0
    je .fallback
    mov ecx, [rsp+0x30]
    call dpi_scale_value
    mov [rsp+0x30], eax
    mov ecx, [rsp+0x34]
    call dpi_scale_value
    mov [rsp+0x34], eax
    mov ecx, [rsp+0x38]
    call dpi_scale_value
    mov [rsp+0x38], eax
    mov ecx, [rsp+0x3C]
    call dpi_scale_value
    mov [rsp+0x3C], eax
    mov rcx, [rel g_draw_dc]
    call dpi_mapping_reset
    mov rcx, [rel g_draw_dc]
    lea rdx, [rsp+0x48]
    call [__imp_GdipCreateFromHDC]
    test eax, eax
    jnz .fail_mapping
    mov rcx, [rsp+0x48]
    mov edx, 4
    call [__imp_GdipSetSmoothingMode]
    mov rcx, [rsp+0x48]
    mov edx, 2
    call [__imp_GdipSetPixelOffsetMode]
    mov ecx, [rsp+0x40]
    mov eax, ecx
    and eax, 0xFF
    shl eax, 16
    mov edx, ecx
    and edx, 0xFF00
    or eax, edx
    mov edx, ecx
    shr edx, 16
    and edx, 0xFF
    or eax, edx
    or eax, 0xFF000000
    mov ecx, eax
    lea rdx, [rsp+0x50]
    mov qword [rsp+0x50], 0
    call [__imp_GdipCreateSolidFill]
    test eax, eax
    jnz .fail_graphics
    mov rcx, [rsp+0x48]
    mov rdx, [rsp+0x50]
    mov r8d, [rsp+0x30]
    mov r9d, [rsp+0x34]
    mov eax, [rsp+0x38]
    mov [rsp+0x20], rax
    mov eax, [rsp+0x3C]
    mov [rsp+0x28], rax
    call [__imp_GdipFillEllipseI]
    mov rcx, [rsp+0x50]
    test rcx, rcx
    jz .fail_graphics
    call [__imp_GdipDeleteBrush]
.fail_graphics:
    mov rcx, [rsp+0x48]
    call [__imp_GdipDeleteGraphics]
.fail_mapping:
    mov rcx, [rel g_draw_dc]
    call dpi_mapping_apply
    add rsp, 0x88
    ret
.fallback:
    mov ecx, [rsp+0x30]
    mov edx, [rsp+0x34]
    mov r8d, [rsp+0x38]
    mov r9d, [rsp+0x3C]
    mov r10d, 16
    mov r11d, [rsp+0x40]
    call round_fill
    add rsp, 0x88
    ret

round_fill:
    ; rcx=x, edx=y, r8d=w, r9d=h, r10d=radius, r11d=color
    sub rsp, 0x78
    mov [rsp+0x58], ecx
    mov [rsp+0x5C], edx
    add ecx, r8d
    mov [rsp+0x60], ecx
    add edx, r9d
    mov [rsp+0x64], edx
    mov [rsp+0x68], r10d
    mov [rsp+0x6C], r11d
    mov rax, [rel g_draw_dc]
    mov [rsp+0x38], rax
    mov ecx, [rsp+0x6C]
    call get_solid_brush
    mov [rsp+0x40], rax
    mov rcx, [rsp+0x38]
    cmp rax, [rel g_sel_brush]
    je .brush_ok
    mov rdx, rax
    call [__imp_SelectObject]
    mov rax, [rsp+0x40]
    mov [rel g_sel_brush], rax
.brush_ok:
    mov rax, [rel g_stock_null_pen]
    test rax, rax
    jnz .pen_ready
    mov ecx, 8
    call [__imp_GetStockObject]
    mov [rel g_stock_null_pen], rax
.pen_ready:
    mov [rsp+0x48], rax
    mov rcx, [rsp+0x38]
    cmp rax, [rel g_sel_pen]
    je .pen_ok
    mov rdx, rax
    call [__imp_SelectObject]
    mov rax, [rsp+0x48]
    mov [rel g_sel_pen], rax
.pen_ok:
    mov eax, [rsp+0x64]
    mov [rsp+0x20], eax
    mov eax, [rsp+0x68]
    mov [rsp+0x28], eax
    mov [rsp+0x30], eax
    mov rcx, [rsp+0x38]
    mov edx, [rsp+0x58]
    mov r8d, [rsp+0x5C]
    mov r9d, [rsp+0x60]
    call [__imp_RoundRect]
    add rsp, 0x78
    ret


; ============================================================
; 数据
; ============================================================
section .data
%include "data.inc"

index_labels:
    dq s_idx_1, s_idx_2, s_idx_3, s_idx_4, s_idx_5, s_idx_6, s_idx_7, s_idx_8
    dq s_idx_9, s_idx_10, s_idx_11, s_idx_12, s_idx_13, s_idx_14, s_idx_15, s_idx_16
    dq s_idx_17, s_idx_18, s_idx_19, s_idx_20, s_idx_21, s_idx_22, s_idx_23, s_idx_24
    dq s_idx_25, s_idx_26, s_idx_27, s_idx_28, s_idx_29, s_idx_30, s_idx_31, s_idx_32
    dq s_idx_33, s_idx_34, s_idx_35, s_idx_36, s_idx_37, s_idx_38, s_idx_39, s_idx_40
    dq s_idx_41, s_idx_42, s_idx_43, s_idx_44, s_idx_45, s_idx_46, s_idx_47, s_idx_48
    dq s_idx_49, s_idx_50, s_idx_51, s_idx_52, s_idx_53, s_idx_54, s_idx_55, s_idx_56
    dq s_idx_57, s_idx_58, s_idx_59, s_idx_60, s_idx_61, s_idx_62, s_idx_63, s_idx_64

font_slots:
    dq g_font_11, g_font_12, g_font_13, g_font_14, g_font_16, g_font_20
    dq g_font_med_13, g_font_med_14, g_font_med_16
    dq g_font_bold_13, g_font_bold_16, g_font_bold_20
    dq g_font_icon_14, g_font_icon_16, g_font_icon_18, g_font_icon_20
    dq 0

%include "file_state.inc"
%include "playback_skip.inc"
%include "import_result.inc"
%include "import_task.inc"
%include "import_progress_ui.inc"
%include "import_feedback.inc"
%include "extras.inc"
%include "track_identity.inc"
%include "track_identity_runtime.inc"
%include "playlist_identity.inc"
%include "queue_identity.inc"
%include "ordered_identity.inc"
%include "settings_identity.inc"
%include "audiofade.inc"
%include "smtc.inc"
%include "dpi.inc"
%include "effects.inc"
%include "library.inc"
%include "playlists.inc"
%include "m3u_core.inc"
%include "m3u_playlist.inc"
%include "hotkey_config.inc"
%include "hotkey_runtime.inc"
%include "features.inc"
%include "playback_skip_integration.inc"
%include "batch_undo.inc"
%include "batch.inc"
%include "settings.inc"
%include "historyfile.inc"
%include "debug.inc"
%include "drag_reorder.inc"
%include "folder.inc"
%include "search_norm.inc"
%include "search.inc"
%include "tags.inc"
%include "metadata.inc"
%include "lyrics.inc"
%if ENABLE_DESKTOP_LYRICS
%include "desktollyrics.inc"
%endif
%include "cover.inc"
%include "library_remove.inc"
%include "library_remove_ui.inc"
%include "relink.inc"
%include "dialogs.inc"
%include "tray.inc"
%include "sleep_timer_integration.inc"
%include "sleep_timer.inc"
%define HISTORY_STATS_STORE_EMBEDDED
%include "history_stats.inc"
%include "history_stats_store.inc"
%undef HISTORY_STATS_STORE_EMBEDDED
%include "history_stats_integration.inc"
%include "stats_ui.inc"
%include "virtual_view.inc"
%define VV_PRODUCTION_LINKED
%include "virtual_view_prod.inc"
