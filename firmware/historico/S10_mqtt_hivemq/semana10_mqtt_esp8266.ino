/*
 * SEMANA 10 - Laboratorio MQTT (version ESP8266 / NodeMCU)
 * Proyecto Integrador: Monitoreo Inteligente de Aula
 *
 * - Publica temperatura, humedad y luminosidad cada 5 s en broker.hivemq.com
 * - Se suscribe a los actuadores (LED rojo y buzzer) y los controla con ON/OFF
 * - Publica "online" (retenido) al conectar y deja "offline" como LWT
 *
 * Librerias: PubSubClient (Nick O'Leary) y DHT sensor library (Adafruit)
 * Equipo: johann_alexis
 */

#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>

// --- WiFi ---
const char* ssid     = "TU_RED_WIFI";
const char* password = "TU_CLAVE_WIFI";

// --- MQTT ---
const char* mqtt_server = "broker.hivemq.com";
const int   mqtt_port   = 1883;

// --- Topicos ---
const char* topic_temp   = "aula/uts/johann_alexis/temperatura";
const char* topic_hum    = "aula/uts/johann_alexis/humedad";
const char* topic_luz    = "aula/uts/johann_alexis/luminosidad";
const char* topic_led    = "aula/uts/johann_alexis/actuadores/led_rojo";
const char* topic_buzzer = "aula/uts/johann_alexis/actuadores/buzzer";
const char* topic_estado = "aula/uts/johann_alexis/estado";

// --- Pines (NodeMCU) ---
#define DHTPIN   D5   // GPIO14
#define DHTTYPE  DHT11
#define LDR_PIN  A0   // unico ADC del ESP8266, lectura 0-1023
#define LED_ROJO D6   // GPIO12
#define BUZZER   D7   // GPIO13 (buzzer activo)

DHT dht(DHTPIN, DHTTYPE);
WiFiClient espClient;
PubSubClient client(espClient);

String clientId;
unsigned long ultimoEnvio = 0;
const unsigned long INTERVALO_ENVIO = 5000;  // 5 segundos

void conectarWiFi() {
  Serial.print("Conectando WiFi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\n[OK] WiFi conectado. IP: " + WiFi.localIP().toString());
}

// Se ejecuta cada vez que llega un mensaje a un topico suscrito
void callback(char* topic, byte* payload, unsigned int length) {
  String msg;
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];
  msg.trim();
  msg.toUpperCase();
  bool encender = (msg == "ON");

  if (strcmp(topic, topic_led) == 0) {
    digitalWrite(LED_ROJO, encender ? HIGH : LOW);
  } else if (strcmp(topic, topic_buzzer) == 0) {
    digitalWrite(BUZZER, encender ? HIGH : LOW);
  }
  Serial.printf("[CMD] %s -> %s\n", topic, msg.c_str());
}

void reconnectMQTT() {
  while (!client.connected()) {
    Serial.print("Conectando MQTT...");
    // LWT: si el ESP8266 se cae sin desconectarse, el broker publica "offline" retenido
    if (client.connect(clientId.c_str(), topic_estado, 1, true, "offline")) {
      Serial.println("OK");
      client.publish(topic_estado, "online", true);  // retenido
      client.subscribe(topic_led, 1);                // PubSubClient: QoS max 1 al suscribir
      client.subscribe(topic_buzzer, 1);
    } else {
      Serial.print("Fallo, rc=");
      Serial.println(client.state());
      delay(2000);
    }
  }
}

void publicarDatos() {
  float temperatura = dht.readTemperature();
  float humedad     = dht.readHumidity();
  int   luminosidad = analogRead(LDR_PIN);

  if (isnan(temperatura) || isnan(humedad)) {
    Serial.println("[ERROR] Fallo lectura DHT11");
    return;
  }

  client.publish(topic_temp, String(temperatura, 1).c_str());
  client.publish(topic_hum,  String(humedad, 1).c_str());
  client.publish(topic_luz,  String(luminosidad).c_str());

  Serial.println("--- Datos publicados ---");
  Serial.print("Temp: "); Serial.println(temperatura);
  Serial.print("Hum:  "); Serial.println(humedad);
  Serial.print("Luz:  "); Serial.println(luminosidad);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_ROJO, OUTPUT);
  pinMode(BUZZER, OUTPUT);
  digitalWrite(LED_ROJO, LOW);
  digitalWrite(BUZZER, LOW);
  dht.begin();

  // Client ID unico: en un broker publico dos clientes con el mismo ID se expulsan
  clientId = "ESP8266-johann_alexis-" + String(ESP.getChipId(), HEX);

  conectarWiFi();
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) conectarWiFi();
  if (!client.connected()) reconnectMQTT();
  client.loop();

  if (millis() - ultimoEnvio >= INTERVALO_ENVIO) {
    ultimoEnvio = millis();
    publicarDatos();
  }
}
