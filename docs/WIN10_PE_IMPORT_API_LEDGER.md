# 10F.6 Windows PE 导入 API 台账

审计日期：2026-12-19（Asia/Shanghai）

本文件记录的是静态审计结果和基于 Windows API 已发布兼容范围的判断。它不表示已在 Windows 10 或 Windows 11 上运行验证。本文只写文档，没有修改源码、构建脚本、工具、复选框或发版状态。

## 1. 审计对象与可复现方法

| 项目 | 结果 |
|---|---|
| 对象 | `<PORTABLE_EXE>` |
| 文件大小 | 176640 字节 |
| SHA-256 | `436bb654bdb1493e298e05195a052cbed14cd1bef8aac5b21ae77cd314c1dab0` |
| PE 格式 | COFF-x86-64 / x86_64，64 位 GUI |
| PE 子系统版本 | 6.0（Vista 基线；这个字段本身不能证明 Vista 可运行） |
| 调试目录 | DebugRVA/DebugSize 均为 0，与“便携去调试 EXE”相符 |
| 异常目录 | ExceptionTableSize 为 0 |
| 证书目录 | CertificateTableSize 为 0 |

主审计命令：

```powershell
& '<LLVM_BIN>/llvm-readobj.exe' --coff-imports --file-headers '<PORTABLE_EXE>'
```

实际使用 LLVM 23.1.7 的 llvm-readobj.exe 解析 COFF 导入描述符、导入查找表和图头。下表的 DLL 名与函数名由该命令输出直接生成，没有按源码猜测静态导入。Get-FileHash 计算的 SHA-256 与指定值一致。只审计上述 176640 字节对象，没有把 dist 目录中的另一个 EXE 混入台账。

## 2. 汇总

静态导入共有 **166 个函数、12 个 DLL**。

| DLL | 静态导入函数数 |
|---|---:|
| kernel32.dll | 41 |
| user32.dll | 57 |
| gdi32.dll | 26 |
| gdiplus.dll | 19 |
| dwmapi.dll | 1 |
| comdlg32.dll | 1 |
| shell32.dll | 7 |
| ole32.dll | 3 |
| imm32.dll | 4 |
| combase.dll | 5 |
| comctl32.dll | 1 |
| shlwapi.dll | 1 |
| **合计** | **166 / 12 DLL** |

这些都是 Windows 桌面系统或系统组件 DLL，没有 VC 运行库、.NET 运行库、Python、Node，也没有把 bass.dll、bass_fx.dll、bassflac.dll 或 bass_aac.dll 写成静态依赖。是否存在运行时加载面见第 4、5 节。

## 3. 全量静态导入表

导入方式一列均为 **直接静态导入**，即 Windows 装载器必须在创建进程前解析该 DLL/API 名称。没有按序号导入的条目，也没有延迟导入描述符。

“最低版本结论”用于判断此 PE 能由何种 Windows 装载：`Windows Vista（或更低）` 表示该函数在 Vista 已存在，且本 PE 的 x64 装载基线就是 Vista；这里不把 Vista 之前各客户端版本作为支持目标。只有少数函数需要比 Vista 更高的装载基线。

