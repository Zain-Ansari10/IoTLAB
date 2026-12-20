/*
 * ESP32 + DHT21 (AM2301) temperature & humidity logger
 * --------------------------------------------------------------
 * Reads the DHT21 on the pin set by DHTPIN and uploads readings to ThingSpeak.
 * The GitHub Pages dashboard (index.html in the repo root) reads
 * them back from ThingSpeak and shows live values + charts.
 *
 *   ThingSpeak channel fields:
 *     field1 = Temperature (°C)
 *     field2 = Humidity (%)
 *     field3 = Heat index (°C)
 *
 * Wiring (DHT21 / AM2301):
 *   Red    (VCC)  -> ESP32 3V3
 *   Black  (GND)  -> ESP32 GND
 *   Yellow (DATA) -> node 1: GPIO32 (G32), node 2: GPIO23 (D23)
 *                    (+ 10k pull-up DATA -> 3V3 recommended)
 *
 * Libraries (Arduino IDE -> Library Manager):
 *   - "DHT sensor library" by Adafruit
 *   - "Adafruit Unified Sensor" by Adafruit
 *
 * Before uploading: copy secrets.example.h to secrets.h and fill it in.
 *
 * Two nodes: each board uploads to its OWN ThingSpeak channel (one channel
 * can't take two boards' uploads within the 15 s rate limit). Set NODE_ID
 * below to 1 or 2 before uploading to each board.
 */

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <DHT.h>
#include "secrets.h"   // WIFI_SSID, WIFI_PASSWORD, THINGSPEAK_WRITE_KEY_NODE1/2

// ---------- Which board is this? Change to 2 for the second ESP32 ----------
#define NODE_ID 1

#if NODE_ID == 1
  #define THINGSPEAK_WRITE_KEY THINGSPEAK_WRITE_KEY_NODE1
  #define NODE_HOSTNAME        "iotlab-node1"
  #define DHTPIN               32      // node 1: DHT21 data wire on G32
#elif NODE_ID == 2
  #define THINGSPEAK_WRITE_KEY THINGSPEAK_WRITE_KEY_NODE2
  #define NODE_HOSTNAME        "iotlab-node2"
  #define DHTPIN               23      // node 2: DHT21 data wire on D23
#else
  #error "NODE_ID must be 1 or 2"
#endif

// ---------- Settings ----------
#define DHTTYPE  DHT21          // DHT21 = AM2301

// ThingSpeak free accounts accept one update every 15 s; 20 s leaves margin.
const unsigned long UPLOAD_INTERVAL_MS = 20000;
const unsigned long WIFI_TIMEOUT_MS    = 20000;

DHT dht(DHTPIN, DHTTYPE);
unsigned long lastUpload = 0;
bool firstRun = true;

// ---------- Wi-Fi ----------
bool connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return true;

  Serial.printf("Connecting to Wi-Fi \"%s\"", WIFI_SSID);
  WiFi.setHostname(NODE_HOSTNAME);   // shows up by this name in your router
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_TIMEOUT_MS) {
    delay(500);
    Serial.print('.');
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Connected. IP: ");
    Serial.println(WiFi.localIP());
    return true;
  }
  Serial.println("Wi-Fi connection failed, will retry.");
  return false;
}

// ---------- ThingSpeak upload ----------
bool uploadReading(float tempC, float humidity, float heatIndexC) {
  WiFiClientSecure client;
  client.setInsecure();   // skips certificate check; traffic is still encrypted

  HTTPClient http;
  String url = "https://api.thingspeak.com/update?api_key=";
  url += THINGSPEAK_WRITE_KEY;
  url += "&field1=" + String(tempC, 1);
  url += "&field2=" + String(humidity, 1);
  url += "&field3=" + String(heatIndexC, 1);

  if (!http.begin(client, url)) {
    Serial.println("HTTP begin failed");
    return false;
  }

  int code = http.GET();
  String body = http.getString();
  http.end();

  // ThingSpeak replies with the new entry id, or "0" if the update was rejected
  // (wrong key, or sent faster than the rate limit).
  if (code == 200 && body.toInt() > 0) {
    Serial.printf("Uploaded, entry #%s\n", body.c_str());
    return true;
  }
  Serial.printf("Upload failed (HTTP %d, reply \"%s\")\n", code, body.c_str());
  return false;
}

// ---------- Arduino ----------
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("\nESP32 DHT21 logger starting - node %d\n", NODE_ID);

  dht.begin();
  delay(2000);            // DHT21 needs ~2 s after power-up
  connectWiFi();
}

void loop() {
  if (!firstRun && millis() - lastUpload < UPLOAD_INTERVAL_MS) {
    delay(100);
    return;
  }

  float humidity = dht.readHumidity();
  float tempC    = dht.readTemperature();   // Celsius

  if (isnan(humidity) || isnan(tempC)) {
    Serial.printf("Failed to read DHT21 - check wiring on GPIO%d. Retrying in 2 s.\n", DHTPIN);
    delay(2000);          // sensor can't be read faster than every 2 s
    return;
  }

  float heatIndexC = dht.computeHeatIndex(tempC, humidity, false);
  Serial.printf("[node %d] Temp: %.1f °C  Humidity: %.1f %%  Heat index: %.1f °C\n",
                NODE_ID, tempC, humidity, heatIndexC);

  firstRun = false;
  lastUpload = millis();

  if (connectWiFi()) {
    uploadReading(tempC, humidity, heatIndexC);
  }
}
