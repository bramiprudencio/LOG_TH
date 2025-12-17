#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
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

#define uS_TO_S_FACTOR 1000000ULL
#define TIME_TO_SLEEP  600

TwoWire I2Cone = TwoWire(1);
Adafruit_BME280 bme;

String espID = "G";
String LoRaMessage = "";

float t = 0.0;
float h = 0.0;

SX1262 radio = new Module(LoRa_nss, LoRa_dio1, LoRa_nrst, LoRa_busy);

void startBME() {
  I2Cone.begin(SDA, SCL, 100000);
  
  delay(100);
  
  bool status1 = bme.begin(0x76, &I2Cone);  
  if (!status1) {
    Serial.println("Error: Could not find BME280 sensor!");
    status1 = bme.begin(0x77, &I2Cone);
    if (!status1) {
      Serial.println("Error: BME280 not found at 0x77 either!");
    }
  } else {
    Serial.println("BME280 Sensor OK");
  }
  
  bme.setSampling(Adafruit_BME280::MODE_FORCED,
                  Adafruit_BME280::SAMPLING_X1,
                  Adafruit_BME280::SAMPLING_X1,
                  Adafruit_BME280::SAMPLING_X1,
                  Adafruit_BME280::FILTER_OFF);
  
  delay(100);
}

void startLORA() {
  SPI.begin(LoRa_SCK, LoRa_MISO, LoRa_MOSI, LoRa_nss);
  Serial.println(F("SPI communication initialized."));

  Serial.print(F("[SX1262] Initializing ... "));
  int state = radio.begin();
  if (state == RADIOLIB_ERR_NONE) {
    Serial.println(F("Initialization successful!"));
    radio.setFrequency(866000000);
    radio.setBandwidth(125.0);
    radio.setSpreadingFactor(9);
    radio.setCodingRate(7);
    radio.setOutputPower(17);
    radio.setSyncWord(0x12);
  } else {
    Serial.print(F("Initialization failed, code "));
    Serial.println(state);
    esp_sleep_enable_timer_wakeup(TIME_TO_SLEEP * uS_TO_S_FACTOR);
    esp_deep_sleep_start();
  }
}

void getReadings() {
  bme.takeForcedMeasurement();
  delay(100);
  
  t = bme.readTemperature();
  h = bme.readHumidity();

  Serial.print("Temp *C = "); 
  Serial.println(t);
  Serial.print("Hum. % = "); 
  Serial.println(h);
}

void sendReadings() {
  LoRaMessage = espID + "/" + String(t, 2) + "&" + String(h, 2);
  
  Serial.print("Sending packet: ");
  Serial.println(LoRaMessage);

  int state = radio.transmit(LoRaMessage);
  
  if (state == RADIOLIB_ERR_NONE) {
    Serial.println(F("Packet sent successfully!"));
  } else {
    Serial.print(F("Failed to send packet, code "));
    Serial.println(state);
  }
  
  delay(100);
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  
  Serial.println(F("--- Waking Up ---"));
  
  startBME();
  delay(500);
  
  getReadings();
  delay(500);
  
  startLORA();
  delay(500);
  
  sendReadings();
  
  radio.sleep();

  esp_sleep_enable_timer_wakeup(TIME_TO_SLEEP * uS_TO_S_FACTOR);
  
  Serial.println("Going to sleep now for 10 minutes...");
  Serial.flush();
  
  esp_deep_sleep_start();
}

void loop() {
}