/*
 * ============================================================================
 *  LABORATORIO SEMANA 9 – CONEXIÓN WiFi BÁSICA
 *  Curso: Internet de las Cosas (TSI519) – Unidades Tecnológicas de Santander
 *  Autor: Johann Camilo Martínez Serrano
 *  Placa: NodeMCU / Wemos D1 mini (ESP8266)
 *
 *  NOTA SOBRE LA PLACA:
 *  La guía está escrita para ESP32 (librería WiFi.h). En el ESP8266 la librería
 *  equivalente es ESP8266WiFi.h, que expone la MISMA API (WiFi.begin, WiFi.status,
 *  WiFi.localIP, WiFi.macAddress, WiFi.RSSI, WiFi.scanNetworks, WiFi.config...).
 *  Las diferencias se señalan en los comentarios marcados con [ESP32].
 *
 *  QUÉ HACE ESTE PROGRAMA
 *   1. Escanea las redes WiFi disponibles (diagnóstico).
 *   2. Se conecta a la red del laboratorio (DHCP o IP fija, configurable).
 *   3. Muestra en el monitor serial: IP, MAC, RSSI, gateway, máscara, DNS, canal.
 *   4. Detecta desconexiones con eventos y se reconecta automáticamente.
 *   5. Watchdog de software: si lleva demasiado tiempo sin red, reinicia la placa.
 *   6. Sigue leyendo DHT + LDR + HC-SR04 aunque no haya WiFi y guarda las lecturas en un
 *      buffer circular para enviarlas cuando vuelva la conexión (store & forward).
 *   7. LED 1 (estado WiFi): fijo = conectado, parpadeando = reconectando.
 *      LED 2 (alerta): se enciende si T >= 30 °C o hay un objeto a menos de 20 cm.
 *      Buzzer: pitido corto al perder la red y doble al recuperarla.
 *
 *  LIBRERÍAS (Gestor de librerías del Arduino IDE):
 *   - Core "esp8266 by ESP8266 Community" (gestor de tarjetas)
 *   - "DHT sensor library" de Adafruit (+ "Adafruit Unified Sensor")
 *
 *  CONEXIONES (NodeMCU)
 *   DHT11/DHT22 DATA -> D4 (GPIO2)   (resistencia pull-up de 10 kΩ a 3V3)
 *   LDR (divisor con 10 kΩ) -> A0    (único ADC del ESP8266, 0–1023)
 *   LED 1 (estado WiFi) -> D5 (GPIO14) con resistencia de 220 Ω
 *   LED 2 (alerta)      -> D6 (GPIO12) con resistencia de 220 Ω
 *   Buzzer              -> D7 (GPIO13)
 *   HC-SR04 VCC -> VIN (5 V)   GND -> GND
 *   HC-SR04 TRIG -> D1 (GPIO5)
 *   HC-SR04 ECHO -> divisor 1 kΩ / 2 kΩ -> D2 (GPIO4)
 *     (el ECHO entrega 5 V y el ESP8266 solo tolera 3,3 V: el divisor
 *      baja la señal a ~3,3 V; sin él se puede dañar el pin)
 * ============================================================================
 */

#include <ESP8266WiFi.h>   // [ESP32] aquí sería #include <WiFi.h>
#include <DHT.h>

// ---------------------------------------------------------------------------
// 1) CONFIGURACIÓN DE RED  (cambiar por los datos del laboratorio)
// ---------------------------------------------------------------------------
const char* WIFI_SSID = "RED_LABORATORIO";
const char* WIFI_PASS = "CLAVE_LABORATORIO";

// Descomentar para usar IP fija en lugar de DHCP (pedir al docente un rango libre)
// #define USAR_IP_FIJA
#ifdef USAR_IP_FIJA
IPAddress ipFija   (192, 168, 1, 150);
IPAddress gateway  (192, 168, 1, 1);
IPAddress mascara  (255, 255, 255, 0);
IPAddress dns1     (8, 8, 8, 8);
#endif

// ---------------------------------------------------------------------------
// 2) PINES Y SENSORES
// ---------------------------------------------------------------------------
#define PIN_DHT     D4
#define TIPO_DHT    DHT11        // Cambiar a DHT22 si es el sensor que se usa
#define PIN_LDR     A0
#define PIN_LED     D5      // LED 1: estado de la conexión WiFi
#define PIN_ALERTA  D6      // LED 2: alerta local (temperatura o proximidad)
#define PIN_BUZZER  D7
#define PIN_TRIG    D1      // HC-SR04: disparo del pulso ultrasónico
#define PIN_ECHO    D2      // HC-SR04: eco (a través del divisor de voltaje)

