@echo off
rem run.cmd <mode> <tag>: runs ds_probe.exe at low priority, results in out\<tag>.*
set PATH=C:\msys64\ucrt64\bin;%PATH%
cd /d "%~dp0"
if not exist out mkdir out
del /q out\%2.done 2>nul
start "" /b /belownormal /wait ds_probe.exe %1 out\%2 > out\%2.stdout 2>&1
echo %ERRORLEVEL% > out\%2.done
