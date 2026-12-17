[CmdletBinding()]
param(
    [string]$SourceDir = (Join-Path $PSScriptRoot '..\dist'),
    [string]$InstallDir = (Join-Path $env:LOCALAPPDATA 'Programs\MediaPlayer'),
    [switch]$NoShortcut,
    [switch]$DesktopShortcut,
    [switch]$NoAssociations,
    [switch]$CopyUserData
)

$ErrorActionPreference = 'Stop'

$pwsh = (Get-Command 'pwsh.exe' -ErrorAction SilentlyContinue | Select-Object -First 1).Source
if (-not $pwsh) {
    $cand = Join-Path $PSHOME 'pwsh.exe'
    if (Test-Path -LiteralPath $cand) { $pwsh = $cand }
}
if (-not $pwsh) {
    throw '需要 PowerShell 7（pwsh.exe）。请先安装 PowerShell 7 并确保 pwsh 在 PATH 中。'
}

$source = (Resolve-Path -LiteralPath $SourceDir).Path
$sourceExe = Join-Path $source 'MediaPlayer.exe'
if (-not (Test-Path -LiteralPath $sourceExe -PathType Leaf)) {
    throw "找不到 $sourceExe，请先构建项目。"
}

$sourceFull = [IO.Path]::GetFullPath($source).TrimEnd('\')
$installFull = [IO.Path]::GetFullPath($InstallDir).TrimEnd('\')

if ($sourceFull -ine $installFull) {
    New-Item -ItemType Directory -Path $installFull -Force | Out-Null

    Copy-Item -LiteralPath $sourceExe -Destination (Join-Path $installFull 'MediaPlayer.exe') -Force
    $readme = Join-Path $source 'README.md'
    if (Test-Path -LiteralPath $readme) {
        Copy-Item -LiteralPath $readme -Destination (Join-Path $installFull 'README.md') -Force
    }
    Get-ChildItem -LiteralPath $source -Filter '*.dll' -File | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $installFull $_.Name) -Force
    }
    $assets = Join-Path $source 'assets'
    if (Test-Path -LiteralPath $assets) {
        New-Item -ItemType Directory -Path (Join-Path $installFull 'assets') -Force | Out-Null
        Copy-Item -Path (Join-Path $assets '*') -Destination (Join-Path $installFull 'assets') -Recurse -Force
    }
    if ($CopyUserData) {
        Get-ChildItem -LiteralPath $source -Filter '*.dat' -File | ForEach-Object {
            Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $installFull $_.Name) -Force
        }
    }
}

$installedExe = Join-Path $installFull 'MediaPlayer.exe'
$uninstallSource = Join-Path $PSScriptRoot 'uninstall.ps1'
$uninstallInstalled = Join-Path $installFull 'uninstall.ps1'
if (-not (Test-Path -LiteralPath $uninstallSource -PathType Leaf)) {
    throw "找不到卸载脚本 $uninstallSource"
}
if ($uninstallSource -ine $uninstallInstalled) {
    Copy-Item -LiteralPath $uninstallSource -Destination $uninstallInstalled -Force
}

$progId = 'MediaPlayer.AudioFile'
$appName = '媒体播放器'
$extensions = @('.mp3', '.wav', '.flac', '.aac', '.m4a', '.ogg', '.wma', '.ape', '.opus', '.aiff', '.aif')
$classes = 'HKCU:\Software\Classes'
$capKey = 'HKCU:\Software\MediaPlayer'
$uninstallKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\MediaPlayer'

