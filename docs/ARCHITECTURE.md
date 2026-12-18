# 架构说明

> 适用于本仓库的源码快照（内部版本 2.3）。描述以 `src/` 源码为准；行号会随修改漂移。

## 1. 总览

- **语言/平台**：纯 NASM x64 汇编，Win32 GUI（Windows 10/11 x64），自绘界面。
- **可执行产物**：`dist\MediaPlayer.exe`，无 .NET / WinUI / C 运行库依赖；链接 Windows 系统 DLL（`gdi32`、`gdiplus`、`dwmapi`、`shlwapi`、`ole32`、`comdlg32`、`shell32`、`comctl32`、`advapi32`、`imm32`、`combase`、`user32`、`kernel32`）。
- **音频引擎**：BASS（`bass.dll`）及 BASSFLAC、BASS_AAC、BASS_FX 插件（均需用户自行获取，见 `THIRD_PARTY_NOTICES.md`）。
- **组织方式**：`src\mediaplayer.asm` 是唯一汇编主文件，末尾 `%include` 20 余个 `.inc` 模块；最终汇编为一个目标文件，模块间通过全局标签/全局变量直接调用。模块边界清晰，但全局状态耦合较强。
- **线程模型**：单线程 UI；音频由 BASS 内部线程处理；周期任务（进度刷新、歌词高亮、队列延迟写盘、SMTC tick、淡入淡出）由窗口计时器驱动。

## 2. 源码模块

| 模块 | 职责 |
|---|---|
| `mediaplayer.asm` | 入口 `Entry`、导入库声明、`WndProc`、窗口/菜单/键盘/鼠标/IME 处理、布局与大部分绘制、字体加载与切换、DPI 适配、计时器 |
| `extras.inc` | BASS 动态加载/初始化、流创建与变速包装（`BASS_STREAM_DECODE` + `BASS_FX_TempoCreate`，失败回退 `BASS_ATTRIB_FREQ`）、播放起点、命令行导入、对话框封装、原子写 `write_file_atomic` |
| `features.inc` | 视图切换与重建（`rebuild_view`）、标题栏菜单命令分发（`handle_menu_command`）、自定义顺序、队列、历史、侧栏/右侧面板绘制辅助 |
| `settings.inc` | `settings.dat` v9 读写与旧版本兼容（含上次曲目索引迁移）、窗口位置恢复、设置页两列卡片绘制/点击/搜索过滤、字号/密度/字体切换 |
| `cover.inc` | 封面提取（ID3v2 `PIC`/`APIC`、FLAC 多图、MP4 `coverart`、OGG Vorbis `METADATA_BLOCK_PICTURE`）、base64 解码、`SHCreateMemStream` + GDI+ 内存缩略图、HBITMAP 缓存 |
| `tags.inc` | ID3v1/ID3v2、OGG/FLAC 注释、MP4/M4A、APE、RIFF INFO 标签解析与格式识别 |
| `lyrics.inc` | `lyrics.dat` v3 读写与 v1/v2 迁移、LRC 解析（含一行多时间标签）、歌词准备/保存 |
| `metadata.inc` | `metadata.dat` v2 读写与 v1 迁移（标题/艺术家/专辑/自定义封面路径覆盖层） |
| `playlists.inc` | 用户歌单（最多 8 个，每单 64 首）、封面路径、`playlists.dat` v3 读写（兼容 v1/v2 与旧索引迁移）、添加/移除/移动/压缩/删除 |
| `library.inc` | `library.dat` 读写、导入收尾、清空媒体库、批量导入与重复跳过 |
| `folder.inc` | 文件夹选择器与递归导入（深度上限 32）、命令行文件夹解析 |
| `search.inc` | 搜索输入状态、IME 组合文本、视图过滤、`search_history.dat`、搜索历史菜单、设置页搜索分流 |
| `batch.inc` | 批量多选状态、勾选位（`MAX_TRACKS`=256）、全选/取消/收藏切换、歌单/队列批量移除（一次内存修改、一次保存）、批量工具栏绘制 |
| `historyfile.inc` | `history.dat` v2 读写（最多 64 条，兼容 v1 并迁移旧索引） |
| `dialogs.inc` | 音乐信息、歌词、歌单命名、自定义 EQ 对话框 |
| `effects.inc` | BASS_FX 加载、三段均衡器（`BASS_FX_BFX_PEAKEQ`）、预设/自定义增益 |
| `audiofade.inc` | 20 ms 淡入淡出计时器与播放/暂停音量过渡 |
| `smtc.inc` | Windows SMTC 桌面 interop 注册、元数据/状态同步、按钮回调 |
| `tray.inc` | 托盘图标、右键菜单、隐藏/恢复 |
| `dpi.inc` | Per-Monitor DPI Awareness V2、逻辑/物理坐标换算、GDI 映射模式 |
| `debug.inc` | 开发期状态导出：隐藏命令 `WM_COMMAND 0x1F00` 写出 `state.bin`（2560 字节，多组状态字段） |
| `desktollyrics.inc` | 桌面歌词窗口（默认 `ENABLE_DESKTOP_LYRICS=0`，暂未启用） |
| `data.inc` | 由 `tools\gen_data.py` 生成的 UTF-16 界面字符串与容量常量（`TRACK_COUNT=0`，无演示曲目/歌词/历史数据） |

