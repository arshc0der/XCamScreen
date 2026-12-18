@echo off
REM XCamScreen deploy helper:  deploy.bat "C:\path\to\XCamScreen.exe"
REM Copies the thirdparty folder next to the exe and runs windeployqt (must be on PATH, e.g. from the Qt MinGW prompt).
if "%~1"=="" (
  echo Usage: deploy.bat "path\to\XCamScreen.exe"
  exit /b 1
)
set EXE=%~f1
set DIR=%~dp1
echo Copying thirdparty...
xcopy /E /I /Y /Q "%~dp0thirdparty" "%DIR%thirdparty" >nul
echo Running windeployqt...
windeployqt --release --compiler-runtime "%EXE%"
echo Done. Your app folder: %DIR%
