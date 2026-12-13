#include <Arduino.h>
#include "DHT.h"          // Required for DHT sensor
#include <ArduinoJson.h>  // Required for JSON handling
#include <WiFi.h>         // Required for ESP32 Wi-Fi
#include <PubSubClient.h> // Required for MQTT
#include <Wire.h>         // Required for I2C communication with OLED
#include <U8g2lib.h>      // Required for OLED display
#include <pitches.h>      // Required for buzzer tones
#include "scheduler.h"    // Required for task scheduling

// Constructor for a 0.96-inch SSD1306 128x64 I2C display using U8g2
// U8G2_R0 means no rotation
U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, /* reset=*/U8X8_PIN_NONE);

// --- Pin Configurations ---
#define DHTPIN 22
#define DHTTYPE DHT11

#define OLED_SDA_PIN 21
#define OLED_SCL_PIN 19

#define BUZZER_PIN 25

// --- Wi-Fi & MQTT Configurations ---
const char *ssid = "iPhone";         // Put your Wi-Fi name here
const char *password = "himomha123"; // Put your Wi-Fi password here

// The MQTT Broker address (Change this to your actual broker)
const char *mqtt_server = "broker.hivemq.com";
const int mqtt_port = 1883;

// Your specific MQTT Topic
const char *mqtt_topic = "csc113/ambientenv/";

// --- Melody and Note Durations ---
int melody[] = {
    NOTE_C5, NOTE_D5, NOTE_E5, NOTE_F5, NOTE_E5, NOTE_D5, NOTE_C5, NOTE_C5,
    NOTE_AS4, NOTE_A4, NOTE_AS4, NOTE_C5, NOTE_C5, NOTE_C5, NOTE_D5, NOTE_C5,
    NOTE_AS4, NOTE_A4, NOTE_G4, NOTE_F4, NOTE_G4, NOTE_A4, NOTE_AS4, NOTE_A4,
    NOTE_G4, NOTE_A4, NOTE_AS4, NOTE_C5, NOTE_D5, NOTE_E5, NOTE_F5};

int noteDurations[] = {
    4, 4, 2, 4, 4, 4, 2, 4,
    4, 4, 4, 2, 8, 4, 4, 4,
    2, 4, 4, 4, 4, 2, 4, 4,
    4, 4, 4, 4, 4, 4, 1 // The final NOTE_F5 holds out as a massive whole note (1)
};

// --- Object Initializations ---
DHT dht(DHTPIN, DHTTYPE);
WiFiClient espClient;
PubSubClient client(espClient);

// Function to handle Wi-Fi connection
void setup_wifi()
{
  delay(10);
  Serial.println();
  Serial.print("Connecting to ");
  Serial.println(ssid);

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED)
  {
    delay(500);
    Serial.print(".");
  }

  Serial.println("");
  Serial.println("WiFi connected");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());
}

// Function to handle MQTT reconnection
void reconnect()
{
  while (!client.connected())
  {
    Serial.print("Attempting MQTT connection...");
    String clientId = "ESP32Client-";
    clientId += String(random(0xffff), HEX);

    if (client.connect(clientId.c_str()))
    {
      Serial.println("connected");
    }
    else
    {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" try again in 5 seconds");
      delay(5000);
    }
  }
}

void setup()
{
  Serial.begin(9600);
  while (!Serial)
    continue;

  Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN);

  u8g2.begin();
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_ncenB08_tr);
  u8g2.drawStr(0, 10, "OLED Ready");
  u8g2.sendBuffer();

  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  setup_wifi();
  client.setServer(mqtt_server, mqtt_port);
  dht.begin();
}

void measureTemp()
{
  float h = dht.readHumidity();
  float t = dht.readTemperature();
  float f = dht.readTemperature(true);

  if (isnan(h) || isnan(t) || isnan(f))
  {
    Serial.println(F("Failed to read from DHT sensor!"));
    return;
  }

  float hif = dht.computeHeatIndex(f, h);
  float hic = dht.computeHeatIndex(t, h, false);

  // 1. Build your JSON structure
  JsonDocument doc;
  doc["ID"] = "PF"; // Added to the very beginning of the JSON
  doc["humidity"] = h;

  JsonObject temperature = doc["temperature"].to<JsonObject>();
  temperature["celsius"] = t;
  temperature["fahrenheit"] = f;

  JsonObject gps = doc["gps"].to<JsonObject>();
  gps["lat"] = 48.8584;
  gps["lon"] = 2.2945;

  // 2. Convert JSON object into a string buffer for MQTT
  char jsonBuffer[256];
  serializeJson(doc, jsonBuffer);

  // 3. Publish the JSON string to your MQTT topic
  Serial.print("Publishing to topic [");
  Serial.print(mqtt_topic);
  Serial.print("]: ");
  Serial.println(jsonBuffer);

  if (client.publish(mqtt_topic, jsonBuffer))
  {
    Serial.println("Publish successful!");
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_ncenB08_tr);
    u8g2.drawStr(0, 10, "Publish successful!");
    u8g2.sendBuffer();
  }
  else
  {
    Serial.println("Publish failed. Is the payload too large or broker down?");
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_ncenB08_tr);
    u8g2.drawStr(0, 10, "Publish failed!");
    u8g2.sendBuffer();
  }
}

void loop()
{
  static unsigned long lastRead = 0;

  if (!client.connected())
  {
    reconnect();
  }
  client.loop();

  unsigned long now = millis();
  if (now - lastRead >= 2500)
  {
    lastRead = now;
    measureTemp();
  }
}