| DLL | function | 导入方式 | 最低版本结论 |
|---|---|---|---|
| kernel32.dll | CloseHandle | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | CompareStringOrdinal | 直接静态导入 | Windows 7 |
| kernel32.dll | CreateFileW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | CreateMutexW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | DeleteFileW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | ExitProcess | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | FindClose | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | FindFirstFileW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | FindNextFileW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | FlushFileBuffers | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | FreeLibrary | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | GetCommandLineW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | GetEnvironmentVariableW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | GetFileAttributesW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | GetFileSize | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | GetLastError | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | GetModuleFileNameW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | GetModuleHandleW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | GetProcAddress | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | GlobalAlloc | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | GlobalFree | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | GlobalLock | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | GlobalUnlock | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | IsDBCSLeadByteEx | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | LoadLibraryW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | LocalFree | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | MoveFileExW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | MultiByteToWideChar | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | ReadFile | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | RegCloseKey | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | RegOpenKeyExW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | RegQueryValueExW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | Sleep | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | VirtualAlloc | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | VirtualFree | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | WriteFile | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | lstrcatW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | lstrcmpiW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | lstrcpyW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | lstrcpynW | 直接静态导入 | Windows Vista（或更低） |
| kernel32.dll | lstrlenW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | AppendMenuW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | BeginPaint | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | CloseClipboard | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | CreatePopupMenu | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | CreateWindowExW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | DefWindowProcW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | DestroyMenu | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | DestroyWindow | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | DialogBoxParamW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | DispatchMessageW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | DrawTextW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | EndDialog | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | EndPaint | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | FillRect | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | GetClientRect | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | GetClipboardData | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | GetCursorPos | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | GetDC | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | GetDlgItem | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | GetDlgItemTextW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | GetKeyState | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | GetMessageW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | GetMonitorInfoW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | GetSystemMetrics | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | GetWindowRect | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | InvalidateRect | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | IsIconic | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | IsZoomed | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | KillTimer | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | LoadCursorW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | LoadIconW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | MessageBoxW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | MonitorFromRect | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | OpenClipboard | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | PostMessageW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | PostQuitMessage | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | RegisterClassExW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | RegisterHotKey | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | ReleaseCapture | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | ReleaseDC | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | ScreenToClient | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | SendDlgItemMessageW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | SetCapture | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | SetDlgItemTextW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | SetFocus | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | SetForegroundWindow | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | SetTimer | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | SetWindowPos | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | SetWindowTextW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | ShowWindow | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | SystemParametersInfoW | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | TrackMouseEvent | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | TrackPopupMenuEx | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | TranslateMessage | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | UnregisterHotKey | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | UpdateWindow | 直接静态导入 | Windows Vista（或更低） |
| user32.dll | wsprintfW | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | AddFontResourceExW | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | BitBlt | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | CreateCompatibleBitmap | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | CreateCompatibleDC | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | CreateFontW | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | CreatePen | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | CreateRoundRectRgn | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | CreateSolidBrush | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | DeleteDC | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | DeleteObject | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | GetDeviceCaps | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | GetFontResourceInfoW | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | GetGlyphIndicesW | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | GetStockObject | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | GetTextFaceW | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | IntersectClipRect | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | RemoveFontResourceExW | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | RoundRect | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | SelectClipRgn | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | SelectObject | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | SetBkColor | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | SetBkMode | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | SetMapMode | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | SetTextColor | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | SetViewportExtEx | 直接静态导入 | Windows Vista（或更低） |
| gdi32.dll | SetWindowExtEx | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipCreateBitmapFromFile | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipCreateBitmapFromStream | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipCreateFromHDC | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipCreateSolidFill | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipDeleteBrush | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipDeleteGraphics | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipDisposeImage | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipDrawImageRectI | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipFillEllipseI | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipGetImageHeight | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipGetImageThumbnail | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipGetImageWidth | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipResetClip | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipSetClipHrgn | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipSetInterpolationMode | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipSetPixelOffsetMode | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdipSetSmoothingMode | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdiplusShutdown | 直接静态导入 | Windows Vista（或更低） |
| gdiplus.dll | GdiplusStartup | 直接静态导入 | Windows Vista（或更低） |
| dwmapi.dll | DwmSetWindowAttribute | 直接静态导入 | Windows Vista（或更低） |
| comdlg32.dll | GetOpenFileNameW | 直接静态导入 | Windows Vista（或更低） |
| shell32.dll | CommandLineToArgvW | 直接静态导入 | Windows Vista（或更低） |
| shell32.dll | DragAcceptFiles | 直接静态导入 | Windows Vista（或更低） |
| shell32.dll | DragFinish | 直接静态导入 | Windows Vista（或更低） |
| shell32.dll | DragQueryFileW | 直接静态导入 | Windows Vista（或更低） |
| shell32.dll | SHBrowseForFolderW | 直接静态导入 | Windows Vista（或更低） |
| shell32.dll | SHGetPathFromIDListW | 直接静态导入 | Windows Vista（或更低） |
| shell32.dll | Shell_NotifyIconW | 直接静态导入 | Windows Vista（或更低） |
| ole32.dll | CoInitializeEx | 直接静态导入 | Windows Vista（或更低） |
| ole32.dll | CoTaskMemFree | 直接静态导入 | Windows Vista（或更低） |
| ole32.dll | CoUninitialize | 直接静态导入 | Windows Vista（或更低） |
| imm32.dll | ImmGetCompositionStringW | 直接静态导入 | Windows Vista（或更低） |
| imm32.dll | ImmGetContext | 直接静态导入 | Windows Vista（或更低） |
| imm32.dll | ImmReleaseContext | 直接静态导入 | Windows Vista（或更低） |
| imm32.dll | ImmSetCompositionWindow | 直接静态导入 | Windows Vista（或更低） |
| combase.dll | RoGetActivationFactory | 直接静态导入 | Windows 8 |
| combase.dll | RoInitialize | 直接静态导入 | Windows 8 |
| combase.dll | RoUninitialize | 直接静态导入 | Windows 8 |
| combase.dll | WindowsCreateString | 直接静态导入 | Windows 8 |
| combase.dll | WindowsDeleteString | 直接静态导入 | Windows 8 |
| comctl32.dll | InitCommonControlsEx | 直接静态导入 | Windows Vista（或更低） |
| shlwapi.dll | SHCreateMemStream | 直接静态导入 | Windows Vista（或更低） |

