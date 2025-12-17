#include <WiFi.h>
#include <PubSubClient.h>
#include "esp_wifi.h"   // needed for esp_wifi_set_mac

//Libraries for LoRa
#include <SPI.h>
#include <LoRa.h>

//Libraries for OLED Display
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#include <HTTPClient.h>

//define the pins used by the LoRa transceiver module
#define SCK 5
#define MISO 19
#define MOSI 27
#define SS 18
#define RST 14
#define DIO0 26

//433E6 for Asia
//866E6 for Europe
//915E6 for North America
#define BAND 866E6

//OLED pins
#define OLED_SDA 21   // SDA pin of your board
#define OLED_SCL 22   // SCL pin of your board
#define OLED_RST 16   // (or whatever your module uses)
#define SCREEN_WIDTH 128 // OLED display width, in pixels
#define SCREEN_HEIGHT 64 // OLED display height, in pixels

// Replace with your network credentials
const char* ssid     = "Brewnet-OT";
const char* password = "1890abOTinbev";
// Set your new MAC Address
uint8_t newMACAddress[] = {0xD4, 0xD4, 0xDA, 0x5B, 0x90, 0x58};

// Initialize variables to get and save LoRa data
//int rssi;
//String loRaMessage;
String temperature;
String humidity;
String espID;

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RST);

// Add your MQTT Broker IP address, example:
const char* mqtt_server = "10.235.213.160";

WiFiClient espClient;
PubSubClient client(espClient);

//Initialize OLED display
void startOLED() {
  pinMode(OLED_RST, OUTPUT);
  digitalWrite(OLED_RST, LOW);
  delay(20);
  digitalWrite(OLED_RST, HIGH);

  // use the working pins
  Wire.begin(OLED_SDA, OLED_SCL);

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C, false, false)) {
    Serial.println(F("SSD1306 allocation failed"));
    for (;;); // stop here
  }

  display.clearDisplay();
  display.setTextColor(WHITE);
  display.setTextSize(1);
  display.setCursor(0,0);
  display.print("Gateway");
  display.display();
}

//Initialize LoRa module
void startLoRA(){
  int counter;
  //SPI LoRa pins
  SPI.begin(SCK, MISO, MOSI, SS);
  //setup LoRa transceiver module
  LoRa.setPins(SS, RST, DIO0);

  while (!LoRa.begin(BAND) && counter < 10) {
    Serial.print(".");
    counter++;
    delay(500);
  }
  if (counter == 10) {
    // Increment readingID on every new reading
    Serial.println("Starting LoRa failed!"); 
  }
  Serial.println("LoRa working!");
  display.setCursor(0,10);
  display.clearDisplay();
  display.print("LoRa conectado");
  display.display();
  delay(2000);
}

//Initialize WiFi connection
void connectWiFi(){
  Serial.print("Conectando a ");
  Serial.println(ssid);

  WiFi.mode(WIFI_STA);   // must set mode first

  if (esp_wifi_set_mac(WIFI_IF_STA, newMACAddress) == ESP_OK) {
    Serial.println("MAC changed successfully");
  } else {
    Serial.println("Failed to change MAC");
  }

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nWiFi conectado");
  Serial.print("MAC: ");
  Serial.println(WiFi.macAddress());

  display.clearDisplay();
  display.setCursor(0,10);
  display.print("Wifi conectado");
  display.setCursor(0,20);
  display.print("MAC:");
  display.setCursor(20,20);
  display.print(WiFi.macAddress());
  display.setCursor(0,30);
  display.print("IP:");
  display.setCursor(20,30);
  display.print(WiFi.localIP());
  display.display();
  delay(1000);
}

// Read LoRa packet and get the sensor readings
void getLoRaData() {
  Serial.print("Lora packet received: ");
  // Read packet
  while (LoRa.available()) {
    String LoRaData = LoRa.readString();
    // LoRaData format: espID/temperature&soilMoisture#batterylevel
    // String example: 1/27.43&654#95.34
    Serial.println(LoRaData);

    int pos1 = LoRaData.indexOf('/');
    int pos2 = LoRaData.indexOf('&');
    espID = LoRaData.substring(0, pos1);
    temperature = LoRaData.substring(pos1 +1, pos2);
    humidity = LoRaData.substring(pos2+1, LoRaData.length());

    // Construir payload estilo InfluxDB Line Protocol
    String payload = "t" + espID + "=" + String(temperature) + "," + "h" + espID + "=" + String(humidity);

    Serial.println("Payload: " + payload);

    client.publish("LOG_TH", payload.c_str());
  }
}

void reconnect() {
  // Bucle hasta que conecte
  while (!client.connected()) {
    Serial.print("Intentando conexión MQTT...");
    if (client.connect("ESP32Client")) {
      Serial.println("Conectado");
    } else {
      Serial.print("falló, rc=");
      Serial.print(client.state());
      Serial.println(" intentando de nuevo en 5 segundos");
      delay(5000);
    }
  }
}

void setup() { 
  Serial.begin(115200); // Initialize Serial Monitor
  startOLED();
  startLoRA();
  connectWiFi();
  client.setServer(mqtt_server, 1883);
}

void loop() {
  // Check if there are LoRa packets available
  int packetSize = LoRa.parsePacket();
  if (packetSize) {
      if (!client.connected()) {
      reconnect();
    }
    client.loop();
    getLoRaData();
  }
}