## 3. 启动与消息流

`Entry` 的主要顺序：

1. `SetProcessDpiAwarenessContext(-4)` 设置 Per-Monitor DPI Awareness V2，`dpi_init`。
2. 取 exe 目录写入 `g_path_buf`；`ensure_single_instance` 按数据目录 FNV 哈希创建命名互斥体，同目录已有实例则直接退出。
3. 无内置演示曲目（`TRACK_COUNT=0`）：`g_track_count=0`，播放栏写入“未在播放”占位文本，初始化为空视图/空历史/当前曲目 0、进度 0。
4. 依次加载：`settings_load` → `load_fonts` → `theme_apply` → `gdiplus_init` → `register_class` / `create_main_window` → `settings_restore_window` / `media_hotkeys_init` → `tray_init` / `bass_init` → `load_library` / `metadata_load` / `lyrics_load` → `playlists_load` / `history_load_file` / `search_history_load` → `settings_restore_playback` / `parse_cmdline_import` / `smtc_init`。
5. `SetTimer(200 ms)` 周期计时器；进入 `GetMessageW` 消息循环。

`WndProc` 显式分发：窗口非客户区/命中测试、DPI 变化、绘制（`WM_PAINT` 双缓冲）、大小变化、鼠标/滚轮/键盘、文本与 IME、拖放（`WM_DROPFILES`）、菜单命令（`WM_COMMAND`）、计时器、全局热键/媒体键/托盘/SMTC 回调、`WM_CLOSE`/`WM_DESTROY`、`WM_QUERYENDSESSION`/`WM_ENDSESSION` 落盘。

默认开启“关闭到托盘”：此时 `WM_CLOSE` 只隐藏窗口；真正退出需关闭该选项或走托盘菜单“退出”。系统关机/注销时通过 `WM_ENDSESSION` 走正常销毁流程落盘。

## 4. 绘制与 UI

- 采用内存 DC 双缓冲：`BeginPaint` 后绘制到后台位图再 `BitBlt` 到窗口；逻辑坐标固定 96 DPI，绘制层按窗口 DPI 映射。
- 字号 4 档（90/100/110/120%）、列表密度 3 档（行高 42/36/48）；主题跟随系统/浅色/深色；字体模式：内置字体 / 系统默认（Microsoft YaHei UI）/ 自选字体文件。
- 局部重绘：音量拖动仅失效音量区；播放条/侧栏/标题栏/行带/右侧面板有局部绘制路径；圆角封面（42×42 播放条、18×18 歌单）缓存为 HBITMAP 后 `BitBlt`；GDI 画刷/画笔使用哈希缓存。
- 右侧面板三页：歌词、队列、信息；窗口宽度不足时自动收起。
- 自定义标题栏提供 文件 / 播放 / 视图 / 帮助 菜单，以及“速度”“EQ”快捷入口；工具栏含排序、多选、导入等入口。

