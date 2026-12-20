# Windows 10 静态审查（只读）

审查日期：2026-12-19（Asia/Shanghai）

## 结论口径与对象

本次没有启动播放器 UI，没有下载、创建或启动 VM，也没有修改源码、工具、矩阵状态或发版。以下“PASS 静态”只表示当前源码和最终 PE 的静态证据满足某项条件；不表示 Windows 10 已运行通过。VM 矩阵现有状态仍全部为 `NOT_RUN`。

| 对象 | 复核结果 |
|---|---|
| `_portable_snapshot_work/package/MediaPlayer.exe` | 176,640 字节；SHA-256 `436bb654bdb1493e298e05195a052cbed14cd1bef8aac5b21ae77cd314c1dab0` |
| 工具复核 | `llvm-readobj --coff-imports/--file-headers` 得到 x64 GUI、12 DLL、166 个静态函数；与 `WIN10_PE_IMPORT_API_LEDGER.md` 一致 |
| PE 证书 | CertificateTableSize 为 0；`Get-AuthenticodeSignature` 为 `NotSigned` |
| 审查依据 | 当前 `src/*.asm/*.inc`、上述最终 EXE、导入台账、VM 矩阵、工程门禁及 F19/F21/F23 记录/备份 |

## 1. 装载、导入与动态解析

### 1.1 静态导入基线

- **PASS 静态**：最终 PE 的静态导入是 kernel32/user32/gdi32/gdiplus/dwmapi/comdlg32/
    shell32/ole32/imm32/combase/comctl32/shlwapi，共 166 个名字；
    没有延迟导入、按序号导入或非 Windows 运行库。`combase` 的 `RoInitialize`、`RoUninitialize`、`R
    oGetActivationFactory`、`WindowsCreateString`、`WindowsDeleteString`
    把最低装载边界定为 Windows 8 x64，高于 PE 子系统头写的 6.0。
    台账逐项核对的无序静态 API 在 Win10 22H2/11 x64 均有导出，因此未发现普通启动会因缺少静态导出而在加载阶段失败的项目。
- **PASS 静态**：当前 PE 不含 DPI 较新函数的静态导入；`Entry →
    dpi_enable_awareness/dpi_init` 将其留在运行时解析，避免这些符号抬高装载边界。
    `dpi_enable_awareness` 对 user32 模块句柄、三个 `GetProcAddress` 结果均判空；
    shcore 的 `LoadLibraryW` 成功后才保存句柄，解析/调用后 `FreeLibrary`。失败分支不形成空函数指针调用。
- **风险（中，兼容边缘）**：`dpi_enable_awareness` 对 `SetProcessDpiAwarenessContext`
    检查返回值，失败会继续；但 `SetProcessDpiAwareness` 一旦导出存在，调用后不检查 HRESULT 就跳至结束。
    若该调用失败，代码不会继续尝试 `SetProcessDPIAware`。Win10 22H2 正常会先走上下文路径，
    故这不是已证明的 22H2 启动失败；旧 Win10 或异常策略下可能丢失 DPI awareness。建议仅在返回值失败时进入旧回退。
- **风险（低，回退陈述与代码不符）**：`dpi_init` 的 `GetDpiForSystem` 仅在函数指针为空时进入
    `GetDC(NULL)/GetDeviceCaps/ReleaseDC`；函数存在但返回 0 或越界时直接去检查环境变量，保留 96 DPI，
    并没有按台账叙述执行 GDI 回退。Win10 22H2 正常返回 96–480，实际触发概率低。
    `GetDpiForWindow` 和结果范围有检查，失败保留已有值。

### 1.2 BASS 与其他动态模块

- **PASS 静态**：`bass_init` 先清零 18 个函数槽，`LoadLibraryW` 或任一导出失败都清槽、卸载模块，
    并以 `g_bass_ok=0` 降级；调用包装还有状态或函数指针检查。`bass_fx.dll` 缺少时只失去可选能力；
    `BASS_FX_TempoCreate` 为空时路径退回普通流。`bassflac.dll`、`bass_aac.dll` 的
    `BASS_PluginLoad` 返回值未使用，属于明确的“插件不可用则少一种格式”，不阻断基础启动。
