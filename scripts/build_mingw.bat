@echo off
setlocal

cd /d "%~dp0\.."

if not defined QT_DIR (
    echo QT_DIR is not set
    goto :failed
)
if not defined MINGW_DIR (
    echo MINGW_DIR is not set
    goto :failed
)
set "PATH=%QT_DIR%\bin;%MINGW_DIR%\bin;%PATH%"

echo [1/4] Configure...
cmake --preset mingw-release
if errorlevel 1 goto :failed

echo.
echo [2/4] Build...
cmake --build --preset mingw-release --parallel
if errorlevel 1 goto :failed

echo.
echo [3/4] Tests...
ctest --preset mingw-release
if errorlevel 1 goto :failed

echo.
echo [4/4] Deploy...
if exist "dist\AS_MED" rmdir /s /q "dist\AS_MED"
mkdir "dist\AS_MED" || goto :failed

copy /y "build\AS_MED.exe" "dist\AS_MED\" >nul || goto :failed
windeployqt --release --compiler-runtime --dir "dist\AS_MED" "dist\AS_MED\AS_MED.exe" || goto :failed

if exist "examples" xcopy /e /i /y "examples" "dist\AS_MED\examples" >nul

echo.
echo Done: dist\AS_MED\AS_MED.exe
start "" "dist\AS_MED\AS_MED.exe"
exit /b 0

:failed
echo.
echo BUILD FAILED
pause
exit /b 1
