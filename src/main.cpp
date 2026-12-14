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
#define DHTPIN 22     // DHT sensor pin
#define DHTTYPE DHT11 // DHT sensor type

#define OLED_SDA_PIN 21 // OLED SDA pin
#define OLED_SCL_PIN 19 // OLED SCL pin

#define BUZZER_PIN 25 // Buzzer pin

// --- Wi-Fi & MQTT Configurations ---
const char *ssid = "iPhone";         // Wi-Fi SSID (name)
const char *password = "himomha123"; // Wi-Fi password

// The MQTT Broker address (Change contextually)
const char *mqtt_server = "broker.hivemq.com"; // MQTT broker address
const int mqtt_port = 1883;                    // MQTT broker port

// Specific MQTT Topic for final project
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
DHT dht(DHTPIN, DHTTYPE);       // DHT sensor object
WiFiClient espClient;           // Wi-Fi client object
PubSubClient client(espClient); // MQTT client object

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

  Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN); // Initialize I2C communication for the OLED display

  u8g2.begin();                       // Initialize the OLED display
  u8g2.clearBuffer();                 // Clear the OLED display buffer
  u8g2.setFont(u8g2_font_ncenB08_tr); // Set the font for the OLED display
  u8g2.drawStr(0, 10, "OLED Ready");  // Draw the "OLED Ready" message on the OLED display
  u8g2.sendBuffer();                  // Send the buffer to the OLED display

  pinMode(BUZZER_PIN, OUTPUT);   // Set the buzzer pin as an output
  digitalWrite(BUZZER_PIN, LOW); // Initialize the buzzer to be off

  setup_wifi();                             // Set up the Wi-Fi connection
  client.setServer(mqtt_server, mqtt_port); // Set the MQTT server address and port
  dht.begin();                              // Initialize the DHT sensor
}

void measureTemp() // Function to measure temperature and humidity from the DHT sensor
{
  float h = dht.readHumidity();        // Read the humidity from the DHT sensor
  float t = dht.readTemperature();     // Read the temperature in Celsius from the DHT sensor
  float f = dht.readTemperature(true); // Read the temperature in Fahrenheit from the DHT sensor

  if (isnan(h) || isnan(t) || isnan(f)) // Check if any of the readings are invalid
  {
    Serial.println(F("Failed to read from DHT sensor!")); // Print an error message if reading fails
    return;                                               // Exit the function if reading fails
  }

  float hif = dht.computeHeatIndex(f, h);        // Compute the heat index in Fahrenheit
  float hic = dht.computeHeatIndex(t, h, false); // Compute the heat index in Celsius

  JsonDocument doc;    // Create a JSON document to hold the sensor data for MQTT
  doc["ID"] = "PF";    // Add the device ID to the beginning of the JSON
  doc["humidity"] = h; // Add the humidity reading to the JSON

  JsonObject temperature = doc["temperature"].to<JsonObject>(); // Create a nested JSON object for temperature
  temperature["celsius"] = t;                                   // Add the temperature in Celsius to the nested JSON object
  temperature["fahrenheit"] = f;                                // Add the temperature in Fahrenheit to the nested JSON object

  JsonObject gps = doc["gps"].to<JsonObject>(); // Create a nested JSON object for GPS coordinates
  gps["lat"] = 48.8584;                         // Add the latitude to the nested JSON object
  gps["lon"] = 2.2945;                          // Add the longitude to the nested JSON object

  char jsonBuffer[256];           // Buffer to hold the JSON string for MQTT
  serializeJson(doc, jsonBuffer); // Convert the JSON object to a string buffer for MQTT

  Serial.print("Publishing to topic ["); // Print the topic being published to
  Serial.print(mqtt_topic);
  Serial.print("]: ");
  Serial.println(jsonBuffer); // Print the JSON string being published

  if (client.publish(mqtt_topic, jsonBuffer)) // Publish the JSON string to the MQTT topic and check if it was successful
  {
    Serial.println("Publish successful!");      // Print a success message if publishing is successful
    u8g2.clearBuffer();                         // Clear the OLED display buffer before showing the success message
    u8g2.setFont(u8g2_font_ncenB08_tr);         // Set the font for the OLED display
    u8g2.drawStr(0, 10, "Publish successful!"); // Draw the success message on the OLED display
    u8g2.sendBuffer();                          // Send the buffer to the OLED display
  }
  else // Handle the case where publishing fails
  {
    Serial.println("Publish failed. Is the payload too large or broker down?"); // Print an error message if publishing fails
    u8g2.clearBuffer();                                                         // Clear the OLED display buffer before showing the error message
    u8g2.setFont(u8g2_font_ncenB08_tr);                                         // Set the font for the OLED display
    u8g2.drawStr(0, 10, "Publish failed!");                                     // Draw the error message on the OLED display
    u8g2.sendBuffer();                                                          // Send the buffer to the OLED display
  }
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
  if (now - lastRead >= 2500)   // Check if 2.5 seconds have passed since the last read
  {
    lastRead = now; // Update the last read time
    measureTemp();  // Measure and publish temperature
  }
}