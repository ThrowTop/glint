#!/bin/bash
# Frame rates on the laptop's own screen (about 50 s, the panel shows there): bash tools/laptop/run.sh
# Needs presentmon.exe in %TEMP% there and Glint installed. Pictures and numbers come to build/laptop-fps.
here="$(cd "$(dirname "$0")" && pwd)"; mkdir -p "$here/../../build/laptop-fps"; cd "$here/../../build/laptop-fps"; rm -rf got; mkdir got
ssh -o BatchMode=yes laptop 'mkdir %TEMP%\glint-fps' 2>/dev/null
scp -q -o BatchMode=yes "$here/fps.ps1" laptop:AppData/Local/Temp/glint-fps/ 2>/dev/null
ssh -o BatchMode=yes laptop 'del %TEMP%\glint-fps\done %TEMP%\glint-fps\*.csv 2>nul & schtasks /create /f /tn glint-fps /sc once /st 00:00 /it /rl highest /tr "powershell -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File %TEMP%\glint-fps\fps.ps1" >nul & schtasks /run /tn glint-fps & powershell -NoProfile -c "for($i=0;$i -lt 95 -and -not (Test-Path $env:TEMP\glint-fps\done);$i++){sleep 1}" & schtasks /delete /f /tn glint-fps' 2>/dev/null
scp -q -o BatchMode=yes 'laptop:AppData/Local/Temp/glint-fps/*.*' got/ 2>/dev/null
grep -v "^\*\|^[A-Z][a-zA-Z ]*: " got/log.txt; ls -la got; python "$here/stat.py" got
