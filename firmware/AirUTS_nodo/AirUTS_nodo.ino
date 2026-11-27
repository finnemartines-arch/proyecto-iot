/*
 * ============================================================================
 *  AirUTS - Nodo IoT de monitoreo ambiental de aulas (versión final integrada)
 *  Internet de las Cosas (TSI519) - Unidades Tecnológicas de Santander (UTS)
 *  Equipo johann_alexis: Johann Camilo Martínez Serrano · Edinson Alexis Moreno Afanador
 * ----------------------------------------------------------------------------
 *  Integra lo trabajado en el semestre:
 *    S7  Monitor serial en formato tabla, validación y alertas por rango
 *    S8  Semáforo local (LED verde/rojo + buzzer) con histéresis
 *    S9  WiFi con IP/MAC/RSSI y reconexión automática
 *    S10 MQTT: tópicos jerárquicos, QoS, LWT (estado online/offline)
 *    S12 Adafruit IO: publicación autenticada + control remoto (led-rojo, buzzer)
 *    S13 Luminosidad (LDR) para la regla de IFTTT / alertas
 *    S14-15 Los datos siguen a Python -> SQLite -> Grafana + umbral dinámico
 *
 *  Placa: NodeMCU 1.0 (ESP-12E Module) - ESP8266
 *  Librerías: Adafruit MQTT Library, DHT sensor library (+ Adafruit Unified Sensor)
 *  Credenciales: copiar secrets.example.h como secrets.h y llenarlo (no se sube a GitHub)
 *
 *  Patrones de diseño aplicados en este archivo (ver informe, sección de patrones):
 *    Proxy           -> ProxyDHT: cachea el DHT11 (máx. 1 lectura cada 2 s)
 *    Factory Method  -> crearSensorClima(): crea el sensor según TIPO_DHT
 *    Adapter         -> AdaptadorLDR: convierte cuentas del ADC (0-1023) a lux
 *    Bridge          -> Semaforo (abstracción) usa Actuador (LED/Buzzer, implementación)
 *    Facade          -> NodoAirUTS: el loop() solo llama nodo.actualizar()
 *    Singleton       -> NodoAirUTS::instancia(): un único nodo / cliente MQTT
 * ============================================================================
 */

#include <ESP8266WiFi.h>
#include <DHT.h>
#include "Adafruit_MQTT.h"
#include "Adafruit_MQTT_Client.h"
#include "secrets.h"   // WIFI_SSID, WIFI_PASS, AIO_USERNAME, AIO_KEY

// ============================================================================
//  1. CONFIGURACIÓN
// ============================================================================
// Niveles del semáforo. Va aquí arriba porque el IDE de Arduino genera
// prototipos automáticos de las funciones antes de la primera función.
enum Nivel { BUENO, MODERADO, CRITICO };

#define AIO_SERVER   "io.adafruit.com"
#define AIO_PORT     1883

// ---- Pines (NodeMCU) -------------------------------------------------------
#define PIN_DHT        D5   // GPIO14  DHT11 DATA
#define PIN_LDR        A0   // ADC     divisor LDR + 10 kΩ
#define PIN_MQ135_DO   D0   // GPIO16  salida digital del MQ-135 (divisor 10k/20k si el módulo va a 5 V)
#define PIN_TRIG       D6   // GPIO12  HC-SR04 TRIG
#define PIN_ECHO       D7   // GPIO13  HC-SR04 ECHO (divisor 1k/2k: ECHO sale a 5 V)
#define PIN_LED_VERDE  D1   // GPIO5   + 220 Ω a GND
#define PIN_LED_ROJO   D2   // GPIO4   + 220 Ω a GND
#define PIN_BUZZER     D8   // GPIO15  buzzer activo a GND (D8 debe estar en bajo al arrancar)

// ---- Habilitar / deshabilitar módulos (por si falta alguno en el montaje) ---
#define USAR_MQ135     true
#define USAR_HCSR04    true
#define TIPO_DHT       DHT11

