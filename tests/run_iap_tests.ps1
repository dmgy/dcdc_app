$ErrorActionPreference = 'Stop'
$bootRoot = Split-Path $PSScriptRoot -Parent
$testOut = Join-Path $bootRoot 'OBJ/iap_tests'
New-Item -ItemType Directory -Force -Path $testOut | Out-Null
$source = Get-Content -Raw -LiteralPath (Join-Path $bootRoot 'SWAPP/iap.c')
$source = $source.Split([string[]]@('__asm void MSR_MSP'), [StringSplitOptions]::None)[0]
$source = [regex]::Replace($source, '(?m)^#include[^\r\n]*', '')
Set-Content -LiteralPath (Join-Path $testOut 'iap_under_test.h') -Value $source -Encoding UTF8
$build = @'
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2019\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /utf-8 /W3 /TC /I OBJ\iap_tests /Fo:OBJ\iap_tests\test.obj /Fe:OBJ\iap_tests\test.exe tests\test_iap_failure.c
if errorlevel 1 exit /b 1
OBJ\iap_tests\test.exe
exit /b %errorlevel%
'@
Set-Content -LiteralPath (Join-Path $testOut 'run.bat') -Value $build -Encoding ASCII
Push-Location $bootRoot
try { & cmd.exe /c OBJ\iap_tests\run.bat; if ($LASTEXITCODE -ne 0) { throw 'IAP test failed' } }
finally { Pop-Location }
