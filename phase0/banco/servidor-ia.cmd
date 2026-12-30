@echo off
chcp 65001 >nul
cd /d "%~dp0"
rem Para la HP: deja la IA local (Qwen2.5-Coder 7B en la RTX 3050) disponible SOLO para la red privada propia.
net session >nul 2>nul && goto :ya
powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
exit /b
:ya
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0servidor-ia.ps1"
pause