- **需实机证据**：损坏/位数不匹配的 BASS DLL、缺失依赖 DLL、被只读 ACL 阻止读取，以及第三方 DLL 内部回调。
    Windows 可能先让 `LoadLibraryW` 失败，代码对此安全；但 DLL 初始化例程或已加载 DLL 内部故障不受本 EXE
    的判空保护。F18/F17 及 ABN-04 仍须在 Win10 跑。

## 2. Win10 图标字体与 GDI

- **PASS 静态**：`resolve_icon_face` 先试 `Segoe Fluent Icons`（0 列），
    再试 `Segoe MDL2 Assets`（1 列）。`icon_face_available` 用 `GetTextFaceW(HDC,
    64, 64-WCHAR 缓冲)`，随后以 `lstrcmpiW` 核对实际被 GDI 选中的字体族；不是只按字体名称或文件存在猜测。
- **PASS 静态**：探测按 Win64 ABI 给 `GetGlyphIndicesW` 传递 `(HDC, lpstr, 1,
    lpwsz, GGI_MARK_NONEXISTING_GLYPHS=1)`，第 5 参数位于调用前 32 字节影子区后的 `[rsp+20]`。
    返回数必须为 1，输出不得为 `FFFF`。映射表 `ICON_GLYPH_MAP_COUNT=36`，循环确有 0 到 35，
    读取 `左列/右列 + index*4` 不越表。唯一非恒等映射是时钟 `E917 → E121`；
    `icon_map_clock` 根据实际命中列改写显示码位，其余 35 项左右相同。
- **PASS 静态（默认 Win10 路径）**：未改动的 Win10 22H2 x64 默认带 Segoe MDL2 Assets，
    通常先找不到 Fluent，再由 MDL2 探针接受字体。此处是系统版本知识加代码路径判断，不是本机字体清单证据，仍由 VIS-01 实机确认。
- **PASS 静态（失败安全）**：两套字体都未通过时 `g_icon_face=0`；图标 `make_font` 返回空，
    `text_line` 先查字体和 DC，不会把空字体当作成功绘制。结果是图标禁用/留空，而不是调用空句柄。
    普通文本字体创建失败同样由 `text_line` 跳过。
- **PASS 静态（探测资源）**：`icon_face_available` 保存旧选中对象，
    常规出口先恢复、再 `DeleteDC`、再 `DeleteObject`；创建 DC 或选择字体失败也有对应清理。恢复调用的返回值没有核对，
    但随后删除 DC 会解除选择，静态未发现确定的访问已删 GDI 对象路径。DrawText/SelectObject/SetTextColor
    的普通失败只影响一次绘制，没有后续指针解引用。
- **风险（低，累计注册）**：`load_fonts` 每次重载都由 `AddFontResourceExW` 添加内附三个字重的
    FR_PRIVATE 字体并忽略返回，也没有对应 `RemoveFontResourceExW`。每次换字体都再加重载计数；
    进程退出会释放，但长时间频繁切换会累计系统字体资源。`reload_ui_fonts` 对已选入内存 DC 的自定义字体则先切回默认字体，
    其卸载/删除顺序更完整。
- **需实机证据**：Win10 实际字体枚举、36 个码位在同一系统字体中的视觉语义、ClearType、DPI 缩放、GDI 对象计数，
    以及两套字体均禁用时的整套界面。现有 F19 记录是文本/路径和文件夹框冒烟，不能支撑图标实机通过。

## 3. Win32、Shell、COM、托盘与拖放

- **PASS 静态（Ro/WinRT）**：`smtc_init` 只把 HRESULT 非负（含 `S_FALSE`）视为成功并置
    `g_smtc_ro_inited`；负值不卸载。局部接口先清零，失败按 controls→interop→factory 逆序 Release；
    成功取得后由 `smtc_shutdown` 先解除按钮事件、停用/清空、Release，再按成功标志 `RoUninitialize`。
    按钮订阅失败不标记已订阅，退出不误注销。部分 Winset 接口 HRESULT 未逐项检查，但对象仍被持有并释放，
    典型失败退化为系统媒体控件不更新，不形成空调用。
- **PASS 静态（STA/Shell）**：主线程先以 `RO_INIT_SINGLETHREADED` 建立 STA；
    `open_folder_dialog` 再调 `CoInitializeEx(NULL, COINIT_APARTMENTTHREADED)`。
    仅 HRESULT 非负才调用 Shell，`S_OK/S_FALSE` 均 `CoUninitialize`，
    `RPC_E_CHANGED_MODE` 等负值不调用且不误解引用。`SHBrowseForFolderW` 的
    `BIF_NEWDIALOGSTYLE|BIF_RETURNONLYFSDIRS|BIF_EDITBOX` 配置 Win10 支持；
    PIDL 非空后，无论 `SHGetPathFromIDListW` 成败都 `CoTaskMemFree`，取消时无 PIDL。