DHT dht(PIN_DHT, TIPO_DHT);

// ---------------------------------------------------------------------------
// 3) TIEMPOS (en milisegundos) – todo es NO bloqueante, se usa millis()
// ---------------------------------------------------------------------------
const unsigned long INTERVALO_LECTURA      = 5000;    // leer sensores cada 5 s
const unsigned long INTERVALO_REPORTE_RED  = 10000;   // imprimir RSSI cada 10 s
const unsigned long INTERVALO_REINTENTO    = 15000;   // reintento manual cada 15 s
const unsigned long TIEMPO_MAX_SIN_RED     = 120000;  // watchdog: 2 min sin red -> reinicio
const unsigned long TIMEOUT_CONEXION_INICIAL = 20000; // espera máxima en setup()

// Umbrales del LED de alerta
const float TEMP_ALERTA       = 30.0;   // °C
const float DISTANCIA_ALERTA  = 20.0;   // cm

// ---------------------------------------------------------------------------
// 4) BUFFER CIRCULAR PARA LECTURAS SIN CONEXIÓN (store & forward)
// ---------------------------------------------------------------------------
struct Lectura {
  unsigned long t;     // marca de tiempo (millis)
  float temperatura;
  float humedad;
  int   luz;           // 0–1023
  float distancia;     // cm (-1 si no hubo eco)
};

const int TAM_BUFFER = 60;          // 60 lecturas x 5 s = 5 minutos de respaldo
Lectura buffer[TAM_BUFFER];
int inicioBuffer = 0;               // índice de la lectura más antigua
int cantidadBuffer = 0;             // cuántas lecturas hay guardadas
unsigned long lecturasPerdidas = 0; // se sobrescribieron por buffer lleno

// ---------------------------------------------------------------------------
// 5) VARIABLES DE ESTADO
// ---------------------------------------------------------------------------
volatile bool hayConexion = false;   // lo actualizan los eventos WiFi
volatile bool eventoConecto = false;
volatile bool eventoDesconecto = false;
volatile int  ultimoMotivoDesconexion = 0;

unsigned long momentoUltimaConexion = 0;   // para el watchdog
unsigned long ultimoReintento = 0;
unsigned long ultimaLectura = 0;
unsigned long ultimoReporteRed = 0;
unsigned long ultimoParpadeo = 0;
unsigned int  contadorDesconexiones = 0;
unsigned int  contadorReconexiones = 0;
bool avisoCaida = false;                   // evita contar varias veces la misma caída

// En ESP8266 los manejadores de eventos DEBEN guardarse en variables globales;
// si se destruyen, el evento deja de dispararse.
// [ESP32] se usaría WiFi.onEvent(funcion, ARDUINO_EVENT_WIFI_STA_GOT_IP), etc.
WiFiEventHandler manejadorIP;
WiFiEventHandler manejadorDesconexion;

// ===========================================================================
//  FUNCIONES AUXILIARES
// ===========================================================================

// Pitidos del buzzer (cortos para no bloquear demasiado el loop)
void pitar(int veces) {
  for (int i = 0; i < veces; i++) {
    digitalWrite(PIN_BUZZER, HIGH);
    delay(80);
    digitalWrite(PIN_BUZZER, LOW);
    delay(80);
  }
}

// Traduce el código de WiFi.status() a texto para documentar fallos
const char* textoEstado(wl_status_t estado) {
  switch (estado) {
    case WL_IDLE_STATUS:     return "IDLE (en espera)";
    case WL_NO_SSID_AVAIL:   return "NO_SSID_AVAIL (no encuentra la red: nombre mal escrito, red 5 GHz o fuera de alcance)";
    case WL_SCAN_COMPLETED:  return "SCAN_COMPLETED";
    case WL_CONNECTED:       return "CONNECTED";
    case WL_CONNECT_FAILED:  return "CONNECT_FAILED (fallo de autenticación)";
    case WL_CONNECTION_LOST: return "CONNECTION_LOST (conexión perdida)";
    case WL_WRONG_PASSWORD:  return "WRONG_PASSWORD (contraseña incorrecta)";
    case WL_DISCONNECTED:    return "DISCONNECTED";
    default:                 return "DESCONOCIDO";
  }
}

