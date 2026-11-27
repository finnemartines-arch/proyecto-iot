/*
 * ============================================================================
 *  AirUTS - Nodo IoT de monitoreo de calidad del aire, ruido y confort
 *  Curso: Internet de las Cosas (TSI519) - Unidades Tecnologicas de Santander
 *  Autor: Johann Camilo Martinez Serrano  |  Equipo MQTT: johann_alexis
 * ----------------------------------------------------------------------------
 *  Placa: NodeMCU ESP8266 (ESP-12E)
 *  Sensores: MQ-135 (gases / CO2 equivalente), DHT11/DHT22 (temp/humedad),
 *            microfono analogico (ruido), LDR (luz), HC-SR04 (paso por puerta)
 *  Actuadores: LED verde, LED rojo, buzzer activo
 *  Comunicacion: WiFi + MQTT (PubSubClient), mensajes JSON (ArduinoJson 7)
 *
 *  Librerias (Gestor de librerias del Arduino IDE):
 *    - PubSubClient            (Nick O'Leary)
 *    - DHT sensor library      (Adafruit) + Adafruit Unified Sensor
 *    - Adafruit ADS1X15        (Adafruit)
 *    - ArduinoJson             (Benoit Blanchon) version 7.x
 * ============================================================================
 */

#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <Wire.h>
#include <Adafruit_ADS1X15.h>
#include <ArduinoJson.h>
#include <EEPROM.h>
#include <time.h>

// ============================================================================
//  1. CONFIGURACION  (lo unico que normalmente hay que cambiar)
// ============================================================================
#define WIFI_SSID      "TU_RED_WIFI"
#define WIFI_PASS      "TU_CLAVE_WIFI"

#define MQTT_HOST      "broker.hivemq.com"   // cambiar por el broker del curso
#define MQTT_PORT      1883
#define MQTT_USER      ""                    // vacio si el broker es abierto
#define MQTT_PASS      ""

#define TOPIC_BASE     "aula/uts/johann_alexis/airuts"
#define BLOQUE         "B"                   // bloque del salon
#define SALON          "301"                 // numero del salon

#define USE_ADS1115    true    // false = modo alterno sin ADS1115 (ver informe)
#define DHT_TYPE       DHT11   // o DHT22

// ---- Pines (NodeMCU) -------------------------------------------------------
#define PIN_DHT        D4      // GPIO2
#define PIN_TRIG       D3      // GPIO0
#define PIN_ECHO       D7      // GPIO13  (con divisor 1k/2k: ECHO sale a 5 V)
#define PIN_LED_VERDE  D5      // GPIO14
#define PIN_LED_ROJO   D6      // GPIO12
#define PIN_BUZZER     D8      // GPIO15
#define PIN_RUIDO_DO   D0      // GPIO16  (solo en modo alterno)
#define PIN_ANALOG     A0      // microfono (o MQ-135 en modo alterno)

// ---- Canales del ADS1115 ---------------------------------------------------
#define ADS_CH_MQ135   0
#define ADS_CH_LDR     1

// ---- MQ-135 ----------------------------------------------------------------
#define MQ_VC          5.0     // tension de alimentacion del modulo
#define MQ_RL_KOHM     1.0     // resistencia de carga del modulo (suele ser 1k "102")
#define MQ_DIVISOR     1.5     // divisor 10k/20k: V_AO = V_medido * 30/20
#define MQ_PAR_A       116.6020682   // curva CO2 (Rs/R0 vs ppm), ajuste comun
#define MQ_PAR_B       -2.769034857
#define CO2_EXTERIOR   420.0   // ppm de referencia para calibrar al aire libre
#define MQ_R0_DEFECTO  76.63   // R0 por defecto (kOhm) hasta calibrar
#define CALENTAMIENTO_MS (10UL * 60UL * 1000UL)  // 10 min de calentamiento

// ---- Ruido -----------------------------------------------------------------
//  dB_aprox = RUIDO_A * log10(pico_a_pico) + RUIDO_B
//  Calibrar comparando con una app sonometro (ver plan de pruebas).
#define RUIDO_A        20.0
#define RUIDO_B        20.0
#define VENTANA_RUIDO_MS 50

