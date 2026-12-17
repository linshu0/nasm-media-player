param(
    [string]$Offset,
    [int]$Context = 8
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

function Find-Nasm {
    $candidates = @()
    if ($env:NASM) { $candidates += $env:NASM }
    $candidates += (Join-Path $env:ProgramFiles 'NASM\nasm.exe')
    $x86 = [Environment]::GetEnvironmentVariable('ProgramFiles(x86)')
    if ($x86) { $candidates += (Join-Path $x86 'NASM\nasm.exe') }
    $candidates += 'C:\NASM\nasm.exe'
    foreach ($cand in $candidates) {
        if ($cand -and (Test-Path -LiteralPath $cand)) { return (Resolve-Path -LiteralPath $cand).Path }
    }
    $cmd = Get-Command 'nasm.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($cmd) { return $cmd.Source }
    throw '未找到 NASM。请设置环境变量 NASM 指向 nasm.exe，或把 NASM 加入 PATH。'
}

$nasm = Find-Nasm

if (-not $Offset) {
    $ev = Get-WinEvent -FilterHashtable @{LogName='Application'; Level=2; StartTime=(Get-Date).AddDays(-1)} -ErrorAction SilentlyContinue |
        Where-Object { $_.Message -match 'MediaPlayer\.exe' } |
        Select-Object -First 1
    if (-not $ev) { throw '最近一天没有找到 MediaPlayer.exe 的应用程序崩溃事件' }
    $m = [regex]::Match($ev.Message, '(错误偏移|Fault offset)[：:\s]+0x([0-9A-Fa-f]+)')
    if (-not $m.Success) { throw '事件中没有找到崩溃偏移' }
    $Offset = $m.Groups[2].Value
    Write-Host ("event: {0}" -f $ev.TimeCreated)
}
$offsetValue = [Convert]::ToUInt64(("0x" + ($Offset -replace '^0x', '')), 16)

$listing = Join-Path $root 'build\crash_lookup.lst'
New-Item -ItemType Directory -Force -Path (Join-Path $root 'build') | Out-Null
& $nasm -f win64 -I (Join-Path $root 'src') -l $listing -o (Join-Path $root 'build\crash_lookup.tmp') (Join-Path $root 'src\mediaplayer.asm')
if ($LASTEXITCODE -ne 0) { throw 'NASM 生成列表失败' }

# The PE .text section starts at RVA 0x1000 in this project.
$textRva = 0x1000
if ($offsetValue -lt $textRva) { throw ("崩溃偏移 0x{0:X} 小于 .text RVA 0x1000" -f $offsetValue) }
$target = [int]($offsetValue - $textRva)
Write-Host ("fault RVA: 0x{0:X}  -> text offset: 0x{1:X}" -f $offsetValue, $target)

$lines = Get-Content -LiteralPath $listing -Encoding UTF8
$matches = @()
for ($i = 0; $i -lt $lines.Count; $i++) {
    $m = [regex]::Match($lines[$i], '^\s*\d+\s+([0-9A-Fa-f]{8})\s')
    if ($m.Success) {
        $addr = [Convert]::ToInt32($m.Groups[1].Value, 16)
        $matches += [pscustomobject]@{ Index = $i; Addr = $addr }
    }
}
if ($matches.Count -eq 0) { throw '列表中没有地址行' }
$best = $matches | Where-Object { $_.Addr -le $target } | Sort-Object Addr -Descending | Select-Object -First 1
if (-not $best) { throw '没有匹配到目标地址之前的指令' }
$from = [Math]::Max(0, $best.Index - $Context)
$to = [Math]::Min($lines.Count - 1, $best.Index + $Context)
for ($i = $from; $i -le $to; $i++) {
    $mark = if ($i -eq $best.Index) { '>>' } else { '  ' }
    '{0}{1,5}: {2}' -f $mark, ($i + 1), $lines[$i]
}
