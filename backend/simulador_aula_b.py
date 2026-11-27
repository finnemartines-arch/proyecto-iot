"""
simulador_aula_b.py - Simula un segundo nodo IoT ("Aula B") que publica temperatura.

Como el equipo cuenta con un solo NodeMCU, el Aula B se simula con software:
cada 15 s publica en el feed `temperatura-b` de Adafruit IO una temperatura
realista (ciclo lento de calentamiento/enfriamiento + ruido de sensor),
usando la misma API REST que usaría un dispositivo real. Desde ahí el dato
recorre el mismo camino que el Aula A: Adafruit IO -> ingesta.py -> SQLite -> Grafana.

Uso:
    python simulador_aula_b.py
"""
import json
import math
import random
import time
import urllib.error
import urllib.request
from datetime import datetime

import config

FEED = "temperatura-b"
INTERVALO_SEG = 15
BASE_C = 25.0        # temperatura media del aula B (algo más cálida que la A)
AMPLITUD_C = 1.5     # oscilación por uso del aula / ventilación
PERIODO_SEG = 1800   # un ciclo completo cada 30 min
RUIDO_C = 0.3        # ruido típico de un DHT11

URL = "https://io.adafruit.com/api/v2/{u}/feeds".format(u=config.AIO_USERNAME)
HEADERS = {"X-AIO-Key": config.AIO_KEY, "Content-Type": "application/json"}


def peticion(url, datos=None, metodo="GET"):
    cuerpo = json.dumps(datos).encode() if datos is not None else None
    req = urllib.request.Request(url, data=cuerpo, headers=HEADERS, method=metodo)
    with urllib.request.urlopen(req, timeout=15) as r:
        return json.loads(r.read().decode() or "{}")


def asegurar_feed():
    """Crea el feed temperatura-b si todavía no existe."""
    try:
        peticion(f"{URL}/{FEED}")
    except urllib.error.HTTPError as e:
        if e.code != 404:
            raise
        peticion(URL, {"feed": {"name": FEED, "key": FEED}}, "POST")
        print(f"Feed '{FEED}' creado en Adafruit IO.")


def temperatura_simulada(t):
    ciclo = AMPLITUD_C * math.sin(2 * math.pi * t / PERIODO_SEG)
    return round(BASE_C + ciclo + random.gauss(0, RUIDO_C), 1)


def main():
    asegurar_feed()
    print(f"Simulando Aula B -> feed '{FEED}' cada {INTERVALO_SEG} s (Ctrl+C para parar)")
    inicio = time.time()
    try:
        while True:
            valor = temperatura_simulada(time.time() - inicio)
            try:
                peticion(f"{URL}/{FEED}/data", {"value": valor}, "POST")
                print(f"[{datetime.now():%H:%M:%S}] Aula B: {valor} °C -> publicado")
            except (urllib.error.HTTPError, urllib.error.URLError) as e:
                print(f"[{datetime.now():%H:%M:%S}] Error al publicar ({e}); se reintenta")
            time.sleep(INTERVALO_SEG)
    except KeyboardInterrupt:
        print("\nSimulador detenido.")


if __name__ == "__main__":
    main()