// ---- HC-SR04 (montado sobre el marco de la puerta, mirando al piso) --------
#define PUERTA_UMBRAL_CM   150   // menos de esto = hay una persona debajo
#define PUERTA_REARME_MS   700   // tiempo minimo entre dos pasos
#define OCUPADO_VENTANA_MS (15UL * 60UL * 1000UL)

// ---- Tiempos ---------------------------------------------------------------
#define PUBLICAR_MS_DEF    10000UL   // telemetria cada 10 s
#define ALARMA_RETARDO_MS  30000UL   // critico sostenido 30 s antes del buzzer

// ============================================================================
//  2. UMBRALES DEL SEMAFORO (modificables por MQTT con la accion "umbral")
// ============================================================================
struct Umbral { float modBajo, modAlto, critBajo, critAlto; };
//  BUENO      : modBajo  <= x <= modAlto
//  MODERADO   : critBajo <= x < modBajo  o  modAlto < x <= critAlto
//  CRITICO    : x < critBajo  o  x > critAlto
Umbral uCO2   = {    0,  800,     0, 1200 };   // ppm CO2 equivalente
Umbral uRuido = {    0,   55,     0,   70 };   // dB aprox.
Umbral uTemp  = {   20,   26,    18,   29 };   // grados C
Umbral uHum   = {   30,   70,    25,   80 };   // % HR

enum Nivel { BUENO = 0, MODERADO = 1, CRITICO = 2 };
const char* NIVEL_TXT[] = { "BUENO", "MODERADO", "CRITICO" };

// ============================================================================
//  3. OBJETOS Y ESTADO GLOBAL
// ============================================================================
WiFiClient wifi;
PubSubClient mqtt(wifi);
DHT dht(PIN_DHT, DHT_TYPE);
#if USE_ADS1115
Adafruit_ADS1115 ads;
bool adsOk = false;
#endif

String tTelemetria, tEstado, tAlerta, tCmd, tEvento, clientId;

struct Persistente { uint32_t magic; float r0; uint32_t publicarMs; };
Persistente cfg;
const uint32_t MAGIC = 0xA1A2C0DE;

// Lecturas
float temp = NAN, hum = NAN, co2 = NAN, rsR0 = NAN, luz = NAN;
float ruidoAcumEnergia = 0; uint16_t ruidoMuestras = 0; float ruidoMax = 0;
float ruidoUltimo = NAN;
uint16_t pasosIntervalo = 0; uint32_t pasosTotal = 0;
unsigned long ultimoPaso = 0; bool personaDebajo = false;

// Estado de alarma
Nivel nivelActual = BUENO; String causaActual = "ninguna"; float valorCausa = 0;
unsigned long inicioCritico = 0; unsigned long silencioHasta = 0;

// Temporizadores
unsigned long tPublicar = 0, tRuido = 0, tPuerta = 0, tReconexion = 0, tParpadeo = 0;
bool estadoParpadeo = false;

// ============================================================================
//  4. UTILIDADES
// ============================================================================
void guardarCfg() { EEPROM.put(0, cfg); EEPROM.commit(); }

void cargarCfg() {
  EEPROM.begin(64);
  EEPROM.get(0, cfg);
  if (cfg.magic != MAGIC || isnan(cfg.r0) || cfg.r0 <= 0) {
    cfg.magic = MAGIC; cfg.r0 = MQ_R0_DEFECTO; cfg.publicarMs = PUBLICAR_MS_DEF;
    guardarCfg();
  }
}

bool calentando() { return millis() < CALENTAMIENTO_MS; }

Nivel evaluar(float x, const Umbral& u) {
  if (isnan(x)) return BUENO;
  if (x < u.critBajo || x > u.critAlto) return CRITICO;
  if (x < u.modBajo  || x > u.modAlto)  return MODERADO;
  return BUENO;
}

