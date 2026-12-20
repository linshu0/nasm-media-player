$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$nasm = '<NASM_EXE>'
$lld = '<LLVM_BIN>/lld-link.exe'
$work = Join-Path $root 'build\verify\f11-identity-test'
$imports = Join-Path $root 'build\imports'

if (Test-Path -LiteralPath $work) {
    $resolvedRoot = (Resolve-Path -LiteralPath $root).Path
    $resolvedWork = (Resolve-Path -LiteralPath $work).Path
    if (-not $resolvedWork.StartsWith($resolvedRoot + '\', [StringComparison]::OrdinalIgnoreCase)) {
        throw '隔离测试目录不在工程目录内'
    }
    Remove-Item -LiteralPath $resolvedWork -Recurse -Force
}
New-Item -ItemType Directory -Path $work | Out-Null

$productObj = Join-Path $work 'mediaplayer_f11.obj'
$harnessObj = Join-Path $work 'f11_identity_test.obj'
$exe = Join-Path $work 'f11_identity_test.exe'
& $nasm '-f' 'win64' '-I' (Join-Path $root 'src') '-o' $productObj (Join-Path $root 'src\mediaplayer.asm')
if ($LASTEXITCODE -ne 0) { throw 'F11 产品源码汇编失败' }
& $nasm '-f' 'win64' '-I' (Join-Path $root 'src') '-o' $harnessObj (Join-Path $root 'tools\f11_identity_test.asm')
if ($LASTEXITCODE -ne 0) { throw 'F11 身份册测试夹具汇编失败' }

$libs = @('kernel32', 'user32', 'gdi32', 'gdiplus', 'dwmapi', 'advapi32', 'comdlg32',
    'shell32', 'ole32', 'imm32', 'combase', 'comctl32', 'shlwapi') |
    ForEach-Object { Join-Path $imports "$_.lib" }
$linkArgs = @('/nologo', '/subsystem:windows', '/entry:f11_test_entry', '/machine:x64',
    '/nodefaultlib', ('/out:' + $exe), $harnessObj, $productObj) + $libs
& $lld @linkArgs
if ($LASTEXITCODE -ne 0) { throw 'F11 身份册测试链接失败' }

$process = Start-Process -FilePath $exe -WorkingDirectory $work -PassThru -Wait -WindowStyle Hidden
if ($process.ExitCode -ne 0) {
    throw "F11 身份册测试失败项数：$($process.ExitCode)"
}

$dat = Join-Path $work 'identity_roundtrip_v1.dat'
if ((Get-Item -LiteralPath $dat).Length -ne 274480) {
    throw 'F11 往返文件尺寸不符'
}
if (Test-Path -LiteralPath ($dat + '.tmp')) {
    throw 'F11 往返遗留 .tmp 文件'
}
Write-Host 'F11 identity core: PASS (12 groups, isolated roundtrip)'
