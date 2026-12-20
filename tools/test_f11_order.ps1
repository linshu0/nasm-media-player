$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$nasm = '<NASM_EXE>'
$lld = '<LLVM_BIN>/lld-link.exe'
$work = Join-Path $root 'build\verify\f11-order-test'
$imports = Join-Path $root 'build\imports'

if (Test-Path -LiteralPath $work) {
    $resolvedRoot = (Resolve-Path -LiteralPath $root).Path
    $resolvedWork = (Resolve-Path -LiteralPath $work).Path
    if (-not $resolvedWork.StartsWith($resolvedRoot + '\', [StringComparison]::OrdinalIgnoreCase)) {
        throw '顺序隔离目录不在工程目录内'
    }
    Remove-Item -LiteralPath $resolvedWork -Recurse -Force
}
New-Item -Path $work -ItemType Directory -Force | Out-Null

$productObj = Join-Path $work 'mediaplayer_f11_order.obj'
$harnessObj = Join-Path $work 'f11_order_test.obj'
$exe = Join-Path $work 'f11_order_test.exe'
& $nasm '-f' 'win64' '-I' (Join-Path $root 'src') '-o' $productObj (Join-Path $root 'src\mediaplayer.asm')
if ($LASTEXITCODE -ne 0) { throw 'F11 阶段4产品源码汇编失败' }
& $nasm '-f' 'win64' '-I' (Join-Path $root 'src') '-o' $harnessObj (Join-Path $root 'tools\f11_order_test.asm')
if ($LASTEXITCODE -ne 0) { throw 'F11 阶段4顺序夹具汇编失败' }

$libs = @('kernel32', 'user32', 'gdi32', 'gdiplus', 'dwmapi', 'advapi32', 'comdlg32',
    'shell32', 'ole32', 'imm32', 'combase', 'comctl32', 'shlwapi') |
    ForEach-Object { Join-Path $imports "$_.lib" }
$linkArgs = @('/nologo', '/subsystem:windows', '/entry:f11_order_test_entry', '/machine:x64',
    '/nodefaultlib', ('/out:' + $exe), $harnessObj, $productObj) + $libs
& $lld @linkArgs
if ($LASTEXITCODE -ne 0) { throw 'F11 阶段4顺序夹具链接失败' }

$process = Start-Process -FilePath $exe -ArgumentList ('"' + $work + '"') -WorkingDirectory $work -PassThru -Wait -WindowStyle Hidden
if ($process.ExitCode -ne 0) {
    throw "F11 阶段4顺序隔离测试首个失败检查点：$($process.ExitCode)"
}

$historySide = Join-Path $work 'history_ids_v1.dat'
$historyLegacy = Join-Path $work 'history.dat'
if (-not (Test-Path -LiteralPath $historySide -PathType Leaf) -or (Get-Item -LiteralPath $historySide).Length -ne 72) {
    throw 'F11 阶段4历史侧存不是预期的三条 ID 布局'
}
if (-not (Test-Path -LiteralPath $historyLegacy -PathType Leaf) -or (Get-Item -LiteralPath $historyLegacy).Length -ne 24) {
    throw 'F11 阶段4旧历史文件不是兼容 v2 布局'
}
foreach ($name in @('track_ids_v1.dat', 'custom_order.dat', 'custom_ids_v1.dat', 'history.dat', 'history_ids_v1.dat')) {
    $path = Join-Path $work $name
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "F11 阶段4缺少隔离文件：$name" }
    if (Test-Path -LiteralPath ($path + '.tmp')) { throw "F11 阶段4遗留临时文件：$name.tmp" }
}

Write-Host 'F11 custom/history identity: PASS (14 isolated groups; fallback, failure and retry; no user data)'
