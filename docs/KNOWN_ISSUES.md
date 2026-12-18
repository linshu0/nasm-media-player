# 已知问题与限制

> 本文件记录 **版本 2.3 源码快照** 中已知的问题、风险和限制。项目为 AI 生成的实验性作品（见 `AI_DISCLOSURE.md`），未经独立安全审计；以下列表不保证完整。

## 1. 代码评审发现的问题与当前状态

以下问题来自对 `src/` 的只读代码评审，按影响与修复成本排序。**版本 2.3 已修复 R1、R2（改为明确拒绝）、R3（演示曲目已删除）、R4、R5（退格/粘贴代理对与 Unicode 大小写折叠）、R6（设置搜索头部控件随 mask 隐藏并禁用点击）、R8 代码（`WM_DPICHANGED` 高/低字与建议矩形校验，真实双屏待实测），以及审计项 F-04/F-10/F-11/F-12/F-14/F-15/F-17/F-18/F-22 与 10F DPI API 运行时解析**；未修复项保留原文并在标题标注状态。

### R1（已修复）清空媒体库后 `metadata.dat` / `lyrics.dat` 未清理

- **位置**：`src\library.inc` 的 `clear_import_library`；`src\metadata.inc`、`src\lyrics.inc` 按 `g_tracks` 下标存取。
- **原现象**：清空媒体库只重置 `g_track_count`，没有清理 `metadata.dat`、`lyrics.dat` 中旧记录；重新导入后下标被复用，旧标题/歌词/封面挂到新曲目。
- **修复**：新增 `metadata_clear_imported` / `lyrics_clear_imported`，清空导入槽位记录并写回，同时释放封面缓存（`src\library.inc` 清空路径调用）。版本 2.3 起 `TRACK_COUNT=0`，清空时覆盖全部 256 个槽位。

### R2（已修复，改为明确拒绝）超过 260 字符的路径被静默截断

- **位置**：`src\playlists.inc` 的 `playlist_pick_cover`、`src\mediaplayer.asm` 的 `font_pick_custom`、`src\extras.inc` 的封面选择、`src\settings.inc` 的字体路径读写。
- **原现象**：选择较长路径的封面/字体时被截断且没有提示。
- **修复**：选择文件时检查长度，超过持久化上限（260 字符）明确提示并拒绝，不再静默截断。持久化字段宽度未变（`settings.dat` 148–667、`playlists.dat` 封面路径 520 字节、`metadata.dat` 520 字节）。

### R3（已解决）歌单与历史未严格限制导入曲目索引

- **原现象**：演示曲目索引 0–11 可能被写入历史或歌单，占用 64 条历史容量。
- **现状**：版本 2.3 已删除全部演示曲目（`TRACK_COUNT=0`），旧数据迁移时 `<12` 的索引被丢弃/置 0；`history_load_file` 仍只做上界过滤，歌单压缩/添加只检查 `< g_track_count`，但在 `TRACK_COUNT=0` 下不再存在演示曲目区间问题。手工编辑文件写入越界索引仍会被过滤。

### R4（已修复）批量移除逐条落盘并逐条重建视图

- **修复**：新增 `playlist_remove_track_raw` / `queue_remove_track_raw` 内部变体，批量循环只改内存，结束时统一保存一次并重建视图一次（`src\batch.inc`、`src\features.inc`）。

### R5（已修复）搜索框按 UTF-16 码元退格/限长

- **修复**：退格检测低位代理并一次删除两个码元；`search_paste` 与 `search_char` 均保证代理对成对，63 码元边界不写入孤立代理项；`wcs_contains_ci` 改用 `CompareStringOrdinal(..., TRUE)` 做 Unicode 序数不区分大小写匹配。仍存在的搜索增强项（文件名/格式匹配、多关键词、结果计数）属于功能扩展。

### R6（已修复）设置页搜索时头部“字号/密度”控件仍常显且可点

- **修复**：搜索过滤时 `draw_set_head_controls` 与 `settings_click` 使用同一 `g_set_search_head_mask`；不匹配的头部控件不绘制且点击热区被跳过（已用“循环”“字号”关键词实测）。

### R8（代码已修，待实测）`WM_DPICHANGED` 只取低字 DPI

- **修复**：解析 `wParam` 高/低字并分别校验（优先有效 X，其次有效 Y）；校验 `lParam` 建议矩形有效后再 `SetWindowPos`；`MP_DPI_OVERRIDE=144` 回归通过。真实 100%+150% 双屏跨屏仍未实测。

### R8（待实测）`WM_DPICHANGED` 只取低字 DPI，真实多屏未验证

- **位置**：`src\mediaplayer.asm` / `src\dpi.inc`。
- **现象**：`WM_DPICHANGED` 只使用 `wParam` 低字（`and eax, 0xFFFF`）作为新 DPI，未校验高字；`MP_DPI_OVERRIDE` 非零时跳过 DPI 更新与窗口矩形调整。历史测试仅覆盖 `MP_DPI_OVERRIDE=144` 的离线高 DPI，没有真实双屏验证。
- **影响**：混合 DPI 多显示器跨屏移动时，若高/低字不同，布局与鼠标命中可能按错误 DPI 缩放。
- **建议**：在 100%+150% 双屏环境实测；若高低字不一致，按正确 DPI 重新布局，并按 `lParam` RECT 设置窗口位置。

