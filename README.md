# AirUTS · Monitoreo IoT ambiental de aulas

Proyecto integrador del curso **Internet de las Cosas (TSI519)** · Tecnología en Desarrollo de Sistemas Informáticos · Unidades Tecnológicas de Santander (UTS), Bucaramanga.

**Equipo `johann_alexis`:** Johann Camilo Martínez Serrano · Edinson Alexis Moreno Afanador
**Docente:** Eliecer Montero Ojeda · **Periodo:** 2026-2

AirUTS es un nodo IoT de bajo costo (NodeMCU ESP8266) que mide en el aula **temperatura, humedad, luminosidad, calidad del aire y ocupación**, avisa en el salón con un semáforo de LEDs y un buzzer, publica los datos por MQTT en **Adafruit IO**, los guarda en una base de datos local **SQLite** y los muestra en **Grafana**, con **alertas inteligentes de umbral dinámico** (promedio ± 2σ).

---

## Arquitectura

```mermaid
flowchart LR
  subgraph Aula_A["Aula A · NodeMCU ESP8266"]
    S["DHT11 · LDR · MQ-2 · HC-SR04"] --> N["Firmware AirUTS"]
    N --> L["Semáforo local<br/>LED verde/rojo + buzzer"]
  end
  B["Aula B (simulada)<br/>simulador_aula_b.py"] -- REST --> AIO
  N -- "MQTT 1883 (QoS 0/1, LWT)" --> AIO["Adafruit IO<br/>feeds + dashboard móvil"]
  AIO -- "led-rojo / buzzer" --> N
  AIO -- "API REST cada 30 s" --> I["ingesta.py"]
  I --> DB[("SQLite<br/>datos_iot.db")]
  DB --> A["alertas_dinamicas.py<br/>promedio ± 2σ"]
  A --> DB
  A --> LOG["alertas.log"]
  DB --> G["Grafana<br/>dashboard final"]
```

| Capa | Componentes |
|---|---|
| Percepción | DHT11 (T/H), LDR (luz), MQ-2 (humo/gas, salida digital), HC-SR04 (ocupación), LED verde/rojo, buzzer |
| Red | WiFi 2.4 GHz, MQTT sobre TCP 1883 hacia Adafruit IO, API REST HTTPS |
| Almacenamiento | Python + SQLite (histórico propio, sin el límite de 30 días del plan gratuito) |
| Aplicación | Dashboard de Adafruit IO (control remoto) y Grafana (histórico, comparativas, alertas) |

## Hardware (Aula A)

| Componente | Pin NodeMCU | Nota |
|---|---|---|
| DHT11 DATA | D5 (GPIO14) | Módulo a 3V3 |
| LDR + 10 kΩ | A0 | Divisor: 3V3 – LDR – A0 – 10 kΩ – GND |
| MQ-2 DO | D0 (GPIO16) | Módulo a 5 V (VIN); divisor 1 kΩ/2 kΩ en DO |
| HC-SR04 TRIG / ECHO | D6 (GPIO12) / D7 (GPIO13) | Módulo a 5 V; divisor 1 kΩ/2 kΩ en ECHO |
| LED verde / rojo | D1 (GPIO5) / D2 (GPIO4) | 330 Ω / 240 Ω a GND |
| Buzzer activo | D8 (GPIO15) | A GND (D8 debe estar en bajo al arrancar) |

> El ESP8266 tiene una sola entrada analógica: se usa para la LDR. El MQ-2 entra por su salida digital (umbral ajustado con el potenciómetro). Con un ADS1115 se podría medir CO₂ equivalente en ppm (ver `firmware/historico/S11_airuts_v1_hivemq`).

## Feeds MQTT (Adafruit IO)

Tópico: `<usuario>/feeds/<feed>`

| Feed | Dirección | QoS | Contenido |
|---|---|---|---|
| `temperatura-a` | Nodo → nube | 0 | °C, cada 20 s |
| `humedad-a` | Nodo → nube | 0 | %, cada 20 s |
| `luminosidad` | Nodo → nube | 0 | lux, cada 20 s |
| `aire-a` | Nodo → nube | 0 | 0 = aire bueno, 1 = contaminado |
| `ocupacion-a` | Nodo → nube | 0 | 0 = libre, 1 = ocupada |
| `estado-a` | Nodo → nube | 0 | `online` al conectar; `offline` por LWT si el nodo se cae |
| `led-rojo` | Nube → nodo | 1 | `ON` enciende el LED rojo; `OFF` vuelve a automático |
| `buzzer` | Nube → nodo | 1 | `ON` suena; `OFF` apaga y silencia la alarma 10 min |
| `temperatura-b` | Simulador → nube | — | °C del Aula B simulada |

