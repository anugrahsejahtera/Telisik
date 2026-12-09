@echo off
rem ALAT PENJUAL - jangan ikut dikirim ke pembeli.
rem Menerbitkan serial TELISIK dari Nomor Mesin pembeli; serial otomatis disalin ke clipboard.
set PATH=C:\msys64\ucrt64\bin;%PATH%
:ulang
echo.
set "NOMOR="
set "CATATAN="
set /p NOMOR=Tempel Nomor Mesin pembeli : 
set /p CATATAN=Nama / WA pembeli (boleh kosong) : 
"%~dp0build\telisik-kunci.exe" serial "%NOMOR%" %CATATAN% > "%TEMP%\telisik_serial.txt"
if errorlevel 1 goto tanya
echo.
type "%TEMP%\telisik_serial.txt"
type "%TEMP%\telisik_serial.txt" | clip
echo.
echo Serial sudah disalin ke clipboard - tinggal tempel di WA pembeli.
echo Tercatat di %USERPROFILE%\TELISIK_RAHASIA\catatan_serial.csv
:tanya
echo.
set "LAGI="
set /p LAGI=Terbitkan serial lain? (y/n) : 
if /i "%LAGI%"=="y" goto ulang
