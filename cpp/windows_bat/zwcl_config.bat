@echo off

set "VSBT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
if not defined QTDIR set "QTDIR=C:\Qt\6.12.0\msvc2022_64"
if not defined FFTW_ROOT set "FFTW_ROOT=C:\devel\fftw"
if not defined SQLite3_ROOT set "SQLite3_ROOT=C:\devel\sqlite3"
if not defined MTHOTEL_BASE set "MTHOTEL_BASE=%HOMEDRIVE%%HOMEPATH%\mtxsw\mthotel"

exit /b 0
