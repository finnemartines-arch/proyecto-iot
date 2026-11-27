#include <DHT.h>

// ==========================================
// CONFIGURACIÓN DE PINES
// ==========================================

#define DHTPIN D4
#define DHTTYPE DHT11

#define LDR_PIN A0

#define TRIG_PIN D5
#define ECHO_PIN D6

// Crear objeto del sensor DHT
DHT dht(DHTPIN, DHTTYPE);


// ==========================================
// CONFIGURACIÓN INICIAL
// ==========================================

void setup() {

  // Iniciar comunicación con el Monitor Serial
  Serial.begin(115200);

  // Iniciar sensor DHT11
  dht.begin();

  // Configurar pines del HC-SR04
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  // Mensaje inicial
  Serial.println();
  Serial.println("================================");
  Serial.println("       MONITOREO AULA");
  Serial.println("================================");

  delay(2000);
}


// ==========================================
// FUNCIÓN PARA MEDIR DISTANCIA
// ==========================================

float medirDistancia() {

  // Aseguramos que TRIG esté apagado
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);

  // Enviamos pulso ultrasónico
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  // Medimos cuánto tarda en regresar el eco
  long tiempo = pulseIn(ECHO_PIN, HIGH, 30000);

  // Si no recibe respuesta
  if (tiempo == 0) {
    return -1;
  }

  // Convertimos el tiempo a centímetros
  float distancia = tiempo * 0.0343 / 2;

  return distancia;
}


// ==========================================
// PROGRAMA PRINCIPAL
// ==========================================

void loop() {

  // ----------------------------------------
  // LEER DHT11
  // ----------------------------------------

  float temperatura = dht.readTemperature();
  float humedad = dht.readHumidity();


  // ----------------------------------------
  // LEER LDR
  // ----------------------------------------

  int luz = analogRead(LDR_PIN);


  // ----------------------------------------
  // LEER HC-SR04
  // ----------------------------------------

  float distancia = medirDistancia();


  // ----------------------------------------
  // MOSTRAR INFORMACIÓN
  // ----------------------------------------

  Serial.println();
  Serial.println("=== MONITOREO AULA ===");


  // Temperatura
  if (isnan(temperatura)) {

    Serial.println("Temperatura: Error");

  } else {

    Serial.print("Temperatura: ");
    Serial.print(temperatura, 1);
    Serial.println(" °C");
  }


  // Humedad
  if (isnan(humedad)) {

    Serial.println("Humedad: Error");

  } else {

    Serial.print("Humedad: ");
    Serial.print(humedad, 1);
    Serial.println(" %");
  }


  // Luz
  Serial.print("Luz: ");
  Serial.println(luz);


  // Distancia
  if (distancia < 0) {

    Serial.println("Distancia: Error");

  } else {

    Serial.print("Distancia: ");
    Serial.print(distancia, 1);
    Serial.println(" cm");
  }


  // ----------------------------------------
  // DETERMINAR SI EL AULA ESTÁ OCUPADA
  // ----------------------------------------

  if (distancia > 0 && distancia < 30) {

    Serial.println("Estado: Ocupado");

  } else {

    Serial.println("Estado: Libre");
  }


  Serial.println("======================");

  // Esperar 2 segundos antes de realizar
  // una nueva lectura
  delay(2000);
}