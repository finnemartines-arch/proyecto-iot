"""
inyectar_anomalia.py - Inserta manualmente un dato ALTO en la base de datos
para simular una anomalía y comprobar que alertas_dinamicas.py la detecta.

Uso:
    python inyectar_anomalia.py                      # 45.0 °C en temperatura-a
    python inyectar_anomalia.py temperatura-a 42.5   # feed y valor a elección
    python inyectar_anomalia.py luminosidad 2500

El dato se marca con id "MANUAL-..." para distinguirlo de las lecturas reales.
alertas_dinamicas.py (que debe estar corriendo) lo evalúa en su próximo ciclo
(máximo 60 s), lo registra en la tabla `alertas` y en `alertas.log`.
"""
import sqlite3
import sys
from datetime import datetime, timezone

import config

feed = sys.argv[1] if len(sys.argv) > 1 else "temperatura-a"
valor = float(sys.argv[2]) if len(sys.argv) > 2 else 45.0

ahora = datetime.now(timezone.utc)
id_manual = f"MANUAL-{int(ahora.timestamp())}"
fecha_utc = ahora.strftime("%Y-%m-%dT%H:%M:%SZ")
fecha_local = ahora.astimezone().strftime("%Y-%m-%d %H:%M:%S")

con = sqlite3.connect(config.DB_PATH)
con.execute("INSERT INTO lecturas VALUES (?, ?, ?, ?, ?, ?)",
            (id_manual, feed, valor, fecha_utc, fecha_local, datetime.now().strftime("%Y-%m-%d %H:%M:%S")))
con.commit()
con.close()
print(f"Anomalía inyectada: {feed} = {valor} ({fecha_local}) id={id_manual}")
print("Mire la ventana de alertas_dinamicas.py: en menos de 60 s debe aparecer '>>> ALERTA ALTA'.")
