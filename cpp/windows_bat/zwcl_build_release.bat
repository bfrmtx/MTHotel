@echo off
setlocal EnableExtensions

call "%~dp0zwcl_config.bat"
if errorlevel 1 exit /b 1

call "%VSBT%\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1

if not defined BOOST_ROOT set "BOOST_ROOT=C:\devel\boost"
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

:deploy_prompt
setlocal EnableDelayedExpansion
set "deploy_answer="
set /p "deploy_answer=Do you want to deploy now [Y/n] "
if not defined deploy_answer (endlocal & goto deploy)
if /i "!deploy_answer!"=="y" (endlocal & goto deploy)
if /i "!deploy_answer!"=="n" (endlocal & exit /b 0)
echo Please enter Y or N.
endlocal
goto deploy_prompt

:deploy
call "%~dp0zwcl_deploy_release.bat"
exit /b %errorlevel%