// Escanea redes cercanas: sirve para verificar que la red del laboratorio
// es visible (si no aparece, probablemente es solo de 5 GHz).
void escanearRedes() {
  Serial.println(F("\n[SCAN] Buscando redes WiFi de 2.4 GHz..."));
  int n = WiFi.scanNetworks();
  if (n <= 0) {
    Serial.println(F("[SCAN] No se encontraron redes."));
    return;
  }
  Serial.printf("[SCAN] %d redes encontradas:\n", n);
  for (int i = 0; i < n; i++) {
    Serial.printf("  %2d) %-28s  RSSI: %4d dBm  Canal: %2d  %s\n",
                  i + 1,
                  WiFi.SSID(i).c_str(),
                  WiFi.RSSI(i),
                  WiFi.channel(i),
                  (WiFi.encryptionType(i) == ENC_TYPE_NONE) ? "abierta" : "cifrada");
  }
  WiFi.scanDelete();   // libera la memoria del escaneo
}

// Clasifica la intensidad de señal para el informe
const char* calidadSenal(long rssi) {
  if (rssi >= -50) return "Excelente";
  if (rssi >= -60) return "Buena";
  if (rssi >= -70) return "Aceptable";
  if (rssi >= -80) return "Débil";
  return "Muy débil";
}

// Imprime todos los datos que pide la evidencia del monitor serial
void imprimirDatosRed() {
  long rssi = WiFi.RSSI();
  Serial.println(F("\n================ DATOS DE CONEXIÓN ================"));
  Serial.printf("SSID         : %s\n", WiFi.SSID().c_str());
  Serial.printf("Dirección IP : %s  (%s)\n", WiFi.localIP().toString().c_str(),
#ifdef USAR_IP_FIJA
                "IP fija");
#else
                "asignada por DHCP");
#endif
  Serial.printf("Dirección MAC: %s\n", WiFi.macAddress().c_str());
  Serial.printf("RSSI         : %ld dBm (%s)\n", rssi, calidadSenal(rssi));
  Serial.printf("Gateway      : %s\n", WiFi.gatewayIP().toString().c_str());
  Serial.printf("Máscara      : %s\n", WiFi.subnetMask().toString().c_str());
  Serial.printf("DNS          : %s\n", WiFi.dnsIP().toString().c_str());
  Serial.printf("Canal        : %d\n", WiFi.channel());
  Serial.printf("BSSID (AP)   : %s\n", WiFi.BSSIDstr().c_str());
  Serial.printf("Hostname     : %s\n", WiFi.hostname().c_str());
  Serial.println(F("===================================================\n"));
}

// Inicia (o reinicia) el intento de conexión
void conectarWiFi() {
  Serial.printf("[WiFi] Conectando a \"%s\"...\n", WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
}

// ===========================================================================
//  EVENTOS WiFi  (se ejecutan automáticamente cuando cambia el estado)
//  Dentro de los eventos solo se cambian banderas; el trabajo pesado
//  (imprimir, pitar, vaciar buffer) se hace en loop().
// ===========================================================================
void alObtenerIP(const WiFiEventStationModeGotIP& evento) {
  hayConexion = true;
  eventoConecto = true;
}

void alDesconectar(const WiFiEventStationModeDisconnected& evento) {
  hayConexion = false;
  eventoDesconecto = true;
  ultimoMotivoDesconexion = evento.reason;   // código del estándar 802.11
}

// ===========================================================================
//  HC-SR04: mide la distancia con un pulso ultrasónico
//  1) Pulso de 10 µs en TRIG.  2) pulseIn() mide cuánto dura el ECHO en alto
//  (ida y vuelta del sonido).  3) distancia = tiempo × 0,0343 cm/µs ÷ 2.
//  El timeout de 30 ms (≈ 5 m) evita que el programa se bloquee si no hay eco.
// ===========================================================================
float medirDistancia() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  unsigned long duracion = pulseIn(PIN_ECHO, HIGH, 30000UL);
  if (duracion == 0) return -1;            // sin eco: fuera de rango
  return duracion * 0.0343 / 2.0;
}

