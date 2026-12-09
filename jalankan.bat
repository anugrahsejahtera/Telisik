@echo off
rem Menjalankan TELISIK dari folder build (memakai DLL Qt dari MSYS2)
set PATH=C:\msys64\ucrt64\bin;%PATH%
start "" "%~dp0build\telisik.exe" %*