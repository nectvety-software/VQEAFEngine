@echo off
setlocal EnableExtensions
chcp 65001 >nul 2>&1

REM ============================================================
REM  VQEAFEngine - nang cap len ban 05/12 va don ban cu
REM
REM  Double-click, bam Yes o UAC. Script se:
REM    1. Kiem tra goi MSI co that su chua ban moi khong
REM    2. Go ban cu (04/12) qua msiexec /X
REM    3. Cai ban moi (05/12) qua msiexec /i
REM    4. Xac minh file da cai: hash exe + text-align:left
REM
REM  Vi sao phai go truoc thay vi cai de: ca hai cung UpgradeCode
REM  (07F07CA9-61EE-453C-8CE9-6C5EFB305E34) nen MajorUpgrade se tu
REM  thay the. Nhung go truoc cho ket qua "sach" va de doc log hon
REM  khi co su co.
REM ============================================================

set "REPO=%~dp0"
set "MSI=%REPO%dist-vqeafengine\VQEAFEngine-1.0.0-x64.msi"
set "LOGDIR=%REPO%reports"
set "OLDGUID={BFFD98D3-E656-423F-9ADB-BCB0C597C8EF}"
set "TARGET=C:\Program Files\VQEAFEngine"
set "STAGE=%REPO%product\vqeafengine\build\app"

if not exist "%LOGDIR%" mkdir "%LOGDIR%"

echo ============================================================
echo  VQEAFEngine - nang cap + don ban cu
echo ============================================================
echo.

if not exist "%MSI%" (
    echo [LOI] Khong thay MSI: %MSI%
    pause & exit /b 1
)

REM ---------- buoc 1: go ban cu ----------
echo [1/4] Go ban cu (neu co)...
reg query "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\%OLDGUID%" >nul 2>&1
if errorlevel 1 (
    echo       Khong thay ban cu trong registry - bo qua.
) else (
    echo       Dang go %OLDGUID% ...
    REM /qb hien thanh tien trinh; /norestart de khong reboot may
    msiexec /X%OLDGUID% /qb /norestart /L*v "%LOGDIR%\uninstall-old.log"
    REM Phai bat ERRORLEVEL ngay: mot lenh echo o giua se reset no ve 0.
    set "URC=%ERRORLEVEL%"
    echo       msiexec /X exit = %URC%
    if not "%URC%"=="0" (
        echo       [CANH BAO] Go that bai. Van tiep tuc cai de - MajorUpgrade se thay the.
    )
)

echo.
echo [2/4] Dong tien trinh dang chay (neu con)...
taskkill /IM VQEAFEngine.exe /F >nul 2>&1
timeout /t 2 /nobreak >nul

REM ---------- buoc 3: cai ban moi ----------
echo [3/4] Cai ban moi (05/12)...
echo.
msiexec /i "%MSI%" /qb /norestart /L*v "%LOGDIR%\install-new.log"
set "RC=%ERRORLEVEL%"
echo.
if not "%RC%"=="0" (
    echo [LOI] Cai that bai, exit = %RC%
    echo       Log: %LOGDIR%\install-new.log
    echo.
    echo       Ma thuong gap: 103/1625 = khong co Admin
    echo                      1603 = loi chung
    pause & exit /b 1
)

REM ---------- buoc 4: xac minh ----------
echo [4/4] Xac minh ban da cai...
echo.
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$t='%TARGET%';" ^
  "$exe=Join-Path $t 'VQEAFEngine.exe';" ^
  "$qss=Join-Path $t 'app\resources\dark_theme.qss';" ^
  "$stage='%STAGE%\resources\dark_theme.qss';" ^
  "if(-not (Test-Path -LiteralPath $exe)){ Write-Host '  [LOI] khong thay exe'; exit 1 }" ^
  "$i=Get-Item -LiteralPath $exe;" ^
  "$h=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash;" ^
  "$WANT='10BD83B48B65DC44760FFBB61713B77B35ABD59246F72E31E3711143E7CB4F4B';" ^
  "Write-Host ('  exe        : ' + $i.Length + ' bytes  ' + $i.LastWriteTime);" ^
  "Write-Host ('  exe sha256 : ' + $h);" ^
  "if($h -eq $WANT){ Write-Host '  ban 05/12  : DUNG' } else { Write-Host '  ban 05/12  : SAI - exe khong phai ban moi' }" ^
  "if(Test-Path -LiteralPath $qss){" ^
  "  $s=Get-Content -LiteralPath $qss -Raw;" ^
  "  Write-Host ('  can trai   : ' + ($s -match '#SidebarButton,\s*#SidebarUtility\s*\{[^}]*text-align:left'));" ^
  "  if(Test-Path -LiteralPath $stage){" ^
  "    Write-Host ('  qss == stage: ' + ((Get-FileHash -LiteralPath $stage -Algorithm SHA256).Hash -eq (Get-FileHash -LiteralPath $qss -Algorithm SHA256).Hash));" ^
  "  }" ^
  "} else { Write-Host '  [LOI] khong thay dark_theme.qss' }" ^
  "Write-Host '';" ^
  "Write-Host '  Bo goc 4 goc nam trong exe - mo app de xem.';"

echo.
echo ============================================================
echo  Xong. Ban cu da go, ban moi da cai.
echo  Log: %LOGDIR%\uninstall-old.log, %LOGDIR%\install-new.log
echo ============================================================
pause