void publicarEvento(const String& msg) {
  JsonDocument d;
  d["id"] = clientId; d["evento"] = msg; d["uptime_s"] = millis() / 1000;
  String s; serializeJson(d, s);
  mqtt.publish(tEvento.c_str(), s.c_str());
  Serial.println("[EVENTO] " + msg);
}

// ============================================================================
//  5. LECTURA DE SENSORES
// ============================================================================

// Factor de correccion del MQ-135 por temperatura y humedad (ajuste empirico
// sobre las curvas del fabricante, usado en la libreria MQ135 de G. Krocker).
float correccionMQ(float t, float h) {
  if (isnan(t) || isnan(h)) return 1.0;
  if (t < 20) return 0.00035 * t * t - 0.02718 * t + 1.39538 - (h - 33.0) * 0.0018;
  return -0.003333333 * t - 0.001923077 * h + 1.130128205;
}

// Devuelve la resistencia del sensor Rs en kOhm (o NAN si no hay lectura)
float leerRsMQ() {
  float vAO;
#if USE_ADS1115
  if (!adsOk) return NAN;
  int16_t raw = ads.readADC_SingleEnded(ADS_CH_MQ135);
  vAO = ads.computeVolts(raw) * MQ_DIVISOR;
#else
  vAO = analogRead(PIN_ANALOG) / 1023.0 * 3.3 * MQ_DIVISOR;
#endif
  if (vAO < 0.01) return NAN;
  return MQ_RL_KOHM * (MQ_VC - vAO) / vAO;
}

void leerMQ135() {
  float rs = leerRsMQ();
  if (isnan(rs)) { co2 = NAN; rsR0 = NAN; return; }
  float rsCorr = rs / correccionMQ(temp, hum);
  rsR0 = rsCorr / cfg.r0;
  co2 = MQ_PAR_A * pow(rsR0, MQ_PAR_B);
  if (co2 > 5000) co2 = 5000;                 // fuera del rango util del sensor
}

// Calibracion: con el nodo AL AIRE LIBRE (o salon vacio y ventilado),
// se asume CO2_EXTERIOR ppm y se despeja R0.
bool calibrarMQ() {
  if (calentando()) return false;
  float suma = 0; int n = 0;
  for (int i = 0; i < 20; i++) {
    float rs = leerRsMQ();
    if (!isnan(rs)) { suma += rs / correccionMQ(temp, hum); n++; }
    delay(100);
  }
  if (n == 0) return false;
  float rs = suma / n;
  cfg.r0 = rs / pow(CO2_EXTERIOR / MQ_PAR_A, 1.0 / MQ_PAR_B);
  guardarCfg();
  return true;
}

void leerDHT() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (!isnan(t)) temp = t;
  if (!isnan(h)) hum = h;
}

void leerLuz() {
#if USE_ADS1115
  if (!adsOk) { luz = NAN; return; }
  float v = ads.computeVolts(ads.readADC_SingleEnded(ADS_CH_LDR));
  luz = constrain(v / 3.3 * 100.0, 0, 100);  // % relativo (mas luz = mas %)
#else
  luz = NAN;
#endif
}

// Ruido: pico a pico del microfono en una ventana corta, cada segundo.
// Se acumula la "energia" para sacar un promedio equivalente por intervalo.
void muestrearRuido() {
#if USE_ADS1115
  int vMin = 1023, vMax = 0;
  unsigned long t0 = millis();
  while (millis() - t0 < VENTANA_RUIDO_MS) {
    int v = analogRead(PIN_ANALOG);
    if (v < vMin) vMin = v;
    if (v > vMax) vMax = v;
    delayMicroseconds(250);
    yield();                                   // no bloquear el WiFi
  }
  int ptp = max(vMax - vMin, 1);
  float db = RUIDO_A * log10((float)ptp) + RUIDO_B;
#else
  // Modo alterno: solo hay salida digital (supera / no supera el umbral
  // ajustado con el potenciometro del modulo).
  float db = digitalRead(PIN_RUIDO_DO) == HIGH ? uRuido.critAlto + 1 : uRuido.modAlto - 10;
#endif
  ruidoUltimo = db;
  ruidoAcumEnergia += pow(10.0, db / 10.0);
  ruidoMuestras++;
  if (db > ruidoMax) ruidoMax = db;
}