- **PASS 静态（文件框）**：`open_audio_dialog` 使用 152 字节的 x64
    `OPENFILENAME`、16,384 字符缓冲和 Explorer 风格多选标志，并检查 `GetOpenFileNameW` 的布尔结果。
    取消或缓冲不足返回假时不写路径；不足的具体错误没有向用户区分，但不会越过固定缓冲。
- **风险（中，极长拖放路径）**：`handle_dropfiles` 查文件数后逐一调用 `DragQueryFileW(…,
    16384)`，却不核对每次返回的实际/所需长度，也不重新判空，直接执行 `GetFileAttributesW/import_audio_pat
    h`。超长拖放路径可能受截断结果影响；普通路径安全，且所有正常出口都 `DragFinish`，不泄漏 HDROP。建议仅在返回长度小于容量且串已终止时继续。
- **风险（低，输出未初始化）**：`tray_callback` 的坐标栈槽未清零，`GetCursorPos` 返回值未检查，
    失败后仍把未初始化坐标交给 `TrackPopupMenuEx`。菜单对象创建失败有判空，AppendMenu 的局部失败只可能少菜单项；
    托盘添加失败由 `g_tray_added=0` 阻止隐藏/删除，托盘不可用不会让关闭流程挂住。
- **需实机证据**：Win10 22H2 的 STA 下 Ro/Co 真实返回值、Shell 新样式、取消/PIDL
    取路径失败、托盘通知区重建、Explorer 拖放和 DPI 下菜单坐标。

## 4. 字体、文件、路径和 F19/F23

- **PASS 静态（F23）**：`path_copy/path_append` 对目标/源空指针、空串、总长超过 519
    字符和追加溢出返回失败；长度相加在 32 位发生前，输入范围受 520 字符工作缓冲约束。
    `build_child_path` 及批量导入构造会传播失败并清空或停止，不再把截断路径交给文件 API。
    文件夹递归还限制深度 32、跳过重解析点和满库后的继续遍历。
