@echo off
setlocal
rem Find g++: PATH, W64DEVKIT env, common install locations, MSYS2 UCRT64
set "CXX="
for %%I in (g++.exe) do if not defined CXX if not "%%~$PATH:I"=="" set "CXX=%%~$PATH:I"
if not defined CXX if defined W64DEVKIT if exist "%W64DEVKIT%\bin\g++.exe" set "CXX=%W64DEVKIT%\bin\g++.exe"
if not defined CXX if exist "C://w64devkit//bin//g++.exe" set "CXX=C://w64devkit//bin//g++.exe"
if not defined CXX if exist "%USERPROFILE%\w64devkit\w64devkit\bin\g++.exe" set "CXX=%USERPROFILE%\w64devkit\w64devkit\bin\g++.exe"
if not defined CXX if exist "C://msys64//ucrt64//bin//g++.exe" set "CXX=C://msys64//ucrt64//bin//g++.exe"
if not defined CXX (
    echo g++ not found. Install w64devkit, add its bin folder to PATH, or set W64DEVKIT.
    exit /b 1
)
echo Using compiler: "%CXX%"
"%CXX%" -std=c++17 -O2 -Wall -Wextra -Wno-missing-field-initializers -municode -mwindows ^
    src\main.cpp src\ui.cpp src\render.cpp src\dpi.cpp src\bible_data.cpp src\sqlite_reader.cpp src\settings.cpp ^
    -o "中文圣经投影.exe" -lgdiplus -luser32 -lgdi32 -lcomdlg32 -lcomctl32
if errorlevel 1 exit /b 1
echo Build OK: 中文圣经投影.exe
endlocal