函数存在不等于某一种行为在每个 Windows 版本都相同。例如 DwmSetWindowAttribute 在 Vista 已存在，但深色标题栏等属性值由较新的 Windows 特别处理；RoGetActivationFactory 可激活的 WinRT 类也随系统功能变化。调用失败或属性不受支持时，仍应由 VM 矩阵验证界面和回退，不能用 API 名存在推断外观或功能一致。

## 4. 源码动态解析：DPI

以下内容由当前源码确认，不来自 PE 导入表。mediaplayer.asm 第 39–40 行说明这些 DPI API 已从静态导入改为运行时解析；src/dpi.inc 只通过已经静态导入的 LoadLibraryW/GetModuleHandleW/GetProcAddress 取得函数指针。源码中没有对其他 DPI 名称的解析。

| 动态函数 | 从哪个模块解析 | 最低 Windows 版本结论 | 源码用途与回退 |
|---|---|---|---|
| GetDpiForWindow | user32.dll | Windows 10 1607 | 设置窗口 DPI；指针为空时不调用，保留此前 DPI（src/dpi.inc:171–190） |
| GetDpiForSystem | user32.dll | Windows 10 1607 | 启动时取得系统 DPI；为空或结果不合理时，用静态导入的 GetDC、GetDeviceCaps(LOGPIXELSX) 回退（src/dpi.inc:108–139） |
| SetProcessDpiAwarenessContext | user32.dll | Windows 10 1703 | 优先解析；存在时调用，返回失败再尝试下一层（src/dpi.inc:27–48） |
| SetProcessDpiAwareness | shcore.dll | Windows 8.1 | 先加载 shcore.dll 再解析；找不到导出才进入旧回退。当前代码调用该函数后不检查返回值，找到即结束（src/dpi.inc:49–77） |
| SetProcessDPIAware | user32.dll | Windows Vista | 旧回退，仅在 shcore 路径不可用或未找到 SetProcessDpiAwareness 时解析（src/dpi.inc:68–77） |

这五项均未出现在 166 个静态导入中，也没有出现 SetThreadDpiAwarenessContext、SetThreadDpiHostingBehavior、GetDpiForMonitor 等其他名字。DPI 路径会在需要时直接加载 user32.dll 或 shcore.dll；它们是 Windows 系统模块。旧版 Windows 10 如果缺少较新的导出，装载阶段不会被该导出阻断，但具体缩放行为仍必须实机测试。

## 5. 其他 LoadLibraryW / GetProcAddress 动态加载

| 模块 | 来源与加载方式 | 动态符号 | 审计结论 |
|---|---|---|---|
| bass.dll | src/extras.inc:150–151 用 LoadLibraryW 按名称加载 | 18 个：BASS_Init、BASS_Free、BASS_StreamCreateFile、BASS_ChannelPlay、BASS_ChannelPause、BASS_StreamFree、BASS_ChannelGetLength、BASS_ChannelBytes2Seconds、BASS_PluginLoad、BASS_ChannelSetAttribute、BASS_ChannelSetPosition、BASS_ChannelGetTags、BASS_ChannelGetPosition、BASS_ChannelSetFX、BASS_ChannelRemoveFX、BASS_FXSetParameters、BASS_ChannelGetAttribute、BASS_ChannelIsActive | 通过 GetProcAddress 逐个解析；其中一个缺失会记录失败 API 并回滚，不等同于 PE 静态导入 |
| bass_fx.dll | src/effects.inc:49–60 从程序插件路径拼接后 LoadLibraryW | BASS_FX_GetVersion、BASS_FX_TempoCreate | 通过 GetProcAddress 解析；GetVersion 用于确认插件可用，TempoCreate 指针单独保存，不可用时有调用点回退逻辑 |
| bassflac.dll、bass_aac.dll | src/extras.inc:189–215 把插件路径传给已解析的 BASS_PluginLoad | 未由本 EXE 用 GetProcAddress 列出 | 不是 EXE 的直接 LoadLibraryW 调用；BASS 核心库负责后续插件加载，属于第三方库内部动态行为 |
| user32.dll、shcore.dll | 第 4 节 DPI 逻辑 | 第 4 节 5 个 DPI 函数 | 属于系统 API 的版本兼容回退 |

