/*
 * ============================================================
 *  Proyecto IoT Semana 13 - Monitoreo de luminosidad
 *  Flujo: LDR -> ESP32 -> Adafruit IO (MQTT) -> IFTTT -> Push
 *  Autor: Johann Camilo Martínez Serrano - UTS (TSI519)
 * ============================================================
 *
 *  Conexión (divisor de voltaje):
 *     3.3V ── LDR ──┬── GPIO 34 (ADC)      [ESP8266: A0]
 *                   │
 *                  10kΩ
 *                   │
 *                  GND
 *
 *  Más luz -> menor resistencia del LDR -> mayor voltaje en el pin.
 *
 *  Librerías (Gestor de librerías del Arduino IDE):
 *   - "Adafruit MQTT Library" (Adafruit_MQTT.h, Adafruit_MQTT_Client.h)
 *   - WiFi.h (incluida en el core ESP32) / ESP8266WiFi.h (core ESP8266)
 *
 *  El código compila tanto en ESP32 como en ESP8266 (NodeMCU).
 */

#if defined(ESP32)
  #include <WiFi.h>
  #define PIN_LDR   34      // ADC1_CH6, solo entrada
  #define ADC_MAX   4095.0  // ADC de 12 bits
#elif defined(ESP8266)
  #include <ESP8266WiFi.h>
  #define PIN_LDR   A0      // Único ADC del ESP8266
  #define ADC_MAX   1023.0  // ADC de 10 bits
#endif

#include "Adafruit_MQTT.h"
#include "Adafruit_MQTT_Client.h"

// ---------------- Credenciales (CAMBIAR) ----------------
#define WIFI_SSID     "TU_RED_WIFI"
#define WIFI_PASS     "TU_CLAVE_WIFI"

#define AIO_SERVER    "io.adafruit.com"
#define AIO_PORT      1883
#define AIO_USERNAME  "TU_USUARIO_ADAFRUIT"
#define AIO_KEY       "TU_AIO_KEY"
// NOTA: no subir la AIO_KEY real a GitHub. Reemplazarla por texto genérico antes del commit.

// ---------------- Parámetros del sensor ----------------
const float VCC        = 3.3;      // Voltaje de alimentación del divisor
const float R_FIJA     = 10000.0;  // Resistencia fija del divisor (10 kΩ)
// Modelo típico de LDR GL55xx: R = RL10 * (10 / lux)^GAMMA
const float RL10       = 50000.0;  // Resistencia del LDR a 10 lux (Ω), aprox.
const float GAMMA      = 0.7;      // Pendiente característica del LDR

// ---------------- Temporización ----------------
const unsigned long INTERVALO_PUBLICACION = 15000; // 15 s (Adafruit IO free: máx. 30 datos/min)
const unsigned long INTERVALO_LECTURA     = 1000;  // Lectura local cada 1 s
unsigned long ultimaPublicacion = 0;
unsigned long ultimaLectura     = 0;
float luxActual = 0;

// ---------------- Objetos MQTT ----------------
WiFiClient cliente;
Adafruit_MQTT_Client mqtt(&cliente, AIO_SERVER, AIO_PORT, AIO_USERNAME, AIO_KEY);
// Tópico del feed: <usuario>/feeds/luminosidad
Adafruit_MQTT_Publish feedLuminosidad(&mqtt, AIO_USERNAME "/feeds/luminosidad");

// ------------------------------------------------------------
// Convierte la lectura del ADC a lux aproximados
// ------------------------------------------------------------
float leerLux() {
  // Promedio de 10 muestras para reducir ruido del ADC
  long suma = 0;
  for (int i = 0; i < 10; i++) {
    suma += analogRead(PIN_LDR);
    delay(2);
  }
  float adc = suma / 10.0;
  if (adc < 1) adc = 1;                 // Evita división por cero (oscuridad total)
  if (adc > ADC_MAX - 1) adc = ADC_MAX - 1;

  float vout = adc / ADC_MAX * VCC;                 // Voltaje en el pin
  float rLdr = R_FIJA * (VCC - vout) / vout;        // Resistencia actual del LDR
  float lux  = 10.0 * pow(RL10 / rLdr, 1.0 / GAMMA); // Despeje del modelo R-lux
  return lux;
}

// ------------------------------------------------------------
// Conexión WiFi
// ------------------------------------------------------------
void conectarWiFi() {
  Serial.print("Conectando a WiFi ");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("WiFi conectado. IP: ");
  Serial.println(WiFi.localIP());
}

// ------------------------------------------------------------
// reconnect(): mantiene viva la conexión MQTT con Adafruit IO
// ------------------------------------------------------------
void reconnect() {
  if (mqtt.connected()) return;          // Ya conectado: no hace nada

  if (WiFi.status() != WL_CONNECTED) conectarWiFi();

  Serial.print("Conectando a Adafruit IO (MQTT)... ");
  int8_t ret;
  uint8_t intentos = 5;
  while ((ret = mqtt.connect()) != 0) {  // 0 = conexión exitosa
    Serial.println(mqtt.connectErrorString(ret));
    Serial.println("Reintentando en 5 s...");
    mqtt.disconnect();
    delay(5000);
    if (--intentos == 0) {
      Serial.println("No se pudo conectar. Reiniciando placa.");
      ESP.restart();
    }
  }
  Serial.println("¡Conectado a Adafruit IO!");
}

void setup() {
  Serial.begin(115200);
  delay(100);
#if defined(ESP32)
  analogSetPinAttenuation(PIN_LDR, ADC_11db); // Rango 0–3.3 V en el ADC del ESP32
#endif
  conectarWiFi();
  reconnect();
}

void loop() {
  reconnect();                 // Verifica/recupera la conexión MQTT
  mqtt.processPackets(10);     // Atiende tráfico MQTT sin bloquear
  unsigned long ahora = millis();

  // Lectura local frecuente (para el monitor serial)
  if (ahora - ultimaLectura >= INTERVALO_LECTURA) {
    ultimaLectura = ahora;
    luxActual = leerLux();
  }

  // Publicación cada 15 s usando millis() (sin delay largos)
  if (ahora - ultimaPublicacion >= INTERVALO_PUBLICACION) {
    ultimaPublicacion = ahora;
    Serial.print("Luminosidad: ");
    Serial.print(luxActual, 1);
    Serial.print(" lux -> ");
    if (feedLuminosidad.publish(luxActual)) {
      Serial.println("publicado OK en feed 'luminosidad'");
    } else {
      Serial.println("ERROR al publicar");
    }
    if (luxActual < 100) {
      Serial.println("  [!] Valor bajo el umbral de 100 lux (IFTTT debería alertar)");
    }
  }

  // Keep-alive: ping al broker cada ~60 s
  static unsigned long ultimoPing = 0;
  if (ahora - ultimoPing >= 60000) {
    ultimoPing = ahora;
    if (!mqtt.ping()) mqtt.disconnect(); // Si falla, reconnect() lo recupera
  }
}
