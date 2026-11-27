/*
 * ============================================================
 *  Proyecto IoT Semana 15 - Nodo "Aula A"
 *  Sensores: LDR (luminosidad) + DHT11 (temperatura y humedad)
 *  Flujo: NodeMCU ESP8266 -> Adafruit IO (MQTT) -> Python -> BD -> Grafana
 *  Autor: Johann Camilo Martínez Serrano - UTS (TSI519)
 * ============================================================
 *
 *  CONEXIONES
 *   LDR (divisor de voltaje, igual que la semana 13):
 *     3V3 ── LDR ──┬── A0
 *                 10kΩ
 *                  │
 *                 GND
 *
 *   DHT11 (módulo de 3 pines, ya trae resistencia pull-up):
 *     VCC / +   -> 3V3
 *     DATA / S  -> D5  (GPIO14)
 *     GND / -   -> GND
 *   (Si es el DHT11 suelto de 4 patas: pata 1 VCC, pata 2 DATA con
 *    resistencia de 10kΩ entre DATA y VCC, pata 3 sin conectar, pata 4 GND)
 *
 *  LIBRERÍAS (Gestor de librerías del Arduino IDE)
 *   - Adafruit MQTT Library
 *   - DHT sensor library (Adafruit)  -> pedirá instalar "Adafruit Unified Sensor": aceptar
 *
 *  FEEDS EN ADAFRUIT IO (se crean solos al primer dato)
 *   luminosidad      (el mismo de la semana 13, para no perder el histórico)
 *   temperatura-a    (°C, Aula A)
 *   humedad-a        (%,  Aula A)
 *
 *  Límite del plan gratuito: 30 datos/min. Este nodo envía 3 datos
 *  cada 15 s = 12/min; el simulador del Aula B envía 4/min. Total 16/min.
 */

#include <ESP8266WiFi.h>
#include <DHT.h>
#include "Adafruit_MQTT.h"
#include "Adafruit_MQTT_Client.h"

// ---------------- Credenciales (CAMBIAR) ----------------
#define WIFI_SSID     "TU_RED_WIFI"
#define WIFI_PASS     "TU_CLAVE_WIFI"
#define AIO_SERVER    "io.adafruit.com"
#define AIO_PORT      1883
#define AIO_USERNAME  "TU_USUARIO_ADAFRUIT"
#define AIO_KEY       "TU_AIO_KEY"        // No subir la key real a GitHub/ATENA

// ---------------- Pines ----------------
#define PIN_LDR   A0
#define PIN_DHT   D5          // GPIO14
#define TIPO_DHT  DHT11

// ---------------- Parámetros del LDR ----------------
const float VCC    = 3.3;
const float R_FIJA = 10000.0;   // Resistencia del divisor
const float RL10   = 50000.0;   // Resistencia del LDR a 10 lux (aprox.)
const float GAMMA  = 0.7;
const float ADC_MAX = 1023.0;

// ---------------- Temporización ----------------
const unsigned long INTERVALO_PUBLICACION = 15000;  // 15 s
unsigned long ultimaPublicacion = 0;
unsigned long ultimoPing = 0;

// ---------------- Objetos ----------------
DHT dht(PIN_DHT, TIPO_DHT);
WiFiClient cliente;
Adafruit_MQTT_Client mqtt(&cliente, AIO_SERVER, AIO_PORT, AIO_USERNAME, AIO_KEY);
Adafruit_MQTT_Publish feedLuz (&mqtt, AIO_USERNAME "/feeds/luminosidad");
Adafruit_MQTT_Publish feedTemp(&mqtt, AIO_USERNAME "/feeds/temperatura-a");
Adafruit_MQTT_Publish feedHum (&mqtt, AIO_USERNAME "/feeds/humedad-a");

// Lee el LDR (promedio de 10 muestras) y lo convierte a lux aproximados
float leerLux() {
  long suma = 0;
  for (int i = 0; i < 10; i++) { suma += analogRead(PIN_LDR); delay(2); }
  float adc = suma / 10.0;
  if (adc < 1) adc = 1;
  if (adc > ADC_MAX - 1) adc = ADC_MAX - 1;
  float vout = adc / ADC_MAX * VCC;
  float rLdr = R_FIJA * (VCC - vout) / vout;
  return 10.0 * pow(RL10 / rLdr, 1.0 / GAMMA);
}

void conectarWiFi() {
  Serial.print("Conectando a WiFi ");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.print("\nWiFi conectado. IP: ");
  Serial.println(WiFi.localIP());
}

// Mantiene viva la conexión MQTT (reintenta 5 veces y luego reinicia)
void reconnect() {
  if (mqtt.connected()) return;
  if (WiFi.status() != WL_CONNECTED) conectarWiFi();
  Serial.print("Conectando a Adafruit IO (MQTT)... ");
  int8_t ret;
  uint8_t intentos = 5;
  while ((ret = mqtt.connect()) != 0) {
    Serial.println(mqtt.connectErrorString(ret));
    mqtt.disconnect();
    delay(5000);
    if (--intentos == 0) { Serial.println("Reiniciando placa."); ESP.restart(); }
  }
  Serial.println("¡Conectado a Adafruit IO!");
}

void setup() {
  Serial.begin(115200);
  delay(100);
  dht.begin();
  conectarWiFi();
  reconnect();
}

void loop() {
  reconnect();
  mqtt.processPackets(10);
  unsigned long ahora = millis();

  if (ahora - ultimaPublicacion >= INTERVALO_PUBLICACION) {
    ultimaPublicacion = ahora;

    float lux = leerLux();
    float temp = dht.readTemperature();   // °C
    float hum  = dht.readHumidity();      // %

    Serial.print("Luz: "); Serial.print(lux, 1); Serial.print(" lux");
    feedLuz.publish(lux);

    // El DHT11 a veces falla una lectura: solo se publica si es válida
    if (isnan(temp) || isnan(hum)) {
      Serial.println(" | DHT11: lectura fallida (revise el cable DATA en D5)");
    } else {
      Serial.print(" | Temp: "); Serial.print(temp, 1); Serial.print(" °C");
      Serial.print(" | Hum: ");  Serial.print(hum, 0);  Serial.println(" %");
      feedTemp.publish(temp);
      feedHum.publish(hum);
    }
  }

  // Keep-alive del broker cada 60 s
  if (ahora - ultimoPing >= 60000) {
    ultimoPing = ahora;
    if (!mqtt.ping()) mqtt.disconnect();
  }
}