## 5. 音频与音效

- 打开曲目：`BASS_StreamCreateFile(..., BASS_STREAM_DECODE)` 建解码流；若 `bass_fx.dll` 与 `BASS_FX_TempoCreate` 可用，则包装为音高保持变速流（`g_stream_tempo=1`），通过 `BASS_ATTRIB_TEMPO` 设速度；否则回退普通流 + `BASS_ATTRIB_FREQ`。失败时回滚 `g_playing`。
- 六档速度：0.5x / 0.75x / 1.0x / 1.25x / 1.5x / 2.0x。
- EQ：关闭 + 4 个内置三段（100 Hz / 1 kHz / 10 kHz）预设 + 自定义三段滑块（-12.0 ~ +12.0 dB，0.1 dB 步进），BASS_FX `BASS_FX_BFX_PEAKEQ`。
- 其他：播放/暂停、上一首/下一首、随机、停止、循环三态（全部循环/单曲循环/不循环）、A-B 循环、淡入淡出（20 ms 定时器）、静音、音量滑条、进度条点击/拖动、播放位置记忆、全局媒体键与 `WM_APPCOMMAND` 快进/快退。
- 播放位置计时器在导入曲目上读取 `BASS_ChannelGetPosition`，保证变速/拖动/暂停恢复后的显示一致。

## 6. 资料库、歌单、队列与搜索

- `library.dat`（UTF-16 文本列表）持久化导入路径；导入时读取标签，重复路径跳过；最多导入 256 首（`MAX_IMPORTS=256`、`MAX_TRACKS=256`，无内置演示曲目 `TRACK_COUNT=0`）。
- 视图（全部/最近添加/收藏/队列/历史/用户歌单）通过 `rebuild_view` 生成当前 `g_view_order`，再经 `filter_view_by_search` 与排序。所有视图只包含导入曲目（索引从 `TRACK_COUNT`=0 起）。
- 歌单最多 8 个、每单 64 首、名称 64 字符、封面路径 260 字符（`playlists.dat` v3 每条 908 字节，兼容 v1/v2 并迁移旧索引）；队列 v3 去重；历史最多 64 条（v2）；自定义顺序 v2；搜索历史最多 8 条。
- 搜索：标题/艺术家/专辑匹配，ASCII 大小写不敏感；输入法组合文本显示；退格支持成对删除 UTF-16 代理对；搜索历史菜单；设置页搜索按词表过滤卡片（只绘制并响应匹配卡片；头部字号/密度控件仍常显）。
- 批量多选：工具栏切换、勾选位 256、全选/取消、加入歌单（已有/新建）、加入队列、收藏/取消收藏、歌单/队列批量移除（一次保存）、A 键全选、Esc 退出。

## 7. 媒体标签与封面管线

- 标签：ID3v1；ID3v2.2 `PIC`/`TT2`/`TP1`/`TAL`；ID3v2.3/v2.4 `APIC`（扩展头、整体/帧级非同步、v2.4 数据长度指示符）；FLAC/OGG 注释；MP4/M4A；APE；RIFF INFO。ID3v2 声明长度上限 16 MiB。
- 封面：优先用户自定义封面；否则按 ID3v2 → FLAC → MP4 → OGG 查找内嵌图片（OGG 使用 `BASS_TAG_OGG` + 纯汇编 strict base64 + PICTURE 解析，两轮查找优先正面封面）。图片经 `SHCreateMemStream` 建只读流交给 GDI+ 解码，内存缩略图缓存；上限 16 MiB / 8192 边长 / 2400 万像素；OGG 解码缓冲用 `VirtualAlloc/VirtualFree` 隔离。`metadata.dat` 每曲 2080 字节覆盖层（标题/艺术家/专辑/封面路径各 520 字节），v2 共 256 条记录。
- 歌词：`lyrics.dat` v3（16 + 256×4096 字节）；读取 v2（44 条）时前移 12..43 → 0..31，读取 v1（8192 字节/条）时跳过前 12 条并截断到 4096；LRC 支持一行最多 6 个时间标签并展开排序。

