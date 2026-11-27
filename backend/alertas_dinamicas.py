"""
alertas_dinamicas.py - AirUTS: alertas inteligentes con umbral dinámico estadístico.

PROBLEMA DEL UMBRAL FIJO
  Un límite fijo (p. ej. 100 lux o 30 °C) no se adapta al lugar ni al momento:
  si el aula normalmente está en 1.000 lux, una caída a 600 lux es anómala
  pero el umbral fijo no la ve; y en un aula oscura alertaría todo el tiempo.

SOLUCIÓN: UMBRAL DINÁMICO
  umbral_superior = promedio_historico + 2 * desviacion_estandar
  umbral_inferior = promedio_historico - 2 * desviacion_estandar
  Si los datos se distribuyen de forma aproximadamente normal, solo ~5 % de las
  lecturas normales caen fuera de esa banda; un valor fuera de ella es anomalía.

CÓMO TRABAJA (cada 60 s, para cada variable)
  1. Toma el HISTÓRICO de las últimas 24 h hasta la última lectura ya revisada,
     sin incluir las alertas de los últimos 10 min (así un pico no "infla" la
     desviación); si la anomalía dura más, se toma como un cambio real y entra.
  2. Calcula promedio, desviación estándar y la banda; la guarda en la tabla
     `umbrales_dinamicos` (Grafana la grafica y la usa en el Gauge).
  3. Revisa TODAS las lecturas nuevas desde el ciclo anterior; las que caen
     fuera de la banda se guardan en la tabla `alertas` y en `alertas.log`.

Uso:
    python alertas_dinamicas.py            # en bucle cada 60 s (Ctrl+C para parar)
    python alertas_dinamicas.py --una-vez  # un solo ciclo
"""
import sqlite3
import statistics
import sys
import time
from datetime import datetime, timedelta, timezone

import config

VARIABLES = {                      # feed -> (nombre para mostrar, unidad, mínimo físico)
    "luminosidad":   ("Luminosidad Aula A", "lux", 0.0),
    "temperatura-a": ("Temperatura Aula A", "°C", None),
    "temperatura-b": ("Temperatura Aula B", "°C", None),
    "humedad-a":     ("Humedad Aula A", "%", 0.0),
}
# Desviación mínima por variable (resolución/ruido del sensor). El DHT11 mide en
# pasos de 1 °C: si la temperatura está muy estable, σ sale ~0,3 °C y un simple
# salto de 1 °C parecería anomalía. Con este piso la banda nunca es más angosta
# que lo que el sensor puede distinguir.
DESV_MINIMA = {"luminosidad": 50.0, "temperatura-a": 1.0, "temperatura-b": 1.0, "humedad-a": 2.0}
VENTANA_HORAS = 24     # histórico usado para la estadística
K_SIGMAS      = 2      # el "2 x desviación estándar"
MIN_MUESTRAS  = 20     # mínimo de datos para que la estadística sea confiable
MINUTOS_CAMBIO_NIVEL = 10   # una anomalía que dura más que esto se toma como el "nuevo normal"
INTERVALO_SEG = 60
ARCHIVO_LOG   = "alertas.log"

FMT = "%Y-%m-%dT%H:%M:%SZ"


def crear_tablas(con):
    con.execute("""
        CREATE TABLE IF NOT EXISTS umbrales_dinamicos (
            ts          INTEGER,    -- epoch UTC del cálculo
            feed        TEXT,
            promedio    REAL,
            desviacion  REAL,
            umbral_sup  REAL,
            umbral_inf  REAL,
            muestras    INTEGER,
            ultimo      REAL,       -- última lectura evaluada
            z           REAL,       -- (ultimo - promedio) / desviacion
            estado      TEXT,       -- NORMAL / ATENCION / ALERTA
            PRIMARY KEY (ts, feed)
        )""")
    con.execute("""
        CREATE TABLE IF NOT EXISTS alertas (
            id_adafruit TEXT PRIMARY KEY,
            ts          INTEGER,
            fecha_local TEXT,
            valor       REAL,
            tipo        TEXT,       -- 'BAJA' o 'ALTA'
            umbral      REAL,
            promedio    REAL,
            desviacion  REAL
        )""")
    columnas = [c[1] for c in con.execute("PRAGMA table_info(alertas)")]
    if "feed" not in columnas:   # tabla creada la semana anterior: se amplía
        con.execute("ALTER TABLE alertas ADD COLUMN feed TEXT")
        con.execute("UPDATE alertas SET feed = 'luminosidad' WHERE feed IS NULL")
    con.commit()


def epoch(fecha_utc):
    return int(datetime.strptime(fecha_utc, FMT).replace(tzinfo=timezone.utc).timestamp())