> 注：内部评审中的 R7（安装脚本硬编码 PowerShell 5.1）与 R9（构建脚本硬编码本机路径）已在本公开快照中处理：`tools\install.ps1`、`build_installer.ps1` 改用 PowerShell 7；`build.ps1`、`gen_imports.ps1`、`crash_lookup.ps1`、`lldb_run.ps1` 改为环境变量/PATH 探测。内部测试脚本未包含（见 `DEVELOPMENT.md`）。
>
> 2026-12-18 审计修复（F-04/F-15/F-10/F-11/F-12/F-14/F-17/F-18/F-22、10F）：`folder_import_recursive` 在曲目容量已满时立即停止目录树遍历；`library_load` 在 `ReadFile` 失败或 UTF-16 字节数为奇数时拒绝解析；文件夹选择器与 SMTC 的 COM 初始化失败时不再继续调用 Shell/Windows API，主 UI 线程统一 STA；SMTC 初始化失败逆序释放局部接口；BASS/BASS_FX 初始化失败回滚并释放模块；全部 `.dat` 加载器校验 `ReadFile` 返回值、版本对应长度与截断拒绝；`SetProcessDpiAwarenessContext`/`GetDpiForWindow`/`GetDpiForSystem` 改为运行时解析并带旧系统回退；新增 `tools\static_gate.py`。

## 2. 其他功能限制

### 播放与格式

- Opus 播放需要额外 `bassopus.dll`，未随包提供；WMA/APE/DSD 等取决于额外 BASS 插件。
- 仅支持本地文件；无网络流、在线音乐、云同步。
- 无输出设备选择、无 ReplayGain/响度归一化、无交叉淡入淡出、无睡眠定时。
- 播放速度仅 6 个固定档位（0.5x–2.0x）；无自定义速度输入。
- EQ 固定为三段 + 4 个内置预设 + 自定义三段；无更多频段/更多预设。
- 无视频/Media Foundation、无 CUE 分轨、无 M3U 导入导出、无内嵌歌词读取（ID3v2 USLT/SYLT、Vorbis LYRICS）。

### 资料库与界面

- 固定上限：无内置演示曲目，最多导入 256 首（`MAX_TRACKS=256`、`MAX_IMPORTS=256`）；最多 8 个用户歌单，每单 64 首；搜索历史 8 条；歌词按曲目保存（编辑框上限 2048 字符）。
- 曲目、歌单、队列、历史、元数据均用数组下标引用，无稳定 ID；删除/重排曲目仍可能带来引用漂移风险。
- 列表无虚拟滚动；无网格视图；无键盘方向键选歌/回车播放等完整键盘导航；无拖动排序、无右键列头交互、无迷你模式。
- 导入/封面解码在 UI 线程执行，大文件夹或大图可能短时阻塞；封面仍为全尺寸解码后缩放（有上限兜底）。
- 歌词不支持 LRC `[offset:]`、双语/逐字；无同名 `.lrc` 自动加载、无导入导出。
- 设置页搜索已过滤卡片与头部控件；无设置项单列重排/跳转。
- 批量操作缺少完成提示/撤销、Shift 连选、批量从媒体库移除。
- 桌面歌词默认未启用（`ENABLE_DESKTOP_LYRICS=0`）；不提供云母/亚克力效果。

### 数据与持久化

- 数据文件按固定槽位/固定大小保存（256 曲目等）；不保证任意损坏文件的恢复。
- 解析器（ID3v2/FLAC/MP4/OGG 封面）已做长度/边界校验，但尚未进行系统化 fuzz 测试。
- 清空媒体库已清理元数据/歌词（R1 已修复）；旧版数据迁移（v2.3）在加载时按索引规则迁移，但未对任意损坏/手工构造文件做完整容错。

### 构建、发布与运行

- 未做代码签名；Windows SmartScreen 可能提示未知发布者。
- 未做独立安全审计；仅建议在可信环境运行。
- 安装器/卸载脚本尚未在公开仓库内完成自动化实装回归（会写入用户注册表与开始菜单）。
- 无 CI、无自动化发布流水线；构建依赖 NASM/LLVM 版本兼容。
- 公开仓库不含 BASS DLL 与字体，首次运行需要用户自行放置依赖。

### 验证范围

- 版本 2.1 历史结果：13 组 248/248、压力 7 维度 117/117。
- 版本 2.2：14 组（预计约 301 项）**未完整重跑**；仅完成 OGG/MP4/设置过滤/批量补充/空库导入等定向验证。
- 版本 2.3：L0 构建通过；L1 隔离目录定向验证 62/62（空库启动、导入 1 首重启恢复、旧数据迁移、8 歌单、100 首批量操作）；完整套件（需先更新旧基线断言）与压力测试未重跑。
- 真实多显示器混合 DPI、托盘右键点击、SMTC 外部面板、IME 高 DPI 候选窗、安装/卸载实装等未自动覆盖。

## 3. 报告问题

欢迎在 GitHub Issues 中反馈问题，请尽量附上：

- Windows 版本、DPI/显示器配置、复现步骤；
- 相关音频文件类型与标签/封面特征（无需上传有版权音频本身）；
- 现象、期望结果与（如可获取）崩溃偏移/日志。
