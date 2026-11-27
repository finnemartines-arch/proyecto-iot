@echo off
cd /d "%~dp0"
start "1 Ingesta Adafruit -> SQLite (no cerrar)" cmd /k python ingesta.py
start "2 Simulador Aula B (no cerrar)" cmd /k python simulador_aula_b.py
start "3 Alertas umbral dinamico (no cerrar)" cmd /k python alertas_dinamicas.py
