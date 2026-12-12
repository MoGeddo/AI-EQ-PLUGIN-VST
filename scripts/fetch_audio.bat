@echo off
REM ---------------------------------------------------------------------------
REM  fetch_audio.bat - download the reference takes, then measure them
REM
REM  Two jobs in one file because they are one workflow: get the audio, then find
REM  out what the plugin does to it.  Nothing is committed to the repository; the
REM  .gitignore already drops wav/mp3 and analysis\out\.
REM
REM    scripts\fetch_audio.bat                 REM -> analysis\out\amir15\wav
REM    scripts\fetch_audio.bat "D:\MyTakes"    REM use a folder you already have
REM ---------------------------------------------------------------------------
setlocal
set PY=python
where py >nul 2>&1 && set PY=py -3

if not "%~1"=="" (
  echo using the folder you gave: %~1
  %PY% analysis\scripts\fetch_amir_audio.py --from "%~1"
) else (
  echo downloading from the ids in analysis\out\amir15\drive_ids.json
  echo   Google serves big files through a confirm page; the script says so plainly
  echo   if a file comes back as HTML instead of audio.
  %PY% analysis\scripts\fetch_amir_audio.py
)
if errorlevel 1 (
  echo.
  echo fetch failed - if a file came back as HTML, open it in a browser once and
  echo re-run with:  scripts\fetch_audio.bat "%%USERPROFILE%%\Downloads"
  exit /b 1
)
echo.
%PY% analysis\scripts\measure_amir_stems.py analysis\out\amir15\wav --name "AMIR 15"
echo.
%PY% analysis\scripts\measure_ceiling.py --audio analysis\out\amir15\wav --json ceiling.json
endlocal
