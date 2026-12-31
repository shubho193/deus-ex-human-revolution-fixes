@echo off
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul || exit /b 1
cl /nologo /LD /MT /O2 /W3 /EHsc- /arch:SSE2 fovmod.cpp /Fe:version.dll /link /DEF:version.def user32.lib kernel32.lib || exit /b 1
del fovmod.obj version.exp version.lib 2>nul
