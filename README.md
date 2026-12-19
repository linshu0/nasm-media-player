# NASM Media Player（汇编音乐播放器）

一个使用 **NASM x64 汇编** 编写的 Windows 原生界面本地音乐播放器，适合技术学习、汇编/Win32 实践和个人本地曲库使用。项目是 AI 生成代码的实验性作品（详见 [AI 项目声明](AI_DISCLOSURE.md)），**不是成熟的正式发行版**，请先阅读[已知问题与限制](docs/KNOWN_ISSUES.md)。

本仓库是 **2026-12-19 维护快照（r4，发布为 v2.4）对应的公开源码形态**。源码仓库不包含第三方二进制；可运行包（含 BASS 解码器与字体）已发布在 [GitHub Releases](https://github.com/linshu0/nasm-media-player/releases/tag/v2.4)，第三方组件许可与获取要求见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。`dist/`、`build/` 和本地数据文件不会提交到 Git。

## 功能概览

- 纯 NASM 实现的 Win64 GUI，无 Python/Node 运行时依赖；Python/PowerShell 仅用于构建与测试。
- 本地导入：文件、文件夹递归、`WM_DROPFILES` 文件拖放；支持 BASS 核心及随行插件能解码的 WAV/MP3/FLAC/AAC 等格式。
- 曲库与播放：最多 256 首导入曲目、8 个用户歌单（每单 64 首）、列表/搜索/七种排序与升降序、播放/暂停/切歌、进度、循环、随机、静音/音量、倍速、A-B 循环、EQ、淡入淡出。
- 信息组织：收藏、播放队列、历史、用户歌单、元数据编辑、歌词编辑及显示、元数据/歌词独立持久化。
- 设置：主题、字号四档、窗口密度/布局、设置搜索、热键、关闭到托盘等。
- 兼容性：Win10 22H2/11 x64 的系统 API 导入基线；Win10 图标字体 Fluent → MDL2 回退；较新 DPI API 运行时解析并带旧回退。

## 最新变更：v2.4（相对 v2.3）

### 缺陷修复与稳定性

- **列表越界（Issue #1 / P0）**：动态生成列表序号，取消 64 项固定标签限制；统一校验视图索引/排序/滚动/点击边界，隔离验证 95 首与 256 首到底及点击映射。
- **Win10 图标空白（Issue #8 / P1）**：修正字体探测参数，增加 36 个唯一图标码位完整覆盖校验及 Fluent → MDL2 回退（时钟 `E917 → E121`）。
- **元数据迁移寄存器（Issue #9 / P1）**：`metadata_load` ABI 保存/恢复 RSI/RDI，旧 v1 元数据迁移回归通过。
- **持久化失败反馈**：所有 8 类保存函数写失败时给出统一中文警告；队列等失败保留 dirty 并以状态重试。
- **编码/路径边界**：分类容量常量、转换状态（非法编码/嵌入 NUL/孤立代理项/截断）、非法输入安全处理；路径 helper 返回值端到端传播。
- **Timer 调度**：单一 Timer owner 按状态在淡变 20ms、播放/保存/SMTC 200ms、桌面歌词 1s、空闲停止间切换，窗口销毁清理。
- **导入文件夹崩溃**：修复 `import_audio_path` 调用路径检查后未重新加载易失 `RCX` 导致的访问违规；`paths_equal_w` 增加空指针防护。
- **无标签歌曲空标题**：修正 `copy_basename` 未从最后一个路径分隔符后复制文件名的问题，无 TITLE 的 WAV/FLAC/MP3 正确回退显示文件名。
- **损坏身份册时可用性（r4）**：身份册损坏仍保留原文件/封锁其写入，但不再阻断旧 `queue.dat`、`custom_order.dat`、`history.dat` 保存，也不会启动时连续弹保存失败；旧库立即按旧槽号正常显示。

### 稳定曲目 ID 与持久化

- 保留原有七类 DAT 格式/版本，新增独立 **Track Identity** v1（`track_ids_v1.dat`）：64 位 ID、路径规范化复用、墓碑/同路径复活、generation、next_id、校验、原子保存。
- 队列、自定义顺序、历史、用户歌单、设置中的上次曲目、元数据、歌词分别有独立 ID 侧存（`*_ids_v1.dat`）；旧文件摘要、代次、结构、ID 可解析性全部有效才按 ID 重排，否则回退旧槽号，不部分错绑。
- 身份册/侧存损坏或被未来版本占用时保守保护原文件，不覆盖未知数据。普通旧 DAT 保存仍可成功；无有效 ID 的领域安全回退旧格式。

### 验证资料

- F‑11 身份册/七域侧存共 **111 组**隔离测试通过（12+9+6+14+24+16+16+14）。
- F‑19 文本/路径 **16/16**、F‑23 路径 **12 组**、F‑21 Timer 静态/名义模型通过。
- F‑12 固定种子解析器 fuzz 矩阵 **1073 例/14 类**：998 passed、0 failed、0 timeout；75 例是直接调用时故意破坏物理长度契约的畸形缓冲 crash，属于已知接口风险，见[已知问题](docs/KNOWN_ISSUES.md)。
- `tools/traversal_smoke.py` v1.1 在最终 r4 便携 EXE 上 `--jobs 5` 自动遍历 **5/5 PASS**：空库/文件夹选择器、无标签文件名回退、实际 WAV 导入播放/暂停/重启恢复、256首滚动并点击底部行、损坏身份册降级。
- 更完整的工程门禁、Win10 PE 台账、静态审查和 VM 矩阵分别见 [ENGINEERING_GATES.md](docs/ENGINEERING_GATES.md)、[WIN10_PE_IMPORT_API_LEDGER.md](docs/WIN10_PE_IMPORT_API_LEDGER.md)、[WIN10_STATIC_REVIEW.md](docs/WIN10_STATIC_REVIEW.md)、[WIN10_VM_TEST_MATRIX.md](docs/WIN10_VM_TEST_MATRIX.md)。**静态检查、局限和待真机验证项目不能当作实机通过。**

## 获取可运行版本

[GitHub Releases](https://github.com/linshu0/nasm-media-player/releases/tag/v2.4) 提供 v2.4 的精简版、完整版和安装器；旧版 v2.2/v2.3 仍保留在 Releases。运行包至少需要：

- `MediaPlayer.exe`
- `bass.dll`、`bassflac.dll`、`bass_aac.dll`、`bass_fx.dll`
- 可选字体 `assets/fonts/HarmonyOS_Sans_SC_{Regular,Medium,Bold}.ttf`（缺省时回退系统字体）

解压到可写目录后运行 `MediaPlayer.exe`；数据保存在 EXE 同目录，不要把唯一重要数据置于只读位置或直接覆盖升级而不备份。Binaries 不随本源码仓库分发。

## 从源码构建

### 工具

- Windows x64、PowerShell 7
- NASM（`nasm.exe`）
- LLVM/Clang tools（`llvm-rc.exe`、`lld-link.exe`；构建首次会自动生成导入库时还需要 `llvm-readobj.exe`/`llvm-dlltool.exe`）
- Python 3 / Node.js 只在维护者重新生成 `src/data.inc` 时需要（`-GenerateData` 的原始数据提取步骤需要项目外部设计源码，普通构建不需要）
- Intel 显卡不是运行程序的必需条件；纯 CPU 也可运行

### 构建

```powershell
$env:LLVM_BIN = 'C:\path\to\llvm\bin'
$env:NASM = 'C:\path\to\nasm.exe'
pwsh -NoProfile -File .\build.ps1
```

脚本也可通过 `PATH` 查找工具。输出在 `dist\MediaPlayer.exe` 与 `build\`（均不入库）。默认构建带调试信息；若将 EXE 公开发布，请自行用不含 `/debug` 的发布构建并扫描本机路径。

字体缺失时正常构建仍可用系统字体；把合法获得的字体放到 `assets\fonts\*.ttf` 会被构建复制。设置 `BASS_DIR` 指向含合法 BASS/BASS_FX DLL 的目录可在构建时复制到 `dist`。第三方组件许可见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。

## 测试

```powershell
python tools\static_gate.py

# 只对干净便携包/独立副本运行；--work 必须是不存在的新目录
python tools\traversal_smoke.py --source <portable-r4.zip或解压目录> `
  --work <新的隔离目录> --cases all --jobs 5 --timeout 105
```

`traversal_smoke.py` 默认不使用解压目录中已有的 `.dat`；所有运行都在新沙盒副本，不修改源/真实媒体库。其它 F11/F19/F23/F21/F12 测试脚本位于 `tools/`；公开副本中本机工具路径已脱敏为 `<NASM_EXE>`、`<LLVM_BIN>` 等占位符，运行前按本机工具位置配置。完整手工遍历与验收要求见 [docs/WIN10_VM_TEST_MATRIX.md](docs/WIN10_VM_TEST_MATRIX.md) 和 [docs/ENGINEERING_GATES.md](docs/ENGINEERING_GATES.md)；本仓库仅列必要说明。

## 目录

```text
src/       NASM x64 源码与模块（含稳定 ID 侧存实现）
assets/    程序图标（不含第三方字体）
res/       资源脚本与图标
tools/     构建辅助、隔离测试/静态门禁/解析器 fuzz 工具（临时测试产物已移除）
docs/      工程门禁、已知问题、Win10 PE台账/静态审查/VM模板
build.ps1  可移植构建脚本
```

## 许可与安全边界

- 项目自身源码采用 [MIT License](LICENSE)。
- BASS/BASS_FX 与 HarmonyOS Sans SC 字体是第三方组件，**不在此源码仓库**，不由此 MIT 许可授权；Releases 中的二进制包包含这些组件，下载与再分发请遵守其各自的许可条款，详见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
- 项目为 AI 生成代码的实验性作品，可能存在未发现缺陷；见 [AI_DISCLOSURE.md](AI_DISCLOSURE.md)。
- EXE 未签名；未在真实 Windows 10 虚拟机验收，真实音频听感/混合DPI多屏/安装器/SMTC 等仍有未验证项。不要在无备份情况用于唯一数据副本。
- 报告安全问题请附版本/EXE SHA-256、合成复现数据与最小步骤；不要上传个人媒体或凭据。

详细变化见 [CHANGELOG.md](CHANGELOG.md)，开发说明见 [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md)，限制见 [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md)。
