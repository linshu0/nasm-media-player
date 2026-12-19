# 开发与验证

## 构建

- 平台：Windows x64，PowerShell 7。
- 依赖：NASM、LLVM `llvm-rc.exe`/`lld-link.exe`（首次生成导入库需 `llvm-readobj.exe`/`llvm-dlltool.exe`）；可选 Python 3/Node.js 仅用于 `-GenerateData` 维护步骤。
- 设置 `LLVM_BIN`/`NASM`，或用 PATH；运行 `pwsh -NoProfile -File build.ps1`。
- 输出 `dist\MediaPlayer.exe` 与 `build\` 默认不入库。默认带调试信息，发布前用不含 `/debug` 的发布构建并对产物做本机路径扫描。
- 仓库不含 BASS/BASS_FX/字体。需要测试音频时按 `THIRD_PARTY_NOTICES.md` 合法取得；字体缺失回退系统字体。`BASS_DIR` 可在构建时复制DLL到dist。
- `-GenerateData` 的 `extract_data.js` 依赖项目外设计源码（不随仓库），普通构建不需要；生成后的 `src/data.inc` 已在源码树。

## 目录

- `src/mediaplayer.asm` 入口，其他 `.inc` 为功能模块；`data.inc` 存放预生成数据/字符串，谨慎手改。
- `src/track_identity*.inc`、`queue_identity.*`、`ordered_identity.*`、`settings/metadata/lyrics/playlist_identity.*`：F11稳定身份与侧存。
- `src/media_text_policy.inc`：F19容量/转换状态；`folder.inc`递归导入；`features.inc`队列/自定义等。
- `tools/`：构建辅助、安装/卸载、静态门禁、隔离测试、解析器 fuzz、遍历 harness。
- `docs/`：工程门禁、已知问题、Win10 PE台账/静态审查/VM矩阵。

## 验证策略

1. 先隔离备份/合成数据，永远不在真实曲库目录内做写入/损坏测试。
2. L0：`pwsh -NoProfile -File build.ps1`。
3. 静态门禁：`python tools\static_gate.py`。仅启发式，INFO路径提示不全是真失败，需人工区分。
4. 隔离回归（可用的测试脚本）：
   - F11身份/生命周期/队列/顺序/歌单/元数据/歌词/设置：12/9/6/14/24/16/16/14组；
   - F19文本/路径16/16、F23路径12组、F21 timer模型、F12 parser fuzz固定种子矩阵。
   - 公开副本中工具路径被脱敏为占位符，运行前按本机配置。
5. 遍历自动：`tools\traversal_smoke.py` v1.1；用 `--source` ZIP/目录，`--work` 新沙盒目录，`--jobs 1..6`。默认 `all` 5项；不要对真实用户目录运行，源目录只读，解压目录中旧`.dat`不会复制到沙盒。`--expect-r3`只匹配历史r3；新构建用 `--expected-exe-sha256`。
6. GUI手工/实机矩阵：参见 docs 中 Win10静态审查、VM测试模板与工程门禁；Win10无VM只可标 NOT_RUN/BLOCKED。

## 验证纪律

- 不把静态审查/隔离夹具/R3结果当成新构建或Win10真机通过。
- 每个修复需描述成功/失败/恢复路径；写盘/身份/路径/导入等改变要有反例回归。
- 文本/路径/状态/证据与最终EXE SHA对应；第三方报告若含恒True“只记录”断言，必须视为待验证观察而不是PASS。
- 不提交 backup、build、dist、.dat、日志、个人路径、媒体或凭据。
