@echo off
setlocal EnableExtensions EnableDelayedExpansion
chcp 65001 >nul 2>&1

REM Double-click this file to install VQEAFEngine onto the PC.
REM Windows shows ONE UAC prompt - click Yes. The MSI is perMachine, so it needs
REM an Administrator token; nothing here can bypass that (and an AI agent session
REM cannot elevate at all, which is why this file exists).

REM Verification is against dist-vqeafengine\VQEAFEngine-1.0.0-x64.build.json,
REM not against one hard-coded feature. A green msiexec exit code proves nothing:
REM a successfully installed package can still carry a stale overlay. Writing the
REM hashes into a receipt at build time keeps this check correct for every future
REM build without being edited to look for one particular fix.

set "REPO=%~dp0"
set "MSI=%REPO%dist-vqeafengine\VQEAFEngine-1.0.0-x64.msi"
set "RECEIPT=%REPO%dist-vqeafengine\VQEAFEngine-1.0.0-x64.build.json"
set "LOG=%REPO%reports\install-from-cmd.log"
set "TARGET=C:\Program Files\VQEAFEngine"

echo ============================================================
echo  VQEAFEngine 1.0.0 - cai dat / install
echo ============================================================
echo.

if not exist "%MSI%" (
    echo [LOI] Khong tim thay MSI:
    echo       %MSI%
    pause
    exit /b 1
)
if not exist "%RECEIPT%" (
    echo [LOI] Khong tim thay build receipt:
    echo       %RECEIPT%
    echo       Chay lai product\vqeafengine\build_release_portable.ps1
    pause
    exit /b 1
)

echo [1/4] Kiem tra goi cai dat doi chieu build receipt...
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$r=Get-Content -LiteralPath '%RECEIPT%' -Raw | ConvertFrom-Json;" ^
  "$msiHash=(Get-FileHash -LiteralPath '%MSI%' -Algorithm SHA256).Hash;" ^
  "Write-Host ('      MSI  sha256 : ' + $msiHash);" ^
  "Write-Host ('      ky vong    : ' + $r.msi.sha256);" ^
  "if($msiHash -ne $r.msi.sha256){ Write-Host '      [LOI] MSI KHONG khop receipt - goi nay khong phai ban vua build.'; exit 9 }" ^
  "Write-Host ('      payload exe : ' + $r.payload.sha256 + '  (' + $r.payload.bytes + ' bytes)');" ^
  "Write-Host '      -- MSI khop receipt.'"
if errorlevel 1 (
    echo.
    echo [LOI] Kiem tra truoc that bai. Dong goi lai truoc khi cai.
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
  "$r=Get-Content -LiteralPath '%RECEIPT%' -Raw | ConvertFrom-Json;" ^
  "$t='%TARGET%';" ^
  "$exe=Join-Path $t 'VQEAFEngine.exe';" ^
  "if(-not (Test-Path -LiteralPath $exe)){ Write-Host '  [LOI] khong thay VQEAFEngine.exe'; exit 1 }" ^
  "$i=Get-Item -LiteralPath $exe;" ^
  "$h=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash;" ^
  "Write-Host ('  exe        : ' + $i.Length + ' bytes  ' + $i.LastWriteTime);" ^
  "Write-Host ('  exe sha256 : ' + $h);" ^
  "Write-Host ('  ky vong    : ' + $r.payload.sha256);" ^
  "if($h -eq $r.payload.sha256){" ^
  "  Write-Host '  -- KHOP: ban tren PC chinh la ban vua dong goi.'" ^
  "} else {" ^
  "  Write-Host '  -- [CANH BAO] KHONG khop: PC dang chay build khac.';" ^
  "  exit 2" ^
  "}"
set "VF=%ERRORLEVEL%"

echo.
echo ============================================================
if "%VF%"=="0" (
    echo  Xong. Mo VQEAFEngine tu Start Menu hoac Desktop.
) else (
    echo  Cai dat xong nhung payload KHONG khop. Xem canh bao o tren.
)
echo  Log: %LOG%
echo ============================================================
echo.
pause
exit /b %VF%
