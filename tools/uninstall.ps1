[CmdletBinding()]
param(
    [string]$InstallDir = (Join-Path $env:LOCALAPPDATA 'Programs\MediaPlayer'),
    [switch]$RemoveFiles,
    [switch]$RemoveUserData
)

$ErrorActionPreference = 'Continue'

$progId = 'MediaPlayer.AudioFile'
$extensions = @('.mp3', '.wav', '.flac', '.aac', '.m4a', '.ogg', '.wma', '.ape', '.opus', '.aiff', '.aif')

if (Test-Path -LiteralPath 'HKCU:\Software\RegisteredApplications') {
    Remove-ItemProperty -Path 'HKCU:\Software\RegisteredApplications' -Name 'MediaPlayer' -ErrorAction SilentlyContinue
}

foreach ($key in @(
    'HKCU:\Software\MediaPlayer',
    "HKCU:\Software\Classes\$progId",
    'HKCU:\Software\Classes\Applications\MediaPlayer.exe',
    'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\MediaPlayer'
)) {
    if (Test-Path -LiteralPath $key) {
        Remove-Item -LiteralPath $key -Recurse -Force -ErrorAction SilentlyContinue
    }
}

foreach ($ext in $extensions) {
    $openWith = "HKCU:\Software\Classes\$ext\OpenWithProgids"
    if (Test-Path -LiteralPath $openWith) {
        Remove-ItemProperty -Path $openWith -Name $progId -ErrorAction SilentlyContinue
    }
}

foreach ($lnk in @(
    (Join-Path ([Environment]::GetFolderPath('Programs')) '媒体播放器.lnk'),
    (Join-Path ([Environment]::GetFolderPath('Desktop')) '媒体播放器.lnk')
)) {
    if (Test-Path -LiteralPath $lnk) {
        Remove-Item -LiteralPath $lnk -Force -ErrorAction SilentlyContinue
    }
}

if ($RemoveFiles) {
    $installFull = [IO.Path]::GetFullPath($InstallDir).TrimEnd('\')
    if (Test-Path -LiteralPath $installFull) {
        if ($RemoveUserData) {
            Remove-Item -LiteralPath $installFull -Recurse -Force -ErrorAction SilentlyContinue
        } else {
            Get-ChildItem -LiteralPath $installFull -Force -ErrorAction SilentlyContinue | Where-Object {
                $_.Name -notlike '*.dat'
            } | ForEach-Object {
                Remove-Item -LiteralPath $_.FullName -Recurse -Force -ErrorAction SilentlyContinue
            }
            $remaining = @(Get-ChildItem -LiteralPath $installFull -Force -ErrorAction SilentlyContinue)
            if ($remaining.Count -eq 0) {
                Remove-Item -LiteralPath $installFull -Force -ErrorAction SilentlyContinue
            }
        }
    }
}

Write-Host '媒体播放器的开始菜单快捷方式、桌面快捷方式和文件关联已移除。'
if ($RemoveFiles -and -not $RemoveUserData) {
    Write-Host '程序文件已移除；用户数据（*.dat）仍保留在安装目录。'
}
