/*
 * ESP32 + DHT21 (AM2301) temperature & humidity logger
 * --------------------------------------------------------------
 * Reads the DHT21 on GPIO32 and uploads readings to ThingSpeak.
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
 *   Yellow (DATA) -> ESP32 GPIO32  (+ 10k pull-up DATA -> 3V3 recommended)
 *
 * Libraries (Arduino IDE -> Library Manager):
 *   - "DHT sensor library" by Adafruit
 *   - "Adafruit Unified Sensor" by Adafruit
 *
 * Before uploading: copy secrets.example.h to secrets.h and fill it in.
 */

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <DHT.h>
#include "secrets.h"   // WIFI_SSID, WIFI_PASSWORD, THINGSPEAK_WRITE_KEY

// ---------- Settings ----------
#define DHTPIN   32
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
  Serial.println("\nESP32 DHT21 logger starting");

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
    Serial.println("Failed to read DHT21 - check wiring on GPIO32. Retrying in 2 s.");
    delay(2000);          // sensor can't be read faster than every 2 s
    return;
  }

  float heatIndexC = dht.computeHeatIndex(tempC, humidity, false);
  Serial.printf("Temp: %.1f °C  Humidity: %.1f %%  Heat index: %.1f °C\n",
                tempC, humidity, heatIndexC);

  firstRun = false;
  lastUpload = millis();

  if (connectWiFi()) {
    uploadReading(tempC, humidity, heatIndexC);
  }
}
