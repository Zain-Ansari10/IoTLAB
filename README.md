# IoTLAB – ESP32 + DHT21 Temperature & Humidity Monitor

An ESP32 reads a **DHT21 (AM2301)** sensor on **GPIO32**, uploads readings to
**ThingSpeak** every 20 s, and a dashboard hosted on **GitHub Pages** shows the live
values and charts.

```
DHT21 ──► ESP32 ──(Wi-Fi, HTTPS)──► ThingSpeak ◄──(fetch)── GitHub Pages dashboard
```

GitHub Pages only hosts static files, so the ESP32 can't send data to it directly.
ThingSpeak (free) stores the readings and the page reads them from there.

## 1. Wiring

| DHT21 wire | ESP32 pin |
|---|---|
| Red (VCC) | 3V3 |
| Black (GND) | GND |
| Yellow (DATA) | GPIO32 |

Add a 10 kΩ pull-up resistor between DATA and 3V3 if your module doesn't have one.
Power the sensor from 3.3 V, not 5 V, because ESP32 pins are not 5 V tolerant.

## 2. ThingSpeak channel

1. Make a free account at <https://thingspeak.mathworks.com>.
2. **Channels → New Channel**, and turn on 3 fields:
   - Field 1: `Temperature`
   - Field 2: `Humidity`
   - Field 3: `Heat Index`
3. Save it. On the **Sharing** tab choose **Share channel view with everyone**
   (that makes it public so the dashboard can read it without a key).
4. Note the **Channel ID** and, on the **API Keys** tab, the **Write API Key**.

## 3. Flash the ESP32

1. Arduino IDE → install the ESP32 board package (Boards Manager → "esp32" by Espressif).
2. Library Manager → install **DHT sensor library** (Adafruit) and **Adafruit Unified Sensor**.
3. In `firmware/esp32_dht21/`, copy `secrets.example.h` to `secrets.h` and fill in your
   Wi-Fi name, password and ThingSpeak **Write** API key.
   `secrets.h` is git-ignored, so it won't get pushed to GitHub.
4. Open `firmware/esp32_dht21/esp32_dht21.ino`, select your board (e.g. *ESP32 Dev Module*)
   and port, and upload.
5. Serial Monitor at **115200** baud should show:
   ```
   Temp: 27.3 °C  Humidity: 55.1 %  Heat index: 28.4 °C
   Uploaded, entry #1
   ```

## 4. Dashboard on GitHub Pages

1. Edit `index.html` and set your channel ID near the top of the `<script>`:
   ```js
   const CHANNEL_ID   = "1234567";  // your ThingSpeak channel ID
   const READ_API_KEY = "";         // leave empty for a public channel
   ```
2. Commit and push to `main`.
3. On GitHub: **Settings → Pages → Build and deployment → Source: Deploy from a branch**,
   Branch **main**, folder **/ (root)** → Save.
4. After a minute the site is live at
   **https://zain-ansari10.github.io/IoTLAB/**

Handy URL options:
- `?demo`: shows simulated data so you can preview the layout before the sensor is running.
- `?channel=1234567`: try a channel without editing the file.

## Troubleshooting

| Symptom | Fix |
|---|---|
| `Failed to read DHT21` | Check the DATA wire is on GPIO32, add the pull-up, and confirm `DHTTYPE` is `DHT21`. |
| `Upload failed (… reply "0")` | Wrong Write API key, or uploads are faster than 15 s. |
| Dashboard says "Channel not found or private" | Make the channel public, or put the **Read** API key in `READ_API_KEY`. |
| Dashboard says "Sensor offline" | No reading for 2 min. Check the ESP32 power and Wi-Fi. |

> If you use a private channel, the Read API key in `index.html` is visible to anyone
> who opens the page. It can only read data, but a public channel is simpler.
