#include <Arduino.h>
#include "DHT.h"          // Required for DHT sensor
#include <ArduinoJson.h>  // Required for JSON handling
#include <WiFi.h>         // Required for ESP32 Wi-Fi
#include <PubSubClient.h> // Required for MQTT
#include <Wire.h>         // Required for I2C communication with OLED
#include <U8g2lib.h>      // Required for OLED display
#include <cmath>         // For std::isfinite()

// --- Pin Configurations ---
#define DHT_PIN 22 // DHT11 data pin

#define OLED_SDA_PIN 21 // OLED SDA pin
#define OLED_SCL_PIN 19 // OLED SCL pin

#define BUZZER_PIN 25 // Buzzer pin

// --- Wi-Fi & MQTT Configurations ---
const char *ssid = "iPhone";                    // Wi-Fi SSID (name)
const char *password = "himomha123"; // Wi-Fi password

// The MQTT Broker address (Change contextually)
const char *mqtt_server = "broker.hivemq.com"; // MQTT broker address
const int mqtt_port = 1883;                    // MQTT broker port

// Specific MQTT Topic for final project
const char *mqtt_topic = "csc113/ambientenv/";
const char *DEVICE_ID = "PF";

// --- Timing and Alarm Settings ---
const unsigned long SENSOR_PERIOD_MS = 2500;
const float HIGH_TEMP_C = 30.0f;

// Note definitions from pitches.h, in hertz.
constexpr int NOTE_F4 = 349;
constexpr int NOTE_G4 = 392;
constexpr int NOTE_A4 = 440;
constexpr int NOTE_AS4 = 466;
constexpr int NOTE_C5 = 523;
constexpr int NOTE_D5 = 587;
constexpr int NOTE_E5 = 659;
constexpr int NOTE_F5 = 698;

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

// Constructor for a 0.96-inch SSD1306 128x64 I2C display using U8g2
// U8G2_R0 means no rotation
U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, /* reset=*/U8X8_PIN_NONE,
                                         OLED_SCL_PIN, OLED_SDA_PIN);

// --- Object Initializations ---
DHT dht(DHT_PIN, DHT11);          // DHT sensor object
WiFiClient espClient;           // Wi-Fi client object
PubSubClient client(espClient); // MQTT client object

// Holds one valid sample and when it was taken.
struct Sample
{
  float celsius;
  float humidity;
  uint32_t capturedAt;
  uint32_t sequence;
};

// Latest valid sample and the status of the most recent read.
struct MonitorState
{
  Sample sample{};
  bool hasSample = false;
  bool sensorOK = false;
};

// Function to handle Wi-Fi connection
void setup_wifi()
{
  delay(10);
  Serial.println();
  Serial.print("Connecting to ");
  Serial.println(ssid); // Print the Wi-Fi SSID being connected to

  WiFi.mode(WIFI_STA);        // Set Wi-Fi mode to station (client)
  WiFi.begin(ssid, password); // Connect to Wi-Fi with SSID and password

  while (WiFi.status() != WL_CONNECTED) // Wait for Wi-Fi connection to be established
  {
    delay(500);
    Serial.print("."); // Print a dot for each attempt to connect
  }

  Serial.println("");
  Serial.println("WiFi connected"); // Print a message when Wi-Fi is connected
  Serial.print("IP address: ");     // Print the label for the IP address
  Serial.println(WiFi.localIP());   // Print the assigned IP address
}

// Function to handle MQTT reconnection
void reconnect()
{
  while (!client.connected()) // Wait for MQTT connection to be established
  {
    Serial.print("Attempting MQTT connection..."); // Print a message when attempting to connect to MQTT
    String clientId = "ESP32Client-";              // Initialize the MQTT client ID with a base string
    clientId += String(random(0xffff), HEX);       // Append a random hexadecimal string to the client ID

    if (client.connect(clientId.c_str())) // Attempt to connect to the MQTT server with the generated client ID
    {
      Serial.println("connected"); // Print a message when MQTT is connected
    }
    else // Handle MQTT connection failure
    {
      Serial.print("failed, rc=");               // Print the MQTT connection failure message with the return code
      Serial.print(client.state());              // Print the MQTT client state
      Serial.println(" try again in 5 seconds"); // Print a message indicating the retry delay
      delay(5000);                               // Wait for 5 seconds before retrying the MQTT connection
    }
  }
}

