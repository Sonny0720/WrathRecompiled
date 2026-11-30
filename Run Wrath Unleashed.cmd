@echo off
cd /d "%~dp0Wrath Unleashed"
set "WRATH_SAVE_DIR=%~dp0WrathUnleashedPC\SaveData"
set "RECOMP_FB_WINDOW=1"
set "RECOMP_HW_GPU=1"
set "RECOMP_RENDER_STEP=1"
start "" "Wrath Unleashed.exe"
