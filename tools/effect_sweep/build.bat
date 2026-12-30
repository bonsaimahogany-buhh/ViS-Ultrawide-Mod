@echo off
rem Builds build\ViSSweep.asi, the test tool described in sweep.cpp. Run the project's build.bat first.
setlocal
cd /d "%~dp0..\.."
set "SH=downloads\safetyhook\safetyhook-amalgamated-zydis\amalgamated-dist"
if not exist build\safetyhook.obj (echo Run build.bat first & exit /b 1)
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cl /nologo /O2 /MT /DNDEBUG /DWIN32_LEAN_AND_MEAN /DNOMINMAX /I"%SH%" /Fobuild\ /c /W4 /external:W0 /external:I"%SH%" /EHsc /std:c++latest tools\effect_sweep\sweep.cpp || exit /b 1
link /nologo /DLL /OUT:build\ViSSweep.asi build\sweep.obj build\safetyhook.obj build\Zydis.obj user32.lib || exit /b 1
echo Built build\ViSSweep.asi