if (-not $NoAssociations) {
    New-Item -Path (Join-Path $classes $progId) -Force | Out-Null
    Set-Item -LiteralPath (Join-Path $classes $progId) -Value '媒体播放器 音频文件'
    New-Item -Path (Join-Path $classes "$progId\DefaultIcon") -Force | Out-Null
    Set-Item -LiteralPath (Join-Path $classes "$progId\DefaultIcon") -Value "$installedExe,0"
    New-Item -Path (Join-Path $classes "$progId\shell\open\command") -Force | Out-Null
    Set-Item -LiteralPath (Join-Path $classes "$progId\shell\open\command") -Value ('"{0}" "%1"' -f $installedExe)

    New-Item -Path (Join-Path $classes 'Applications\MediaPlayer.exe\shell\open\command') -Force | Out-Null
    Set-Item -LiteralPath (Join-Path $classes 'Applications\MediaPlayer.exe\shell\open\command') -Value ('"{0}" "%1"' -f $installedExe)
    New-ItemProperty -Path (Join-Path $classes 'Applications\MediaPlayer.exe') -Name 'FriendlyAppName' -Value $appName -PropertyType String -Force | Out-Null
    New-Item -Path (Join-Path $classes 'Applications\MediaPlayer.exe\SupportedTypes') -Force | Out-Null
    foreach ($ext in $extensions) {
        New-ItemProperty -Path (Join-Path $classes 'Applications\MediaPlayer.exe\SupportedTypes') -Name $ext -Value '' -PropertyType String -Force | Out-Null
        New-Item -Path (Join-Path $classes "$ext\OpenWithProgids") -Force | Out-Null
        New-ItemProperty -Path (Join-Path $classes "$ext\OpenWithProgids") -Name $progId -Value '' -PropertyType String -Force | Out-Null
    }

    New-Item -Path "$capKey\Capabilities\FileAssociations" -Force | Out-Null
    New-ItemProperty -Path "$capKey\Capabilities" -Name 'ApplicationName' -Value $appName -PropertyType String -Force | Out-Null
    New-ItemProperty -Path "$capKey\Capabilities" -Name 'ApplicationDescription' -Value '纯 NASM x64 Win32 媒体播放器' -PropertyType String -Force | Out-Null
    New-ItemProperty -Path "$capKey\Capabilities" -Name 'ApplicationIcon' -Value "$installedExe,0" -PropertyType String -Force | Out-Null
    foreach ($ext in $extensions) {
        New-ItemProperty -Path "$capKey\Capabilities\FileAssociations" -Name $ext -Value $progId -PropertyType String -Force | Out-Null
    }
    New-Item -Path 'HKCU:\Software\RegisteredApplications' -Force | Out-Null
    Set-ItemProperty -Path 'HKCU:\Software\RegisteredApplications' -Name 'MediaPlayer' -Value 'Software\MediaPlayer\Capabilities'
}

if (-not $NoAssociations) {
    New-Item -Path $uninstallKey -Force | Out-Null
    New-ItemProperty -Path $uninstallKey -Name 'DisplayName' -Value $appName -PropertyType String -Force | Out-Null
    New-ItemProperty -Path $uninstallKey -Name 'DisplayVersion' -Value '2.2' -PropertyType String -Force | Out-Null
    New-ItemProperty -Path $uninstallKey -Name 'Publisher' -Value 'Local' -PropertyType String -Force | Out-Null
    New-ItemProperty -Path $uninstallKey -Name 'InstallLocation' -Value $installFull -PropertyType String -Force | Out-Null
    New-ItemProperty -Path $uninstallKey -Name 'DisplayIcon' -Value "$installedExe,0" -PropertyType String -Force | Out-Null
    $uninstallCommand = '"{0}" -NoProfile -ExecutionPolicy Bypass -File "{1}" -InstallDir "{2}" -RemoveFiles' -f $pwsh, $uninstallInstalled, $installFull
    New-ItemProperty -Path $uninstallKey -Name 'UninstallString' -Value $uninstallCommand -PropertyType ExpandString -Force | Out-Null
    New-ItemProperty -Path $uninstallKey -Name 'NoModify' -Value 1 -PropertyType DWord -Force | Out-Null
    New-ItemProperty -Path $uninstallKey -Name 'NoRepair' -Value 1 -PropertyType DWord -Force | Out-Null
}

if (-not $NoShortcut) {
    $shell = New-Object -ComObject WScript.Shell
    $lnk = Join-Path ([Environment]::GetFolderPath('Programs')) '媒体播放器.lnk'
    $shortcut = $shell.CreateShortcut($lnk)
    $shortcut.TargetPath = $installedExe
    $shortcut.WorkingDirectory = $installFull
    $shortcut.IconLocation = "$installedExe,0"
    $shortcut.Description = $appName
    $shortcut.Save()
    if ($DesktopShortcut) {
        $desktopLnk = Join-Path ([Environment]::GetFolderPath('Desktop')) '媒体播放器.lnk'
        $desktopShortcut = $shell.CreateShortcut($desktopLnk)
        $desktopShortcut.TargetPath = $installedExe
        $desktopShortcut.WorkingDirectory = $installFull
        $desktopShortcut.IconLocation = "$installedExe,0"
        $desktopShortcut.Description = $appName
        $desktopShortcut.Save()
    }
}

Write-Host "已安装到: $installFull"
if (-not $NoShortcut) {
    Write-Host '已创建开始菜单快捷方式。'
}
if (-not $NoAssociations) {
    Write-Host '已注册音频文件“媒体播放器”打开方式；可在“打开方式”中选择它，或到 Windows 默认应用中选择。'
}
