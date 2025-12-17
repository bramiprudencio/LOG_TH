#include <Arduino.h>
#include <SPI.h>
#include <LoRa.h>
#include <Wire.h>
#include "Adafruit_SHT31.h"

// --- LIBRERIAS OLED ---
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// --- DEFINICION DE PINES ---

// Pines LoRa (TTGO LoRa32 Default)
#define SCK 5
#define MISO 19
#define MOSI 27
#define SS 18
#define RST 14
#define DIO0 26

// Frecuencia LoRa (Ajusta si es necesario)
#define BAND 866E6

// Pines Sensor SHT31 (Externo)
#define SHT_SDA 21
#define SHT_SCL 22

// Pines OLED (TTGO LoRa32 Built-in)
#define OLED_SDA 4
#define OLED_SCL 15
#define OLED_RST 16
#define SCREEN_WIDTH 128 
#define SCREEN_HEIGHT 64

// Configuracion Sueño
#define uS_TO_S_FACTOR 1000000ULL  
#define TIME_TO_SLEEP  600         // 10 Minutos

// --- OBJETOS ---

// 1. Creamos el canal I2C secundario
TwoWire I2Cone = TwoWire(1);

// 2. IMPORTANTE: Pasamos el puntero &I2Cone al crear el objeto SHT31
Adafruit_SHT31 sht31(&I2Cone);

// 3. OLED en el bus I2C principal (Wire)
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RST);

// Variables
String espID = "A"; 
String LoRaMessage = "";
float t = 0.0;
float h = 0.0;

// --- FUNCIONES DE INICIALIZACION ---

void startOLED() {
  pinMode(OLED_RST, OUTPUT);
  digitalWrite(OLED_RST, LOW);
  delay(20);
  digitalWrite(OLED_RST, HIGH);

  Wire.begin(OLED_SDA, OLED_SCL);

  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) { 
    Serial.println(F("Fallo al iniciar OLED"));
  } else {
    display.clearDisplay();
    display.setTextColor(WHITE);
    display.setTextSize(1);
    display.setCursor(0,0);
    display.println("Iniciando...");
    display.display();
  }
}

void startLORA(){
  SPI.begin(SCK, MISO, MOSI, SS);
  LoRa.setPins(SS, RST, DIO0);

  if (!LoRa.begin(BAND)) {
    Serial.println("Fallo LoRa!");
    display.clearDisplay();
    display.setCursor(0,0);
    display.println("LoRa FALLO!");
    display.display();
    // No bloqueamos con while(1) para que al menos intente dormir y reiniciar
  } else {
    Serial.println("LoRa OK!");
  }
}

void startSHT(){
  Serial.println("Iniciando I2C para SHT31...");
  
  // 1. Iniciamos los cables físicamente
  I2Cone.begin(SHT_SDA, SHT_SCL, 100000);
  
  // 2. Damos un momento al bus para estabilizarse (CLAVE)
  delay(100);

  // 3. Iniciamos el sensor en la dirección 0x44 (Confirmada por tu escáner)
  if (! sht31.begin(0x44)) {   
    Serial.println("Intento 1 fallido. Reintentando...");
    delay(100);
    if (! sht31.begin(0x44)) {
       Serial.println("ERROR: No se detecta SHT31 en 0x44");
       display.setCursor(0,10);
       display.println("Error Sensor!");
       display.display();
    } else {
       Serial.println("SHT31 Detectado (Intento 2)");
    }
  } else {
    Serial.println("SHT31 OK (0x44)");
  }
}

void showDataOnScreen() {
  display.clearDisplay();
  
  // Titulo
  display.setTextSize(1);
  display.setCursor(0,0);
  display.print("ID: "); display.println(espID);
  
  // Temperatura
  display.setTextSize(2);
  display.setCursor(0, 18);
  display.print(t, 1);
  display.setTextSize(1);
  display.print(" C");
  
  // Humedad
  display.setTextSize(2);
  display.setCursor(0, 45);
  display.print(h, 1);
  display.setTextSize(1);
  display.print(" %");
  
  // Indicador
  display.setTextSize(1);
  display.setCursor(80, 55);
  display.print("ENVIADO");
  
  display.display();
}

// --- FUNCIONES PRINCIPALES ---

void setup() {
  Serial.begin(115200);
  delay(500); 
  Serial.println("--- DESPERTANDO ---");
  
  startOLED();
  startSHT();
  startLORA();

  // Configurar temporizador de sueño
  esp_sleep_enable_timer_wakeup(TIME_TO_SLEEP * uS_TO_S_FACTOR);
}

void getReadings(){
  // Forzamos lectura
  t = sht31.readTemperature();
  h = sht31.readHumidity();

  // Si falla la lectura, asignamos 0.0 para no enviar NaN
  if (isnan(t)) { Serial.println("Error leyendo Temp"); t = 0.0; }
  if (isnan(h)) { Serial.println("Error leyendo Hum"); h = 0.0; }
  
  Serial.print("T: "); Serial.print(t);
  Serial.print(" H: "); Serial.println(h);
}

void sendReadings() {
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
  showDataOnScreen();
  
  // Esperar 2 segundos para que puedas ver la pantalla
  delay(1000); 
  
  Serial.println("Durmiendo...");
  
  // Apagar pantalla limpiamente
  display.ssd1306_command(SSD1306_DISPLAYOFF);
  
  Serial.flush(); 
  esp_deep_sleep_start();
}