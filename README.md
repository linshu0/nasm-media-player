# 汇编音乐播放器（NASM Media Player）

# 发现重大问题，曲库32上限修改出错，当导入音乐超过64时，第65首之后的音乐序号会错码，曲库拖到底后再往下拖会导致程序崩溃，详情见#1。

一个用 **纯 NASM x64 汇编** 实现的 Windows 原生界面本地音乐播放器（实验性 / WIP 项目）。适合技术学习与展示、个人本地曲库使用（最多 256 首导入曲目、8 个歌单）；**不建议作为大型曲库或每天听歌的主力播放器**（单线程界面、尚无稳定曲目 ID、部分系统集成未做实机验证）。详见[日常使用限制与已知问题](docs/DAILY_USAGE_LIMITATIONS.md)。

> **关于“纯汇编”**：播放器主体（约 2.2 万行 `.asm`/`.inc`）是 100% NASM x64 汇编，成品 exe 不含任何 Python/PowerShell 代码。仓库语言统计里出现的少量 Python / PowerShell 只是构建、打包、数据生成与测试用的辅助脚本，不参与程序运行，用户下载后也用不到。

> **AI 项目声明**：本项目全部代码由 AI 模型 **DeepSeekv4.1flash-1214** 在“**许愿式开发**”（wish-driven development，即由作者提出目标、约束与验收标准，AI 持续生成、调试与修正）方式下完成。详见 [AI_DISCLOSURE.md](AI_DISCLOSURE.md)。

