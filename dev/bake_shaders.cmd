@echo off
rem 編譯 qml\shaders 裡的 .hlsl。平常不用執行；只有改了 .hlsl 才需要。也可以指定檔案：bake_shaders.cmd a.hlsl
setlocal
set ROOT=%~dp0..
set TOOL=%ROOT%\build-main\shaderbake.exe
set QT=C:\Qt\6.9.3\msvc2022_64
set PATH=%QT%\bin;%PATH%
if not exist "%TOOL%" (
  call "C:\VSBT\VC\Auxiliary\Build\vcvars64.bat" >nul
  if not exist "%ROOT%\build-main" mkdir "%ROOT%\build-main"
  cl /nologo /std:c++17 /Zc:__cplusplus /permissive- /utf-8 /O2 /MD /EHsc /DUNICODE /I"%QT%\include" /I"%QT%\include\QtCore" /I"%QT%\include\QtGui" /I"%QT%\include\QtCore\6.9.3" /I"%QT%\include\QtCore\6.9.3\QtCore" /I"%QT%\include\QtGui\6.9.3" /I"%QT%\include\QtGui\6.9.3\QtGui" "%~dp0shaderbake\shaderbake.cpp" /Fo"%ROOT%\build-main\shaderbake.obj" /Fe"%TOOL%" /link "%QT%\lib\Qt6Core.lib" "%QT%\lib\Qt6Gui.lib" d3dcompiler.lib || exit /b 1
)
if "%~1"=="" (
  for %%f in ("%ROOT%\qml\shaders\*.hlsl") do "%TOOL%" "%%f" || exit /b 1
) else (
  for %%f in (%*) do "%TOOL%" "%%~f" || exit /b 1
)
