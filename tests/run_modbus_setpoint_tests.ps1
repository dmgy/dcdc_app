$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$out = Join-Path $root 'OBJ/modbus_setpoint_tests'
New-Item -ItemType Directory -Force $out | Out-Null
$source = Get-Content -Raw (Join-Path $root 'SWAPP/modbus.c')
$source = $source -replace '#include "../HWAPP/bsp_systemtick.h"', ''
Set-Content (Join-Path $out 'modbus_under_test.h') $source -Encoding UTF8
$build = @'
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2019\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /utf-8 /W3 /TC /I SWAPP /I OBJ\modbus_setpoint_tests /Fo:OBJ\modbus_setpoint_tests\ /Fe:OBJ\modbus_setpoint_tests\test.exe tests\test_modbus_setpoints.c SWAPP\ModbusCRC.c
if errorlevel 1 exit /b 1
OBJ\modbus_setpoint_tests\test.exe
exit /b %errorlevel%
'@
Set-Content (Join-Path $out 'run.bat') $build -Encoding ASCII
Push-Location $root
try { & cmd.exe /c OBJ\modbus_setpoint_tests\run.bat; if ($LASTEXITCODE -ne 0) { throw 'Modbus setpoint tests failed' } }
finally { Pop-Location }
