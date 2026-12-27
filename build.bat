@echo off
rem Builds build\ViSWidescreen.asi. Needs Visual Studio with C++ tools, and SafetyHook v0.8.0:
rem unpack safetyhook-amalgamated-zydis.zip from github.com/cursey/safetyhook/releases into the folder below.
setlocal
cd /d "%~dp0"
set "SH=downloads\safetyhook\safetyhook-amalgamated-zydis\amalgamated-dist"
if not exist "%SH%\safetyhook.cpp" (echo SafetyHook not found in %SH% & exit /b 1)
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist build mkdir build
set "OPT=/nologo /O2 /MT /MP /GS /DNDEBUG /DWIN32_LEAN_AND_MEAN /DNOMINMAX /I"%SH%" /Fobuild\"
rem Zydis and SafetyHook rarely change, so they are only compiled once. Delete build\ to redo them.
if not exist build\Zydis.obj cl %OPT% /c /w /TC "%SH%\Zydis.c" || exit /b 1
if not exist build\safetyhook.obj cl %OPT% /c /w /EHsc /std:c++latest "%SH%\safetyhook.cpp" || exit /b 1
cl %OPT% /c /W4 /external:W0 /external:I"%SH%" /EHsc /std:c++latest src\dllmain.cpp || exit /b 1
link /nologo /MAP:"build\ViSWidescreen.map" /DLL /OUT:"build\ViSWidescreen.asi" build\dllmain.obj build\safetyhook.obj build\Zydis.obj user32.lib || exit /b 1
echo Built build\ViSWidescreen.asi
