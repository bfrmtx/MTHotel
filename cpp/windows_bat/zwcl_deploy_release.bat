@echo off
setlocal EnableExtensions

set "VSBT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
call "%VSBT%\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1

if not defined QTDIR set "QTDIR=C:\Qt\6.12.0\msvc2022_64"
if not defined FFTW_ROOT set "FFTW_ROOT=C:\devel\fftw"
if not defined SQLite3_ROOT set "SQLite3_ROOT=C:\devel\sqlite3"
if not defined MTHOTEL_BASE set "MTHOTEL_BASE=%HOMEDRIVE%%HOMEPATH%\mtxsw\mthotel"
set "installdir=%MTHOTEL_BASE%\install\MTHotel"
set "ziproot=%MTHOTEL_BASE%\mthotel_zip_dir"
set "deploydir=%ziproot%\mthotel"
set "zipfile=%MTHOTEL_BASE%\mthotel.zip"
set "windeployqt=%QTDIR%\bin\windeployqt.exe"
if not exist "%windeployqt%" set "windeployqt=%QTDIR%\bin\windeployqt6.exe"
if not exist "%windeployqt%" (
    echo windeployqt not found in "%QTDIR%\bin".
    exit /b 1
)
if not exist "%installdir%\libexec\qt.conf" (
    echo Split deployment not found in "%installdir%". Build and install first.
    exit /b 1
)
for /R "%installdir%\bin" %%f in (*.dll) do (
    if exist "%%~ff" (
        echo Old DLL found: "%%~ff". Use a clean install directory before deploying.
        exit /b 1
    )
)
if exist "%deploydir%" (
    echo Deployment destination already exists: "%deploydir%"
    echo Move or remove that destination before deploying again.
    exit /b 1
)
if exist "%zipfile%" (
    echo Archive already exists: "%zipfile%"
    echo Move or remove that archive before deploying again.
    exit /b 1
)
set "zipper=C:\Program Files\7-Zip\7z.exe"
if not exist "%zipper%" (
    echo 7-Zip not found at "%zipper%".
    exit /b 1
)
if not exist "%FFTW_ROOT%\bin\fftw3.dll" (
    echo FFTW runtime not found: "%FFTW_ROOT%\bin\fftw3.dll"
    exit /b 1
)
if not exist "%SQLite3_ROOT%\bin\sqlite3.dll" (
    echo SQLite runtime not found: "%SQLite3_ROOT%\bin\sqlite3.dll"
    exit /b 1
)

mkdir "%deploydir%"
if errorlevel 1 exit /b 1
xcopy /E /I /Y "%installdir%\*" "%deploydir%\"
if errorlevel 1 exit /b 1
if not exist "%deploydir%\lib" mkdir "%deploydir%\lib"
if errorlevel 1 exit /b 1
copy /Y "%FFTW_ROOT%\bin\fftw3.dll" "%deploydir%\lib\" >nul
if errorlevel 1 exit /b 1
copy /Y "%SQLite3_ROOT%\bin\sqlite3.dll" "%deploydir%\lib\" >nul
if errorlevel 1 exit /b 1

set "PATH=%deploydir%\lib;%QTDIR%\bin;%PATH%"
for %%f in (tsplotter pstplotter xy_plotter cal-plot ats2survey_gui) do (
    if not exist "%deploydir%\libexec\%%f.exe" (
        echo Qt executable missing: "%deploydir%\libexec\%%f.exe"
        exit /b 1
    )
    "%windeployqt%" --release --compiler-runtime --no-translations --dir "%deploydir%\lib" --libdir "%deploydir%\lib" --plugindir "%deploydir%\lib\plugins" "%deploydir%\libexec\%%f.exe"
    if errorlevel 1 exit /b 1
)
for %%d in (Qt6OpenGL.dll Qt6OpenGLWidgets.dll Qt6PrintSupport.dll Qt6Xml.dll Qt6SvgWidgets.dll Qt6Svg.dll) do (
    if not exist "%QTDIR%\bin\%%d" (
        echo Required Qt module missing: "%QTDIR%\bin\%%d"
        exit /b 1
    )
    copy /Y "%QTDIR%\bin\%%d" "%deploydir%\lib\%%d" >nul
    if errorlevel 1 exit /b 1
)
"%zipper%" a -tzip "%zipfile%" "%deploydir%" -mx=9 -mmt
if errorlevel 1 exit /b 1
echo Deployment completed: "%deploydir%"
echo Archive created: "%zipfile%"
exit /b 0
