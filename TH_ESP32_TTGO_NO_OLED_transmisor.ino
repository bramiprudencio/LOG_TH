#include <Arduino.h>
#include <SPI.h>
#include <LoRa.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>

// --- DEFINICION DE PINES LORA ---
#define SCK 5
#define MISO 19
#define MOSI 27
#define SS 18
#define RST 14
#define DIO0 26

// --- DEFINICION DE PINES SENSOR (BME280) ---
#define I2C_SDA 21
#define I2C_SCL 22

// Frecuencia LoRa (Debe ser la misma que el receptor y el otro nodo)
#define BAND 866E6

// Configuración Sueño
#define uS_TO_S_FACTOR 1000000ULL  
#define TIME_TO_SLEEP  600         // 5 Minutos (300 segundos)

// --- OBJETOS ---
Adafruit_BME280 bme; 

// Variables
String espID = "F";  // "B" para identificar este nodo
String LoRaMessage = "";
float t = 0.0;
float h = 0.0;

// --- INICIALIZACION ---

void startLORA(){
  SPI.begin(SCK, MISO, MOSI, SS);
  LoRa.setPins(SS, RST, DIO0);

  if (!LoRa.begin(BAND)) {
    Serial.println("Fallo al iniciar LoRa!");
    while (1); // Si falla LoRa, nos quedamos aquí (o podrías dormir)
  }
  Serial.println("LoRa OK!");
}

void startBME(){
  Serial.println("Iniciando BME280...");
  
  // Iniciamos I2C en los pines definidos
  Wire.begin(I2C_SDA, I2C_SCL);

  // Intentamos dirección 0x76 (común en módulos)
  bool status = bme.begin(0x76, &Wire);  
  
  // Si falla, intentamos 0x77 (dirección alternativa)
  if (!status) {
      Serial.println("No encontrado en 0x76, probando 0x77...");
      status = bme.begin(0x77, &Wire);
  }

  if (!status) {
    Serial.println("ERROR: No se encuentra el sensor BME280. Revisa cables.");
    // No bloqueamos con while(1) para permitir que el ESP duerma y reintente luego
  } else {
    Serial.println("BME280 OK!");
    
    // Configuración para lecturas forzadas (ahorro de energía y precisión)
    bme.setSampling(Adafruit_BME280::MODE_FORCED,
                    Adafruit_BME280::SAMPLING_X1, // Temp
                    Adafruit_BME280::SAMPLING_X1, // Presión
                    Adafruit_BME280::SAMPLING_X1, // Humedad
                    Adafruit_BME280::FILTER_OFF);
  }
}

// --- FUNCIONES PRINCIPALES ---

void setup() {

  pinMode(25, OUTPUT);
  digitalWrite(25, LOW);

  // Intento de apagar LED común en ESP32 genéricos (GPIO 2)
  pinMode(2, OUTPUT);
  digitalWrite(2, LOW);
  
  Serial.begin(115200);
  delay(1000); // Tiempo para abrir el monitor serie
  Serial.println("\n--- DESPERTANDO NODO B ---");
  
  startBME();
  startLORA();

  // Configurar temporizador de sueño
  esp_sleep_enable_timer_wakeup(TIME_TO_SLEEP * uS_TO_S_FACTOR);
}

void getReadings(){
  // Obligatorio en modo forzado: decirle al sensor que tome la foto ahora
  bme.takeForcedMeasurement(); 
  
  t = bme.readTemperature();
  h = bme.readHumidity();

  // Validación simple
  if (isnan(t)) { Serial.println("Error leyendo Temp"); t = 0.0; }
  if (isnan(h)) { Serial.println("Error leyendo Hum"); h = 0.0; }
  
  Serial.print("T: "); Serial.print(t);
  Serial.print(" H: "); Serial.println(h);
}

void sendReadings() {
  // Formato: ID/TEMP&HUM (Ej: B/25.4&60.2)
  LoRaMessage = espID + "/" + String(t) + "&" + String(h);
  
  LoRa.beginPacket();
  LoRa.print(LoRaMessage);
  LoRa.endPacket();

  Serial.print("Enviando LoRa: ");
  Serial.println(LoRaMessage);
}

void loop() {
  getReadings();
  sendReadings();
  
  // Pequeña espera para asegurar transmisión completa antes de apagar
  delay(100); 
  
  // Poner la radio LoRa en modo sueño para ahorrar más (opcional pero recomendado)
  LoRa.sleep();

  Serial.println("Durmiendo por 10 minutos...");
  Serial.flush(); 
  esp_deep_sleep_start();
}