$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$out = Join-Path $root 'OBJ/uart_tests'
New-Item -ItemType Directory -Force $out | Out-Null
$source = Get-Content -Raw (Join-Path $root 'HWAPP/bsp_uart.c')
$source = [regex]::Replace($source, '(?m)^#include[^\r\n]*', '')
Set-Content (Join-Path $out 'uart_under_test.h') $source -Encoding UTF8
$build = @'
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2019\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /utf-8 /W3 /TC /I OBJ\uart_tests /Fo:OBJ\uart_tests\test.obj /Fe:OBJ\uart_tests\test.exe tests\test_soft_uart.c
if errorlevel 1 exit /b 1
OBJ\uart_tests\test.exe
exit /b %errorlevel%
'@
Set-Content (Join-Path $out 'run.bat') $build -Encoding ASCII
Push-Location $root
try { & cmd.exe /c OBJ\uart_tests\run.bat; if ($LASTEXITCODE -ne 0) { throw 'UART tests failed' } }
finally { Pop-Location }
