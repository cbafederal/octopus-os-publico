@echo off
chcp 65001 >nul
cd /d "%~dp0"
rem Abre el banco como administrador (Windows pregunta una vez): hace falta para servicios, red, dispositivos y puntos de restauración.
net session >nul 2>nul && goto :ya
powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
exit /b
:ya
where py >nul 2>nul && (py -3 octo-banco.py --web) || (python octo-banco.py --web)
pause