void setup()
{
  Serial.begin(9600); // Initialize serial communication at 9600 baud rate
  while (!Serial)     // Wait for the serial connection to be established
    continue;

  u8g2.begin();                       // Initialize the OLED display
  u8g2.clearBuffer();                 // Clear the OLED display buffer
  u8g2.setFont(u8g2_font_6x10_tr); // Set the font for the OLED display
  u8g2.drawStr(0, 10, "OLED Ready");  // Draw the "OLED Ready" message on the OLED display
  u8g2.sendBuffer();                  // Send the buffer to the OLED display

  pinMode(BUZZER_PIN, OUTPUT);   // Set the buzzer pin as an output
  digitalWrite(BUZZER_PIN, LOW); // Initialize the buzzer to be off

  setup_wifi();                             // Set up the Wi-Fi connection
  client.setServer(mqtt_server, mqtt_port); // Set the MQTT server address and port
  if (!client.setBufferSize(512)) Serial.println("Could not allocate MQTT packet buffer");
  dht.begin();                              // Initialize the DHT sensor
}

// The monochrome OLED uses the fill style to show the temperature status.
void drawTemperatureStatus(float temperature)
{
  if (temperature >= HIGH_TEMP_C) u8g2.drawDisc(121, 8, 4);
  else u8g2.drawCircle(121, 8, 4);
}

// Keep the last valid sample if the DHT11 returns an invalid reading.
bool takeSample(MonitorState &state)
{
  float humidity = dht.readHumidity();
  float temperature = dht.readTemperature();
  state.sensorOK = std::isfinite(humidity) && std::isfinite(temperature);
  if (!state.sensorOK)
  {
    Serial.println("DHT11 read failed");
    return false;
  }

  state.sample = {temperature, humidity, static_cast<uint32_t>(millis()),
                  state.sample.sequence + 1};
  state.hasSample = true;
  Serial.printf("Sample %lu | %.1f C | %.1f %% RH\n",
                static_cast<unsigned long>(state.sample.sequence), temperature, humidity);
  return true;
}

bool publishSample(const MonitorState &state)
{
  float h = state.sample.humidity;
  float t = state.sample.celsius;
  float f = t * 1.8f + 32.0f;

  JsonDocument doc;    // Create a JSON document to hold the sensor data for MQTT
  doc["ID"] = DEVICE_ID;  // Add the device ID to the beginning of the JSON
  doc["humidity"] = h; // Add the humidity reading to the JSON

  JsonObject temperature = doc["temperature"].to<JsonObject>(); // Create a nested JSON object for temperature
  temperature["celsius"] = t;                                   // Add the temperature in Celsius to the nested JSON object
  temperature["fahrenheit"] = f;                                // Add the temperature in Fahrenheit to the nested JSON object

  JsonObject gps = doc["gps"].to<JsonObject>(); // Create a nested JSON object for GPS coordinates
  gps["lat"] = 48.8584;                         // Add the latitude to the nested JSON object
  gps["lon"] = 2.2945;                          // Add the longitude to the nested JSON object

  doc["sampleSeq"] = state.sample.sequence;
  doc["sampleAgeMs"] = static_cast<uint32_t>(millis() - state.sample.capturedAt);
  doc["sensorOK"] = state.sensorOK;

  char jsonBuffer[384];
  if (measureJson(doc) >= sizeof(jsonBuffer))
  {
    Serial.println("MQTT telemetry exceeds the buffer");
    return false;
  }
  size_t length = serializeJson(doc, jsonBuffer, sizeof(jsonBuffer));

  bool published = client.publish(
      mqtt_topic, reinterpret_cast<const uint8_t *>(jsonBuffer), length);
  Serial.println(published ? "Publish successful!" : "Publish failed!");
  return published;
}

void showReadings(const MonitorState &state, const char *mqttStatus)
{
  u8g2.clearBuffer();
  if (state.hasSample)
  {
    u8g2.setCursor(0, 14);
    u8g2.print("Temp: ");
    u8g2.print(state.sample.celsius, 1);
    u8g2.print(" C");
    u8g2.setCursor(0, 32);
    u8g2.print("Humidity: ");
    u8g2.print(state.sample.humidity, 1);
    u8g2.print("%");
  }
  if (state.sensorOK) drawTemperatureStatus(state.sample.celsius);
  u8g2.setCursor(0, 52);
  u8g2.print(state.sensorOK ? mqttStatus : "DHT11 read failed");
  u8g2.sendBuffer();
}

void measureTemp()
{
  static MonitorState state;
  if (!takeSample(state))
  {
    showReadings(state, "");
    return;
  }
  bool published = publishSample(state);
  showReadings(state, published ? "MQTT published" : "MQTT publish failed");
}

void loop()
{
  static unsigned long lastRead = 0; // Track the last time temperature was read

  if (!client.connected()) // Check if the MQTT client is connected
  {
    reconnect(); // Reconnect to the MQTT broker if not connected
  }
  client.loop(); // Handle MQTT client operations

  unsigned long now = millis(); // Get the current time in milliseconds
  if (now - lastRead >= SENSOR_PERIOD_MS)   // Check if 2.5 seconds have passed since the last read
  {
    lastRead = now; // Update the last read time
    measureTemp();  // Measure and publish temperature
  }
}
