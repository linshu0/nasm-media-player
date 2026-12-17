param(
    [switch]$GenerateData
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$imports = Join-Path $root 'build\imports'

function Find-LlvmBin {
    if ($env:LLVM_BIN -and (Test-Path -LiteralPath (Join-Path $env:LLVM_BIN 'lld-link.exe'))) {
        return (Resolve-Path -LiteralPath $env:LLVM_BIN).Path
    }
    $candidates = @(
        (Join-Path $env:ProgramFiles 'LLVM\bin'),
        'C:\LLVM\bin'
    )
    $localPrograms = Join-Path $env:LOCALAPPDATA 'Programs\LLVM\bin'
    if ($localPrograms) { $candidates += $localPrograms }
    foreach ($cand in $candidates) {
        if ($cand -and (Test-Path -LiteralPath (Join-Path $cand 'lld-link.exe'))) { return $cand }
    }
    $cmd = Get-Command 'lld-link.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($cmd) { return (Split-Path -Parent $cmd.Source) }
    throw '未找到 LLVM 工具链（lld-link.exe）。请设置环境变量 LLVM_BIN 指向 LLVM 的 bin 目录，或把 LLVM 加入 PATH。'
}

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

$llvm = Find-LlvmBin
$nasm = Find-Nasm
$env:LLVM_BIN = $llvm

if (-not (Test-Path -LiteralPath (Join-Path $imports 'kernel32.lib'))) {
    & (Join-Path $root 'tools\gen_imports.ps1')
    if ($LASTEXITCODE -ne 0) { throw '导入库生成失败' }
}

if ($GenerateData) {
    $python = $env:PYTHON
    if (-not $python) {
        $cmd = Get-Command 'python.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($cmd) { $python = $cmd.Source }
    }
    if (-not $python) {
        throw '需要 Python 3 运行 tools\gen_data.py；请设置 PYTHON 或把 python 加入 PATH。'
    }
    & $python (Join-Path $root 'tools\gen_data.py')
    if ($LASTEXITCODE -ne 0) { throw '生成 src\data.inc 失败' }
}

New-Item -ItemType Directory -Force -Path (Join-Path $root 'build'), (Join-Path $root 'dist') | Out-Null

$nasmArgs = @('-f', 'win64', '-g', '-F', 'cv8', '-I', (Join-Path $root 'src'), '-o', (Join-Path $root 'build\mediaplayer.obj'), '-l', (Join-Path $root 'build\mediaplayer.lst'), (Join-Path $root 'src\mediaplayer.asm'))
& $nasm @nasmArgs
if ($LASTEXITCODE -ne 0) { throw 'NASM 汇编失败' }

$resource = Join-Path $root 'build\app.res'
Push-Location (Join-Path $root 'res')
try {
    & (Join-Path $llvm 'llvm-rc.exe') '/FO' $resource 'app.rc'
    if ($LASTEXITCODE -ne 0) { throw '资源编译失败' }
} finally {
    Pop-Location
}

$libs = @('kernel32', 'user32', 'gdi32', 'gdiplus', 'dwmapi', 'advapi32', 'comdlg32', 'shell32', 'ole32', 'imm32', 'combase', 'comctl32', 'shlwapi') | ForEach-Object { Join-Path $imports "$_.lib" }
$exe = Join-Path $root 'dist\MediaPlayer.exe'
$linkArgs = @('/nologo', '/subsystem:windows', '/entry:Entry', '/machine:x64', '/nodefaultlib', '/debug', ('/pdb:' + (Join-Path $root 'build\MediaPlayer.pdb')), ('/map:' + (Join-Path $root 'build\MediaPlayer.map')), ('/out:' + $exe), (Join-Path $root 'build\mediaplayer.obj'), $resource) + $libs
& (Join-Path $llvm 'lld-link.exe') @linkArgs
if ($LASTEXITCODE -ne 0) { throw 'LLD 链接失败' }

# 可选：字体文件不随仓库分发；把 TTF/OTF 放进 assets\fonts 后构建会自动复制到 dist\assets\fonts
$fontsDir = Join-Path $root 'assets\fonts'
if (Test-Path -LiteralPath $fontsDir) {
    $fonts = @(Get-ChildItem -LiteralPath $fontsDir -Filter '*.ttf' -File -ErrorAction SilentlyContinue)
    if ($fonts.Count -gt 0) {
        New-Item -ItemType Directory -Force -Path (Join-Path $root 'dist\assets\fonts') | Out-Null
        $fonts | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $root 'dist\assets\fonts') -Force }
    }
}

# 可选：BASS DLL 不随仓库分发；设置 BASS_DIR 指向包含 bass.dll 等文件的目录即可在构建时复制
if ($env:BASS_DIR -and (Test-Path -LiteralPath $env:BASS_DIR)) {
    foreach ($name in @('bass.dll', 'bassflac.dll', 'bass_aac.dll', 'bass_fx.dll')) {
        $src = Join-Path $env:BASS_DIR $name
        if (Test-Path -LiteralPath $src) { Copy-Item -LiteralPath $src -Destination (Join-Path $root 'dist') -Force }
    }
}

Write-Host "BUILT $exe ($([Math]::Round((Get-Item $exe).Length / 1KB, 1)) KB)"
