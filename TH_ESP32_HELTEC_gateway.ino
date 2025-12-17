#include <WiFi.h>
#include "esp_wifi.h"
#include <PubSubClient.h>
#include <Wire.h>
#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>

#define LoRa_MOSI 10
#define LoRa_MISO 11
#define LoRa_SCK 9
#define LoRa_nss 8
#define LoRa_dio1 14
#define LoRa_nrst 12
#define LoRa_busy 13

#define SDA 41
#define SCL 42

#define I2C_FREQUENCY 20000
#define RESTART_INTERVAL 86400000
#define MAX_TEMP_VALID 35.0
#define MIN_TEMP_VALID -10.0
#define MAX_CONSECUTIVE_ERRORS 5
#define WATCHDOG_TIMEOUT 300000

// --- NUEVO: Intervalo de envio periódico (5 minutos = 300000 ms) ---
#define PERIODIC_INTERVAL 300000 

const char* ssid = "Brewnet-OT";
const char* password = "1890abOTinbev";
uint8_t newMACAddress[] = {0xA0, 0xDD, 0x6C, 0x67, 0xC0, 0x20};
const char* mqtt_server = "10.235.213.160";

TwoWire I2Cone = TwoWire(1);
Adafruit_BME280 bme;
SX1262 radio = new Module(LoRa_nss, LoRa_dio1, LoRa_nrst, LoRa_busy);
WiFiClient espClient;
PubSubClient client(espClient);

String temperature;
String humidity;
String espID;
float tG = 0.0;
float hG = 0.0;

unsigned long lastRestart = 0;
unsigned long lastValidReading = 0;
unsigned long lastLoRaPacket = 0;
// --- NUEVO: Variable para controlar el envío periódico ---
unsigned long lastPeriodicSend = 0; 

int consecutiveErrors = 0;
bool sensorHealthy = true;

// ========== INICIO SECCION DE PRUEBA ==========
unsigned long lastTestReading = 0;
#define TEST_INTERVAL 5000
// ========== FIN SECCION DE PRUEBA ==========

void connectWiFi() {
  Serial.print("Conectando WiFi: ");
  Serial.println(ssid);
  
  WiFi.mode(WIFI_STA);
  esp_wifi_set_mac(WIFI_IF_STA, newMACAddress);
  WiFi.begin(ssid, password);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi OK - IP: " + WiFi.localIP().toString());
  } else {
    Serial.println("\nERROR WiFi - Reiniciando...");
    delay(5000);
    ESP.restart();
  }
}

void startLora() {
  SPI.begin(LoRa_SCK, LoRa_MISO, LoRa_MOSI, LoRa_nss);
  
  int state = radio.begin();
  if (state == RADIOLIB_ERR_NONE) {
    Serial.println("LoRa OK");
    radio.setFrequency(866000000);
  } else {
    Serial.print("ERROR LoRa: ");
    Serial.println(state);
    delay(5000);
    ESP.restart();
  }
}

void startBME() {
  I2Cone.begin(SDA, SCL, I2C_FREQUENCY);
  
  bool status = bme.begin(0x76, &I2Cone);
  
  if (!status) {
    Serial.println("ERROR BME280 - Reiniciando...");
    delay(5000);
    ESP.restart();
  }
  
  Serial.println("BME280 OK");
  
  bme.setSampling(Adafruit_BME280::MODE_FORCED,
                  Adafruit_BME280::SAMPLING_X2,
                  Adafruit_BME280::SAMPLING_X2,
                  Adafruit_BME280::SAMPLING_X2,
                  Adafruit_BME280::FILTER_X16,
                  Adafruit_BME280::STANDBY_MS_500);
  
  consecutiveErrors = 0;
  sensorHealthy = true;
}

void resetBME() {
  Serial.println("Reiniciando sensor BME280...");
  I2Cone.end();
  delay(200);
  
  I2Cone.begin(SDA, SCL, I2C_FREQUENCY);
  bool status = bme.begin(0x76, &I2Cone);
  
  if (status) {
    bme.setSampling(Adafruit_BME280::MODE_FORCED,
                    Adafruit_BME280::SAMPLING_X2,
                    Adafruit_BME280::SAMPLING_X2,
                    Adafruit_BME280::SAMPLING_X2,
                    Adafruit_BME280::FILTER_X16,
                    Adafruit_BME280::STANDBY_MS_500);
    consecutiveErrors = 0;
    sensorHealthy = true;
    Serial.println("BME280 reiniciado OK");
  } else {
    Serial.println("ERROR al reiniciar BME280");
    sensorHealthy = false;
  }
}