- **风险（低，Unicode 大小写）**：`paths_equal_w` 统一 `/` 与 `\`，但只转换 ASCII A–Z；
    NTFS 默认不区分大小写，非 ASCII 字母的两种大小写可指向同一文件，却会被判为不同并按重复路径再次加入。
    是否出现取决于 Windows 的区域不变的大写表、实际文件名和稳定身份去重；建议用系统不区分大小写比较或文件身份辅助判重。
- **风险（低，程序位于超长目录）**：`init_app_path` 忽略 `GetModuleFileNameW` 的截断返回，
    随后扫描到 NUL。Win10 会终止输出，故未发现必然越界；但程序完整路径达到缓冲上限时不能识别截断，数据/字体相对路径可能指错。正常正式/便携目录不受影响。
- **PASS 静态（只读/写失败）**：`write_file_atomic` 检查临时文件创建、写入布尔值和写入字节数、刷盘、关闭后的替换结
    果；替换失败重试后删除临时文件并返回 0。目标只读时通常保留旧文件且保存失败，不把它记成功；各项功能是否都给出可见提示并不完全相同。
- **PASS 静态（BASS 缺失）**：缺 `bass.dll` 时应用仍可建窗和读取旧库，
    播放/导入因 `g_bass_ok=0` 走失败或降级；缺可选 FLAC/AAC 插件只减格式。
    损坏 DLL、错误 ABI/版本及第三方内部异常仍需 ABN-04/实机，不可静态保证。
- **已有记录边界**：F19 的 16/16 非法 UTF-8、标签/代理对和 519/520 路径是转换夹具，
    另有文件夹框打开/Esc 冒烟；F23 的 12 组覆盖空值和溢出。工程门禁明确未把这两组记录当作完整 Win10 GUI/文件系统矩阵。

## 5. F21 Timer 与音频淡变

- **PASS 静态（调度模型）**：唯一窗口 Timer 固定 ID 为 1；
    `timer_desired_interval` 按状态给出淡变 20 ms、播放/队列脏位/SMTC 待同步 200 ms、桌面歌词低速兜底
    1 s，否则 0。`SetTimer` 失败会移除旧 Timer、清 interval，后续窗口消息可重试；
    `timer_shutdown` 先禁止再 KillTimer。淡变结束会复位 active 并同步。
- **PASS 静态（触发覆盖）**：启动末尾同步一次，淡变的开始/结束直接同步，主线 `WndProc` 在返回前也同步。
    暂停先更新 `g_playing=0` 并走淡出，淡出收到 0 后调用 BASS pause；窗口隐藏本身不暂停音频，
    也不按可见性停止 Timer，所以关闭到托盘后仍播放或淡变是符合状态的设计。
- **风险（低，缺 BASS 时状态残留）**：`bass_apply_playing` 在 `g_bass_ok=0` 时直接返回，
    不撤销调用方刚设置的 `g_playing=1/0`。旧库能显示但 BASS 缺失时，
    点播可使 Timer 继续按“正在播放”每 200 ms 空转，直到其他操作或退出；不会崩，也不会有音频。应让播放状态与实际能力一致，
    或让调度判断 BASS 可用性。
- **需实机证据（时序）**：Win10 最小化、隐藏到托盘、锁屏、模态文件/文件夹框、持续 WM_PAINT/拖动期间，
    `WM_TIMER` 可被合并和延后。代码按“收到一次就前进 20 ms”累计淡变，而非墙钟，故后台或繁忙时淡变可能变慢；
    不能从静态证明任何 Win10 调度条件下永不残留或总能按时完成。暂停且无队列/SMTC/歌词工作应关 Timer；
    启用桌面歌词时暂停仍保留 1 s 兜底是上述状态的预期结果。

## 6. PE 与随包 DLL

- **PASS 静态（有限范围）**：最终 EXE 静态导入无网络 DLL/API、进程创建或常见跨进程注入 API；
    动态加载目标是系统 DPI 模块和程序目录 BASS 文件。只能说明这些可见面，不能据此证明整个安装包无网络或恶意行为。
- **证据**：EXE 未签名且证书目录为空。包内 `bass.dll`、`bassflac.dll` 在本次主机校验为有效
    Authenticode；`bass_fx.dll`、`bass_aac.dll` 未签名。四个 DLL 均为 x86-64，
    包内没有发现 32/64 位混装；对它们的静态导入检查未见网络 DLL，但第三方内部行为不在本 EXE 的 166 项覆盖内。
- **风险/实机项**：未签名不等于恶意，但 SmartScreen/企业策略可能提示或阻断；有效签名也只证明签名对象和扫描时信任结果。
    第三方 DLL 的版本/ABI、缺依赖、截断、只读和更新替换须逐项验证。

## 静态审查结论与优先证据

对最终便携 EXE，未发现 Win10 22H2/11 x64 会因缺少 166 个静态导入之一而在装载阶段直接失败的证据；DPI 和 BASS 主要采用动态加载，缺导出/缺文件有明确降级。可确认的主要静态问题是 DPI 两个回退边界、缺 BASS 时逻辑播放/Timer 状态不一致、拖放长度忽略，以及 Unicode 路径大小写、内附字体累计注册和托盘坐标未初始化。它们没有被描述为已在 Win10 触发，当前也没有证据支持“实机通过”。

VM 优先顺序：

1. `PORT-01/ABN-04`：按固定 hash 启动；分别缺/坏/替换 BASS、可选插件，观察是否安全退化及退出清理。
2. `VIS-01` 与 `DPI-01…04`：默认 Win10 字体、36 图标逐项、100/150/200%、混合 DPI 和跨显示器；这是字体/图标及 DPI 回退唯一可解除风险的证据。
3. `IMP-01/04`、`IMP-05`：文件框、文件夹框、WM_DROPFILES、长路径、损坏媒体、只读目标；同步记录 COM/Timer 在模态期间的时序。
4. 托盘可见/隐藏/Explorer 重启，暂停、播放、淡变、队列保存时最小化/隐藏/锁屏；在缺 BASS 条件重复播放操作以验证 Timer CPU 与状态。
5. 隔离 VM 中核对四 DLL hash/签名、SmartScreen 和依赖缺失。除非取得真实 Win10 客户机证据，任何静态 PASS 都不得改写成实机 PASS。
