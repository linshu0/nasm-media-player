$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$imp = Join-Path $root 'build\imports'
New-Item -ItemType Directory -Force -Path $imp | Out-Null

$llvm = $env:LLVM_BIN
if (-not $llvm -or -not (Test-Path -LiteralPath (Join-Path $llvm 'llvm-readobj.exe'))) {
    $cmd = Get-Command 'llvm-readobj.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($cmd) { $llvm = Split-Path -Parent $cmd.Source }
}
if (-not $llvm -or -not (Test-Path -LiteralPath (Join-Path $llvm 'llvm-readobj.exe'))) {
    throw '未找到 llvm-readobj.exe。请设置环境变量 LLVM_BIN 指向 LLVM 的 bin 目录，或把 LLVM 加入 PATH。'
}

$readobj = Join-Path $llvm 'llvm-readobj.exe'
$dlltool = Join-Path $llvm 'llvm-dlltool.exe'
$systemRoot = $env:SystemRoot
if (-not $systemRoot) { $systemRoot = 'C:\Windows' }

$dlls = @('kernel32', 'user32', 'gdi32', 'gdiplus', 'dwmapi', 'advapi32', 'comdlg32', 'shell32', 'ole32', 'imm32', 'combase', 'comctl32', 'shlwapi')
foreach ($dll in $dlls) {
    $dllPath = Join-Path $systemRoot "System32\$dll.dll"
    if (-not (Test-Path -LiteralPath $dllPath)) { Write-Host "missing $dll"; continue }
    $names = & $readobj --coff-exports $dllPath 2>$null |
        Select-String '^\s+Name:\s+(.+?)\s*$' |
        ForEach-Object { $_.Matches[0].Groups[1].Value.Trim() } |
        Where-Object { $_ -and $_ -notmatch '\s' } |
        Sort-Object -Unique
    if (-not $names) { Write-Host "no exports for $dll"; continue }
    $def = "LIBRARY $dll.dll`nEXPORTS`n" + (($names | ForEach-Object { "    $_" }) -join "`n") + "`n"
    $defPath = Join-Path $imp "$dll.def"
    Set-Content -Encoding ASCII -LiteralPath $defPath -Value $def
    & $dlltool -m i386:x86-64 -d $defPath -l (Join-Path $imp "$dll.lib") 2>$null
    if ($LASTEXITCODE -ne 0) { throw "failed to build $dll import library" }
    Write-Host ("{0}: {1} exports" -f $dll, $names.Count)
}