Telemetría: 5 datos cada 20 s (15/min) + Aula B 4/min = **19 datos/min**, por debajo del límite gratuito de 30/min.

## Puesta en marcha

### 1. Nodo
1. Arduino IDE 2 → placa **NodeMCU 1.0 (ESP-12E Module)**.
2. Librerías: **Adafruit MQTT Library** y **DHT sensor library** (+ *Adafruit Unified Sensor*).
3. En `firmware/AirUTS_nodo/` copiar `secrets.example.h` como `secrets.h` y escribir WiFi, usuario y AIO Key.
4. Crear en Adafruit IO los feeds `led-rojo` y `buzzer` (bloques *Toggle* con valores `ON`/`OFF`).
5. Subir el sketch y abrir el monitor serial a 115200.

### 2. Backend (Windows)
1. Python 3.10+ (con *Add python.exe to PATH*).
2. En `backend/` copiar `secrets_local.example.py` como `secrets_local.py` y escribir usuario y AIO Key.
3. Doble clic en `iniciar_datos.bat` → abre **Ingesta**, **Simulador Aula B** y **Alertas**.
4. Prueba de anomalía: doble clic en `inyectar_anomalia.bat` (inserta 45 °C).
5. Persistencia: `python consultar.py` antes y después de reiniciar el PC.

### 3. Grafana
1. Descargar Grafana OSS para Windows (standalone) en *Descargas* y ejecutar `grafana/iniciar_grafana.bat` (instala el plugin `frser-sqlite-datasource`).
2. `http://localhost:3000` → *Connections → Data sources → SQLite* → ruta completa de `backend/datos_iot.db`.
3. *Dashboards → Import* → `grafana/dashboard_airuts.json`.

## Estructura del repositorio

```
airuts/
├── firmware/
│   ├── AirUTS_nodo/            Firmware final (ESP8266) + secrets.example.h
│   └── historico/              Código de cada semana (S7 → S15), sin credenciales
├── backend/                    ingesta, simulador Aula B, alertas dinámicas, consultas
├── grafana/                    dashboard_airuts.json, generador y lanzador
└── docs/                       Informe final (Word), imágenes y evidencias
```

## Patrones de diseño aplicados

| Patrón | Familia | Dónde |
|---|---|---|
| Singleton | Creacional | `NodoAirUTS::instancia()`: un solo nodo y un solo cliente MQTT |
| Factory Method | Creacional | `crearSensorClima()`: crea el sensor según `TIPO_DHT` |
| Proxy | Estructural | `ProxyDHT`: caché de 2 s y filtro de lecturas imposibles |
| Adapter | Estructural | `AdaptadorLDR`: cuentas del ADC → lux; `ingesta.py`: JSON de Adafruit → fila SQL |
| Bridge | Estructural | `Semaforo` (qué mostrar) ↔ `Actuador` (LED/buzzer: cómo hacerlo) |
| Facade | Estructural | `NodoAirUTS::actualizar()`: el `loop()` es una sola línea |

El informe explica además Abstract Factory, Builder, Prototype, Composite, Decorator y Flyweight aplicados al diseño escalable del sistema.

## Evolución del proyecto (semanas)

| Semana | Tema | Aporte a AirUTS |
|---|---|---|
| 1–6 | Fundamentos, requisitos, sensores | Problema, objetivos, DHT11 + LDR + HC-SR04 |
| 7 | Comunicación serial | Tabla en monitor serial y validación |
| 8 | Lógica de control | Semáforo con histéresis, buzzer |
| 9 | WiFi | IP/MAC/RSSI, reconexión automática |
| 10 | MQTT | Tópicos, QoS, LWT |
| 11 | AirUTS v1 | Diseño del nodo, MQ-135 |
| 12 | Adafruit IO | Feeds, dashboard y control remoto |
| 13 | Automatización (IFTTT) | Alerta por luminosidad |
| 14 | Almacenamiento | Python + SQLite con persistencia |
| 15 | Visualización y alertas | Grafana y umbral dinámico promedio ± 2σ |

## Seguridad

Las credenciales nunca se suben: `secrets.h` y `secrets_local.py` están en `.gitignore`. Antes de publicar, ejecutar `git status` y verificar que no aparezcan.
