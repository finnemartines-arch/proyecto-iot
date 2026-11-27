"""
ingesta.py - AirUTS: lee los feeds de Adafruit IO (Aula A y Aula B) y los guarda en SQLite.

Flujo: DHT11 + LDR + MQ-2 + HC-SR04 -> NodeMCU ESP8266 -> Adafruit IO (MQTT) -> ingesta.py (REST) -> SQLite
      simulador_aula_b.py -> Adafruit IO (REST) -> ingesta.py -> SQLite

Uso:
    python ingesta.py            # corre en bucle cada INTERVALO_SEG segundos (Ctrl+C para parar)
    python ingesta.py --una-vez  # hace una sola sincronización y termina

Solo usa la librería estándar de Python (urllib, sqlite3, json): no requiere pip install.
"""
import json
import sqlite3
import sys
import time
import urllib.error
import urllib.request
from datetime import datetime, timezone

import config

URL_BASE = "https://io.adafruit.com/api/v2/{user}/feeds/{feed}/data"

# Feeds que se copian a la base de datos (Aula A real + Aula B simulada).
# Se puede definir FEEDS en config.py; si no, se usa esta lista.
FEEDS = getattr(config, "FEEDS", ["luminosidad", "temperatura-a", "humedad-a", "aire-a", "ocupacion-a", "temperatura-b"])

# Rangos físicamente posibles: una lectura fuera de ellos es un error del sensor
# (p. ej. el DHT11 a veces entrega 0.8 °C / 0 % al arrancar) y no se guarda.
RANGO_VALIDO = {"temperatura-a": (5, 50), "temperatura-b": (5, 50), "humedad-a": (10, 100), "luminosidad": (0, 100000),
                "aire-a": (0, 1), "ocupacion-a": (0, 1)}


def crear_tabla(conexion):
    """Crea la tabla si no existe. El id de Adafruit es la clave primaria,
    así un mismo dato nunca se guarda dos veces."""
    conexion.execute(
        """
        CREATE TABLE IF NOT EXISTS lecturas (
            id_adafruit  TEXT PRIMARY KEY,
            feed         TEXT NOT NULL,
            valor        REAL NOT NULL,
            fecha_utc    TEXT NOT NULL,
            fecha_local  TEXT NOT NULL,
            guardado_en  TEXT NOT NULL
        )
        """
    )
    conexion.execute("CREATE INDEX IF NOT EXISTS idx_fecha ON lecturas(fecha_utc)")
    conexion.commit()


def obtener_datos(limite, feed=None):
    """Consulta la API REST de Adafruit IO y devuelve una lista de diccionarios."""
    feed = feed or config.FEED_KEY
    url = URL_BASE.format(user=config.AIO_USERNAME, feed=feed) + f"?limit={limite}"
    peticion = urllib.request.Request(url, headers={"X-AIO-Key": config.AIO_KEY})
    with urllib.request.urlopen(peticion, timeout=15) as respuesta:
        return json.loads(respuesta.read().decode("utf-8"))


def a_hora_local(fecha_utc):
    """Convierte '2026-11-12T20:15:03Z' a la hora local del PC (Colombia, UTC-5)."""
    dt = datetime.strptime(fecha_utc, "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=timezone.utc)
    return dt.astimezone().strftime("%Y-%m-%d %H:%M:%S")


def guardar(conexion, datos, feed=None):
    """Inserta los datos nuevos. INSERT OR IGNORE descarta los que ya existen."""
    ahora = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    nuevos = 0
    for d in datos:
        try:
            valor = float(d["value"])
        except (ValueError, TypeError):
            continue  # ignora valores que no sean numéricos
        minimo, maximo = RANGO_VALIDO.get(feed, (float("-inf"), float("inf")))
        if not minimo <= valor <= maximo:
            continue  # lectura imposible del sensor: se descarta
        cursor = conexion.execute(
            "INSERT OR IGNORE INTO lecturas VALUES (?, ?, ?, ?, ?, ?)",
            (d["id"], feed or config.FEED_KEY, valor, d["created_at"], a_hora_local(d["created_at"]), ahora),
        )
        nuevos += cursor.rowcount
    conexion.commit()
    return nuevos


def limpiar_invalidas(conexion):
    """Borra lecturas imposibles que hayan quedado guardadas antes del filtro."""
    borradas = 0
    for feed, (minimo, maximo) in RANGO_VALIDO.items():
        borradas += conexion.execute(
            "DELETE FROM lecturas WHERE feed = ? AND (valor < ? OR valor > ?) AND id_adafruit NOT LIKE 'MANUAL-%'",
            (feed, minimo, maximo)).rowcount
    conexion.commit()
    if borradas:
        print(f"Se descartaron {borradas} lecturas imposibles del sensor.")


def sincronizar(conexion, limite):
    """Copia los datos nuevos de cada feed. Un feed que aún no existe se salta."""
    hora = datetime.now().strftime("%H:%M:%S")
    partes = []
    for feed in FEEDS:
        try:
            nuevos = guardar(conexion, obtener_datos(limite, feed), feed)
        except urllib.error.HTTPError as e:
            if e.code == 404:
                partes.append(f"{feed}: (aún no existe)")
                continue
            raise
        ultimo = conexion.execute(
            "SELECT valor FROM lecturas WHERE feed = ? ORDER BY fecha_utc DESC LIMIT 1", (feed,)
        ).fetchone()
        partes.append(f"{feed}: +{nuevos}" + (f" ({ultimo[0]:.1f})" if ultimo else ""))
    total = conexion.execute("SELECT COUNT(*) FROM lecturas").fetchone()[0]
    print(f"[{hora}] total BD: {total} | " + " | ".join(partes))


def main():
    una_vez = "--una-vez" in sys.argv
    conexion = sqlite3.connect(config.DB_PATH)
    crear_tabla(conexion)
    limpiar_invalidas(conexion)
    print(f"Base de datos: {config.DB_PATH} | Usuario: {config.AIO_USERNAME} | Feeds: {', '.join(FEEDS)}")

    limite = config.LIMITE_INICIAL  # primera vez: trae el histórico disponible
    try:
        while True:
            try:
                sincronizar(conexion, limite)
                limite = config.LIMITE_POR_CICLO
            except urllib.error.HTTPError as e:
                if e.code in (401, 403):
                    print("Error de autenticación: revise AIO_USERNAME y AIO_KEY en config.py")
                    break
                print(f"Error HTTP {e.code}; se reintenta en el próximo ciclo")
            except urllib.error.URLError as e:
                print(f"Sin conexión a Adafruit IO ({e.reason}); se reintenta en el próximo ciclo")
            if una_vez:
                break
            time.sleep(config.INTERVALO_SEG)
    except KeyboardInterrupt:
        print("\nIngesta detenida por el usuario.")
    finally:
        conexion.close()
        print("Conexión a la base de datos cerrada. Los datos quedan guardados en", config.DB_PATH)


if __name__ == "__main__":
    main()