上述模块均未成为 PE 的静态 DLL 依赖。本台账不把 bass.dll 等第三方 DLL 的内部导入、内部分配器或行为算入本 EXE，也没有对其作安全签名结论。VM 中若缺少可选插件，仍需验证功能退化和退出清理；不能把附件存在当作系统导入通过。

## 6. 兼容性边界

- **PE 装载的最低边界：Windows 8 x64。** combase.dll 的五个 Windows Runtime API 要求 Windows 8 或更高；这个下界高于 PE 子系统 6.0 所写的 Vista。即使旧 DPI 函数有源码回退，也不能据此声称 Vista/7 可启动。
- **Windows 10 22H2 x64：静态 API 可用性相容。** 该版本包含表中全部导出；DPI 动态解析的 Windows 10 1607/1703 API 也存在。此为基于已发布 Windows API 兼容范围的结论。
- **Windows 11 x64：静态 API 可用性相容。** 对应系统组件仍提供这些导出；WinRT、DWM、托盘、IMM/GDI+ 的实际行为以及新主题下的绘制需单独验证。此结论不把 Windows 11 运行时行为自动外推到 Windows 10，反过来也一样。
- 兼容性结论只覆盖静态导入和明确列出的动态符号。没有 Windows 10、Windows 11 实机或 VM 验证证据，因此不能把“预计可装载”写成“已通过”。

## 7. 安全相关旁证及边界

| 检查面 | 台账观察 | 可支持的有限结论 |
|---|---|---|
| 网络 | 12 个静态 DLL 中没有 winhttp、wininet、urlmon、ws2_32、netapi32、dnsapi 等网络组件；函数名中也没有 socket、HTTP、WinINet 或 DNS API | 本 EXE 的静态导入面没有直接网络 API；不能证明第三方 BASS DLL、操作系统组件或未来换包没有网络行为 |
| 注入/跨进程操纵 | 未见 WriteProcessMemory、ReadProcessMemory、OpenProcess、CreateRemoteThread、SetWindowsHookEx、QueueUserAPC、Nt*/Zw*、MapViewOfFile 等注入或远程线程 API | 静态表没有常见直接注入入口；这不是完整恶意代码证明 |
| 动态加载 | 有 LoadLibraryW、GetProcAddress、VirtualAlloc、VirtualFree | LoadLibrary/GetProcAddress 是通用双用途能力；源码目前只指向 DPI 系统模块和本地 BASS 插件，VirtualAlloc 本身不能证明注入。第三方 DLL 行为须另行审计 |
| 进程执行 | 未见 CreateProcess、ShellExecute、WinExec | 静态表没有直接启动其他进程的 API；仍需检查间接 COM/Shell 行为和动态模块 |
| 注册表 | RegOpenKeyExW、RegQueryValueExW、RegCloseKey | 可见的是读取/关闭接口；未见 RegSetValueEx 等写入函数。安装脚本属于另一对象，不在本 EXE 导入范围 |
| 文件与桌面集成 | CreateFileW、WriteFile、MoveFileExW、DeleteFileW、剪贴板、Shell 对话框/托盘、IMM、DWM、GDI/GDI+ | 这些能力与本地数据持久化及桌面界面相符，也允许读写文件、剪贴板等本地数据；不能当作“无本地风险”的证明 |

**结论：**静态导入没有引入新的网络 DLL、注入 API、进程执行 API或非系统运行时 DLL；风险旁证的新增面主要来自通用动态加载能力与随包插件。这里没有发现可直接据 API 名判定的新增系统级高危行为，但不能把静态枚举当作整个安装包的零风险证明。后续安全审计若要求覆盖实际运行面，应把随包 BASS DLL、系统 WinRT 激活类和安装脚本列为独立对象。

## 8. 未执行事项

本文件的静态台账可以完成。以下仍是未知项，不是失败或通过结论：Windows 10 22H2 x64 实际启动、Windows 11 x64 实际启动、旧 Win10 缺少较新 DPI 导出时的行为、真实混合 DPI、第三方插件缺失/损坏、系统媒体会话/Tray/DWM 外观。可执行的虚拟机验证模板见同目录 WIN10_VM_TEST_MATRIX.md；目前所有用例均为 NOT_RUN。

