# Changelog

## 2026-12-20 — v2.5（相比 v2.4）

> v2.5 已发布在 [GitHub Releases](https://github.com/linshu0/nasm-media-player/releases/tag/v2.5)。本版不扩大生产曲目容量，生产仍为 v1 数据与 256 首上限。

### 稳定性与缺陷修复

- V24静态审查10项收口：V24‑01～09修复/隔离验证；V24‑10为已评审接受的跨文件非原子残余并补提交/回滚矩阵，不声称WAL/严格原子。
- BUG‑01～09收口：短读、拖放查询长度、DPI回退、托盘坐标、字体卸载、模块路径截断、FileId保守判重、满额安全墓碑回收和持久化边界均有记录/回归。
- 设置崩溃热修：启用态热键行改为不可变静态NUL终止文案，修复已可见复现的`user32 DrawTextW 0xc0000005`；重绑定/捕获提示/错误与冲突回滚保留，启用态不再列出四项实际键值。
- 首帧启动顺序：先绘已缓存曲库/元数据首帧，再执行启动文件属性扫描并二次刷新灰显；扫描次数/F5语义不变。
- 默认全局媒体键映射修正：Windows VK顺序为上一曲`0xB1`、播放/暂停`0xB3`、下一首`0xB0`、停止`0xB2`；修复上一首→下一首、暂停→上一首、下一首→暂停的错位。帮助/生成源/测试同步，无`hotkeys.dat`时使用修正默认；已保存的手工配置不静默改写。

### 已完成新功能（任务书勾选项）

- FEAT‑02：外部删除/不可访问检测、列表灰显+格式列提示、保留记录/ID、启动一次扫描、F5手动重验；内存状态每次启动重算。
- FEAT‑03：缺失/不可访问曲目右键Relink最小v1；验证新路径、拒绝占用冲突、保持原ID/slot/generation，写失败回滚，旧路径不再作别名。
- FEAT‑04：稳定ID/数据迁移基础证据收口（旧DAT、七域ID侧存、摘要/代次/故障回退、FileId保守策略、满册回收、Relink身份语义）。
- FEAT‑07：播放打开/恢复/首播失败有界自动跳过，防重复/全坏停止/错误码与计数、仅成功后写历史、非模态反馈。
- FEAT‑08：`tools/media_data_backup.py`离线备份恢复CLI：白名单ZIP/manifest、隔离验证、恢复前快照、失败回滚、持久事务recover、运行中互斥拒绝。
- FEAT‑09：M3U/M3U8歌单导入导出：UTF‑8/中文/相对绝对路径/EXTINF/去重/缺失与超容量整单拒绝/原子写；右键菜单入口。
- FEAT‑10：主窗口键盘导航+标准快捷键、编辑态让位、任意全局媒体键捕获重绑定、独立`hotkeys.dat`事务保存/冲突回滚、帮助快捷键说明。
- FEAT‑12：搜索窄规范化接入（ASCII大小写、全角ASCII/全角空格、中文与代理对保留），真实搜索链/视图回归；不宣称通用NFC或大库索引性能。
- FEAT‑13：睡眠定时器核心+Timer owner+托盘菜单（取消/15/30/60分钟/本曲结束/剩余秒），到期停止，不落盘、无淡出。
- FEAT‑14：播放历史统计持久层`history_stats_v1.dat`与真实播放会话接入（门槛/暂停恢复不重复/跨重启/坏未来拒绝）；无统计页面UI。
- FEAT‑15：队列/用户歌单单曲拖动排序、插入线、取消路径、当前曲目身份保持、保存重载验证/失败回滚。
- FEAT‑16：五类现有批量动作成功/失败/跳过反馈与最近一次稳定ID撤销；保存失败回滚、撤销失败可重试；不含主库移除。

### 部分完成/未完成（不得计为2.5已完成功能）

- FEAT‑01主库单曲/批量移除：尚未实现，失败整包已撤回，仅有分阶段计划。
- FEAT‑05容量扩大：虚拟映射已接入生产，但只完成独立实验v2身份/runtime/七域侧存/queue store等底座；生产仍v1/256，v2未启用、未做真实1000/5000验收，容量没有扩大。
- FEAT‑06后台导入：同步协作取消、可见进度/Esc入口完成；仍UI线程同步，无worker线程/后台取消或大库性能。
- FEAT‑11歌词自动加载/导入/导出：未完成。
- ARCH‑01～18：全部未完成。

### 验证与发布边界

- 2026‑12‑20任务书真实进度：BUG9/9=100%，FEAT12/16=75%，ARCH0/18=0%，合计21/43=48.84%。静态审查另10/10收口。
- 发布EXE为无调试链接（无`.pdb`/RSDS/本机路径）；已隔离复测空库/95首曲目可见启动与打开设置存活。默认VK映射修正有纯汇编默认/捕获/事务与WM_HOTKEY分派静态回归。
- 无真实音频/GUI自动注入证明所有边界；Win10/11实机、混合DPI、声卡听感、真实移动盘/ACL、系统休眠、人员手工点击仍有限；不把隔离模型/静态检查当实机全量通过。

## 2026-12-20 — r10 开发快照（FEAT‑02新增F5手动重验）

### Added

- 主窗口非编辑/非模态时按F5：忽略自动重复，仅重新调用同一`file_state_scan_tracks`并重绘；不重建、不写盘、不改current/selected/scroll/曲库/稳定ID。
- 隔离F5测试：3首曲目缺少1首时编辑态F5被拦；恢复文件后F5使missing1→0；换为目录后F5使unavailable0→1；状态与library.dat不变、无弹窗。

### Verification

- r10 EXE 180224字节 SHA-256 `d7a90ea5c7ea58d2d644633e121290d48e8ac547f547b0c2ba8fc127705747ef`；自动遍历5/5 PASS（首轮IMPORT_PLAY在Popen即WinError5未启动，并行flake；新目录重跑PASS）。
- FEAT‑02已完成任务书验收（启动显式扫描+F5主动重验、MISSING/UNAVAILABLE保留记录/ID/灰显标记、状态每次启动重算、不在Timer tick扫描）。范围边界：无后台自动定时重验；无真实移动盘/ACL和多DPI视觉实机核对；无慢盘/网络盘延迟基准。

## 2026-12-20 — r9 开发快照（FEAT‑02 服务与启动灰显部分集成）

### Added

- `src/file_state.inc`：UNKNOWN/AVAILABLE/MISSING/UNAVAILABLE；仅WinError2/3判MISSING，其余权限/共享/设备/目录/未就绪等UNAVAILABLE；256槽显式状态API，不自动扫描。
- 启动load_library后仅显式reset+按track_count refresh一次，不在Timer/绘制扫描；MISSING/UNAVAILABLE保留曲目/稳定ID，列表灰显，格式列标“文件不存在”/“不可访问”；state尾部导出file_missing/file_unavail。
- 新增FEAT‑02模块/真实sandbox集成测试；FEAT‑08独立离线工具/真实r8集成测试保留。

### Verification

- r9去调试EXE 180224字节 SHA-256 `0c4c93bcadc7966ad9a7b9193df2fcb9a4ea12e524fdd07cda37ef3040e1e105`；自动遍历5/5 PASS（首轮EMPTY在Popen即WinError5未启动，属并行flake；新目录重跑全PASS）。
- FEAT‑02仍**部分完成**：缺用户主动刷新入口、事件驱动/移动盘恢复重验、持久策略、大批量/慢盘分批、实机ACL与多DPI灰显核对；复选框不勾。

## 2026-12-20 — FEAT‑08 数据备份与恢复（独立离线CLI，验收完成）

### Added

- `tools/media_data_backup.py`：独立离线CLI，仅备份17个白名单播放器数据文件，不含媒体/字体/DLL/EXE；备份ZIP含manifest版本/长度/SHA-256。
- `restore --yes` 先在隔离目录校验格式、CRC、摘要、路径安全、身份册/侧存头；未来或损坏备份拒绝且不碰目标；先保留目标`.pre-restore-*`快照，注入替换失败完整回滚。
- 按同数据目录播放器单实例互斥体只读检测运行中程序，backup/restore/recover在产生副作用前拒绝；不枚举/杀进程。需关闭播放器运行，不自动触发恢复。
- 恢复中断增强：持久JSON事务状态、原子写+fsync、互斥锁、pre-restore原文件长度/SHA-256；硬退出后`restore --recover --data-dir DIR`幂等回滚或拒绝坏快照/未知状态。测试21项中20通过、1跳过。

### Verification

- `test_v24_feat08_backup.py`：21项中20通过、1跳过（账号无符号链接权限）；`test_v24_feat08_r8_integration.py`：真实r8应用数据生成/备份/恢复/重启22/22 PASS，无WAV/state进入备份，损坏/未来/缺核心输入拒绝且目标不变，无弹窗无残留。
- 交付入口为独立离线CLI，不含应用内菜单/自动触发/安装器集成；这些不是验收必需。

## 2026-12-20 — r8 开发快照（V24静态审查收口）

### Added

- V24-06/BUG-07 保守路径语义：仅卷号+FileId证明同一在线文件才合并/复用稳定ID；离线不可访问不按Unicode字符串猜测，避免大小写敏感目录误合并；v1哈希/格式不变，旧册/侧存无需迁移。
- V24-09/BUG-08 满册安全墓碑回收：count已满且存在TOMBSTONE时回收最低索引槽，仍用单调next_id分配全新ID，绝不复用旧ID；旧侧存引用被回收ID则UNRESOLVED回退旧槽，未回收墓碑仍原ID复活。保留FULL/EXHAUSTED用户反馈，全ACTIVE/next_id耗尽仍拒绝。
- `docs/PERSISTENCE_ATOMICITY_MATRIX.md`：七域提交顺序/失败dirty/返回/摘要回退/F11证据与非原子边界；V24-10/BUG-09按已评审并接受残余收口，不声称WAL或双槽原子已实现。
- `tools/test_v24_bug01_shortread.py`真实ReadFile短读IAT注入；`tools/test_v24_bug09_reclaim.py/.asm`满册/回收/旧ID不复用/3000轮滚动测试。

### Verification

- L0/static、F11八阶段111组、V24-01/06/08/09探针、F19/F23/F21通过。
- r8去调试EXE 179712字节 SHA-256 `7bb7a4056509e949bd24b635e269d04f6da1db8593a2c14b37cc9b741880aedc`；自动遍历5/5 PASS。
- 小写敏感目录本机权限不足未直接实测；算法只以FileId比较，无字符串合并路径。V24-10不是严格原子修复，仅接受已记录残余。

## 2026-12-19 — r7 开发快照（BUG‑08/V24‑09 容量反馈切片，未关闭BUG）

### Added

- 身份册分配返回 `FULL`/`EXHAUSTED` 时给用户明确中文告警：手动新曲入库/播放处理结束后提示一次；批量/文件夹静默导入仅累计，批尾汇总提示一次；无新曲原有提示后仍提示容量问题。
- 新增 `identity_capacity_feedback.inc` 纯分类/消息 helper；仅FULL(5)/EXHAUSTED(9)触发，其它身份错误沿用既有无新反馈。
- 告警说明曲目可能仍可正常播放但未获得稳定ID，歌单/队列等按ID关联或增强能力可能受限，建议先备份并等待后续清理/扩容；不回滚导入或播放，不删除用户文件。

### Not done

- 固定256容量、永久墓碑占用、ID分配与身份册v1格式/哈希完全未改；没有可增长v2、墓碑回收压缩、迁移回滚。BUG‑08/V24‑09仍不勾选。

### Verification

- 新`test_v24_bug08_feedback.py`验证分类、批计数、256满册、generation耗尽、旧册/旧文件字节不变，不调用 MessageBox；主会话通过。
- r7去调试EXE 179712字节 SHA-256 `116fe8e2dd2b55854fd9da3c1f15140c284fe76a8ef27baab86021694f293fcf`；自动遍历5/5 PASS。真实MessageBox点击/真实满册导入UI未测。

## 2026-12-19 — r6 开发快照（BUG‑07/V24‑06 第一阶段）

### Added

- 新增 FileId 运行时路径别名层：`identity_same_file_w` 用 `GetFileInformationByHandle` 的卷序列号+FileIndexHigh/Low 证明同一在线文件，不依赖Unicode大小写字符串猜测。
- `identity_register_path`/`identity_find_path`/`find_track_by_path` 在旧哈希/文本未命中后回退FileId；活动记录复用原ID，墓碑按原代次复活原ID，原路径/哈希/记录位置不变，不增记录/不改next_id。
- v1身份册哈希/格式/校验/序列化、旧侧存摘要、`paths_equal_w`字符串语义保持未改；不回收ID、不做未知格式迁移。

### Fixed

- FileId辅助新增纯字符串候选门（双方ASCII大小写与斜杠规范化，仅等长且差异在非ASCII码元时查询系统），避免256首初始化O(n²)打开元数据导致首个state超时；失败r6包已移归档，重建r6后list256自动遍历恢复PASS。

### Verification

- 真实API：é/É同FileId；不同文件ID/缺失不合并；CREATED→别名FOUND同ID；remove→别名REVIVED同ID；记录/next_id/身份册字节不变。
- r6去调试EXE 178688字节 SHA-256 `1def535d2e5ccb1b641d39fbc1ae9b498b75e533fa643d95ae06489df166c17f`；自动遍历5/5 PASS。
- BUG‑07仍开放：大小写敏感目录权限不足未实测；离线Unicode规则与v2持久迁移/回滚未做；性能仍有最坏非ASCII近似名扫描成本待基准。

## 2026-12-19 — r5 开发快照（V24 静态缺陷第一批）

### Fixed

- 队列身份侧存加载：拒绝超过最大合法结构的文件；`ReadFile` 成功后实际读取字节数必须精确等于原始文件长度，短读按损坏整体回退，不应用部分 ID。
- 拖放路径：校验 `DragQueryFileW` 返回长度、容量、结尾 NUL 和前段无提前 NUL；坏项跳过继续，仍执行 `DragFinish`。
- 缺 BASS 时统一播放失败回退：清逻辑播放状态、释放流/淡变并同步 Timer；不再假播放空转。
- DPI 回退：检查 `SetProcessDpiAwareness` HRESULT 及旧 `SetProcessDPIAware`；48–480 范围校验，缺失/0/越界走 GDI 回退并释放 DC。
- 托盘菜单：坐标清零并检查 `GetCursorPos`，失败不弹菜单；菜单/追加项失败统一销毁。
- 内置 Regular/Medium/Bold 字体分别记录成功注册；重载和退出时先删绘制对象再按状态卸载，可重复清理。
- `GetModuleFileNameW` 返回 0、达到容量或截断路径时拒绝；无效根路径在任何数据/字体初始化前报错退出。

### Verification

- 开发 L0：176.5KB/180736字节，SHA-256 `96BB9B17461119136A409CC63E0BC0F03DA6305DD86E33858DBA389F6821076B`。
- 新增 V24 隔离探针通过；F11 111组、F19 16/16、F23 12组、F21、static_gate回归通过。精确 ReadFile 短读注入夹具仍待补。
- 去调试 r5 便携 EXE：177664字节，SHA-256 `a674396963a382573da4d22f790fb20a6f34e6c1c0cefbb2f79f679a99d46e1f`；自动遍历5/5 PASS。

### Still open

- V24-06/BUG-07 Unicode路径语义：尚无迁移实现，v1只折ASCII策略未改。
- V24-09/BUG-08 容量/永久墓碑：独立数据模型v2设计，未实施。
- V24-10/BUG-09 跨DAT/侧存的跨文件事务：独立持久化设计，未实施。
- 缺BASS点播尝试可能仍留下历史记录（不再进入播放态）；Win10真机/实机音频与资源压力仍未验证。

## 2026-12-19 — v2.4（维护快照 r4，基于 v2.3）

### Fixed

- 修复导入文件夹/单文件导入时的访问违规：路径检查后重新加载易失 `RCX`，并给路径比较加空指针防护。
- 修复无 TITLE/ARTIST 标签歌曲显示空标题：文件名回退正确复制最后一个路径分隔符后的 UTF‑16 basename。
- 修复损坏 `track_ids_v1.dat` 时连续保存失败弹窗与启动视图暂时为空：仅跳过受保护的身份册/侧存，旧 DAT 仍可按旧槽号正常保存；损坏文件不覆盖，F11回归新增验证。
- 修复多首歌曲列表超过 64 后的序号越界、滚动/点击索引边界。
- 修复 Win10 图标字族探测参数错误及 Fluent 缺失时回退；MDL2 使用 36 个 glyph 全量校验和时钟 E917→E121 映射。
- 修复 `metadata_load` 旧数据迁移中 RSI/RDI 恢复。
- 修复 LRC 时间字段 32 位累积溢出；扩展解析器 fuzz 矩阵。
- 修复标签 UTF‑8/UTF‑16 非法/截断/嵌入 NUL/代理项处理与路径容量策略；路径 helper 失败端到端传播。
- 修复保存失败静默：全部保存函数失败路径统一中文提示；队列失败保留 dirty。
- Timer 改为按状态调度（淡变20ms/常规200ms/桌面歌词1s/空闲停止），避免固定周期空转。

### Added

- 独立 Track Identity v1 身份册：64 位稳定 ID、路径复用、墓碑/复活、代次、next_id、FNV校验、原子save/load、损坏保留/写封锁。
- 队列/自定义顺序/历史/用户歌单/设置上次曲目/元数据/歌词的独立 ID 侧存、摘要+代次+校验、旧槽号回退、清库失效与重载测试。
- `tools/traversal_smoke.py`（v1.1）：隔离、可并行、脱敏的自动遍历；含 `corrupt_identity` 回归。
- 工程门禁、Win10 PE 导入台账、静态审查、VM测试模板等 docs。

### Verification

- 开发/发版 L0 构建与静态门禁通过；F11八阶段111组、F19 16/16、F23 12组、F21模型回归通过。
- r4/v2.4 便携 EXE SHA‑256 `9061191c0d67f3cf9d097a06caa89d5885ef31110889b21b90f542512c1fc691`（177152 字节），自动遍历 5/5。
- 独立测试会话在 r3 快照上完成的 47 项自动遍历未全部独立复核；其中 PER‑03 观测已确认为真实缺陷（损坏身份册时连续弹保存失败、启动视图暂时为空），并在 r4/v2.4 修复。

### Known limitations

见 [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md)。Win10 真机/VM、真实听感、物理多显示器/混合DPI、安装器实际安装卸载、目录拖放、压缩音频听感等仍未验收；项目保持实验性、未签名。
