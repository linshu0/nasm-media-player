# 开发、构建与测试说明


## 2.3 版本变更速览（相比 2.2）

> 想在第一时间了解 2.3 改了什么？要点如下；完整表格（含影响范围、是否影响正常使用、严重程度、使用建议）见 **[README 顶部"2.3 版本变更速览"](../README.md#23-版本变更速览相比-22)** 或独立的 [WHAT_IS_NEW_2.3.md](WHAT_IS_NEW_2.3.md)。

- **新增功能**：导入容量 32→**256 首**、歌单 4→**8 个**、批量勾选 64→256；删除内置演示曲目；7 类数据文件升级并**自动迁移旧数据**。
- **功能改进**：搜索支持 Unicode 不区分大小写 + 代理对处理；设置搜索隐藏头部控件；Win10 图标字体回退；DPI API 运行时解析带旧系统回退。
- **已修复 Bug**：**【严重】** 清空库后歌词/信息串歌、空库导入文件夹卡死；**【中等】** 长路径静默截断、Win10 图标空白；**【轻微】** 演示曲占历史、批量写放大、搜索代理对、设置搜索控件、DPI 高低字，以及原子写/GDI 缓存/BASS 回滚/`.dat` 校验等稳定性修复。
- **尚未修复**：无稳定曲目 ID（**中等**，删除/重排后引用漂移，建议备份）；混合 DPI 双屏与 Win10 早期版本实机、安装器安装/卸载未实测（**中等**，建议测试环境验证）；持久化失败反馈、解析器 fuzz、Opus 插件、单线程导入卡顿、无代码签名等（**轻微**）。

---
## 1. 环境要求

| 组件 | 用途 | 备注 |
|---|---|---|
| Windows 10/11 x64 | 运行与构建 | 应用为 Win32 x64 |
| NASM 3.02 | 汇编 `src\mediaplayer.asm` | 需支持 `-f win64` |
| LLVM 23.1.7 | `lld-link.exe`、`llvm-rc.exe`、`llvm-dlltool.exe`、`llvm-readobj.exe` | 较新版本通常兼容，但脚本按 23.1.7 验证 |
| PowerShell 7（`pwsh`） | 运行 `build.ps1`、`tools\*.ps1`、安装/卸载脚本 | **不要使用 Windows PowerShell 5.1**；脚本按 PowerShell 7 编写 |
| Python 3 | 仅运行 `tools\gen_data.py` 时需要 | 生成 `src\data.inc` |
| BASS / BASSFLAC / BASS_AAC / BASS_FX | 运行时音频引擎与插件 | 不随仓库分发，见 `THIRD_PARTY_NOTICES.md` |
| 字体（可选） | 默认界面字体 | 不随仓库分发；缺失时回退系统字体 |

> 工具不在常见位置时：设置 `LLVM_BIN`（LLVM `bin` 目录）、`NASM`（`nasm.exe` 路径）、`PYTHON`（Python 可执行文件）、`BASS_DIR`（含 `bass*.dll` 的目录）。构建脚本会优先读取这些环境变量。

## 2. 构建

```pwsh
pwsh -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
```

首次构建会调用 `tools\gen_imports.ps1` 从 `%SystemRoot%\System32` 的系统 DLL 生成导入库（`build\imports\*.lib`、`*.def`）；之后复用。

常用环境变量示例：

```pwsh
$env:LLVM_BIN = 'C:\LLVM\bin'
$env:NASM = 'C:\NASM\nasm.exe'
$env:BASS_DIR = 'C:\BASS\x64'
pwsh -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
```

可选步骤：

- 字体：把 TTF 放进 `assets\fonts\`（构建时复制到 `dist\assets\fonts\`），或直接放进 `dist\assets\fonts\`。
- 重新生成 `src\data.inc`：`python tools\gen_data.py`，或 `pwsh -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -GenerateData`（需要 `PYTHON` 或 PATH 中有 `python`）。
- 音频依赖：把 `bass.dll`、`bassflac.dll`、`bass_aac.dll`、`bass_fx.dll` 放到 `dist\`（或构建时设置 `BASS_DIR`）。

## 3. 运行

```pwsh
.\dist\MediaPlayer.exe
.\dist\MediaPlayer.exe "C:\Music\demo.wav"
.\dist\MediaPlayer.exe "C:\Music"
.\dist\MediaPlayer.exe "a.mp3" "b.flac"
```

首次运行会在 `dist\` 生成数据文件；删除对应 `.dat` 可重置某项数据（不要在未备份时清理用户数据）。

## 4. 源码开发约定

- 纯 NASM x64，调用 Win32 API 前保持 0x28 字节 shadow space 与 16 字节栈对齐；保护被调用者保存寄存器。
- 路径缓冲统一 1040 字节（520 字符），使用 `path_copy`/`path_append` 做有界拼接。
- 新增 API：同步更新 `tools\gen_imports.ps1` 的 DLL 列表与 `build.ps1` 的 `$libs`，再重新生成导入库。
- 新增设置字段：提升 `settings.dat` 版本并在 `settings_load` 中保留旧版兼容。
- 文件写入统一用 `write_file_atomic`；队列写盘使用脏标记延迟合并。
- 界面字符串/常量优先放到 `tools\gen_data.py` / `tools\seed.json` 并重新生成 `src\data.inc`（`TRACK_COUNT=0`，`seed.json` 中的曲目/歌单不再参与输出）。
- 临时诊断：可通过 `debug.inc` 的隐藏命令 `WM_COMMAND 0x1F00` 导出状态；修复后务必移除临时字段和调试代码。
- 修改数据文件格式时必须提升版本号并在加载端保留旧版本迁移；旧版 12 首演示曲目偏移按“≥12 减 12、<12 丢弃/置 0”处理。

## 5. 调试与排查

构建会输出 `build\MediaPlayer.pdb`、`build\MediaPlayer.map`、`build\mediaplayer.lst`，可用于符号/地址对照。

**LLVM 工具示例**：

```pwsh
$llvm = if ($env:LLVM_BIN) { $env:LLVM_BIN } else { 'C:\LLVM\bin' }
$exe = '.\dist\MediaPlayer.exe'
& "$llvm\llvm-readobj.exe" --file-headers --sections --coff-imports $exe
& "$llvm\llvm-objdump.exe" -p $exe | Select-Object -First 40
& "$llvm\llvm-pdbutil.exe" dump -summary .\build\MediaPlayer.pdb
```

**反汇编**：

- `nasm` 发行版自带 `ndisasm.exe -b 64 file.bin`；
- 或 `llvm-objdump -d .\dist\MediaPlayer.exe`（选项以 `--help` 为准）。

**崩溃排查**：

- `pwsh -NoProfile -File .\tools\crash_lookup.ps1`：读取最近一天 Application 日志中的 `MediaPlayer.exe` 崩溃偏移，生成 NASM 列表并显示附近指令（需要 NASM；`text` 段 RVA 按 0x1000 处理）。
- 需要交互调试时用 WinDbg（Attach / 打开 dump，`!analyze -v`、`lm`、`kn`、`.reload`）或 `pwsh -NoProfile -File .\tools\lldb_run.ps1`（需要 `LLDB` 或 `LLVM_BIN`）。
- 需要局部性能分析时可用 Intel VTune Profiler（CLI/GUI），采集结果不要提交到仓库。

**UI 探针**：`tools\ui_probe.py` 可启动/驱动窗口、发送命令/按键/鼠标、截图并读取 `state.bin`。示例动作：`wait`、`click`、`dclick`、`drag`、`wheel`、`type`、`key`、`vk`、`paste`、`ctrlv`、`focus`、`state`、`shot`、`screen`、`escape`、`list`、`listdlg`、`cmd`、`rawmsg`、`dialog`、`setdlg`、`getdlg`、`tbm`、`resize`、`import`、`filedlg`、`drop`、`menu`、`appcommand`、`hotkey`、`close`。详见脚本头部说明。

## 6. 测试与验证状态（如实说明）

内部开发使用过一套基于隔离实例的自动化测试套件（Python 标准库 + `ctypes`，每用例独立目录、硬链接程序与资源、不写 `dist`、通过 `state.bin` 断言），以及一套 7 维度压力测试脚本。**这些内部测试脚本及其依赖测试音频/状态数据未包含在本公开仓库中**，原因包括：

- 测试依赖本地曲库（多首真实 MP3/FLAC/MP4 文件）与预置 `.dat` 测试数据；
- 测试包含本机坐标、窗口布局假设与特定的示例曲目名称；
- 需要避免将个人音频/路径与状态数据带入公开仓库。

**历史结果（版本 2.1）**：

- 自动化回归：13 组、**248/248** 项通过（覆盖界面/导入/播放/变速回退/搜索历史/歌单批量/设置对话框/系统集成/144 DPI/兼容/稳定性/现代媒体/资源性能）。
- 压力测试：7 维度、**117/117** 项通过（启动关闭、播放控制、UI 导航、资料库/歌单/批量、封面/标签、144 DPI、多实例并发；墙钟约 16.1 秒）。

**版本 2.2 状态**：

- 测试套件已扩展为 14 组、预计约 301 项断言，但**尚未在版本 2.2 上完整重跑**。
- 已完成定向验证：OGG 无封面/正面封面/多图/坏 base64/截断 PICTURE、真实 M4A PNG/JPEG/无封面、FLAC 与 ID3v2.4 共享路径回归、设置页搜索过滤、批量多选补充、空库导入按钮。
- 未自动覆盖/未验证项：真实多显示器混合 DPI、托盘右键点击、SMTC 外部面板、IME 在 144 DPI 的候选窗位置、安装器实际安装/卸载、文件夹选择器 UI、歌词滚动高亮、拖放文件夹、进度条拖动全语义、循环曲末行为、自定义顺序移动、窗口位置恢复等。

**版本 2.3 状态（2026-12-18 数据迁移收尾）**：

- 变更：删除内置演示曲目（`TRACK_COUNT=0`）；`MAX_TRACKS=256`、`MAX_IMPORTS=256`、`MAX_USER_PLAYLISTS=8`、`VIEW_MAX/VIEW_SETTINGS=16`；批量勾选位扩为 `MAX_TRACKS`；数据格式升级（`settings.dat` v9、`playlists.dat` v3、`metadata.dat` v2、`lyrics.dat` v3、`queue.dat` v3、`custom_order.dat` v2、`history.dat` v2）并带旧索引迁移（旧索引 ≥12 减 12、<12 丢弃/置 0）；同时包含审计修复 R1/R2/R4/R5/R6/R8（代码）、F-04、F-10/F-11/F-12/F-14/F-15/F-17/F-18/F-22、标签/路径容量常量集中，以及较新 DPI API 的运行时解析与旧系统回退。
- 构建：`dist\MediaPlayer.exe` 158208 字节，SHA-256 `1fa0f486e3bc075e05528eec0aed5d5d89cb93d684965b2d3a7a066199cf1cbb`；L0 构建通过。
- 验证：隔离目录 L1 定向验证：数据迁移 **62/62** 项通过（空库启动/关闭、导入 1 首并重启恢复、旧格式 `.dat` 迁移对应原曲目、8 个歌单保存/加载与第 9 个拒绝、勾选 100 首批量加入歌单/队列与 `queue.dat` v3 100 条）；审计收尾 **22/22** 项通过（Unicode 搜索、代理对边界、设置搜索头部控件、DPI 覆盖 144、缺失 `bass_fx.dll`/`bass.dll` 回退、截断 `.dat` 拒绝）；未写真实 `dist` 数据。
- 未执行：完整 14 组套件（其中 12+32 首上限、`settings.dat` v8、`playlists.dat` 升 v2、演示曲目占位等旧断言需先按 v2.3 更新）与 117 项压力测试重跑；安装器/便携包重建；发布产物未做真实安装回归；真实混合 DPI 双屏与 Windows 10 旧版本实机装载未验证。
- 静态门禁：`tools\static_gate.py`（只读，检查 ReadFile/WriteFile 返回值与路径调用点，只报疑点）。

**后续测试工程化建议**：

- 测试样本参数化：使用 `MP_AUDIO_DIR` 指向用户合法拥有的音频目录，缺失时跳过相关用例；
- 合成样本（`tools\fixtures\ogg_base.ogg`、`mp4_png.m4a`、`mp4_jpeg.m4a`、`mp4_plain.m4a`）可直接用于无版权回归；
- 用 CI（Windows runner）执行构建 + 构建产物检查 + 合成样本 smoke test；
- 任何修复后先在隔离目录做定向验证，再进行完整回归。

## 7. 公开版本与内部版本的差异

为了让仓库可公开且可构建，本快照相对内部项目做了以下整理（不改变 `src/` 中的程序源码）：

- `build.ps1`、`tools\gen_imports.ps1`、`crash_lookup.ps1`、`lldb_run.ps1` 改为环境变量 + 常见安装位置 + PATH 探测，不包含本机路径；
- `tools\install.ps1`、`tools\build_installer.ps1` 的卸载/安装链路统一使用 PowerShell 7（`pwsh`），不再使用 `powershell.exe`；
- 内部测试脚本、预置 `.dat` 测试数据、备份目录、构建产物、内部工作文档未包含；
- 文档重写为面向公开读者的版本；
- BASS DLL、字体未包含（见 `THIRD_PARTY_NOTICES.md`）。

## 8. 发布前检查清单（维护者）

- [ ] `build.ps1` 在干净环境（仅 NASM、LLVM、PowerShell 7）可生成 `dist\MediaPlayer.exe`；
- [ ] 未提交 `dist\*.dat`、`state.bin`、`build\`、`backup\`、个人路径或私有音频；
- [ ] 未提交 BASS DLL、字体或其他受限第三方二进制；
- [ ] `docs/KNOWN_ISSUES.md`、README 的验证状态与实际一致（不把定向通过写成全量通过）；
- [ ] 新增依赖/字体/测试夹具时同步更新 `THIRD_PARTY_NOTICES.md` 与 `AI_DISCLOSURE.md`；
- [ ] 发布前检查 `LICENSE` 与源码中的版权/许可声明。
