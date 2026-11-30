@echo off
cd /d "%~dp0WrathUnleashedPC"
if not exist "SaveDataUnlocked\conversion-result.txt" (
  echo The unlocked save has not been prepared.
  pause
  exit /b 1
)
set "WRATH_SAVE_DIR=%CD%\SaveDataUnlocked"
cd /d "%~dp0Wrath Unleashed"
set "WRATH_CREATE_UNLOCKED_SAVE="
set "RECOMP_FB_WINDOW=1"
set "RECOMP_HW_GPU=1"
set "RECOMP_RENDER_STEP=1"
start "" "Wrath Unleashed.exe"