## 8. 数据文件

| 文件 | 格式/说明 |
|---|---|
| `settings.dat` | v9，668 字节：主题/热键/步长/循环/窗口位置/播放状态/排序/托盘/字号密度/速度/EQ/列宽/淡入淡出/DPI/自定义 EQ/字体模式与路径（260 字符）；兼容 v1–v8 并迁移 `last_track`（≥12 减 12、<12 置 0） |
| `playlists.dat` | v3，魔数 `MPPL`，12 字节头 + 8×908 字节记录（名称 128 + 封面路径 520 + 曲目数 4 + 曲目 256，缓冲 7276 字节）；兼容 v1（388 字节）/v2（908 字节），旧索引 ≥12 减 12、<12 置无效并压缩，首次保存写 v3 |
| `queue.dat` | v3，魔数 `QUEU`；16 字节头 + 最多 256×4 字节索引，去重；兼容 v2 旧索引迁移；脏标记约 1 秒防抖落盘 |
| `history.dat` | v2，魔数 `HIST`；12 字节头 + 最多 64 条曲目索引；兼容 v1 旧索引迁移 |
| `custom_order.dat` | v2，魔数 `ORDR`；16 字节头 + 最多 256×4 字节索引；兼容 v1 旧索引迁移 |
| `library.dat` | UTF-16 文本，路径逐行（CRLF），最多 256 条导入路径（缓冲 16+256×1044 字节） |
| `lyrics.dat` | v3，魔数 `LYRC`，16 + 256×4096 = 1,048,592 字节；兼容 v1/v2 迁移 |
| `metadata.dat` | v2，魔数 `META`，16 + 256×2080 = 532,496 字节；兼容 v1（44 条）迁移 |
| `search_history.dat` | 魔数 `SCHR`/版本 1，8 条 ×128 字节 |
| `state.bin` | 调试导出，2560 字节（隐藏命令 `0x1F00` 触发） |

所有 `.dat` 写入统一走 `write_file_atomic`：写 `.tmp` → `FlushFileBuffers` → `MoveFileExW(REPLACE_EXISTING | WRITE_THROUGH)`，失败清理 `.tmp`。

## 9. 构建管线

`build.ps1`：
1. 查找 NASM 与 LLVM 工具目录（`LLVM_BIN` / `NASM` 环境变量优先，其次常见位置与 PATH）；
2. 若 `build\imports\kernel32.lib` 不存在，调用 `tools\gen_imports.ps1` 用 `llvm-readobj` + `llvm-dlltool` 生成系统 DLL 导入库；
3. `nasm -f win64 -g -F cv8` 汇编 `src\mediaplayer.asm`（生成 `build\mediaplayer.obj`/`.lst`）；
4. `llvm-rc` 编译 `res\app.rc`；
5. `lld-link /entry:Entry /subsystem:windows /machine:x64 /nodefaultlib ...` 链接 `dist\MediaPlayer.exe`，输出 PDB/MAP；
6. 可选复制 `assets\fonts\*.ttf` 与 `BASS_DIR` 中的 DLL 到 `dist\`。

## 10. 架构层已知债务

- 全局状态与直接 `call` 耦合；`mediaplayer.asm` 约 6200 行，栈帧/裸偏移依赖人工约定。
- 曲目、歌单、队列、历史、自定义顺序、元数据、歌词均以 `g_tracks` 数组下标引用，没有稳定曲目 ID；清空库、删除/重排曲目时容易出现引用漂移（清空库的元数据/歌词残留已在 2.3 清理，但稳定 ID 仍未实现）。
- 固定容量（256 曲目、8 歌单、8 搜索历史；歌词编辑框 2048 字符）；单线程导入/解码；封面全尺寸解码后缩放。
- 数据格式字段上限不一致（运行期路径缓冲 520 字符，部分持久化路径字段 260 字符；超限选择时已改为明确拒绝，见 R2）。
