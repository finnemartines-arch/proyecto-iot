@echo off
title Grafana - Semana 15
set "DL=%USERPROFILE%\Downloads"
set "GF=%DL%\grafana-13.3.1"
if not exist "%GF%\bin" (
  echo Extrayendo Grafana... ^(1-2 minutos^)
  tar -xzf "%DL%\grafana_13.3.1_42849527790_windows_amd64.tar.gz" -C "%DL%"
)
if not exist "%GF%\bin\grafana.exe" (
  echo No se encontro grafana.exe. Revise que la descarga haya terminado.
  pause
  exit /b 1
)
if not exist "%GF%\data\plugins\frser-sqlite-datasource" (
  echo Instalando plugin SQLite para Grafana...
  "%GF%\bin\grafana.exe" cli --homepath "%GF%" --pluginsDir "%GF%\data\plugins" plugins install frser-sqlite-datasource
)
echo.
echo Iniciando Grafana... abra http://localhost:3000  (usuario: admin / clave: admin)
echo Si Windows pregunta por el Firewall, pulse "Permitir".
start "Grafana (no cerrar)" /D "%GF%\bin" "%GF%\bin\grafana.exe" server --homepath "%GF%"
echo.
echo Grafana quedo corriendo en otra ventana. Puede cerrar esta.
pause