> 当前公开快照基于内部 **版本 2.3**（删除内置演示曲目，导入容量 256 首、用户歌单 8 个，数据格式升级并带旧数据迁移）；状态为**实验性作品/技术展示**，不是成熟商业播放器。请先阅读[已知问题](docs/KNOWN_ISSUES.md)与[限制](#已知限制)。

## 2.3 版本变更速览（相比 2.2）

> 一句话：**容量放大 8 倍、删除演示曲目、旧数据自动迁移，并修复了"清空库串数据""空库导入文件夹卡死""Win10 图标空白"三个用户实测问题**。升级只需覆盖安装/解压，旧 `.dat` 会在首次启动时自动迁移，无需手动处理。严重程度说明：**严重**＝会显示错误数据或让界面不可用；**中等**＝特定场景出错或需手动规避；**轻微**＝观感/便利性问题，不影响主体使用。

### 一、新增功能

| 项目 | 影响范围 | 是否影响正常使用 | 严重程度 | 使用建议 |
|---|---|---|---|---|
| 导入容量 32→**256 首**、用户歌单 4→**8 个**、批量勾选位 64→256 | 全部用户 | 否（扩容） | 轻微 | 直接可用；歌单超过 8 个仍需等待后续版本 |
| 删除 12 首内置演示曲目，空库播放栏显示"未在播放" | 空库启动用户 | 否 | 轻微 | 空库不再出现假播放栏，导入文件后正常播放 |
| 7 类数据文件升级并**自动迁移旧数据**（`settings` v9 / `playlists` v3 / `metadata` v2 / `lyrics` v3 / `queue` v3 / `custom_order` v2 / `history` v2） | 从 2.2 升级的用户 | 否（自动完成） | 轻微 | 升级前无需操作；旧演示曲索引会被丢弃，旧歌词/信息前移到新索引 |

### 二、功能改进

| 项目 | 影响范围 | 是否影响正常使用 | 严重程度 | 使用建议 |
|---|---|---|---|---|
| 搜索改用 Unicode 序数不区分大小写，退格/粘贴按代理对成对处理 | 中文 / emoji 搜索用户 | 否 | 轻微 | 中文与 emoji 搜索、退格更准确 |
| 设置搜索时头部字号/密度控件随过滤隐藏并禁用点击 | 设置页搜索用户 | 否 | 轻微 | 搜索时只显示匹配项，不会出现"藏起来的按钮还能点" |
| Win10 图标字体缺失时回退 `Segoe MDL2 Assets`（含 E917→E121 码位映射） | Windows 10 用户 | 否（修复空白图标） | 轻微 | Win10 图标应正常显示，无需安装字体 |
| 较新的 DPI API 改为运行时解析并带旧系统回退 | Windows 10 早期版本 | 否（降低启动失败风险） | 轻微 | 更早的 Win10 版本也可能正常启动 |
| 批量/歌单命令 ID 重排避免冲突，歌单色表扩为 8 色 | 批量操作与歌单用户 | 否 | 轻微 | 无 |

### 三、已修复 Bug

| 问题 | 影响范围 | 是否影响正常使用 | 严重程度 | 使用建议 |
|---|---|---|---|---|
| 清空媒体库后旧歌词/信息/封面串到新歌（R1） | 编辑过元数据/歌词/封面并清空库的用户 | **是**（会显示错误数据） | **严重** | 升级后清空库同步清理，不再串数据 |
| 空库点"导入文件夹"卡死、鼠标转圈（F-15 COM apartment 冲突） | 空库用文件夹导入的用户 | **是**（界面假死） | **严重** | 升级后不再卡死；仍为单线程，超大目录导入可能短时无响应 |
| 很长的路径被静默截断、选了没生效（R2） | 选封面/字体且路径 >260 字符的用户 | 否（特定场景） | 中等 | 现改为明确提示并拒绝；请把文件放到较短路径 |
| Win10 界面图标全部空白（F-03） | Win10 无 `Segoe Fluent Icons` 的用户 | 否（仅显示） | 中等 | 升级后自动回退 MDL2，图标正常 |
| 演示曲目占用历史/歌单位置（R3） | 空库用户 | 否 | 轻微 | 演示曲目已删除，不再产生假历史 |
| 批量移除逐条写盘、逐条重建视图卡顿（R4） | 批量移除多首的用户 | 否（性能） | 轻微 | 改为一次保存、一次重建 |
| 搜索代理对退格/大小写折叠错误（R5 / F-10 / F-11） | 中文 / emoji 搜索用户 | 否 | 轻微 | 搜索与退格更准确 |
| 设置搜索时头部控件仍可点（R6） | 设置页搜索用户 | 否 | 轻微 | 已随过滤隐藏并禁用点击 |
| `WM_DPICHANGED` 只取低字 DPI（R8） | 混合 DPI 多屏用户 | 否（代码已修，实机待验） | 轻微 | 代码已修，真实双屏仍建议观察反馈 |
| 原子写路径失败仍覆盖、GDI 缓存槽位错误、目录导入满不停止、BASS 初始化失败不回滚、`.dat` 加载缺校验（F-01/F-02/F-04/F-17/F-18/F-22） | 特定异常场景 | 否 | 中等→轻微 | 升级后稳定性更好，详见 [KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md) |

### 四、尚未修复的问题

| 问题 | 影响范围 | 是否影响正常使用 | 严重程度 | 使用建议 |
|---|---|---|---|---|
| 无稳定曲目 ID（歌单/队列/历史按数组下标引用） | 删除或重排曲目后的歌单/队列/历史 | 特定场景（引用漂移） | 中等 | 尽量避免频繁删除/重排；重要曲库先备份 |
| 持久化写入失败的上层反馈不完整 | 磁盘满、只读目录等写入失败场景 | 否（特定场景） | 轻微 | 重要修改后建议重启确认是否保存 |
| 解析器无系统 fuzz 覆盖 | 畸形标签的音频文件 | 否 | 轻微 | 只导入可信来源的音频 |
| 真实混合 DPI 双屏、Win10 早期版本实机未验证 | 多屏用户、旧 Win10 用户 | 否（未验证） | 中等 | 遇到问题请到 Issue 反馈配置与复现步骤 |
| 安装器未做实际安装/卸载回归 | 使用安装器的用户 | 否（未验证） | 中等 | 建议先在测试环境验证；或直接用便携版 |
| 无代码签名，触发 SmartScreen | 所有下载用户 | 否（安装时提示） | 轻微 | 选"更多信息 → 仍要运行" |
| Opus 需额外 `bassopus.dll`，当前未随包提供 | Opus 格式用户 | 否（该格式不能播放） | 轻微 | 转码为 MP3/FLAC，或自行获取插件 |
| UI 单线程，大文件夹导入/大封面解码短时卡顿 | 一次导入大量文件 | 否（短时） | 轻微 | 分批导入更顺畅 |
| 批量操作无结果提示/撤销；长路径字段仍 260 字符；键盘导航不完整；设置搜索未单列重排 | 特定使用习惯 | 否 | 轻微 | 详见 [日常使用限制](docs/DAILY_USAGE_LIMITATIONS.md) |

> 完整开发者视角的逐条定位见 [KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md)，验证口径见 [DEVELOPMENT.md](docs/DEVELOPMENT.md)，后续计划见 [ROADMAP.md](docs/ROADMAP.md)；本速览也可单独分享：[WHAT_IS_NEW_2.3.md](docs/WHAT_IS_NEW_2.3.md)。

---

## 核心优势

本项目的取舍很明确：**用尽可能少的体积与资源开销，换来一个功能完整、可长时间稳定运行的本地播放器**。以下为隔离环境实测（性能数据为版本 2.1 基线；体积为版本 2.3 构建实测值，随系统与曲目变化）。

| 维度 | 表现 | 说明 |
|---|---|---|
| **极致体积** | 单 exe **158208 字节（约 154.5 KB）** | 不含 .NET / WinUI / C/C++ 运行库；便携包解压即用，无需安装框架 |
| **极低内存** | 私有内存约 **6.7 MiB** | 干净环境实测；日常长期使用（缓存累积后）可能略高一些，远低于同功能 Electron/WPF 类应用 |
| **极低 CPU** | 播放约 **0.5%–1% 单核**，暂停约 **0%** | 事件驱动、局部重绘，无后台轮询 |
| **启动迅速** | 窗口出现约 **25–36 ms** | 无大型运行时初始化开销 |
| **句柄稳定** | GDI/USER 句柄在高频交互后**无增长** | 位图缓存 + 局部重绘，长时间运行不泄漏 |
| **高并发稳定** | 开发期曾同时运行约 **62 个实例**未崩溃/卡顿 | 早期并行回归期间由测试脚本启动的偶发峰值；另有受控 6 实例并发压测（属 117/117 压力套件）|
| **可靠持久化** | 全部 `.dat` 走 `write_file_atomic` | 临时文件 + `FlushFileBuffers` + `MoveFileExW` 原子替换，断电/中断不产生半截文件；`settings.dat` v9 / `playlists.dat` v3 / `lyrics.dat` v3 / `metadata.dat` v2 / `queue.dat` v3 / `history.dat` v2 / `custom_order.dat` v2 带版本兼容与旧索引迁移 |
| **健壮解析** | 多层边界校验 | ID3v2 声明长度 16 MiB 上限、封面 16 MiB / 8192 边长 / 2400 万像素限制、队列/歌单加载校验记录数与文件容量、按数据目录单实例避免并发写坏文件 |
| **技术稀缺性** | 主体为**纯 NASM x64 汇编** | 从 Win32 窗口、自绘 UI 到音频/标签/持久化全部手写，无高级语言运行时，同类完整实现非常少见 |

> 量化数据来自版本 2.1 的历史全量测试与压力测试（248/248、117/117，含 25 轮混合操作与连续重启）；版本 2.2 / 2.3 的验证状态见下方“验证状态（如实说明）”。
>
> 关于“62 个实例”：这是 2026-12-15 早期并行回归时，由测试脚本（异常路径未及时清理进程）造成的偶发峰值，用户当时观察到约 62 个 `MediaPlayer.exe` 同时运行，未出现崩溃或卡顿。它反映的是低资源占用下的并发稳定性，并非程序主动多开；此后脚本改用 `try/finally` 清理、实例目录唯一命名。2026-12-17 起同一数据目录只允许单实例，不同数据目录仍可并行；受控的 6 实例并发压测已纳入压力套件并通过。

## 功能特性

- **自绘桌面界面**：无边框自定义标题栏、跟随系统/浅色/深色主题、界面字体切换、字号 90%–120%、列表密度三档、96/144 DPI 适配、右侧歌词/队列/信息面板。
- **本地播放能力**：BASS 音频引擎；BASS_FX 音高保持变速（0.5x–2.0x，失败回退 `BASS_ATTRIB_FREQ`）；三段均衡器（4 个内置预设 + 自定义）；A-B 循环、淡入淡出、循环三态、静音/音量滑条、进度条点击与拖动。
- **标签与封面**：ID3v1 / ID3v2.2–2.4（含扩展头、非同步、v2.4 数据长度指示符）、FLAC/OGG 注释、MP4/M4A、APE、RIFF INFO；自定义封面；内嵌封面支持 ID3v2 `PIC`/`APIC`、FLAC 多图 `PICTURE`、MP4 `coverart`、OGG Vorbis `METADATA_BLOCK_PICTURE`（base64 解码 + 正面封面优先）。
- **资料库与交互**：侧栏（全部音乐/最近添加/收藏/播放队列/历史/用户歌单）；搜索与搜索历史；中文 IME 组合文本；歌单（新建/重命名/删除/封面/曲目移动，最多 8 个、每单 64 首）；队列去重与持久化；批量多选（全选/取消、加入歌单/队列、收藏切换、歌单/队列批量移除、Esc 退出、A 键全选，勾选位随曲目上限扩为 256）；空库导入引导（无内置演示曲目，空库播放栏显示“未在播放”）；设置页搜索过滤；导入曲目最多 256 首。
- **系统集成**：系统托盘、全局媒体键与 `WM_APPCOMMAND`、SMTC 系统媒体会话、命令行/拖放导入、按数据目录单实例。

## 截图

**主界面 · 全部音乐（媒体库列表、播放栏与右侧歌词面板）**

![主界面 - 全部音乐](docs/screenshots/main-library.png)

**设置页 · 外观 / 播放 / 媒体库 / 高级 / 关于 / 快捷键**

![设置页](docs/screenshots/settings.png)

> 截图来自内部版本 2.2 的实际运行界面（版本 2.3 界面与之一致，仅空库占位文本改为“未在播放”）；界面字体为 HarmonyOS Sans SC（未随仓库分发），不放字体时程序回退到系统字体。曲目与歌单均为本机测试素材，仅作界面演示。

---

## 下载版本

三种可直接运行的包都在 [v2.3 Releases 页面](https://github.com/linshu0/nasm-media-player/releases/tag/v2.3) 提供下载，均含主程序与 BASS 解码器（MP3 / WAV / OGG / FLAC / M4A-AAC），无需另行安装：

- **`MediaPlayer-2.3-lite.zip` · 精简版（约 521 KB）**：不含界面字体，使用系统字体，功能完全一致。**推荐**只想听歌、看重小体积的用户。
- **`MediaPlayer-2.3-portable.zip` · 完整版（约 17 MB）**：内含 HarmonyOS Sans SC 三个字重的字体，界面观感与截图一致。
- **`MediaPlayer-2.3-Setup.exe` · 安装器**：完整版的一键安装（自带字体）。

> 字体只影响界面外观，不影响播放、标签、封面等功能。Opus 需额外插件，当前包均不含。

---

## 环境要求

- **系统**：Windows 10/11 x64（应用为 Win32 x64 GUI 程序）。
- **构建工具**：
  - NASM 3.02（`nasm.exe`）；
  - LLVM 23.1.7（`lld-link.exe`、`llvm-rc.exe`、`llvm-dlltool.exe`、`llvm-readobj.exe`）；
  - PowerShell 7（`pwsh.exe`，7.6 及以上；**不使用 Windows PowerShell 5.1**）；
  - Python 3（仅在重新生成 `src\data.inc` 时需要，运行 `tools\gen_data.py`）。
- **运行时依赖（不随本仓库分发）**：
  - **BASS 音频库及插件**：`bass.dll`、`bassflac.dll`、`bass_aac.dll`、`bass_fx.dll`。请从 Un4seen Developments 及其插件作者处获取并遵守其许可（商用需单独授权）；
  - **字体（可选）**：默认界面字体为 HarmonyOS Sans SC（`Regular` / `Medium` / `Bold` 三个 TTF），本仓库不包含字体文件；不放字体时程序回退到系统字体；
  - 其余依赖为 Windows 自带系统 DLL（`gdiplus.dll`、`dwmapi.dll`、`shlwapi.dll` 等）。

详见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。

---

## 构建

在仓库根目录（`build.ps1` 所在目录）执行：

```pwsh
pwsh -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
```

脚本会按顺序：生成系统 DLL 导入库（`build\imports\`，已存在则跳过）→ NASM 汇编 `src\mediaplayer.asm` → `llvm-rc` 编译 `res\app.rc` → `lld-link` 链接 `dist\MediaPlayer.exe`，并输出 `build\MediaPlayer.pdb`、`.map`、`mediaplayer.lst`。

如果工具不在常见位置或 PATH 中，可用环境变量指定：

```pwsh
$env:LLVM_BIN = 'C:\LLVM\bin'          # 包含 lld-link.exe / llvm-rc.exe / llvm-dlltool.exe / llvm-readobj.exe
$env:NASM     = 'C:\NASM\nasm.exe'
$env:BASS_DIR = 'C:\BASS\x64'          # 可选：构建时把 bass*.dll 复制到 dist\
pwsh -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
```

- 可选的界面字体放到 `assets\fonts\*.ttf`，构建时会复制到 `dist\assets\fonts\`；不提供也能启动（回退系统字体）。
- 重新生成界面字符串/种子数据（`src\data.inc`）：

```pwsh
python tools\gen_data.py
# 或（需要 PATH 中有 python，或设置 $env:PYTHON）
pwsh -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -GenerateData
```

> `tools\gen_imports.ps1` 从 `%SystemRoot%\System32` 的系统 DLL 导出表生成 x64 导入库，需要 LLVM 的 `llvm-readobj` 与 `llvm-dlltool`。

---

## 运行

1. 把获取到的 `bass.dll`、`bassflac.dll`、`bass_aac.dll`、`bass_fx.dll` 放到 `dist\`（或构建时设置 `BASS_DIR`）；
2. 可选：把字体 TTF 放到 `dist\assets\fonts\`；
3. 双击 `dist\MediaPlayer.exe`，或通过命令行传入文件/文件夹：

```pwsh
.\dist\MediaPlayer.exe "C:\Music\demo.wav"
.\dist\MediaPlayer.exe "C:\Music"                  # 递归导入文件夹
.\dist\MediaPlayer.exe "a.mp3" "b.flac"            # 多文件导入
```

首次运行会在 `dist\` 生成 `settings.dat`、`library.dat`、`queue.dat`、`history.dat` 等用户数据文件。

### 数据文件与旧版本迁移（v2.3）

版本 2.3 删除了内置的 12 首演示曲目，导入曲目索引从 0 开始（旧版本导入曲目位于索引 12..43）。旧数据文件会在加载时自动迁移：旧索引 ≥12 减 12、<12 丢弃（歌单中置无效并压缩，设置中的“上次曲目”置 0 且进度清零）。

| 文件 | 当前版本 | 大小/容量 | 旧版兼容 |
|---|---|---|---|
| `settings.dat` | v9 | 668 字节 | 兼容 v1–v8；迁移 `last_track` |
| `playlists.dat` | v3 | 12 字节头 + 8×908 记录（缓冲 7276 字节） | 兼容 v1（388 字节）/v2（908 字节）；迁移旧索引，首次保存写 v3 |
| `metadata.dat` | v2 | 16 + 256×2080 = 532,496 字节 | 兼容 v1（44 条记录），记录 12..43 前移到 0..31 |
| `lyrics.dat` | v3 | 16 + 256×4096 = 1,048,592 字节 | 兼容 v1（8192 字节/条）/v2（44 条）；前移/跳过前 12 条并截断 |
| `queue.dat` | v3 | 16 字节头 + 索引数组 | 兼容 v2，迁移旧索引 |
| `custom_order.dat` | v2 | 16 字节头 + 索引数组 | 兼容 v1，迁移旧索引 |
| `history.dat` | v2 | 12 字节头 + 最多 64 条索引 | 兼容 v1，迁移旧索引 |
| `library.dat` | 无版本号 | UTF-16 BOM + CRLF 路径文本 | 直接沿用 |

---

## 目录结构

```text
.
├─ build.ps1                 一键构建（NASM + LLVM）
├─ src\                      全部 NASM 源码（mediaplayer.asm + 20 余个 .inc）
├─ res\                      资源脚本与图标
├─ assets\app.ico            应用图标源文件（字体不随仓库分发）
├─ tools\
│  ├─ gen_data.py, seed.json 生成 src\data.inc
│  ├─ gen_imports.ps1        生成 build\imports\*.lib
│  ├─ ui_probe.py            UI 自动化/状态探针
│  ├─ static_gate.py         只读静态门禁（ReadFile/WriteFile 返回值、路径调用检查）
│  ├─ install.ps1, uninstall.ps1, build_installer.ps1  用户级安装/卸载/单文件安装器脚本（PowerShell 7）
│  ├─ crash_lookup.ps1, lldb_run.ps1   WER 崩溃偏移反查与 LLDB 调试辅助
│  └─ fixtures\              无版权合成 OGG/M4A 测试夹具
├─ docs\
│  ├─ WHAT_IS_NEW_2.3.md     v2.3 相比 v2.2 的完整变更速览（可单独分享）
│  ├─ ARCHITECTURE.md        架构、模块、数据格式
│  ├─ DEVELOPMENT.md         开发、构建、调试与测试说明
│  ├─ KNOWN_ISSUES.md        已知问题、代码评审发现与限制
│  └─ ROADMAP.md             后续计划
├─ AI_DISCLOSURE.md          AI 项目声明
├─ THIRD_PARTY_NOTICES.md    第三方依赖与许可说明
└─ LICENSE                   MIT
```

> 本仓库**不包含**：BASS DLL、字体、`dist\` 构建产物、用户 `.dat` 数据、`backup\` 快照、内部自动化测试脚本（其依赖私有音频库与本地状态导出）以及内部工作文档。测试与验证口径见 [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md)。

---

## 验证状态（如实说明）

- **版本 2.1 历史全量结果**：13 组自动化回归 **248/248** 通过；7 维度压力测试 **117/117** 通过（墙钟约 16.1 秒）。这些是内部套件结果，测试套件与原始 `summary.json` 不随公开仓库发布。
- **版本 2.2 状态**：套件已扩展到 14 组、预计约 301 项断言，但**未在版本 2.2 上完整重跑**；该轮只做了定向验证：OGG 多场景封面、真实 M4A PNG/JPEG/无封面、FLAC/ID3v2.4 回归、设置搜索过滤、批量多选补充、空库导入按钮等。
- **版本 2.3 当前状态**：L0 构建通过；L1 隔离目录定向验证通过：数据迁移 **62/62** 项（空库启动/关闭、导入 1 首并重启恢复、旧格式 `.dat` 迁移、8 个歌单保存/加载与第 9 个拒绝、勾选 100 首批量加入歌单/队列与 `queue.dat` v3）；审计收尾 **22/22** 项（Unicode 搜索、代理对边界、设置搜索头部控件、DPI 覆盖 144、缺失 `bass_fx.dll`/`bass.dll` 回退、截断 `.dat` 拒绝）。**完整 14 组套件（含旧基线断言，需先按 v2.3 更新）与 117 项压力测试尚未重跑**。
- 完整验证记录与未覆盖路径见 [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md)。

## 已知限制

- 仅 Windows 10/11 x64；无跨平台计划。
- 固定容量：无内置演示曲目，最多导入 **256 首**、最多 **8 个用户歌单**（每单 64 首）、搜索历史 8 条；歌词记录按曲目保存（编辑框上限 2048 字符）。
- 无视频、流媒体、在线音乐、云同步、M3U/CUE 播放列表、输出设备切换、睡眠定时、自定义速度输入。
- Opus 播放需要额外 `bassopus.dll`，当前未随包提供；WMA/APE/DSD 等同样取决于 BASS 插件。
- UI 单线程：大文件夹导入或大封面解码可能短时阻塞；封面目前为全尺寸解码后缩放（有 16 MiB / 8192 边长 / 2400 万像素上限）。
- `tools\fixtures\` 中的 OGG/M4A 样本为合成测试音频；真实曲库与测试音频未包含在仓库中。
- **未做代码签名**；可执行文件未经过独立安全审计，请自行评估风险。

**重要已知缺陷（下一轮优先修复）**：曲目/歌单/队列/历史仍以 `g_tracks` 数组下标引用，没有稳定曲目 ID；批量操作缺少结果提示与撤销；持久化写入失败的上层反馈不完整；解析器尚无系统 fuzz；真实混合 DPI 双屏与 Windows 10 旧版本实机装载尚未验证；设置搜索保留双列位置、未做单列重排；Opus 需 `bassopus.dll`。此前评审的 R1（清空媒体库残留元数据/歌词）、R2（长路径静默截断，现改为明确拒绝）、R3（演示曲目占用历史/歌单，演示曲目已删除）、R4（批量移除逐条写盘，现为一次保存）、R5（代理对退格/粘贴与 Unicode 大小写折叠）、R6（设置搜索头部控件随过滤隐藏并禁用点击）、R8（`WM_DPICHANGED` 高/低字与建议矩形校验）以及审计项 F-04/F-15/F-10/F-11/F-12/F-14/F-17/F-18/F-22 已在版本 2.3 修复；较新的 DPI API 已改为运行时解析并带旧系统回退。开发者视角的逐条定位见 [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md)；面向使用者的完整影响、规避方法与是否适合日常使用的判断见 **[docs/DAILY_USAGE_LIMITATIONS.md](docs/DAILY_USAGE_LIMITATIONS.md)**。

---

## 后续开发计划

项目的长期目标是把上面的限制逐项消除，从“技术展示”推进到“日常可用”。按优先级分三步：

1. **数据正确性（P0）**：R1–R6、R8（代码）与演示曲目占用历史/歌单等问题已在版本 2.3 修复；下一步是引入稳定曲目 ID，彻底消除按数组下标引用带来的漂移风险，并补充持久化失败反馈与清空库后重导入的自动化回归。
2. **容量与体验（P1）**：版本 2.3 已把导入曲目上限提到 256、用户歌单提到 8；仍待补齐键盘导航、搜索增强（文件名/格式、多关键词）、导入/播放结果反馈与长路径持久化字段扩容（当前超限会明确拒绝）。
3. **发布工程化（P2）**：统一 PowerShell 7 脚本、构建去硬编码、安装器安装/卸载回归，并在完成后按 v2.3 更新断言重跑完整回归与压力测试。

更细的任务拆解与验收标准见 [docs/ROADMAP.md](docs/ROADMAP.md) 与 [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md)。当前版本尚未完成这些改动。

---

## English Summary

**NASM Media Player** is an experimental, AI-generated local music player for Windows 10/11 x64 written in pure NASM x64 assembly (no .NET, WinUI, or C/C++ runtime). It features a custom-drawn Win32 UI, BASS audio playback, pitch-preserving speed control, a 3-band EQ, lyrics, playlists, queues, search, batch selection, cover extraction (ID3v2 / FLAC / MP4 / OGG Vorbis), system tray, global media keys, SMTC integration, and atomic persistence.

- **Key advantages**: a single 158208-byte (~154.5 KB) executable with no framework runtime; ~6.7 MiB private memory, ~0.5–1% CPU while playing and ~0% when paused, ~25–36 ms window creation, flat GDI/USER handle counts, atomic persistence, and defensive parser limits — measured in isolated tests.
- **AI disclosure**: all code was produced by the AI model **DeepSeekv4.1flash-1214** through "wish-driven development" (the author states requirements, constraints, and acceptance criteria; the AI generates, debugs, and documents). See [AI_DISCLOSURE.md](AI_DISCLOSURE.md).
- **Status**: source-only snapshot of internal version 2.3 (no built-in demo tracks, up to 256 imported tracks, up to 8 user playlists, v2.3 data-format migration, audit hardening); experimental / work in progress. Historical version 2.1 passed 248/248 regression checks and 117/117 stress checks; version 2.2 was partially verified, and version 2.3 has L0 build plus 62/62 data-migration and 22/22 audit-focused L1 checks (full suite not rerun yet). See [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md).
- **Not included**: BASS/BASS_FX DLLs, third-party fonts, build outputs, user data, and internal test harness. Obtain BASS binaries from Un4seen Developments and comply with their licenses.
- **Build**: `pwsh -NoProfile -ExecutionPolicy Bypass -File .\build.ps1` with NASM 3.02, LLVM 23.1.7 (`lld-link`, `llvm-rc`, `llvm-dlltool`, `llvm-readobj`), and PowerShell 7. See [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

## 许可

项目代码采用 **MIT License**（见 [LICENSE](LICENSE)）。BASS/BASS_FX、字体等第三方组件不在本仓库中，使用与分发须遵守各自许可，见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
