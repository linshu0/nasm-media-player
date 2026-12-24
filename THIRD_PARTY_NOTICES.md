# Third-Party Notices / 第三方组件与许可说明

本仓库只包含项目自身的源代码、脚本、文档和无版权合成测试夹具。以下第三方组件**不随本仓库分发**；使用、下载、再分发时须遵守其各自许可。

## BASS 音频库及插件

- **BASS**（`bass.dll`）——Un4seen Developments Ltd. 的音频库。
- **BASSFLAC**（`bassflac.dll`）、**BASS_AAC**（`bass_aac.dll`）——BASS 的 FLAC / AAC 解码插件。
- **BASS_FX**（`bass_fx.dll`）——BASS 的效果/变速插件。

这些组件是第三方软件，遵循其各自许可条款；**商用或再分发前需要向对应权利人取得许可**。本项目不包含上述二进制文件，也不代替其许可授权。请从官方渠道获取并阅读许可：

- Un4seen Developments: <https://www.un4seen.com/>
- BASS_FX / BASS 插件：请以 Un4seen 官方及插件作者发布页为准。

程序运行需要 `bass.dll` 以及所需插件位于 `dist\` 目录；打包/发布本项目的二进制版本时，请自行确认是否有权随包分发这些 DLL，或改为要求最终用户自行获取。

## 字体

- **HarmonyOS Sans SC**（Regular / Medium / Bold）是华为发布的字体，本仓库**不包含**其 TTF 文件。
- 程序的字体模式默认尝试加载 `dist\assets\fonts\` 下的字体；缺失时回退系统字体。
- 如需分发字体文件，请先确认并遵守字体的原始许可条款。

## 测试夹具

`tools\fixtures\` 中的 `ogg_base.ogg`、`mp4_png.m4a`、`mp4_jpeg.m4a`、`mp4_plain.m4a` 为项目自制的合成测试样本（正弦波音频与纯色封面图），不含第三方音乐或美术作品。测试夹具生成时使用了 FFmpeg 工具，但 FFmpeg 本身不随仓库分发。

## 构建与开发工具（不随仓库分发）

- **NASM**（BSD 2-Clause 风格许可）
- **LLVM / Clang / LLD**（Apache License 2.0 with LLVM Exceptions）
- **PowerShell 7**（MIT License）
- **Python**（PSF License）
- **Intel VTune / WinDbg** 等分析调试工具（各自许可）

`tools\install.ps1`、`uninstall.ps1`、`build_installer.ps1` 使用 Windows 自带的 IExpress 与 PowerShell 7 生成/执行安装器，不含额外的第三方安装框架。

## 合成样本与版权说明

本仓库不包含任何真实音乐文件、专辑封面或商业字体。请勿把个人曲库、专辑封面、`dist\*.dat` 用户数据或第三方 DLL 提交到公开仓库。
