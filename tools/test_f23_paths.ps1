$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$llvm = '<LLVM_BIN>'
$nasm = '<NASM_EXE>'
$work = Join-Path $root 'build\verify\f23-path-test'
$imports = Join-Path $root 'build\imports'
New-Item -ItemType Directory -Force -Path $work | Out-Null

$source = Get-Content -LiteralPath (Join-Path $root 'src\mediaplayer.asm') -Raw -Encoding UTF8
$exports = "global path_copy, path_append, build_library_path`nglobal g_path_buf, g_library_path`n"
$testSource = Join-Path $work 'mediaplayer_under_test.asm'
Set-Content -LiteralPath $testSource -Value ($exports + $source) -Encoding utf8NoBOM

$productObj = Join-Path $work 'mediaplayer_under_test.obj'
$harnessObj = Join-Path $work 'f23_path_test.obj'
$exe = Join-Path $work 'f23_path_test.exe'
& $nasm '-f' 'win64' '-I' (Join-Path $root 'src') '-o' $productObj $testSource
if ($LASTEXITCODE -ne 0) { throw 'F23 产品源码测试汇编失败' }
& $nasm '-f' 'win64' '-o' $harnessObj (Join-Path $root 'tools\f23_path_test.asm')
if ($LASTEXITCODE -ne 0) { throw 'F23 路径测试汇编失败' }

$libs = @('kernel32', 'user32', 'gdi32', 'gdiplus', 'dwmapi', 'advapi32', 'comdlg32',
    'shell32', 'ole32', 'imm32', 'combase', 'comctl32', 'shlwapi') |
    ForEach-Object { Join-Path $imports "$_.lib" }
$linkArgs = @('/nologo', '/subsystem:windows', '/entry:f23_test_entry', '/machine:x64',
    '/nodefaultlib', ('/out:' + $exe), $harnessObj, $productObj) + $libs
& (Join-Path $llvm 'lld-link.exe') @linkArgs
if ($LASTEXITCODE -ne 0) { throw 'F23 路径测试链接失败' }

$process = Start-Process -FilePath $exe -PassThru -Wait -WindowStyle Hidden
if ($process.ExitCode -ne 0) { throw "F23 路径测试失败项数：$($process.ExitCode)" }
Write-Host 'F23 path tests: PASS (12 groups)'