float ruidoEquivalente() {
  if (ruidoMuestras == 0) return NAN;
  return 10.0 * log10(ruidoAcumEnergia / ruidoMuestras);
}

// HC-SR04 sobre la puerta: cuenta un paso cuando alguien entra en el cono.
void revisarPuerta() {
  digitalWrite(PIN_TRIG, LOW);  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH); delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  unsigned long dur = pulseIn(PIN_ECHO, HIGH, 25000UL);   // max ~4 m
  if (dur == 0) return;
  float cm = dur * 0.0343 / 2.0;
  bool debajo = cm < PUERTA_UMBRAL_CM;
  if (debajo && !personaDebajo && millis() - ultimoPaso > PUERTA_REARME_MS) {
    pasosIntervalo++; pasosTotal++; ultimoPaso = millis();
  }
  personaDebajo = debajo;
}

bool ocupado() {
  return pasosTotal > 0 && (millis() - ultimoPaso) < OCUPADO_VENTANA_MS;
}

// ============================================================================
//  6. LOGICA DEL SEMAFORO Y ALARMAS
// ============================================================================
void evaluarNivel(float ruidoEq) {
  Nivel n = BUENO; String causa = "ninguna"; float val = 0;
  struct { const char* nombre; float v; Umbral* u; bool activo; } vars[] = {
    { "co2",      co2,     &uCO2,   !calentando() },
    { "ruido",    ruidoEq, &uRuido, true },
    { "temp",     temp,    &uTemp,  true },
    { "humedad",  hum,     &uHum,   true },
  };
  for (auto& x : vars) {
    if (!x.activo || isnan(x.v)) continue;
    Nivel e = evaluar(x.v, *x.u);
    if (e > n) { n = e; causa = x.nombre; val = x.v; }
  }

  if (n == CRITICO && nivelActual != CRITICO) inicioCritico = millis();

  if (n != nivelActual || causa != causaActual) {
    nivelActual = n; causaActual = causa; valorCausa = val;
    JsonDocument d;
    d["id"] = clientId; d["bloque"] = BLOQUE; d["salon"] = SALON;
    d["nivel"] = NIVEL_TXT[n]; d["causa"] = causa; d["valor"] = round(val * 10) / 10.0;
    d["ts"] = (long)time(nullptr) > 1700000000L ? (long)time(nullptr) : 0;
    String s; serializeJson(d, s);
    mqtt.publish(tAlerta.c_str(), s.c_str(), true);   // retenido
    Serial.println("[ALERTA] " + s);
  }
}

void actualizarIndicadores() {
  unsigned long ahora = millis();
  if (ahora - tParpadeo > 500) { tParpadeo = ahora; estadoParpadeo = !estadoParpadeo; }

  bool calentandoParpadeo = calentando() && estadoParpadeo;
  switch (nivelActual) {
    case BUENO:
      digitalWrite(PIN_LED_VERDE, calentando() ? calentandoParpadeo : HIGH);
      digitalWrite(PIN_LED_ROJO, LOW);
      digitalWrite(PIN_BUZZER, LOW);
      break;
    case MODERADO:
      digitalWrite(PIN_LED_VERDE, LOW);
      digitalWrite(PIN_LED_ROJO, estadoParpadeo);
      digitalWrite(PIN_BUZZER, LOW);
      break;
    case CRITICO: {
      digitalWrite(PIN_LED_VERDE, LOW);
      digitalWrite(PIN_LED_ROJO, HIGH);
      bool sostenido = ahora - inicioCritico > ALARMA_RETARDO_MS;
      bool silenciado = ahora < silencioHasta;
      // pitido corto de 200 ms cada 2 s
      bool pitido = (ahora % 2000) < 200;
      digitalWrite(PIN_BUZZER, (sostenido && !silenciado && pitido) ? HIGH : LOW);
      break;
    }
  }
}

