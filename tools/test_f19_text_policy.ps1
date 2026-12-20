$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$nasm = '<NASM_EXE>'
$lld = '<LLVM_BIN>/lld-link.exe'
$out = Join-Path $root 'build\verify\f19-isolated'

if (Test-Path -LiteralPath $out) {
    Remove-Item -LiteralPath $out -Recurse -Force
}
New-Item -ItemType Directory -Path $out | Out-Null

$asm = Join-Path $root 'tools\f19_text_policy_test.asm'
$obj = Join-Path $out 'f19_text_policy_test.obj'
$exe = Join-Path $out 'f19_text_policy_test.exe'
& $nasm '-f' 'win64' '-I' (Join-Path $root 'src') '-o' $obj $asm
if ($LASTEXITCODE -ne 0) { throw 'F-19 定向夹具汇编失败' }

$kernel32 = Join-Path $root 'build\imports\kernel32.lib'
& $lld '/nologo' '/subsystem:console' '/entry:test_entry' '/machine:x64' '/nodefaultlib' ('/out:' + $exe) $obj $kernel32
if ($LASTEXITCODE -ne 0) { throw 'F-19 定向夹具链接失败' }

& $exe
if ($LASTEXITCODE -ne 0) { throw "F-19 定向夹具第 $LASTEXITCODE 项失败" }
Write-Host 'F-19 isolated text/path policy: 16/16 passed'
