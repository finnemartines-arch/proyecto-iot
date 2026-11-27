"""
consultar.py - AirUTS: resumen de la base de datos SQLite por variable.

Uso:
    python consultar.py           # resumen por variable y últimas lecturas
    python consultar.py --csv     # además exporta todo a lecturas.csv

Sirve para demostrar que los datos persisten (ejecútelo antes y después de reiniciar el PC).
"""
import csv
import os
import sqlite3
import sys

import config

NOMBRES = {
    "temperatura-a": ("Temperatura Aula A", "°C"),
    "humedad-a": ("Humedad Aula A", "%"),
    "luminosidad": ("Luminosidad Aula A", "lux"),
    "aire-a": ("Aire contaminado Aula A (0/1)", ""),
    "ocupacion-a": ("Ocupación Aula A (0/1)", ""),
    "temperatura-b": ("Temperatura Aula B (simulada)", "°C"),
}


def main():
    if not os.path.exists(config.DB_PATH):
        print(f"No existe {config.DB_PATH}. Ejecute primero: python ingesta.py")
        return
    con = sqlite3.connect(config.DB_PATH)
    total = con.execute("SELECT COUNT(*) FROM lecturas").fetchone()[0]
    print("=" * 92)
    print(f" AirUTS · RESUMEN DE LA BASE DE DATOS ({config.DB_PATH}) · {total} lecturas en total")
    print("=" * 92)
    print(f" {'Variable':32} {'Lecturas':>8} {'Mín':>9} {'Máx':>9} {'Prom':>9}  Última lectura")
    print("-" * 92)
    for feed, n, mn, mx, prom, ult in con.execute(
            "SELECT feed, COUNT(*), MIN(valor), MAX(valor), AVG(valor), MAX(fecha_local) "
            "FROM lecturas GROUP BY feed ORDER BY feed"):
        nombre, unidad = NOMBRES.get(feed, (feed, ""))
        print(f" {nombre:32} {n:>8} {mn:>9.1f} {mx:>9.1f} {prom:>9.1f}  {ult} {unidad}")

    try:
        n_al = con.execute("SELECT COUNT(*) FROM alertas").fetchone()[0]
        print("-" * 92)
        print(f" Alertas dinámicas registradas: {n_al}")
        for fecha, feed, tipo, valor in con.execute(
                "SELECT fecha_local, feed, tipo, valor FROM alertas ORDER BY ts DESC LIMIT 5"):
            print(f"   {fecha}  {NOMBRES.get(feed, (feed,))[0]:30} {tipo:5} {valor:.1f}")
    except sqlite3.OperationalError:
        pass   # aún no se ha ejecutado alertas_dinamicas.py
    print("=" * 92)

    if "--csv" in sys.argv:
        with open("lecturas.csv", "w", newline="", encoding="utf-8") as f:
            w = csv.writer(f)
            w.writerow(["id_adafruit", "feed", "valor", "fecha_utc", "fecha_local", "guardado_en"])
            w.writerows(con.execute("SELECT * FROM lecturas ORDER BY fecha_utc"))
        print("Exportado: lecturas.csv")
    con.close()


if __name__ == "__main__":
    main()
