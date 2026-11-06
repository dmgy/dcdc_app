$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$out = Join-Path $root 'OBJ/modbus_crc_tests'
New-Item -ItemType Directory -Force $out | Out-Null
$source = Get-Content -Raw (Join-Path $root 'SWAPP/modbus.c')
$helper = [regex]::Match($source, '(?s)static uint16_t modbus_crc16\([^}]+}').Value
$send = [regex]::Match($source, '(?s)static void modbus_send\([^}]+}').Value
$receive = [regex]::Match($source, '(?s)static void modbus_process_frame\(uint16_t len\).*?(?=    addr = s_rx_frame\[0\];)').Value
if (!$send -or !$receive) { throw 'Missing production Modbus functions' }
Set-Content (Join-Path $out 'modbus_under_test.h') ($helper + "`n" + $send + "`n" + $receive + "    (void)addr; (void)fc; (void)respond;`n    s_valid++;`n}") -Encoding UTF8
$build = @'
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2019\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /utf-8 /W3 /TC /I OBJ\modbus_crc_tests /Fo:OBJ\modbus_crc_tests\ /Fe:OBJ\modbus_crc_tests\test.exe tests\test_modbus_crc.c SWAPP\ModbusCRC.c
if errorlevel 1 exit /b 1
OBJ\modbus_crc_tests\test.exe
exit /b %errorlevel%
'@
Set-Content (Join-Path $out 'run.bat') $build -Encoding ASCII
Push-Location $root
try { & cmd.exe /c OBJ\modbus_crc_tests\run.bat; if ($LASTEXITCODE -ne 0) { throw 'Modbus CRC tests failed' } }
finally { Pop-Location }
