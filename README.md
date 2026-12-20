# NASM Media Player（汇编音乐播放器）v2.5

一个使用 **NASM x64 汇编** 编写的 Windows 原生界面本地音乐播放器，适合汇编/Win32 学习、技术实践与个人本地曲库。项目是 AI 生成代码的实验性作品（见 [AI 项目声明](AI_DISCLOSURE.md)），不是成熟正式发行版；使用前请读[已知问题与限制](docs/KNOWN_ISSUES.md)并备份数据。

本目录是 **2026-12-20 发布的 v2.5 源码**。它来自开发树和开发快照 r11 之后的修复/功能提交；可运行包已发布在 [GitHub Releases v2.5](https://github.com/linshu0/nasm-media-player/releases/tag/v2.5)。源码仓库不包含 BASS DLL、字体等第三方二进制。第三方组件许可见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。

## v2.5 相对 v2.4 改了什么

### 稳定性修复

- **V24静态审查10/10收口**：V24‑01～09已修复/验证；V24‑10（旧DAT与ID侧存非跨文件原子）为已评审并接受残余，文档化提交顺序/失败回退矩阵，不声称WAL或严格原子。
- **BUG‑01～09收口**：短读/拖放长度/DPI回退/托盘坐标/字体卸载/模块路径截断/FileId保守判重/满册墓碑安全回收/跨文件原子边界均有修复或明确接受记录。
- **设置页访问冲突热修**：热键状态行不再在绘制期拼接状态字符串，改为不可变NUL终止文案，修复已复现的 `user32 DrawTextW 0xc0000005`；重绑定、捕获提示、冲突/失败回滚仍保留。
- **默认全局媒体键映射修正**：按Windows VK定义改为上一曲`0xB1`、播放/暂停`0xB3`、下一首`0xB0`、停止`0xB2`，修复上一首误切下一首、暂停误切上一首、下一首误变暂停；帮助、生成源与回归断言同步。
- **首帧启动顺序**：先绘制已缓存曲库/元数据首帧，再做启动文件状态扫描并二次刷新；不改变启动扫描一次与F5语义。

### 新功能（已完成验收）

- **FEAT‑02 文件状态与灰显**：区分已可用/缺失/不可访问；缺失/不可访问保留曲目、路径、稳定ID，列表灰显并在格式列提示；F5手动重验。状态为内存缓存，每次启动重算；不后台定时扫描。
- **FEAT‑03 Relink最小v1**：对缺失/不可访问的曲目右键“重新定位…”，验证新文件存在、普通文件、BASS可打开；新路径已被其它活动ID占用/同旧FileId/墓碑等拒绝；保持原稳定ID/slot/generation，身份册与库写失败正常回滚，旧路径不再作别名。
- **FEAT‑07 播放失败自动跳过**：打开/恢复/首播失败按当前视图/队列顺序有界尝试下一曲；visited防重复，单曲循环不无限，列表循环可回首但有界，随机只定起点；全失败停止并清播放/Timer态；错误码/计数/非模态反馈；只在成功打开后写历史。
- **FEAT‑08 离线数据备份与恢复CLI**：`tools/media_data_backup.py` 白名单备份17种数据文件生成ZIP+manifest，不含媒体/字体/DLL/EXE；恢复前验证、保留 `.pre-restore-*`，写失败回滚，持久事务支持 `restore --recover --data-dir`；同数据目录播放器运行中互斥检测并拒绝。
- **FEAT‑09 M3U/M3U8歌单**：UTF‑8 M3U/M3U8解析/写出，BOM/CRLF/LF/EXTINF/中文标题路径/相对M3U目录/绝对路径；只复用媒体库已有槽位，缺失/未知/超64首整单拒绝、去重、原子保存；右键对现有歌单导入/导出。
- **FEAT‑10 键盘与媒体热键**：主窗口Up/Down/Enter/Space/Esc/Ctrl+F/Ctrl+A/F5，编辑/搜索态让位；全局媒体键可捕获重绑定，独立 `hotkeys.dat` 支持原子保存、冲突/非法/注册失败回滚/未来或损坏不覆盖，帮助菜单有快捷键说明。
- **FEAT‑12 搜索增强**：有限规范化规则（ASCII大小写、全角ASCII/全角空格→半角、保留中文/emoji等），真实搜索过滤链使用；原始搜索输入不变。支持范围不含通用NFC/NFKC/casefold。
- **FEAT‑13 睡眠定时器**：托盘“睡眠定时”支持取消/15/30/60分钟/本曲结束/剩余秒；唯一Timer owner，到期停止播放并清状态；不写盘，不含到期淡出。
- **FEAT‑14 播放历史统计**：独立 `history_stats_v1.dat`（8232字节v1帧），达到播放门槛后按稳定ID计次/累计时长/最近时间，暂停恢复不重复；启动加载、退出原子保存、坏/未来拒绝；提供只读/清除API。
- **FEAT‑15 队列/歌单拖动排序**：单曲拖动、4px阈值、插入线、取消/失焦/捕获丢失零修改；当前/选择保持曲目ID；队列重复槽拒绝，歌单重复按槽；保存后重载验证，失败恢复原顺序/选择/滚动。
- **FEAT‑16 批量反馈与撤销**：加入歌单/队列、切换收藏、从歌单/队列移除统一成功/失败/跳过；最近一次撤销按稳定ID/原顺序恢复，写失败回滚，撤销失败可重试，`Ctrl+Z`仅批量模式；主库移除不纳入本切片。
- **FEAT‑04 稳定ID基础收口**：旧DAT兼容、七域ID侧存校验/回退、故障注入、FileId保守策略、满册安全墓碑回收、Relink ID语义等已有证据收口。

### 未完成/未上生产（不要误解为2.5已具备）

- **FEAT‑01 主库单曲/批量移除**：首次整包失败已撤回；仅重新拆分计划，未实现。
- **FEAT‑05 扩大容量与虚拟滚动**：只完成虚拟映射核心/生产映射对照与**独立实验v2模块**（identity/runtime/queue/ordered/settings/metadata/lyrics/playlists、queue store）。**生产仍v1侧存、MAX_TRACKS=256，v2未启用，真实容量没有扩大**；不能把实验模块当上线功能。
- **FEAT‑06 后台导入**：完成同步协作取消、用户可见进度/Esc入口；**没有worker线程，导入仍阻塞UI**，无后台性能/1,000+验证。
- **FEAT‑11 歌词自动加载/导入/导出**：未完成。
- **ARCH‑01～18**：均未按任务书收口。

### 2026‑12‑20任务书真实进度

| 范围 | 已完成 | 总数 | 百分比 |
|---|---:|---:|---:|
| BUG | 9 | 9 | 100% |
| FEAT | 12 | 16 | 75% |
| ARCH | 0 | 18 | 0% |
| **合计** | **21** | **43** | **48.84%** |

FEAT已完成：02、03、04、07、08、09、10、12、13、14、15、16；未完成：01、05、06、11。另有静态审查报告10/10收口（9项修复/验证+V24‑10接受残余），与任务书43项不是同一统计口径。

## 功能概览

- 纯NASM实现的Win64 GUI；Python/PowerShell仅用于构建与测试。
- 本地导入文件/文件夹递归/拖放；容量上线值仍为256首、8个用户歌单（每单64首）。
- 播放/暂停/切歌、进度、循环/随机、静音/音量、倍速、A-B、EQ、淡入淡出、SMTC。
- 收藏、队列、历史、歌单、元数据编辑、歌词编辑/显示、搜索及搜索历史。
- 设置：主题、字号/密度、搜索、全局媒体键与自定义绑定、托盘、关闭到托盘。
- 兼容性基线：Win10 22H2/11 x64静态导入审查；Win10 VM/真实混合DPI/声卡听感仍未完整实机验收。

## 获取与文件边界

[GitHub Releases v2.5](https://github.com/linshu0/nasm-media-player/releases/tag/v2.5) 提供以下资产；旧版 v2.2/v2.3/v2.4 仍保留在 Releases：

- `MediaPlayer-2.5-lite.zip`：EXE + 4 个 BASS DLL + README/许可；
- `MediaPlayer-2.5-portable.zip`：在 lite 基础上加 HarmonyOS Sans SC 三字重；
- `MediaPlayer-2.5-Setup.exe`：单文件安装器（IExpress 生成）。

运行至少需要 `MediaPlayer.exe`、`bass.dll`、`bassflac.dll`、`bass_aac.dll`、`bass_fx.dll`；字体可选`assets/fonts/HarmonyOS_Sans_SC_{Regular,Medium,Bold}.ttf`。数据保存在EXE同目录，升级前先备份；不要把唯一数据放只读位置。

## 从源码构建

需要Windows x64、PowerShell 7、NASM、LLVM工具（`llvm-rc.exe`、`lld-link.exe`，首次生成导入库还需`llvm-readobj.exe`/`llvm-dlltool.exe`）。Python/Node仅在`-GenerateData`外部设计源码提取时使用，普通构建不需要。

```powershell
$env:LLVM_BIN = 'C:\path\to\llvm\bin'
$env:NASM = 'C:\path\to\nasm.exe'
pwsh -NoProfile -File .\build.ps1
```

输出 `dist\MediaPlayer.exe`与`build\`不入库。公开源码仓库不含第三方DLL/字体；设置 `BASS_DIR` 指向合法获得的BASS目录可在构建时复制到dist。默认build带调试信息，公开发布需用不含`/debug`的发布链接并扫描路径。

## 验证与已知边界

- 各已完成切片有独立隔离/无窗口测试、F11身份/队列/顺序/歌单/元数据/歌词/设置等回归与静态门禁；工程门禁与证据边界见 `docs/ENGINEERING_GATES.md`。
- 自动遍历 5 项（TITLE/EMPTY/CORRUPT_IDENTITY/IMPORT_PLAY/LIST256）在 r11 全部 PASS。
- 实机未验收：Win10/11混合DPI、真实第三方DLL替换、真实声卡/压缩格式听感、系统休眠/唤醒睡眠定时实际、真实移动盘/ACL、真实GUI人工点击（Relink文件框、M3U菜单、快捷键捕获等）。
- FEAT‑07无真实音频错误注入：损坏容器与缺插件可能同为`FILEFORM/CODEC`，无法细分。
- FEAT‑13不含到期淡出/设置持久化；FEAT‑14不含统计页/清除菜单UI；FEAT‑10启用态设置行只显示静态提示，实际绑定通过捕获流程写入，帮助不再声称显示当前具体键值。
- 生产持久化仍非跨文件崩溃原子（已接受残余）；v2身份/容量迁移实验模块未接入生产，升级/回滚未作为2.5公开功能。

## 测试与备份工具

```powershell
python tools\static_gate.py
python tools\traversal_smoke.py --source <portable的ZIP或目录> --work <不存在的新目录> --cases all --jobs 5 --timeout 105

python tools\media_data_backup.py backup --data-dir <数据目录> --output <备份.zip>
python tools\media_data_backup.py restore --data-dir <数据目录> --input <备份.zip> --yes
```

备份/恢复前须退出使用该数据目录的播放器（工具另有只读互斥检测）。公开测试脚本中开发机工具路径已用 `<NASM_EXE>`/`<LLVM_BIN>`等占位符，需按本机配置；不要对真实媒体/唯一用户数据直接运行隔离测试。

## 目录

```text
src/       NASM x64源码（v1生产实现 + 未启用v2实验核心）
assets/    图标（仓库不含第三方字体）
res/       资源脚本/图标
tools/     构建辅助/隔离测试/静态门禁/备份CLI
docs/      工程门禁、已知问题、功能设计/迁移计划、Win10矩阵等
build.ps1  可移植构建脚本
```

## 许可与安全

项目源码采用 [MIT License](LICENSE)。BASS/BASS_FX及HarmonyOS Sans SC字体为第三方组件，不在源码仓库，不由MIT授权；Releases二进制包再分发请遵守各自许可，见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。

项目为AI生成实验性软件，可能存在未发现缺陷；EXE未签名。不要在无备份情况下作为唯一数据副本。报告安全问题请附版本/EXE SHA‑256、合成复现数据与最小步骤，不要上传个人媒体或凭据。详细变更见 [CHANGELOG.md](CHANGELOG.md)，开发见 [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md)，限制见 [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md)。
