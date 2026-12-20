param(
    [string]$Exe = 'dist/MediaPlayer.exe',
    [string]$Arguments = ''
)

# LLDB needs the Python runtime that ships with DSH; otherwise it cannot start on this machine.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$pythonDir = '<LOCAL_PYTHON_DIR>'
$env:PATH = "$pythonDir;$env:PATH"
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
Set-Content -Encoding ASCII $cmdFile ($commands -join "`n")
Push-Location $root
try {
    & '<LLVM_BIN>/lldb.exe' -b -s $cmdFile
} finally {
    Pop-Location
}
