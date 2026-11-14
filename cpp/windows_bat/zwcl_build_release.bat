@echo off
setlocal EnableExtensions

set "VSBT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
call "%VSBT%\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1

if not defined QTDIR set "QTDIR=C:\Qt\6.12.0\msvc2022_64"
if not defined FFTW_ROOT set "FFTW_ROOT=C:\devel\fftw"
if not defined SQLite3_ROOT set "SQLite3_ROOT=C:\devel\sqlite3"
if not defined BOOST_ROOT set "BOOST_ROOT=C:\devel\boost"
if not defined MTHOTEL_BASE set "MTHOTEL_BASE=%HOMEDRIVE%%HOMEPATH%\mtxsw\mthotel"
set "PATH=%QTDIR%\bin;%PATH%"
set "INCLUDE=%FFTW_ROOT%\include;%SQLite3_ROOT%\include;%INCLUDE%"
set "LIB=%FFTW_ROOT%\lib;%SQLite3_ROOT%\lib;%LIB%"

set "srcdir=Z:\github_mthotel\MTHotel\cpp"
set "builddir=%MTHOTEL_BASE%\build\mthotel"
set "installdir=%MTHOTEL_BASE%\install\MTHotel"
cmake -S "%srcdir%" -B "%builddir%" -G Ninja -DCMAKE_CXX_COMPILER=cl -DCMAKE_CXX_STANDARD=23 -DBoost_ROOT="%BOOST_ROOT%" -DSQLite3_ROOT="%SQLite3_ROOT%" -DCMAKE_PREFIX_PATH="%QTDIR%;%BOOST_ROOT%;%FFTW_ROOT%" -DCMAKE_INSTALL_PREFIX="%installdir%" -DCMAKE_BUILD_TYPE=Release -DMTHOTEL_WINDOWS_SPLIT_DEPLOYMENT=ON
if errorlevel 1 exit /b 1
cmake --build "%builddir%"
if errorlevel 1 exit /b 1
cmake --install "%builddir%"
if errorlevel 1 exit /b 1