// ============================================================================
//  7. MQTT: PUBLICACION Y COMANDOS
// ============================================================================
// Lee todos los sensores lentos y actualiza el semaforo.
// Se ejecuta SIEMPRE, haya o no conexion, para que la alarma local funcione sin red.
float ruidoEqActual = NAN;
void medirYEvaluar() {
  leerDHT();
  leerMQ135();
  leerLuz();
  ruidoEqActual = ruidoEquivalente();
  evaluarNivel(ruidoEqActual);
}

void reiniciarAcumuladores() {
  ruidoAcumEnergia = 0; ruidoMuestras = 0; ruidoMax = 0; pasosIntervalo = 0;
}

void publicarTelemetria() {
  float ruidoEq = ruidoEqActual;

  JsonDocument d;
  d["id"] = clientId;
  d["bloque"] = BLOQUE;
  d["salon"] = SALON;
  long epoch = (long)time(nullptr);
  d["ts"] = epoch > 1700000000L ? epoch : 0;
  d["uptime_s"] = millis() / 1000;
  if (!isnan(temp))    d["temp"] = round(temp * 10) / 10.0;
  if (!isnan(hum))     d["hum"]  = round(hum * 10) / 10.0;
  if (!isnan(co2))     d["co2"]  = (int)round(co2);
  if (!isnan(rsR0))    d["rs_r0"] = round(rsR0 * 1000) / 1000.0;
  d["calentando"] = calentando();
  if (!isnan(ruidoEq)) d["ruido_db"] = round(ruidoEq * 10) / 10.0;
  if (ruidoMuestras)   d["ruido_max"] = round(ruidoMax * 10) / 10.0;
  if (!isnan(luz))     d["luz"] = (int)round(luz);
  d["pasos"] = pasosIntervalo;
  d["pasos_total"] = pasosTotal;
  d["ocupado"] = ocupado();
  d["nivel"] = NIVEL_TXT[nivelActual];
  d["causa"] = causaActual;
  d["rssi"] = WiFi.RSSI();

  String s; serializeJson(d, s);
  bool ok = mqtt.publish(tTelemetria.c_str(), s.c_str());
  Serial.printf("[TX %s] %s\n", ok ? "ok" : "FALLO", s.c_str());
}

Umbral* umbralPorNombre(const String& v) {
  if (v == "co2") return &uCO2;
  if (v == "ruido") return &uRuido;
  if (v == "temp") return &uTemp;
  if (v == "humedad") return &uHum;
  return nullptr;
}

void alRecibir(char* topic, byte* payload, unsigned int len) {
  JsonDocument d;
  if (deserializeJson(d, payload, len)) { publicarEvento("json_invalido"); return; }
  String accion = d["accion"] | "";
  Serial.println("[CMD] " + accion);

  if (accion == "silenciar") {
    int min = d["minutos"] | 10;
    silencioHasta = millis() + (unsigned long)min * 60000UL;
    publicarEvento("silenciado_" + String(min) + "_min");
  } else if (accion == "probar") {
    for (int i = 0; i < 3; i++) {
      digitalWrite(PIN_LED_VERDE, HIGH); digitalWrite(PIN_LED_ROJO, HIGH); digitalWrite(PIN_BUZZER, HIGH);
      delay(150);
      digitalWrite(PIN_LED_VERDE, LOW);  digitalWrite(PIN_LED_ROJO, LOW);  digitalWrite(PIN_BUZZER, LOW);
      delay(150);
    }
    publicarEvento("prueba_ok");
  } else if (accion == "calibrar") {
    publicarEvento(calibrarMQ() ? "calibrado_r0_" + String(cfg.r0, 2) : "calibracion_rechazada_calentando");
  } else if (accion == "intervalo") {
    int s = d["segundos"] | 10;
    cfg.publicarMs = constrain(s, 5, 300) * 1000UL; guardarCfg();
    publicarEvento("intervalo_" + String(cfg.publicarMs / 1000) + "_s");
  } else if (accion == "umbral") {
    Umbral* u = umbralPorNombre(d["variable"] | "");
    if (!u) { publicarEvento("variable_desconocida"); return; }
    if (d["moderado"].is<float>()) u->modAlto  = d["moderado"];
    if (d["critico"].is<float>())  u->critAlto = d["critico"];
    publicarEvento(String("umbral_actualizado_") + (const char*)(d["variable"] | ""));
  } else if (accion == "reiniciar") {
    publicarEvento("reiniciando");
    delay(200); ESP.restart();
  } else {
    publicarEvento("accion_desconocida");
  }
}

