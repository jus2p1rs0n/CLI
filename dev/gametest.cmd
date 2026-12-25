@echo off
rem builds and runs the arrow-key game rules on their own (no window)
call "C:\VSBT\VC\Auxiliary\Build\vcvars64.bat" >nul
set QT=C:\Qt\6.9.3\msvc2022_64
set PATH=%QT%\bin;%PATH%
cd /d "%~dp0.."
if not exist build-test mkdir build-test
cl /nologo /std:c++17 /Zc:__cplusplus /permissive- /EHsc /O2 /MD /utf-8 /I%QT%\include /I%QT%\include\QtCore /Fobuild-test\ /Febuild-test\gametest.exe dev\gametest.cpp courtsim.cpp arena.cpp arena_ai.cpp /link /LIBPATH:%QT%\lib Qt6Core.lib || exit /b 1
build-test\gametest.exe %*
