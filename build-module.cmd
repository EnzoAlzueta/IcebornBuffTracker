@echo off
setlocal
cd /d "%~dp0"
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "BUFF_VS=%%i"
if not defined BUFF_VS exit /b 1
call "%BUFF_VS%\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1
if not exist build\hud-candidate mkdir build\hud-candidate
pushd build\hud-candidate || exit /b 1
cl /nologo /W4 /WX /MT /O2 /EHsc /std:c++20 /utf-8 /LD ..\..\src\module.cpp /Fe:buff_tracker.dll || exit /b 1
cl /nologo /W4 /WX /MT /O2 /EHsc /std:c++20 /utf-8 ..\..\tests\hud_timers.cpp /Fe:hud_timers_test.exe || exit /b 1
hud_timers_test.exe || exit /b 1
popd
python -B -m unittest discover -s tests
exit /b %errorlevel%