bool getReadings() {
  bme.takeForcedMeasurement();
  delay(100);
  
  float tempRead = bme.readTemperature();
  float humRead = bme.readHumidity();
  
  bool validTemp = !isnan(tempRead) && tempRead >= MIN_TEMP_VALID && tempRead <= MAX_TEMP_VALID;
  bool validHum = !isnan(humRead) && humRead >= 0 && humRead <= 100;
  
  if (validTemp && validHum) {
    tG = tempRead;
    hG = humRead;
    consecutiveErrors = 0;
    lastValidReading = millis();
    sensorHealthy = true;
    
    Serial.print("T: ");
    Serial.print(tG, 2);
    Serial.print("°C | H: ");
    Serial.print(hG, 2);
    Serial.println("%");
    
    return true;
  } else {
    consecutiveErrors++;
    Serial.print("Lectura invalida (");
    Serial.print(consecutiveErrors);
    Serial.print("/");
    Serial.print(MAX_CONSECUTIVE_ERRORS);
    Serial.print(") - T:");
    Serial.print(tempRead);
    Serial.print(" H:");
    Serial.println(humRead);
    
    if (consecutiveErrors >= 3 && consecutiveErrors < MAX_CONSECUTIVE_ERRORS) {
      resetBME();
    } else if (consecutiveErrors >= MAX_CONSECUTIVE_ERRORS) {
      Serial.println("ERROR PERSISTENTE - Reiniciando ESP32...");
      delay(2000);
      ESP.restart();
    }
    
    return false;
  }
}

void reconnect() {
  int attempts = 0;
  while (!client.connected() && attempts < 3) {
    Serial.print("Conectando MQTT...");
    
    if (client.connect("ESP32Client")) {
      Serial.println("OK");
      return;
    } else {
      Serial.print("ERROR rc=");
      Serial.println(client.state());
      delay(3000);
      attempts++;
    }
  }
  
  if (!client.connected()) {
    Serial.println("MQTT fallo - Reiniciando WiFi...");
    WiFi.disconnect();
    delay(1000);
    connectWiFi();
  }
}

void checkWatchdog() {
  if (millis() - lastValidReading > WATCHDOG_TIMEOUT) {
    Serial.println("WATCHDOG: Sin lecturas validas por 5 min - Reiniciando...");
    delay(2000);
    ESP.restart();
  }
  
  // Nota: Si quieres que el sistema siga funcionando sin LoRa, 
  // tal vez quieras aumentar este tiempo o quitar este reinicio especifico de LoRa
  // si planeas usarlo solo como sensor local.
  if (millis() - lastLoRaPacket > 3600000 && lastLoRaPacket > 0) {
    Serial.println("WATCHDOG: Sin paquetes LoRa por 1 hora - Verificando sistema...");
    resetBME();
    lastLoRaPacket = millis();
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n========== INICIO ==========");
  
  //startBME();
  connectWiFi();
  startLora();
  
  client.setServer(mqtt_server, 1883);
  
  lastRestart = millis();
  lastValidReading = millis();
  lastLoRaPacket = millis();
  lastPeriodicSend = millis(); // Inicializar temporizador
  
  Serial.println("========== LISTO ==========\n");
}

void loop() {
  checkWatchdog();
  
  if (millis() - lastRestart > RESTART_INTERVAL) {
    Serial.println("Reinicio diario programado");
    delay(1000);
    ESP.restart();
  }
  
  // --- 1. REVISAR LORA ---
  String str;
  int state = radio.receive(str);

  if (state == RADIOLIB_ERR_NONE) {
    lastLoRaPacket = millis();
    
    // Importante: Reiniciamos el contador periódico porque ya vamos a enviar datos ahora
    lastPeriodicSend = millis(); 
    
    //if (!sensorHealthy || !getReadings()) {
    //  Serial.println("Sensor no saludable - Omitiendo envio");
    //  return;
    //}
    
    if (!client.connected()) {
      reconnect();
    }
    client.loop();
    
    int pos1 = str.indexOf('/');
    int pos2 = str.indexOf('&');
    
    if (pos1 > 0 && pos2 > pos1) {
      espID = str.substring(0, pos1);
      temperature = str.substring(pos1 + 1, pos2);
      humidity = str.substring(pos2 + 1, str.length());

      Serial.println("LoRa RX: " + str);

      String payload = "t" + espID + "=" + temperature + 
                       ",h" + espID + "=" + humidity;// + 
                       //",tG=" + String(tG, 2) + 
                       //",hG=" + String(hG, 2);
      
      if (client.publish("LOG_TH", payload.c_str())) {
        Serial.println("MQTT OK (LoRa+Local): " + payload);
      } else {
        Serial.println("MQTT FALLO");
      }
    } else {
      Serial.println("ERROR: Formato LoRa invalido");
    }
    
  } else if (state != RADIOLIB_ERR_RX_TIMEOUT && state != RADIOLIB_ERR_CRC_MISMATCH) {
    Serial.print("ERROR LoRa: ");
    Serial.println(state);
  }
  /*
  
  // --- 2. REVISAR ENVIO PERIÓDICO (SOLO LOCAL) ---
  // Si no ha llegado LoRa y ha pasado el tiempo definido (5 min)
  if (millis() - lastPeriodicSend >= PERIODIC_INTERVAL) {
    
    Serial.println("Tiempo de envio periódico alcanzado (Sin LoRa reciente)");
    lastPeriodicSend = millis(); // Reiniciar contador

    if (sensorHealthy && getReadings()) {
      if (!client.connected()) {
        reconnect();
      }
      client.loop();

      // Payload solo con datos locales
      String payload = "tG=" + String(tG, 2) + 
                       ",hG=" + String(hG, 2);

      if (client.publish("LOG_TH", payload.c_str())) {
        Serial.println("MQTT OK (Solo Local): " + payload);
      } else {
        Serial.println("MQTT FALLO");
      }
    } else {
        Serial.println("Error leyendo sensor para envio periódico");
    }
  }*/
  
  delay(10);
}