// ============================================================================
//  8. CONEXION WIFI / MQTT (no bloqueante)
// ============================================================================
void asegurarConexion() {
  if (WiFi.status() != WL_CONNECTED) return;    // el WiFi reconecta solo
  if (mqtt.connected()) return;
  if (millis() - tReconexion < 5000) return;
  tReconexion = millis();

  Serial.print("[MQTT] conectando a " MQTT_HOST "... ");
  // Last Will: si el nodo se cae, el broker publica "offline" retenido
  bool ok = strlen(MQTT_USER)
    ? mqtt.connect(clientId.c_str(), MQTT_USER, MQTT_PASS, tEstado.c_str(), 1, true, "offline")
    : mqtt.connect(clientId.c_str(), tEstado.c_str(), 1, true, "offline");
  if (ok) {
    Serial.println("ok");
    mqtt.publish(tEstado.c_str(), "online", true);
    mqtt.subscribe(tCmd.c_str(), 1);
    publicarEvento("conectado_ip_" + WiFi.localIP().toString());
  } else {
    Serial.printf("fallo rc=%d\n", mqtt.state());
  }
}

// ============================================================================
//  9. SETUP Y LOOP
// ============================================================================
void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.println("\n=== AirUTS nodo ===");

  pinMode(PIN_LED_VERDE, OUTPUT); pinMode(PIN_LED_ROJO, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);    digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_TRIG, OUTPUT);      pinMode(PIN_ECHO, INPUT);
#if !USE_ADS1115
  pinMode(PIN_RUIDO_DO, INPUT);
#endif

  cargarCfg();
  dht.begin();
#if USE_ADS1115
  Wire.begin(D2, D1);
  adsOk = ads.begin();
  ads.setGain(GAIN_ONE);            // +-4.096 V
  Serial.println(adsOk ? "ADS1115 ok" : "ADS1115 NO encontrado");
#endif

  clientId = "airuts-" + String(ESP.getChipId(), HEX);
  String base = String(TOPIC_BASE) + "/" + BLOQUE + "/" + SALON;
  tTelemetria = base + "/telemetria";
  tEstado     = base + "/estado";
  tAlerta     = base + "/alerta";
  tCmd        = base + "/cmd";
  tEvento     = base + "/evento";

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("[WiFi] conectando");
  for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; i++) { delay(250); Serial.print("."); }
  Serial.println(WiFi.status() == WL_CONNECTED ? " ok " + WiFi.localIP().toString() : " (seguira intentando)");

  configTime(-5 * 3600, 0, "pool.ntp.org", "time.google.com");   // hora de Colombia

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(alRecibir);
  mqtt.setBufferSize(512);

  Serial.printf("R0 MQ-135 = %.2f kOhm | calentando %lu min\n", cfg.r0, CALENTAMIENTO_MS / 60000UL);
}

void loop() {
  asegurarConexion();
  mqtt.loop();

  unsigned long ahora = millis();
  if (ahora - tRuido  >= 1000) { tRuido = ahora;  muestrearRuido(); }
  if (ahora - tPuerta >= 100)  { tPuerta = ahora; revisarPuerta(); }
  if (ahora - tPublicar >= cfg.publicarMs) {
    tPublicar = ahora;
    medirYEvaluar();                          // siempre: el semaforo no depende de la red
    if (mqtt.connected()) publicarTelemetria();
    reiniciarAcumuladores();
  }
  actualizarIndicadores();
}