// ---- Tiempos ----------------------------------------------------------------
const unsigned long T_PUBLICAR    = 20000;  // 5 feeds cada 20 s = 15 datos/min (límite gratis: 30/min)
const unsigned long T_SERIAL      = 2000;   // tabla en monitor serial (S7)
const unsigned long T_PUERTA      = 150;    // muestreo del HC-SR04
const unsigned long T_MQ_CALENTAR = 120000; // 2 min de calentamiento del MQ-135 (10 min en uso real)
const unsigned long T_CRITICO_BUZ = 30000;  // el buzzer suena si el nivel crítico dura 30 s
const unsigned long T_SILENCIO    = 600000; // silencio de 10 min al apagar el buzzer desde la nube

// ---- Umbrales locales (con histéresis, S8) ---------------------------------
const float TEMP_MODERADO = 28.0;   // °C  (S8: LED rojo si T > 28 °C)
const float TEMP_CRITICO  = 32.0;   // °C
const float HISTERESIS_T  = 0.5;    // °C  para no oscilar en el borde
const float HUM_MIN = 30.0, HUM_MAX = 70.0;   // % confort en aulas
const float LUZ_MINIMA = 150.0;     // lux mínimos con el aula ocupada
const int   DIST_OCUPADO_CM = 50;   // HC-SR04: algo/alguien a menos de 50 cm = presencia
const unsigned long T_OCUPADO = 300000;       // presencia válida 5 min después del último paso
const bool  MQ_ACTIVO_BAJO = true;  // la mayoría de módulos ponen DO en LOW al detectar gas

// ============================================================================
//  2. CLASES (patrones de diseño)
// ============================================================================

// ---- Factory Method + Proxy: sensor de clima ------------------------------
class SensorClima {
 public:
  virtual bool leer(float &t, float &h) = 0;
  virtual ~SensorClima() {}
};

// Proxy: protege al DHT11 de lecturas muy seguidas y descarta valores imposibles
class ProxyDHT : public SensorClima {
  DHT real;
  float t = NAN, h = NAN;
  unsigned long ultima = 0;
 public:
  ProxyDHT(uint8_t pin, uint8_t tipo) : real(pin, tipo) {}
  void iniciar() { real.begin(); }
  bool leer(float &to, float &ho) override {
    if (ultima == 0 || millis() - ultima >= 2000) {
      ultima = millis();
      float nt = real.readTemperature(), nh = real.readHumidity();
      // Validación (S7/S8): el DHT11 mide 0-50 °C y 20-90 %; al arrancar a veces da 0.8 °C / 0 %
      if (!isnan(nt) && !isnan(nh) && nt > 1 && nt < 60 && nh > 5 && nh <= 100) { t = nt; h = nh; }
    }
    to = t; ho = h;
    return !isnan(t);
  }
};

// Factory Method: un solo lugar decide qué sensor de clima crear
ProxyDHT *crearSensorClima() { return new ProxyDHT(PIN_DHT, TIPO_DHT); }

// ---- Adapter: LDR (cuentas del ADC) -> lux ---------------------------------
class AdaptadorLDR {
  const float VCC = 3.3, R_FIJA = 10000.0, RL10 = 50000.0, GAMMA = 0.7;
 public:
  float lux() {
    long suma = 0;
    for (int i = 0; i < 10; i++) { suma += analogRead(PIN_LDR); delay(2); }
    float adc = constrain(suma / 10.0, 1.0, 1022.0);
    float vout = adc / 1023.0 * VCC;
    float rLdr = R_FIJA * (VCC - vout) / vout;
    return min(10.0 * pow(RL10 / rLdr, 1.0 / GAMMA), 20000.0);   // tope: la LDR satura con luz directa
  }
};

// ---- Bridge: Actuador (implementación) ------------------------------------
class Actuador {
 public:
  virtual void poner(bool encendido) = 0;
  virtual ~Actuador() {}
};
class ActuadorDigital : public Actuador {   // LED o buzzer activo
  uint8_t pin;
 public:
  ActuadorDigital(uint8_t p) : pin(p) { pinMode(pin, OUTPUT); digitalWrite(pin, LOW); }
  void poner(bool e) override { digitalWrite(pin, e ? HIGH : LOW); }
};

// (enum Nivel se declara arriba, en la sección 1, por los prototipos automáticos del IDE)
const char *nombreNivel(Nivel n) { return n == BUENO ? "BUENO" : n == MODERADO ? "MODERADO" : "CRITICO"; }

