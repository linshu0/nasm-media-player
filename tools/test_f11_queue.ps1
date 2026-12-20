$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$nasm = '<NASM_EXE>'
$lld = '<LLVM_BIN>/lld-link.exe'
$work = Join-Path $root 'build\verify\f11-queue-test'
$imports = Join-Path $root 'build\imports'

if (Test-Path -LiteralPath $work) {
    $resolvedRoot = (Resolve-Path -LiteralPath $root).Path
    $resolvedWork = (Resolve-Path -LiteralPath $work).Path
    if (-not $resolvedWork.StartsWith($resolvedRoot + '\', [StringComparison]::OrdinalIgnoreCase)) {
        throw '队列隔离目录不在工程目录内'
    }
    Remove-Item -LiteralPath $resolvedWork -Recurse -Force
}
New-Item -Path $work -ItemType Directory -Force | Out-Null

$productObj = Join-Path $work 'mediaplayer_f11_queue.obj'
$harnessObj = Join-Path $work 'f11_queue_test.obj'
$exe = Join-Path $work 'f11_queue_test.exe'
& $nasm '-f' 'win64' '-I' (Join-Path $root 'src') '-o' $productObj (Join-Path $root 'src\mediaplayer.asm')
if ($LASTEXITCODE -ne 0) { throw 'F11 阶段3产品源码汇编失败' }
& $nasm '-f' 'win64' '-I' (Join-Path $root 'src') '-o' $harnessObj (Join-Path $root 'tools\f11_queue_test.asm')
if ($LASTEXITCODE -ne 0) { throw 'F11 阶段3队列夹具汇编失败' }

$libs = @('kernel32', 'user32', 'gdi32', 'gdiplus', 'dwmapi', 'advapi32', 'comdlg32',
    'shell32', 'ole32', 'imm32', 'combase', 'comctl32', 'shlwapi') |
    ForEach-Object { Join-Path $imports "$_.lib" }
$linkArgs = @('/nologo', '/subsystem:windows', '/entry:f11_queue_test_entry', '/machine:x64',
    '/nodefaultlib', ('/out:' + $exe), $harnessObj, $productObj) + $libs
& $lld @linkArgs
if ($LASTEXITCODE -ne 0) { throw 'F11 阶段3队列夹具链接失败' }

$process = Start-Process -FilePath $exe -ArgumentList ('"' + $work + '"') -WorkingDirectory $work -PassThru -Wait -WindowStyle Hidden
if ($process.ExitCode -ne 0) {
    throw "F11 阶段3队列隔离测试首个失败检查点：$($process.ExitCode)"
}

$side = Join-Path $work 'queue_ids_v1.dat'
$legacy = Join-Path $work 'queue.dat'
if (-not (Test-Path -LiteralPath $side -PathType Leaf) -or (Get-Item -LiteralPath $side).Length -ne 48) {
    throw 'F11 阶段3清库后侧存不是新代空队列'
}
if (-not (Test-Path -LiteralPath $legacy -PathType Leaf) -or (Get-Item -LiteralPath $legacy).Length -ne 16) {
    throw 'F11 阶段3清库后旧队列不是兼容空 v3 文件'
}
foreach ($path in @($side, $legacy, (Join-Path $work 'track_ids_v1.dat'))) {
    if (Test-Path -LiteralPath ($path + '.tmp')) { throw 'F11 阶段3队列隔离目录遗留 .tmp' }
}

Write-Host 'F11 queue identity: PASS (6 isolated groups; fallback and failure paths; no user data)'
