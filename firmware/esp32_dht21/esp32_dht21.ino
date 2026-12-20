/*
 * ESP32 + DHT21 (AM2301) temperature & humidity node
 * --------------------------------------------------------------
 * Every 2 s : reads the DHT21 and publishes it over MQTT. The dashboard
 *             (index.html) is subscribed and updates instantly.
 * Every 20 s: also uploads to ThingSpeak, which keeps the history for the
 *             dashboard's charts (ThingSpeak free accepts 1 update / 15 s).
 *
 *   MQTT (public HiveMQ broker, TLS port 8883):
 *     <MQTT_PREFIX>/node<N>/reading  {"t":25.9,"h":53.5,"hi":25.9,"ts":<unix time>}  (retained)
 *     <MQTT_PREFIX>/node<N>/status   "online" / "offline"            (retained, last will)
 *
 *   ThingSpeak channel fields:
 *     field1 = Temperature (°C)   field2 = Humidity (%)   field3 = Heat index (°C)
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
 *   - "PubSubClient" by Nick O'Leary
 *
 * Before uploading: copy secrets.example.h to secrets.h and fill it in,
 * then set NODE_ID below to 1 or 2 for the board you are flashing.
 */

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <PubSubClient.h>
#include <DHT.h>
#include "secrets.h"   // WIFI_SSID, WIFI_PASSWORD, THINGSPEAK_WRITE_KEY_NODE1/2

// ---------- Which board is this? Change to 2 for the second ESP32 ----------
#define NODE_ID 1

#if NODE_ID == 1
  #define THINGSPEAK_WRITE_KEY THINGSPEAK_WRITE_KEY_NODE1
  #define NODE_NAME            "node1"
  #define DHTPIN               32      // node 1: DHT21 data wire on G32
#elif NODE_ID == 2
  #define THINGSPEAK_WRITE_KEY THINGSPEAK_WRITE_KEY_NODE2
  #define NODE_NAME            "node2"
  #define DHTPIN               23      // node 2: DHT21 data wire on D23
#else
  #error "NODE_ID must be 1 or 2"
#endif

// ---------- Settings ----------
#define DHTTYPE  DHT21                          // DHT21 = AM2301

// Must match MQTT_PREFIX in index.html. Not a secret: anyone can read it in the page.
#define MQTT_PREFIX  "iotlab/8ca1b765"
const char*    MQTT_HOST = "broker.hivemq.com";
const uint16_t MQTT_PORT = 8883;                // MQTT over TLS

const unsigned long READ_INTERVAL_MS       = 2000;   // DHT21 can't be read faster than every 2 s
const unsigned long THINGSPEAK_INTERVAL_MS = 20000;  // ThingSpeak free limit is 15 s
const unsigned long MQTT_RETRY_MS          = 5000;
const unsigned long WIFI_TIMEOUT_MS        = 20000;

const char* TOPIC_READING = MQTT_PREFIX "/" NODE_NAME "/reading";
const char* TOPIC_STATUS  = MQTT_PREFIX "/" NODE_NAME "/status";

DHT dht(DHTPIN, DHTTYPE);
WiFiClientSecure mqttNet;
PubSubClient mqtt(mqttNet);

unsigned long lastRead = 0, lastThingSpeak = 0, lastMqttTry = 0;
bool haveRead = false, thingSpeakDue = true;

// ---------- Wi-Fi ----------
bool connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return true;

  Serial.printf("Connecting to Wi-Fi \"%s\"", WIFI_SSID);
  WiFi.setHostname("iotlab-" NODE_NAME);   // shows up by this name in your router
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

// ---------- MQTT (real-time) ----------
void connectMqtt() {
  if (mqtt.connected() || millis() - lastMqttTry < MQTT_RETRY_MS) return;
  lastMqttTry = millis();

  // Unique client id (the broker drops a client if another uses the same id)
  String clientId = String("iotlab-") + NODE_NAME + "-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  Serial.print("Connecting to MQTT... ");
  // Last will: if the board loses power or Wi-Fi, the broker publishes "offline" for us.
  if (mqtt.connect(clientId.c_str(), TOPIC_STATUS, 0, true, "offline")) {
    Serial.println("connected");
    mqtt.publish(TOPIC_STATUS, "online", true);
  } else {
    Serial.printf("failed (state %d), retrying in 5 s\n", mqtt.state());
  }
}

void publishReading(float tempC, float humidity, float heatIndexC) {
  if (!mqtt.connected()) return;
  char json[96];
  time_t now = time(nullptr);   // real time from NTP, so the page knows how fresh a reading is
  if (now > 1700000000)
    snprintf(json, sizeof(json), "{\"t\":%.1f,\"h\":%.1f,\"hi\":%.1f,\"ts\":%ld}", tempC, humidity, heatIndexC, (long)now);
  else
    snprintf(json, sizeof(json), "{\"t\":%.1f,\"h\":%.1f,\"hi\":%.1f}", tempC, humidity, heatIndexC);
  // Retained, so a page opened later gets the latest reading immediately.
  if (!mqtt.publish(TOPIC_READING, json, true)) Serial.println("MQTT publish failed");
}

// ---------- ThingSpeak (history) ----------
bool uploadThingSpeak(float tempC, float humidity, float heatIndexC) {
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
    Serial.printf("ThingSpeak: saved entry #%s\n", body.c_str());
    return true;
  }
  Serial.printf("ThingSpeak upload failed (HTTP %d, reply \"%s\")\n", code, body.c_str());
  return false;
}

// ---------- Arduino ----------
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("\nESP32 DHT21 node %d starting (sensor on GPIO%d)\n", NODE_ID, DHTPIN);

  dht.begin();
  mqttNet.setInsecure();               // TLS without certificate check
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setKeepAlive(15);

  delay(2000);                         // DHT21 needs ~2 s after power-up
  connectWiFi();
  configTime(0, 0, "pool.ntp.org", "time.google.com");   // UTC clock for timestamps
}

void loop() {
  if (!connectWiFi()) return;
  connectMqtt();
  mqtt.loop();

  if (haveRead && millis() - lastRead < READ_INTERVAL_MS) return;
  lastRead = millis();
  haveRead = true;

  float humidity = dht.readHumidity();
  float tempC    = dht.readTemperature();   // Celsius
  if (isnan(humidity) || isnan(tempC)) {
    Serial.printf("Failed to read DHT21 - check wiring on GPIO%d\n", DHTPIN);
    return;
  }
  float heatIndexC = dht.computeHeatIndex(tempC, humidity, false);
  Serial.printf("[node %d] Temp: %.1f °C  Humidity: %.1f %%  Heat index: %.1f °C\n",
                NODE_ID, tempC, humidity, heatIndexC);

  publishReading(tempC, humidity, heatIndexC);

  if (thingSpeakDue || millis() - lastThingSpeak >= THINGSPEAK_INTERVAL_MS) {
    lastThingSpeak = millis();
    thingSpeakDue = false;
    uploadThingSpeak(tempC, humidity, heatIndexC);
  }
}