// ===========================================================================
//  SENSORES Y BUFFER
// ===========================================================================
void guardarEnBuffer(const Lectura& l) {
  int posicion = (inicioBuffer + cantidadBuffer) % TAM_BUFFER;
  if (cantidadBuffer < TAM_BUFFER) {
    cantidadBuffer++;
  } else {
    // Buffer lleno: se sobrescribe la lectura más antigua
    inicioBuffer = (inicioBuffer + 1) % TAM_BUFFER;
    lecturasPerdidas++;
  }
  buffer[posicion] = l;
}

// "Envía" las lecturas guardadas. En la semana 10 esta función publicará
// cada lectura en el broker MQTT; por ahora las imprime como si se enviaran.
void vaciarBuffer() {
  if (cantidadBuffer == 0) return;
  Serial.printf("[BUFFER] Reenviando %d lecturas guardadas durante la desconexión...\n",
                cantidadBuffer);
  while (cantidadBuffer > 0) {
    Lectura& l = buffer[inicioBuffer];
    Serial.printf("  t=%lus  T=%.1f°C  H=%.1f%%  Luz=%d  Dist=%.1fcm\n",
                  l.t / 1000, l.temperatura, l.humedad, l.luz, l.distancia);
    inicioBuffer = (inicioBuffer + 1) % TAM_BUFFER;
    cantidadBuffer--;
    yield();   // evita que el watchdog de hardware reinicie la placa
  }
  if (lecturasPerdidas > 0) {
    Serial.printf("[BUFFER] Aviso: %lu lecturas se perdieron por buffer lleno.\n",
                  lecturasPerdidas);
    lecturasPerdidas = 0;
  }
}

void leerSensores() {
  Lectura l;
  l.t = millis();
  l.humedad = dht.readHumidity();
  l.temperatura = dht.readTemperature();
  l.luz = analogRead(PIN_LDR);
  l.distancia = medirDistancia();

  if (isnan(l.humedad) || isnan(l.temperatura)) {
    Serial.println(F("[DHT] Error de lectura (revisar cableado / pull-up)."));
    return;
  }

  // Control local: el LED de alerta funciona aunque no haya WiFi (el sistema
  // no depende de la nube para su función básica).
  bool objetoCerca = (l.distancia > 0 && l.distancia < DISTANCIA_ALERTA);
  digitalWrite(PIN_ALERTA, (l.temperatura >= TEMP_ALERTA || objetoCerca) ? HIGH : LOW);

  if (hayConexion) {
    // Con conexión: se "envía" directamente (en semana 10 -> MQTT)
    Serial.printf("[DATO] T=%.1f°C  H=%.1f%%  Luz=%d  Dist=%.1fcm  -> enviado\n",
                  l.temperatura, l.humedad, l.luz, l.distancia);
  } else {
    // Sin conexión: se guarda para no perder el dato
    guardarEnBuffer(l);
    Serial.printf("[DATO] T=%.1f°C  H=%.1f%%  Luz=%d  Dist=%.1fcm  -> guardado en buffer (%d/%d)\n",
                  l.temperatura, l.humedad, l.luz, l.distancia, cantidadBuffer, TAM_BUFFER);
  }
}

// ===========================================================================
//  SETUP
// ===========================================================================
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println(F("\n\n=== Semana 9 – Conexión WiFi (ESP8266) ==="));

  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_ALERTA, OUTPUT);
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_LED, LOW);
  digitalWrite(PIN_ALERTA, LOW);
  digitalWrite(PIN_TRIG, LOW);
  digitalWrite(PIN_BUZZER, LOW);

  dht.begin();

  // Watchdog de software del ESP8266 (además del de hardware, ~6 s).
  // Si el loop() se queda bloqueado más de 8 s, la placa se reinicia sola.
  // [ESP32] se usaría esp_task_wdt_init() / esp_task_wdt_add().
  ESP.wdtEnable(8000);

  // Modo estación (cliente). No guardar credenciales en flash en cada begin()
  // para no desgastar la memoria.
  WiFi.mode(WIFI_STA);
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);         // reconexión automática del propio SDK
  WiFi.hostname("ESP8266-Johann-IoT"); // nombre visible en el router

#ifdef USAR_IP_FIJA
  if (!WiFi.config(ipFija, gateway, mascara, dns1)) {
    Serial.println(F("[WiFi] Error al configurar la IP fija."));
  }
