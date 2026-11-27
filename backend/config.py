# ============================================================
#  AirUTS · Configuración del backend (Python)
#  Las credenciales reales van en "secrets_local.py" (está en .gitignore):
#      AIO_USERNAME = "su_usuario"
#      AIO_KEY      = "aio_xxxxxxxx"
#  Si ese archivo no existe se usan los valores de ejemplo de abajo.
# ============================================================
try:
    from secrets_local import AIO_USERNAME, AIO_KEY
except ImportError:
    AIO_USERNAME = "TU_USUARIO_ADAFRUIT"   # Username (llave amarilla en io.adafruit.com)
    AIO_KEY      = "TU_AIO_KEY"            # Active Key

FEED_KEY         = "luminosidad"   # feed por defecto (compatibilidad con la semana 14)
DB_PATH          = "datos_iot.db"  # Archivo SQLite (se crea solo)
INTERVALO_SEG    = 30              # Cada cuánto consulta Adafruit IO
LIMITE_INICIAL   = 1000            # Datos históricos a traer en la primera ejecución
LIMITE_POR_CICLO = 50              # Datos a revisar en cada ciclo
UMBRAL_LUX       = 100             # Umbral fijo de la semana 13 (IFTTT), solo como referencia
