param(
    [string]$Exe = 'dist/MediaPlayer.exe',
    [string]$Arguments = ''
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

$lldb = $env:LLDB
if (-not $lldb -and $env:LLVM_BIN) {
    $cand = Join-Path $env:LLVM_BIN 'lldb.exe'
    if (Test-Path -LiteralPath $cand) { $lldb = $cand }
}
if (-not $lldb) {
    $cmd = Get-Command 'lldb.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($cmd) { $lldb = $cmd.Source }
}
if (-not $lldb -or -not (Test-Path -LiteralPath $lldb)) {
    throw '未找到 lldb.exe。请设置环境变量 LLDB 或 LLVM_BIN，或把 LLVM 加入 PATH。'
}
if ($env:LLDB_PYTHON_DIR) { $env:PATH = "$env:LLDB_PYTHON_DIR;$env:PATH" }

$cmdFile = Join-Path $env:TEMP 'mediaplayer-lldb.txt'
$commands = @("target create $Exe")
if ($Arguments) { $commands += "settings set target.run-args $Arguments" }
$commands += @(
    'run'
    'register read rip rsp rcx rdx r8 r9'
    'image list -o -f'
    'thread backtrace'
    'quit'
)
Set-Content -Encoding ASCII -LiteralPath $cmdFile -Value ($commands -join "`n")
Push-Location $root
try {
    & $lldb -b -s $cmdFile
} finally {
    Pop-Location
}