// Semaforo (abstracción): decide QUÉ mostrar; los Actuadores saben CÓMO hacerlo
class Semaforo {
  Actuador *verde, *rojo, *buzzer;
  unsigned long inicioCritico = 0, silencioHasta = 0;
 public:
  bool ledRojoRemoto = false;   // interruptor "led-rojo" de Adafruit IO
  bool buzzerRemoto = false;    // interruptor "buzzer" de Adafruit IO
  Semaforo(Actuador *v, Actuador *r, Actuador *b) : verde(v), rojo(r), buzzer(b) {}
  void silenciar() { silencioHasta = millis() + T_SILENCIO; }
  void mostrar(Nivel n, bool calentando) {
    unsigned long ahora = millis();
    bool parpadeo = (ahora / 500) % 2;
    if (n == CRITICO) { if (inicioCritico == 0) inicioCritico = ahora; } else inicioCritico = 0;

    verde->poner(n == BUENO && (!calentando || parpadeo));   // parpadea mientras calienta el MQ-135
    rojo->poner(ledRojoRemoto || n == CRITICO || (n == MODERADO && parpadeo));

    bool alarma = n == CRITICO && inicioCritico && ahora - inicioCritico >= T_CRITICO_BUZ
                  && ahora > silencioHasta && (ahora / 1000) % 2 == 0;   // pitido intermitente
    buzzer->poner(buzzerRemoto || alarma);
  }
};

// ============================================================================
//  3. FACHADA + SINGLETON: el nodo completo
// ============================================================================
#define FEED(nombre) AIO_USERNAME "/feeds/" nombre

class NodoAirUTS {
  WiFiClient cliente;
  Adafruit_MQTT_Client mqtt;
  Adafruit_MQTT_Publish pubLuz, pubTemp, pubHum, pubAire, pubOcup, pubEstado, getLed, getBuzzer;
  Adafruit_MQTT_Subscribe subLed, subBuzzer;

  ProxyDHT *clima;
  AdaptadorLDR ldr;
  ActuadorDigital ledVerde, ledRojo, buz;
  Semaforo semaforo;

  float temp = NAN, hum = NAN, lux = 0;
  bool aireMalo = false, ocupado = false, objetoCerca = false;
  long distancia = -1;
  unsigned long pasos = 0, ultimoPaso = 0;
  Nivel nivel = BUENO;
  String causa = "-";
  unsigned long tPub = 0, tSerial = 0, tPuerta = 0, tPing = 0, tReconexion = 0, inicio = 0;

  NodoAirUTS()
      : mqtt(&cliente, AIO_SERVER, AIO_PORT, AIO_USERNAME, AIO_KEY),
        pubLuz(&mqtt, FEED("luminosidad")), pubTemp(&mqtt, FEED("temperatura-a")),
        pubHum(&mqtt, FEED("humedad-a")), pubAire(&mqtt, FEED("aire-a")),
        pubOcup(&mqtt, FEED("ocupacion-a")), pubEstado(&mqtt, FEED("estado-a")),
        getLed(&mqtt, FEED("led-rojo") "/get"), getBuzzer(&mqtt, FEED("buzzer") "/get"),
        subLed(&mqtt, FEED("led-rojo"), MQTT_QOS_1), subBuzzer(&mqtt, FEED("buzzer"), MQTT_QOS_1),
        ledVerde(PIN_LED_VERDE), ledRojo(PIN_LED_ROJO), buz(PIN_BUZZER),
        semaforo(&ledVerde, &ledRojo, &buz) {}

 public:
  static NodoAirUTS &instancia() { static NodoAirUTS unico; return unico; }   // Singleton

  void iniciar() {
    Serial.begin(115200);
    delay(200);
    Serial.println(F("\n=== AirUTS · Nodo Aula A ==="));
    inicio = millis();
    clima = crearSensorClima();
    clima->iniciar();
    pinMode(PIN_MQ135_DO, INPUT);
    pinMode(PIN_TRIG, OUTPUT);
    pinMode(PIN_ECHO, INPUT);
    mqtt.subscribe(&subLed);
    mqtt.subscribe(&subBuzzer);
    mqtt.will(FEED("estado-a"), "offline");   // LWT (S10): el broker avisa si el nodo se cae
    conectarWiFi();
  }

