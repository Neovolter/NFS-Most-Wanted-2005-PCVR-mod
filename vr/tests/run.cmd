@echo off
setlocal
cd /d "%~dp0.."
set "VCDIR="
if exist "C:\Program Files (x86)\Microsoft Visual Studio\2017\BuildTools\VC\Auxiliary\Build\vcvars32.bat" set "VCDIR=C:\Program Files (x86)\Microsoft Visual Studio\2017\BuildTools\VC\Auxiliary\Build"
if not defined VCDIR if exist "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" set "VCDIR=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build"
if not defined VCDIR if exist "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" set "VCDIR=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build"
if not defined VCDIR if exist "C:\Program Files\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat" set "VCDIR=C:\Program Files\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build"
if not defined VCDIR (
    echo vcvars32.bat not found - install Visual Studio Build Tools
    exit /b 1
)
call "%VCDIR%\vcvars32.bat" >nul || exit /b 1
if not exist obj\tests mkdir obj\tests
if exist "..\drivermod\driver-runtime.bin" (
    cl /nologo /EHsc /std:c++17 /MT /W3 /D_CRT_SECURE_NO_WARNINGS /Foobj\tests\ /Feobj\tests\custom_driver_tests.exe tests\custom_driver_tests.cpp || exit /b 1
    obj\tests\custom_driver_tests.exe || exit /b 1
) else (
    echo SKIP custom_driver_tests: generated driver-runtime.bin asset is absent.
)
cl /nologo /EHsc /std:c++17 /MT /W3 /Foobj\tests\ /Feobj\tests\cockpit_controls_tests.exe tests\cockpit_controls_tests.cpp || exit /b 1
obj\tests\cockpit_controls_tests.exe || exit /b 1
cl /nologo /EHsc /std:c++17 /MT /W3 /D_CRT_SECURE_NO_WARNINGS /Foobj\tests\ /Feobj\tests\cockpit_tests.exe tests\cockpit_tests.cpp /link /BASE:0x400000 /DYNAMICBASE:NO user32.lib || exit /b 1
obj\tests\cockpit_tests.exe || exit /b 1
cl /nologo /EHsc /std:c++17 /MT /W3 /D_CRT_SECURE_NO_WARNINGS /Foobj\tests\ /Feobj\tests\hook_tests.exe tests\hook_tests.cpp /link /BASE:0x400000 /DYNAMICBASE:NO user32.lib || exit /b 1
obj\tests\hook_tests.exe || exit /b 1
call tests\spectator_run.cmd || exit /b 1
cl /nologo /EHsc /std:c++17 /MT /W3 /D_CRT_SECURE_NO_WARNINGS /Ithird_party\openxr\include /Foobj\tests\ /Feobj\tests\xr_tests.exe tests\xr_tests.cpp /link d3d11.lib dxgi.lib user32.lib advapi32.lib || exit /b 1
obj\tests\xr_tests.exe
