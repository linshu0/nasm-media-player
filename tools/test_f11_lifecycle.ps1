$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$nasm = '<NASM_EXE>'
$lld = '<LLVM_BIN>/lld-link.exe'
$work = Join-Path $root 'build\verify\f11-lifecycle-test'
$imports = Join-Path $root 'build\imports'

if (Test-Path -LiteralPath $work) {
    $resolvedRoot = (Resolve-Path -LiteralPath $root).Path
    $resolvedWork = (Resolve-Path -LiteralPath $work).Path
    if (-not $resolvedWork.StartsWith($resolvedRoot + '\', [StringComparison]::OrdinalIgnoreCase)) {
        throw '生命周期隔离目录不在工程目录内'
    }
    Remove-Item -LiteralPath $resolvedWork -Recurse -Force
}
New-Item -Path $work, (Join-Path $work 'main'), (Join-Path $work 'corrupt'),
    (Join-Path $work 'failure') -ItemType Directory -Force | Out-Null

$productObj = Join-Path $work 'mediaplayer_f11_lifecycle.obj'
$harnessObj = Join-Path $work 'f11_lifecycle_test.obj'
$exe = Join-Path $work 'f11_lifecycle_test.exe'
& $nasm '-f' 'win64' '-I' (Join-Path $root 'src') '-o' $productObj (Join-Path $root 'src\mediaplayer.asm')
if ($LASTEXITCODE -ne 0) { throw 'F11 生命周期产品源码汇编失败' }
& $nasm '-f' 'win64' '-o' $harnessObj (Join-Path $root 'tools\f11_lifecycle_test.asm')
if ($LASTEXITCODE -ne 0) { throw 'F11 生命周期测试夹具汇编失败' }

$libs = @('kernel32', 'user32', 'gdi32', 'gdiplus', 'dwmapi', 'advapi32', 'comdlg32',
    'shell32', 'ole32', 'imm32', 'combase', 'comctl32', 'shlwapi') |
    ForEach-Object { Join-Path $imports "$_.lib" }
$linkArgs = @('/nologo', '/subsystem:windows', '/entry:f11_lifecycle_test_entry', '/machine:x64',
    '/nodefaultlib', ('/out:' + $exe), $harnessObj, $productObj) + $libs
& $lld @linkArgs
if ($LASTEXITCODE -ne 0) { throw 'F11 生命周期测试链接失败' }

$mainIdentity = Join-Path $work 'main\track_ids_v1.dat'
$badIdentity = Join-Path $work 'corrupt\track_ids_v1.dat'
$failIdentity = Join-Path $work 'failure\track_ids_v1.dat'
$sentinel = Join-Path $work 'failure\library.dat'
[IO.File]::WriteAllBytes($badIdentity, [Text.Encoding]::ASCII.GetBytes('MPTRKID1'))
[IO.File]::WriteAllBytes($sentinel, [byte[]](0x4C, 0x49, 0x42, 0x2D, 0x46, 0x31, 0x31))
$badHash = (Get-FileHash -LiteralPath $badIdentity -Algorithm SHA256).Hash
$oldLibraryHash = (Get-FileHash -LiteralPath $sentinel -Algorithm SHA256).Hash

$argLine = @($mainIdentity, $badIdentity, $failIdentity) |
    ForEach-Object { '"' + $_ + '"' }
$process = Start-Process -FilePath $exe -ArgumentList ($argLine -join ' ') -WorkingDirectory $work -PassThru -Wait -WindowStyle Hidden
if ($process.ExitCode -ne 0) {
    throw "F11 生命周期隔离测试首个失败检查点：$($process.ExitCode)"
}

if (-not (Test-Path -LiteralPath $mainIdentity -PathType Leaf) -or
    (Get-Item -LiteralPath $mainIdentity).Length -ne 274480) {
    throw 'F11 主身份册未按固定尺寸落盘'
}
if (Test-Path -LiteralPath ($mainIdentity + '.tmp')) {
    throw 'F11 主身份册遗留 .tmp'
}
if ((Get-FileHash -LiteralPath $badIdentity -Algorithm SHA256).Hash -ne $badHash) {
    throw 'F11 损坏身份册被覆盖'
}
if (-not (Test-Path -LiteralPath $failIdentity -PathType Container)) {
    throw 'F11 保存失败夹具的障碍目录被替换'
}
if ((Get-FileHash -LiteralPath $sentinel -Algorithm SHA256).Hash -ne $oldLibraryHash) {
    throw 'F11 保存失败路径改动了旧曲库哨兵'
}

Write-Host 'F11 identity lifecycle: PASS (9 isolated groups; no user data)'
