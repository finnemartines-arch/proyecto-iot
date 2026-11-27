@echo off
cd /d "%~dp0"
echo Inyectando anomalia: temperatura Aula A = 45 C ...
python inyectar_anomalia.py temperatura-a 45
echo.
echo Revise la ventana "3 Alertas": en menos de 60 s debe salir ">>> ALERTA ALTA".
pause
