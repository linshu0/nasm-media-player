[CmdletBinding()]
param(
    [string]$DistDir = (Join-Path $PSScriptRoot '..\dist'),
    [string]$OutputPath = (Join-Path $PSScriptRoot '..\build\MediaPlayer-Setup.exe')
)

$ErrorActionPreference = 'Stop'

$source = (Resolve-Path -LiteralPath $DistDir).Path
$sourceExe = Join-Path $source 'MediaPlayer.exe'
if (-not (Test-Path -LiteralPath $sourceExe -PathType Leaf)) {
    throw "找不到 $sourceExe，请先构建项目。"
}
$installPs1 = Join-Path $PSScriptRoot 'install.ps1'
$uninstallPs1 = Join-Path $PSScriptRoot 'uninstall.ps1'
if (-not (Test-Path -LiteralPath $installPs1) -or -not (Test-Path -LiteralPath $uninstallPs1)) {
    throw '缺少 install.ps1 或 uninstall.ps1。'
}

$tempRoot = Join-Path ([IO.Path]::GetTempPath()) ('mp-setup-' + [guid]::NewGuid().ToString('N'))
$payloadDir = Join-Path $tempRoot 'payload'
$stageDir = Join-Path $tempRoot 'stage'
$sedPath = Join-Path $tempRoot 'setup.sed'
$targetExe = Join-Path $tempRoot 'MediaPlayer-Setup.exe'

try {
    New-Item -ItemType Directory -Path $payloadDir -Force | Out-Null
    New-Item -ItemType Directory -Path $stageDir -Force | Out-Null

    Copy-Item -LiteralPath $sourceExe -Destination (Join-Path $payloadDir 'MediaPlayer.exe') -Force
    Get-ChildItem -LiteralPath $source -Filter '*.dll' -File | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $payloadDir $_.Name) -Force
    }
    $assets = Join-Path $source 'assets'
    if (Test-Path -LiteralPath $assets) {
        Copy-Item -LiteralPath $assets -Destination (Join-Path $payloadDir 'assets') -Recurse -Force
    }
    $readme = Join-Path $PSScriptRoot '..\README.md'
    if (Test-Path -LiteralPath $readme) {
        Copy-Item -LiteralPath $readme -Destination (Join-Path $payloadDir 'README.md') -Force
    }

    $payloadZip = Join-Path $stageDir 'payload.zip'
    Compress-Archive -Path (Join-Path $payloadDir '*') -DestinationPath $payloadZip -Force
    $utf8Bom = New-Object System.Text.UTF8Encoding($true)
    foreach ($scriptName in @('install.ps1', 'uninstall.ps1')) {
        $scriptSource = Join-Path $PSScriptRoot $scriptName
        $scriptText = [IO.File]::ReadAllText($scriptSource, [Text.Encoding]::UTF8)
        [IO.File]::WriteAllText((Join-Path $stageDir $scriptName), $scriptText, $utf8Bom)
    }

    $installCmd = @'
@echo off
setlocal
set "LOG=%TEMP%\MediaPlayerSetup.log"
echo START>"%LOG%"
echo CD=%CD%>>"%LOG%"
echo SCRIPT=%~dp0>>"%LOG%"
dir "%~dp0">>"%LOG%"
set "PS=%ProgramFiles%\PowerShell\7\pwsh.exe"
if not exist "%PS%" (
  echo POWERSHELL7_NOT_FOUND>>"%LOG%"
  goto fail
)
set "PAY=%TEMP%\MediaPlayerSetup-%RANDOM%%RANDOM%"
if exist "%PAY%" rmdir /s /q "%PAY%"
"%PS%" -NoProfile -ExecutionPolicy Bypass -Command "$ErrorActionPreference='Stop'; Add-Type -AssemblyName System.IO.Compression.FileSystem; [System.IO.Compression.ZipFile]::ExtractToDirectory('%~dp0payload.zip', '%PAY%')">>"%LOG%" 2>&1
if errorlevel 1 (
  echo EXPAND_FAILED>>"%LOG%"
  goto fail
)
echo EXPANDED>>"%LOG%"
dir "%PAY%">>"%LOG%"
"%PS%" -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" -SourceDir "%PAY%">>"%LOG%" 2>&1
echo INSTALL_RC=%ERRORLEVEL%>>"%LOG%"
if errorlevel 1 (
  echo INSTALL_FAILED>>"%LOG%"
  goto fail
)
echo INSTALLED>>"%LOG%"
rmdir /s /q "%PAY%"
exit /b 0
:fail
echo FAILED>>"%LOG%"
echo MediaPlayer setup failed.
rmdir /s /q "%PAY%" 2>nul
exit /b 1
'@
    Set-Content -LiteralPath (Join-Path $stageDir 'install.cmd') -Value $installCmd -Encoding ASCII

    $stagePath = $stageDir.TrimEnd('\') + '\'
    $sed = @"
[Version]
Class=IEXPRESS
SEDVersion=3
[Options]
PackagePurpose=InstallApp
ShowInstallProgramWindow=0
HideExtractAnimation=1
UseLongFileName=1
InsideCompressed=0
CAB_FixedSize=0
CAB_ResvCodeSigning=0
RebootMode=N
InstallPrompt=%InstallPrompt%
DisplayLicense=%DisplayLicense%
FinishMessage=%FinishMessage%
TargetName=%TargetName%
FriendlyName=%FriendlyName%
AppLaunched=%AppLaunched%
PostInstallCmd=%PostInstallCmd%
AdminQuietInstCmd=%AdminQuietInstCmd%
UserQuietInstCmd=%UserQuietInstCmd%
SourceFiles=SourceFiles
[Strings]
InstallPrompt=
DisplayLicense=
FinishMessage=
TargetName=$targetExe
FriendlyName=MediaPlayer Setup
AppLaunched=cmd /c install.cmd
PostInstallCmd=<None>
AdminQuietInstCmd=
UserQuietInstCmd=
FILE0="install.cmd"
FILE1="install.ps1"
FILE2="uninstall.ps1"
FILE3="payload.zip"
[SourceFiles]
SourceFiles0=$stagePath
[SourceFiles0]
%FILE0%=
%FILE1%=
%FILE2%=
%FILE3%=
"@
    Set-Content -LiteralPath $sedPath -Value $sed -Encoding ASCII

    $iexpress = Join-Path $env:SystemRoot 'System32\iexpress.exe'
    if (-not (Test-Path -LiteralPath $iexpress)) {
        throw '找不到 IExpress。'
    }
    $build = Start-Process -FilePath $iexpress -ArgumentList @('/N', '/Q', $sedPath) -Wait -PassThru
    if (-not (Test-Path -LiteralPath $targetExe -PathType Leaf)) {
        throw "IExpress 未生成安装器，退出码 $($build.ExitCode)。"
    }

    $outDir = Split-Path -Parent $OutputPath
    if (-not (Test-Path -LiteralPath $outDir)) {
        New-Item -ItemType Directory -Path $outDir -Force | Out-Null
    }
    Copy-Item -LiteralPath $targetExe -Destination $OutputPath -Force
    Write-Host "已生成安装器: $OutputPath"
}
finally {
    if (Test-Path -LiteralPath $tempRoot) {
        Remove-Item -LiteralPath $tempRoot -Recurse -Force -ErrorAction SilentlyContinue
    }
}
