@echo off
setlocal
cd /d "%~dp0.."
if not defined VCToolsInstallDir call "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
where cl >nul 2>nul
if errorlevel 1 exit /b 1
if not exist build mkdir build
if not exist build\tests mkdir build\tests
if not exist dist mkdir dist
python scripts\verify-local-privacy.py
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /MT /EHsc /utf-8 /Ishared tests\local-privacy\main.cpp /Fo:build\tests\privacy.obj /Fe:build\tests\privacy.exe /link user32.lib shell32.lib
if errorlevel 1 exit /b 1
build\tests\privacy.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /MT /EHsc /utf-8 /Ishared tests\skin-format\parse_test.cpp /Fo:build\tests\skin.obj /Fe:build\tests\skin.exe
if errorlevel 1 exit /b 1
build\tests\skin.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /MT /EHsc /utf-8 tests\rig\rig_test.cpp /Fo:build\tests\rig.obj /Fe:build\tests\rig.exe
if errorlevel 1 exit /b 1
build\tests\rig.exe tests\rig\golden.tsv
if errorlevel 1 exit /b 1
rc /nologo /fo build\resource.res windows\resource.rc
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /DWINVER=0x0601 /guard:cf /W3 windows\src\main.cpp build\resource.res /Fo:build\main.obj /Fe:dist\KuroCatLocal.exe /link /SUBSYSTEM:WINDOWS,6.01 /MANIFEST:EMBED /MANIFESTINPUT:windows\app.manifest /DYNAMICBASE /NXCOMPAT /GUARD:CF user32.lib gdi32.lib gdiplus.lib shell32.lib advapi32.lib wtsapi32.lib ole32.lib comdlg32.lib
if errorlevel 1 exit /b 1
dumpbin /imports dist\KuroCatLocal.exe > build\imports.txt
if errorlevel 1 exit /b 1
python scripts\verify-local-privacy.py --imports build\imports.txt
exit /b %ERRORLEVEL%