def historico(con, feed, hasta):
    """Valores de las últimas VENTANA_HORAS hasta `hasta`.
    Las alertas de los últimos MINUTOS_CAMBIO_NIVEL minutos se excluyen, para que un
    pico aislado no "infle" la desviación. Si la anomalía persiste más que eso, se
    considera un cambio real del ambiente (p. ej. encendieron las luces) y entra al
    cálculo: así la banda se adapta al nuevo nivel en vez de alertar para siempre."""
    fin = datetime.strptime(hasta, FMT)
    desde = (fin - timedelta(hours=VENTANA_HORAS)).strftime(FMT)
    recientes = int(fin.replace(tzinfo=timezone.utc).timestamp()) - MINUTOS_CAMBIO_NIVEL * 60
    sql = """SELECT l.valor FROM lecturas l
             LEFT JOIN alertas a ON a.id_adafruit = l.id_adafruit AND a.ts >= ?
             WHERE l.feed = ? AND a.id_adafruit IS NULL AND l.fecha_utc <= ? {extra}"""
    valores = [v for (v,) in con.execute(sql.format(extra="AND l.fecha_utc >= ?"), (recientes, feed, hasta, desde))]
    if len(valores) < MIN_MUESTRAS:   # poco histórico reciente: se usa todo el disponible
        valores = [v for (v,) in con.execute(sql.format(extra=""), (recientes, feed, hasta))]
    return valores


def registrar_log(texto):
    with open(ARCHIVO_LOG, "a", encoding="utf-8") as f:
        f.write(texto + "\n")


def revisar(con, feed, revisado_hasta):
    """Evalúa las lecturas nuevas de un feed. Devuelve la fecha de la última revisada."""
    nombre, unidad, minimo = VARIABLES[feed]
    nuevas = con.execute(
        "SELECT id_adafruit, valor, fecha_utc, fecha_local FROM lecturas "
        "WHERE feed = ? AND fecha_utc > ? ORDER BY fecha_utc", (feed, revisado_hasta)).fetchall()

    valores = historico(con, feed, revisado_hasta)
    if len(valores) < MIN_MUESTRAS:
        print(f"  {nombre}: {len(valores)} lecturas de histórico; se necesitan {MIN_MUESTRAS}")
        return nuevas[-1][2] if nuevas else revisado_hasta

    prom = statistics.mean(valores)
    desv = max(statistics.stdev(valores), DESV_MINIMA.get(feed, 0.001))
    sup = prom + K_SIGMAS * desv
    inf = prom - K_SIGMAS * desv
    if minimo is not None:
        inf = max(minimo, inf)

    for id_ada, valor, fecha_utc, fecha_local in nuevas:
        tipo = "BAJA" if valor < inf else "ALTA" if valor > sup else None
        if tipo:
            umbral = inf if tipo == "BAJA" else sup
            if con.execute("INSERT OR IGNORE INTO alertas (id_adafruit, ts, fecha_local, valor, tipo, umbral, "
                           "promedio, desviacion, feed) VALUES (?,?,?,?,?,?,?,?,?)",
                           (id_ada, epoch(fecha_utc), fecha_local, valor, tipo, umbral, prom, desv, feed)).rowcount:
                linea = (f"{fecha_local} | ALERTA {tipo} | {nombre}: {valor:.1f} {unidad} | "
                         f"banda normal [{inf:.1f}, {sup:.1f}] {unidad} | "
                         f"promedio {prom:.1f}, desviacion {desv:.2f}, n={len(valores)}")
                print("  >>> " + linea)
                registrar_log(linea)

    ultimo = con.execute("SELECT valor FROM lecturas WHERE feed = ? ORDER BY fecha_utc DESC LIMIT 1",
                         (feed,)).fetchone()
    if ultimo:
        z = (ultimo[0] - prom) / desv
        estado = "ALERTA" if abs(z) > K_SIGMAS else "ATENCION" if abs(z) > 1 else "NORMAL"
        con.execute("INSERT OR REPLACE INTO umbrales_dinamicos VALUES (?,?,?,?,?,?,?,?,?,?)",
                    (int(time.time()), feed, prom, desv, sup, inf, len(valores), ultimo[0], z, estado))
        print(f"  {nombre}: prom={prom:.1f} desv={desv:.2f} banda=[{inf:.1f}, {sup:.1f}] {unidad} | "
              f"último={ultimo[0]:.1f} (z={z:+.1f}, {estado})")
    con.commit()
    return nuevas[-1][2] if nuevas else revisado_hasta


def main():
    con = sqlite3.connect(config.DB_PATH)
    crear_tablas(con)
    print(f"Umbral dinámico = promedio ± {K_SIGMAS}·σ | ventana {VENTANA_HORAS} h | log: {ARCHIVO_LOG}")
    inicio = (datetime.now(timezone.utc) - timedelta(minutes=2)).strftime(FMT)
    revisado = {feed: inicio for feed in VARIABLES}
    try:
        while True:
            print(f"[{datetime.now():%H:%M:%S}]")
            for feed in VARIABLES:
                revisado[feed] = revisar(con, feed, revisado[feed])
            if "--una-vez" in sys.argv:
                break
            time.sleep(INTERVALO_SEG)
    except KeyboardInterrupt:
        print("\nAlertas detenidas.")
    finally:
        con.close()


if __name__ == "__main__":
    main()
