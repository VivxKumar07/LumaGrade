@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cd /d "%~dp0"
rc /nologo app.rc
if errorlevel 1 exit /b 1
cl /nologo /O2 /MT /utf-8 /std:c++17 /EHsc /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN ^
  main.cpp engine.cpp app.res ^
  /Fe:LumaGrade.exe ^
  /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED /MANIFESTINPUT:app.manifest ^
  user32.lib gdi32.lib gdiplus.lib dwmapi.lib shell32.lib ole32.lib advapi32.lib
exit /b %errorlevel%