  void actualizar() {
    unsigned long ahora = millis();
    if (USAR_HCSR04 && ahora - tPuerta >= T_PUERTA) { tPuerta = ahora; leerPuerta(); }
    leerSensores();
    evaluarNivel();
    semaforo.mostrar(nivel, USAR_MQ135 && calentandoMQ());
    mantenerConexion();
    leerComandos();
    if (ahora - tSerial >= T_SERIAL) { tSerial = ahora; imprimirTabla(); }
    if (ahora - tPub >= T_PUBLICAR) { tPub = ahora; publicarTelemetria(); }
  }

 private:
  bool calentandoMQ() { return millis() - inicio < T_MQ_CALENTAR; }

  // ---- S9: WiFi --------------------------------------------------------------
  void conectarWiFi() {
    Serial.printf("Conectando a WiFi '%s' ", WIFI_SSID);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) {
      delay(500); Serial.print('.');
      semaforo.mostrar(nivel, true);
    }
    if (WiFi.status() == WL_CONNECTED) {
      Serial.printf("\nWiFi OK | IP: %s | MAC: %s | RSSI: %d dBm\n",
                    WiFi.localIP().toString().c_str(), WiFi.macAddress().c_str(), WiFi.RSSI());
    } else {
      Serial.println(F("\nSin WiFi: el semáforo local sigue funcionando; se reintenta solo."));
    }
  }

  // ---- S10/S12: MQTT sin bloquear el semáforo ---------------------------------
  void mantenerConexion() {
    if (WiFi.status() != WL_CONNECTED) return;         // WiFi.setAutoReconnect se encarga
    if (mqtt.connected()) {
      if (millis() - tPing > 60000) { tPing = millis(); if (!mqtt.ping()) mqtt.disconnect(); }
      return;
    }
    if (millis() - tReconexion < 5000) return;          // reintenta cada 5 s sin bloquear
    tReconexion = millis();
    Serial.print(F("Conectando a Adafruit IO (MQTT)... "));
    int8_t r = mqtt.connect();
    if (r != 0) { Serial.println(mqtt.connectErrorString(r)); mqtt.disconnect(); return; }
    Serial.println(F("conectado"));
    pubEstado.publish("online");
    getLed.publish("");      // pide el último estado de los interruptores (resiliencia, S12)
    getBuzzer.publish("");
  }

  void leerComandos() {
    if (!mqtt.connected()) return;
    Adafruit_MQTT_Subscribe *sub;
    while ((sub = mqtt.readSubscription(10))) {
      String v = String((char *)sub->lastread);
      v.trim(); v.toUpperCase();
      bool on = v == "ON" || v == "1";
      if (sub == &subLed) {
        semaforo.ledRojoRemoto = on;
        Serial.printf(">> Comando remoto: LED rojo %s\n", on ? "ENCENDIDO" : "en modo automático");
      } else if (sub == &subBuzzer) {
        if (!on && semaforo.buzzerRemoto) semaforo.silenciar();   // solo si se apagó estando encendido
        semaforo.buzzerRemoto = on;
        Serial.printf(">> Comando remoto: buzzer %s\n", on ? "ENCENDIDO" : "APAGADO (alarma silenciada 10 min)");
      }
    }
  }

  // ---- Sensores ---------------------------------------------------------------
  void leerSensores() {
    clima->leer(temp, hum);
    static unsigned long tLuz = 0;
    if (millis() - tLuz >= 1000) { tLuz = millis(); lux = ldr.lux(); }
    if (USAR_MQ135 && !calentandoMQ()) {
      bool d = digitalRead(PIN_MQ135_DO);
      aireMalo = MQ_ACTIVO_BAJO ? (d == LOW) : (d == HIGH);
    }
  }

  void leerPuerta() {
    digitalWrite(PIN_TRIG, LOW); delayMicroseconds(2);
    digitalWrite(PIN_TRIG, HIGH); delayMicroseconds(10);
    digitalWrite(PIN_TRIG, LOW);
    long us = pulseIn(PIN_ECHO, HIGH, 25000);          // timeout ~4 m
    distancia = us ? us / 58 : -1;
    bool cerca = distancia > 0 && distancia < DIST_OCUPADO_CM;
    if (cerca && !objetoCerca) { pasos++; ultimoPaso = millis(); }   // cuenta un paso por flanco
    objetoCerca = cerca;
    ocupado = cerca || (ultimoPaso && millis() - ultimoPaso < T_OCUPADO);
  }

  // ---- S8: lógica de control con histéresis ----------------------------------
  void evaluarNivel() {
    Nivel n = BUENO; causa = "-";
    // Temperatura con histéresis: para subir de nivel debe pasar el umbral,
    // para bajar debe quedar HISTERESIS_T por debajo.
    float subeMod = TEMP_MODERADO, subeCrit = TEMP_CRITICO;
    if (nivel != BUENO && causa_temp) { subeMod -= HISTERESIS_T; }
    if (nivel == CRITICO && causa_temp) { subeCrit -= HISTERESIS_T; }
    bool tempMod = !isnan(temp) && temp > subeMod;
    bool tempCrit = !isnan(temp) && temp > subeCrit;
    if (tempCrit) { n = CRITICO; causa = "temperatura"; }
    else if (tempMod) { n = MODERADO; causa = "temperatura"; }
    if (USAR_MQ135 && aireMalo) { n = CRITICO; causa = "aire"; }
    if (n == BUENO && !isnan(hum) && (hum < HUM_MIN || hum > HUM_MAX)) { n = MODERADO; causa = "humedad"; }
    if (n == BUENO && ocupado && lux < LUZ_MINIMA) { n = MODERADO; causa = "poca luz"; }
    causa_temp = (causa == "temperatura");
    if (n != nivel) Serial.printf("!! Cambio de nivel: %s -> %s (%s)\n", nombreNivel(nivel), nombreNivel(n), causa.c_str());
    nivel = n;
  }
  bool causa_temp = false;

  // ---- S7: monitor serial en tabla -------------------------------------------
  void imprimirTabla() {
    static uint8_t filas = 0;
    if (filas++ % 15 == 0) {
      Serial.println(F("+--------+--------+---------+-------+-------+--------+----------+-------------+"));
      Serial.println(F("| T (°C) | H (%)  | Luz(lux)| Aire  | Dist  | Ocupa. | Nivel    | Causa       |"));
      Serial.println(F("+--------+--------+---------+-------+-------+--------+----------+-------------+"));
    }
    Serial.printf("| %6.1f | %6.0f | %7.0f | %-5s | %5ld | %-6s | %-8s | %-11s |\n",
                  temp, hum, lux,
                  !USAR_MQ135 ? "n/a" : calentandoMQ() ? "calen" : aireMalo ? "MALO" : "ok",
                  distancia, ocupado ? "si" : "no", nombreNivel(nivel), causa.c_str());
    if (isnan(temp)) Serial.println(F("   [ERROR] DHT11 sin lectura válida: revise el cable DATA en D5"));
  }

  // ---- Telemetría a Adafruit IO ----------------------------------------------
  void publicarTelemetria() {
    if (!mqtt.connected()) { Serial.println(F("   (sin conexión: telemetría no enviada)")); return; }
    bool ok = pubLuz.publish(lux);
    if (!isnan(temp)) ok &= pubTemp.publish(temp) & pubHum.publish(hum);
    if (USAR_MQ135 && !calentandoMQ()) ok &= pubAire.publish((uint32_t)(aireMalo ? 1 : 0));
    if (USAR_HCSR04) ok &= pubOcup.publish((uint32_t)(ocupado ? 1 : 0));
    Serial.printf("   -> Adafruit IO: %s (luz %.0f lux, T %.1f °C, H %.0f %%, aire %s, ocupado %s, pasos %lu)\n",
                  ok ? "publicado OK" : "ERROR al publicar", lux, temp, hum,
                  aireMalo ? "MALO" : "ok", ocupado ? "si" : "no", pasos);
  }
};

// ============================================================================
//  4. PROGRAMA PRINCIPAL (gracias a la Fachada, queda en dos líneas)
// ============================================================================
void setup() { NodoAirUTS::instancia().iniciar(); }
void loop()  { NodoAirUTS::instancia().actualizar(); }