#endif

  // Registrar eventos
  manejadorIP          = WiFi.onStationModeGotIP(alObtenerIP);
  manejadorDesconexion = WiFi.onStationModeDisconnected(alDesconectar);

  escanearRedes();
  conectarWiFi();

  // Espera inicial con límite de tiempo (no se queda bloqueado para siempre)
  unsigned long inicio = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - inicio < TIMEOUT_CONEXION_INICIAL) {
    delay(500);
    Serial.print('.');
    digitalWrite(PIN_LED, !digitalRead(PIN_LED));
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    momentoUltimaConexion = millis();
  } else {
    Serial.printf("[WiFi] No se pudo conectar en %lu s. Estado: %s\n",
                  TIMEOUT_CONEXION_INICIAL / 1000, textoEstado(WiFi.status()));
    Serial.println(F("[WiFi] El sistema sigue funcionando en modo local y reintentará."));
    momentoUltimaConexion = millis();  // arranca el conteo del watchdog
  }
}

// ===========================================================================
//  LOOP
// ===========================================================================
void loop() {
  unsigned long ahora = millis();
  ESP.wdtFeed();   // "alimentar" el watchdog: el programa sigue vivo

  // --- a) Atender eventos de conexión -------------------------------------
  if (eventoConecto) {
    eventoConecto = false;
    avisoCaida = false;
    momentoUltimaConexion = ahora;
    digitalWrite(PIN_LED, HIGH);
    if (contadorDesconexiones > 0) {
      contadorReconexiones++;
      Serial.printf("[WiFi] ¡Reconectado! (reconexión #%u)\n", contadorReconexiones);
      pitar(2);
    } else {
      Serial.println(F("[WiFi] ¡Conectado!"));
    }
    imprimirDatosRed();
    vaciarBuffer();
  }

  if (eventoDesconecto) {
    eventoDesconecto = false;
    // El evento se repite en cada intento fallido; solo se cuenta y se pita
    // la primera vez de cada caída (avisoCaida se reinicia al reconectar).
    if (!avisoCaida) {
      avisoCaida = true;
      contadorDesconexiones++;
      Serial.printf("[WiFi] Conexión perdida. Motivo 802.11: %d | Estado: %s\n",
                    ultimoMotivoDesconexion, textoEstado(WiFi.status()));
      pitar(1);
    } else {
      Serial.printf("[WiFi] Intento fallido. Motivo 802.11: %d\n", ultimoMotivoDesconexion);
    }
  }

  // --- b) Estrategias de recuperación -------------------------------------
  if (!hayConexion) {
    // LED parpadeando = reconectando
    if (ahora - ultimoParpadeo >= 300) {
      ultimoParpadeo = ahora;
      digitalWrite(PIN_LED, !digitalRead(PIN_LED));
    }

    // Reintento manual periódico (por si la reconexión automática se atasca)
    if (ahora - ultimoReintento >= INTERVALO_REINTENTO) {
      ultimoReintento = ahora;
      Serial.printf("[WiFi] Reintentando... (%lu s sin red)\n",
                    (ahora - momentoUltimaConexion) / 1000);
      WiFi.disconnect();
      conectarWiFi();
    }

    // Watchdog de conexión: demasiado tiempo sin red -> reinicio completo
    if (ahora - momentoUltimaConexion >= TIEMPO_MAX_SIN_RED) {
      Serial.println(F("[WATCHDOG] Más de 2 min sin red. Reiniciando el ESP8266..."));
      delay(100);
      ESP.restart();
    }
  } else {
    momentoUltimaConexion = ahora;   // mientras haya red, el watchdog no actúa
  }

  // --- c) Lectura de sensores (con o sin red) -----------------------------
  if (ahora - ultimaLectura >= INTERVALO_LECTURA) {
    ultimaLectura = ahora;
    leerSensores();
  }

  // --- d) Reporte periódico de la señal ------------------------------------
  if (hayConexion && ahora - ultimoReporteRed >= INTERVALO_REPORTE_RED) {
    ultimoReporteRed = ahora;
    long rssi = WiFi.RSSI();
    Serial.printf("[RED] IP: %s | MAC: %s | RSSI: %ld dBm (%s) | Caídas: %u\n",
                  WiFi.localIP().toString().c_str(),
                  WiFi.macAddress().c_str(),
                  rssi, calidadSenal(rssi), contadorDesconexiones);
  }
}
