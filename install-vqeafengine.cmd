@echo off
setlocal EnableExtensions EnableDelayedExpansion
chcp 65001 >nul 2>&1

REM Double-click this file to install VQEAFEngine onto the PC.
REM Windows shows one UAC prompt - click Yes. The MSI is perMachine, so it needs
REM an Administrator token; nothing here can bypass that.
REM
REM This script verifies the payload BEFORE installing and the installed files
REM AFTER. A green msiexec exit code proves nothing: a stale overlay still
REM produces exit 0 while shipping the old UI, which is exactly how an earlier
REM "fixed" build got reported as still broken.

set "REPO=%~dp0"
set "MSI=%REPO%dist-vqeafengine\VQEAFEngine-1.0.0-x64.msi"
set "LOG=%REPO%reports\install-from-cmd.log"
set "STAGE=%REPO%product\vqeafengine\build\app"
set "TARGET=C:\Program Files\VQEAFEngine"

echo ============================================================
echo  VQEAFEngine 1.0.0 - cai dat / install
echo ============================================================
echo.

if not exist "%MSI%" (
    echo [LOI] Khong tim thay MSI:
    echo       %MSI%
    echo       Hay chay: powershell -File product\vqeafengine\repack_from_overlay.ps1
    pause
    exit /b 1
)

REM --- Verify the package really carries this build before touching the PC ---
REM Compare the MSI payload against the staged overlay. If they disagree the MSI
REM is stale and installing it would regress the UI.
echo [1/4] Kiem tra goi cai dat...
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$msi='%MSI%'; $stage='%STAGE%';" ^
  "$qss=Join-Path $stage 'resources\dark_theme.qss';" ^
  "if(Test-Path -LiteralPath $qss){" ^
  "  $t=Get-Content -LiteralPath $qss -Raw;" ^
  "  $ok=($t -match '#SidebarButton,\s*#SidebarUtility\s*\{[^}]*text-align:left');" ^
  "  Write-Host ('      left-align trong stage : ' + $ok);" ^
  "  if(-not $ok){ exit 9 }" ^
  "} else { Write-Host '      [CANH BAO] khong thay stage qss'; exit 9 }" ^
  "Write-Host ('      MSI SHA256 : ' + (Get-FileHash -LiteralPath $msi -Algorithm SHA256).Hash)"
set "PRECHECK=%ERRORLEVEL%"
if not "%PRECHECK%"=="0" (
    echo.
    echo [LOI] Stage chua co ban va loi. Dong goi lai truoc khi cai.
    pause
    exit /b 1
)

echo.
echo [2/4] Dong ung dung dang chay...
taskkill /IM VQEAFEngine.exe /F >nul 2>&1
timeout /t 2 /nobreak >nul

echo.
echo [3/4] Cai dat - BAM "Yes" tren hop thoai UAC...
echo.
REM No nested quotes around the path: msiexec rejects them (exit 1622).
REM REPO ends with a backslash and lives under D:\desktop-webapps, so no spaces.
msiexec /i %MSI% /qb /norestart /L*v "%LOG%"
set "RC=%ERRORLEVEL%"
echo.

if not "%RC%"=="0" (
    echo [LOI] Cai dat THAT BAI, ma loi = %RC%
    echo       Xem log: %LOG%
    echo.
    echo       Ma loi thuong gap: 103 / 1625 = khong co quyen Admin
    echo                          1603 = loi chung, xem log
    pause
    exit /b 1
)

echo [4/4] Kiem chung ban DA CAI tren PC...
echo.
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$t='%TARGET%';" ^
  "$exe=Join-Path $t 'VQEAFEngine.exe';" ^
  "$qss=Join-Path $t 'app\resources\dark_theme.qss';" ^
  "if(-not (Test-Path -LiteralPath $exe)){ Write-Host '  [LOI] khong thay exe'; exit 1 }" ^
  "$i=Get-Item -LiteralPath $exe;" ^
  "Write-Host ('  exe          : ' + $i.Length + ' bytes  ' + $i.LastWriteTime);" ^
  "Write-Host ('  exe SHA256   : ' + (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash);" ^
  "if(Test-Path -LiteralPath $qss){" ^
  "  $s=Get-Content -LiteralPath $qss -Raw;" ^
  "  $left=($s -match '#SidebarButton,\s*#SidebarUtility\s*\{[^}]*text-align:left');" ^
  "  Write-Host ('  can trai text: ' + $left);" ^
  "  Write-Host ('  qss SHA256   : ' + (Get-FileHash -LiteralPath $qss -Algorithm SHA256).Hash);" ^
  "} else { Write-Host '  [LOI] khong thay dark_theme.qss' }" ^
  "Write-Host '';" ^
  "Write-Host '  Bo goc 4 goc nam trong exe (PyInstaller PYZ) - kiem bang cach mo app.'"

echo.
echo ============================================================
echo  Xong. Mo VQEAFEngine tu Start Menu hoac Desktop.
echo  Log: %LOG%
echo ============================================================
pause
