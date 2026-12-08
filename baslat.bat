@echo off
chcp 65001 >nul
set "EXE_PATH=%~dp0qt\build\Desktop_Qt_6_12_0_MinGW_64_bit-Debug\CapsuX.exe"
if exist "%EXE_PATH%" (
    start "" "%EXE_PATH%"
) else (
    echo [HATA] CapsuX.exe bulunamadi: %EXE_PATH%
    pause
)
