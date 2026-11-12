@echo off
rem Multi-seed parallel long run (numeric tuning T3). Double-click: build, 3 seeds x 600 turns, snapshots at 150/300/600. Extra arguments are passed to run_seeds.ps1.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0run_seeds.ps1" -Build -SaveAt 150+300+600 %*
pause
