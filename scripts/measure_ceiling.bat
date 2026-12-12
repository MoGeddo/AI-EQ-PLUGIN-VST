@echo off
REM ---------------------------------------------------------------------------
REM  measure_ceiling.bat - what the plugin actually does to a folder of takes
REM
REM  Run this on your own machine.  It needs a built tree (build\aeq_cli.exe).
REM
REM    scripts\measure_ceiling.bat "C:\Users\me\Takes"
REM
REM  Prints, per take, the largest composed cut / body cut / boost, then how many
REM  takes cross the proposed -6 / -4 / +3 dB lines.  Nothing is uploaded and no
REM  audio is copied: aeq_cli renders each take to a temp folder and deletes it.
REM ---------------------------------------------------------------------------
setlocal
if "%~1"=="" (
  echo usage: scripts\measure_ceiling.bat "C:\path\to\takes"
  exit /b 1
)
if not exist build\aeq_cli.exe (
  echo no build\aeq_cli.exe - build first:
  echo    cmake -S plugin -B build -G "Visual Studio 17 2022" -A x64
  echo    cmake --build build --config Release --target aeq_cli
  exit /b 1
)
set PY=python
where py >nul 2>&1 && set PY=py -3
%PY% analysis\scripts\measure_ceiling.py --audio "%~1" --json ceiling.json
echo.
echo per-take table: ceiling.json
endlocal
