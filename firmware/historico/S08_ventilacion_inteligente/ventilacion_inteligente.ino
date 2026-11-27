/*
 * =====================================================================
 *  Sistema de Ventilación Inteligente - Semana 8
 *  Asignatura: Internet de las Cosas (IoT) - TSI519 - UTS
 * ---------------------------------------------------------------------
 *  Placa:     ESP32 DevKit V1
 *  Sensores:  DHT11 (temperatura y humedad), LDR (luminosidad)
 *  Actuadores: LEDs rojo/verde/amarillo/azul/blanco, buzzer activo, relé
 *  Librerías: "DHT sensor library" (Adafruit) + "Adafruit Unified Sensor"
 *  Simulable en Wokwi (https://wokwi.com)
 * =====================================================================
 */

#include <DHT.h>

// ---------------------- Asignación de pines GPIO ----------------------
#define PIN_DHT         4   // Datos del DHT11
#define PIN_LDR        34   // LDR en divisor de voltaje (ADC1, solo entrada)
#define PIN_LED_ROJO   25   // Temperatura alta -> ventilación
#define PIN_LED_VERDE  26   // Estado normal
#define PIN_LED_AMAR   27   // Humedad baja / error de sensor
#define PIN_LED_AZUL   33   // Humedad alta (condición propia)
#define PIN_LED_BLANCO 14   // Iluminación del aula
#define PIN_BUZZER     13   // Buzzer activo (alerta sonora)
#define PIN_RELE       32   // Relé que controla el ventilador

#define DHTTYPE DHT11
DHT dht(PIN_DHT, DHTTYPE);

// Muchos módulos de relé son activos en BAJO; si es tu caso, invierte estos valores
const int RELE_ON  = HIGH;
const int RELE_OFF = LOW;

// ---------------------------- Umbrales --------------------------------
const float TEMP_ALTA    = 28.0;  // > 28 °C: encender ventilación
const float TEMP_CRITICA = 32.0;  // > 32 °C: alarma crítica (condición propia)
const float HISTERESIS   = 1.0;   // el relé se apaga solo por debajo de 27 °C
const float HUM_BAJA     = 40.0;  // < 40 %: alerta de ambiente seco
const float HUM_ALTA     = 70.0;  // > 70 %: alerta de condensación (condición propia)
const int   LDR_OSCURO   = 1000;  // lectura ADC (0-4095) bajo este valor = oscuridad. Calibrar en el aula

// --------------------------- Temporización ----------------------------
const unsigned long INTERVALO_MS = 2000;  // el DHT11 necesita >= 1 s entre lecturas
unsigned long ultimaLectura = 0;

bool ventilacionOn = false;  // estado actual del relé (para la histéresis)

// Emite 'veces' pitidos cortos con el buzzer
void pitar(int veces) {
  for (int i = 0; i < veces; i++) {
    digitalWrite(PIN_BUZZER, HIGH);
    delay(120);
    digitalWrite(PIN_BUZZER, LOW);
    delay(120);
  }
}

void setup() {
  Serial.begin(115200);

  // Configurar actuadores como salida
  pinMode(PIN_LED_ROJO,   OUTPUT);
  pinMode(PIN_LED_VERDE,  OUTPUT);
  pinMode(PIN_LED_AMAR,   OUTPUT);
  pinMode(PIN_LED_AZUL,   OUTPUT);
  pinMode(PIN_LED_BLANCO, OUTPUT);
  pinMode(PIN_BUZZER,     OUTPUT);
  pinMode(PIN_RELE,       OUTPUT);
  pinMode(PIN_LDR,        INPUT);   // GPIO34 no tiene pull-up interno

  digitalWrite(PIN_RELE, RELE_OFF); // arrancar con el ventilador apagado

  dht.begin();
  Serial.println("[INFO] Sistema de ventilación inteligente iniciado");
}

void loop() {
  // Leer solo cada INTERVALO_MS sin bloquear el programa
  if (millis() - ultimaLectura < INTERVALO_MS) return;
  ultimaLectura = millis();

  // ---------------- 1. Lectura de sensores ----------------
  float temp = dht.readTemperature();   // °C
  float hum  = dht.readHumidity();      // %
  int   luz  = analogRead(PIN_LDR);     // 0 - 4095

  // ---------------- 2. Validación de la lectura ----------------
  // Si el DHT11 falla, no se toman decisiones con datos inválidos
  if (isnan(temp) || isnan(hum)) {
    Serial.println("[ERROR] Falla de lectura del DHT11. Revise conexión.");
    digitalWrite(PIN_LED_AMAR, !digitalRead(PIN_LED_AMAR)); // parpadeo de error
    return;
  }

  Serial.printf("[DATOS] T=%.1f °C | H=%.1f %% | LDR=%d\n", temp, hum, luz);

  // ---------------- 3. Temperatura y ventilación ----------------
  // LEDs según el umbral exacto pedido en la guía
  if (temp > TEMP_ALTA) {
    digitalWrite(PIN_LED_ROJO, HIGH);
    digitalWrite(PIN_LED_VERDE, LOW);
  } else {
    digitalWrite(PIN_LED_ROJO, LOW);
  }

  // Relé con histéresis: enciende > 28 °C, apaga < 27 °C
  if (temp > TEMP_ALTA && !ventilacionOn) {
    ventilacionOn = true;
    digitalWrite(PIN_RELE, RELE_ON);
    Serial.println("[ACCION] Ventilación ENCENDIDA");
    pitar(1);                             // aviso sonoro al activarse
  } else if (temp < TEMP_ALTA - HISTERESIS && ventilacionOn) {
    ventilacionOn = false;
    digitalWrite(PIN_RELE, RELE_OFF);
    Serial.println("[ACCION] Ventilación APAGADA");
  }

  // Condición propia 1: temperatura crítica
  if (temp > TEMP_CRITICA) {
    Serial.println("[ALERTA] Temperatura CRÍTICA en el aula");
    pitar(3);
  }

  // ---------------- 4. Humedad ----------------
  bool humBaja = hum < HUM_BAJA;
  bool humAlta = hum > HUM_ALTA;          // condición propia 2

  digitalWrite(PIN_LED_AMAR, humBaja ? HIGH : LOW);
  digitalWrite(PIN_LED_AZUL, humAlta ? HIGH : LOW);

  if (humBaja) {
    Serial.println("[ALERTA] Humedad baja (< 40 %)");
    pitar(1);
  }
  if (humAlta) {
    Serial.println("[ALERTA] Humedad alta (> 70 %): riesgo de condensación");
  }

  // ---------------- 5. Estado normal ----------------
  // Verde solo si temperatura y humedad están en rango
  bool normal = (temp <= TEMP_ALTA) && !humBaja && !humAlta;
  digitalWrite(PIN_LED_VERDE, normal ? HIGH : LOW);
  if (normal) Serial.println("[ESTADO] Condiciones normales");

  // ---------------- 6. Luminosidad ----------------
  if (luz < LDR_OSCURO) {
    digitalWrite(PIN_LED_BLANCO, HIGH);
    Serial.println("[ACCION] Oscuridad detectada: iluminación ENCENDIDA");
  } else {
    digitalWrite(PIN_LED_BLANCO, LOW);
  }
}
