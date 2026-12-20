# IoTLAB – ESP32 + DHT21 Temperature & Humidity Monitor

Two ESP32 **nodes**, each with a **DHT21 (AM2301)** sensor, upload readings to
**ThingSpeak** every 20 s. A dashboard hosted on **GitHub Pages** shows both nodes'
live values and charts side by side.

```
Node 1: DHT21 ──► ESP32 ──(HTTPS)──► ThingSpeak channel A ─┐
                                                            ├──► GitHub Pages dashboard
Node 2: DHT21 ──► ESP32 ──(HTTPS)──► ThingSpeak channel B ─┘
```

GitHub Pages only hosts static files, so the ESP32s can't send data to it directly.
ThingSpeak (free) stores the readings and the page reads them from there.
**Each node needs its own ThingSpeak channel**: a channel accepts one update every
15 s, so two boards sharing one channel would get uploads rejected.

| Node | Sensor data pin | Channel ID | Firmware setting |
|---|---|---|---|
| Node 1 | G32 (GPIO32) | 3618799 | `NODE_ID 1` |
| Node 2 | D23 (GPIO23) | 3625294 | `NODE_ID 2` |

## 1. Wiring (each node)

| DHT21 wire | ESP32 pin |
|---|---|
| Red (VCC) | 3V3 |
| Black (GND) | GND |
| Yellow (DATA) | Node 1: G32 (GPIO32) · Node 2: D23 (GPIO23) |

Add a 10 kΩ pull-up resistor between DATA and 3V3 if your module doesn't have one.
Power the sensor from 3.3 V, not 5 V, because ESP32 pins are not 5 V tolerant.
To use a different data pin, change that node's `DHTPIN` line in the sketch.

## 2. ThingSpeak channels (one per node)

1. Make a free account at <https://thingspeak.mathworks.com> (the free plan allows 4 channels).
2. **Channels → New Channel**, and turn on 3 fields, in this order:
   - Field 1: `Temperature`
   - Field 2: `Humidity`
   - Field 3: `Heat Index`
3. Save it. On the **Sharing** tab choose **Share channel view with everyone**
   (that makes it public so the dashboard can read it without a key).
4. Note the **Channel ID** and, on the **API Keys** tab, the **Write API Key**.
5. Repeat for the next node.

## 3. Flash each ESP32

1. Arduino IDE → install the ESP32 board package (Boards Manager → "esp32" by Espressif).
2. Library Manager → install **DHT sensor library** (Adafruit) and **Adafruit Unified Sensor**.
3. In `firmware/esp32_dht21/`, copy `secrets.example.h` to `secrets.h` and fill in your
   Wi-Fi name, password and each channel's **Write** API key
   (`THINGSPEAK_WRITE_KEY_NODE1`, `THINGSPEAK_WRITE_KEY_NODE2`).
   `secrets.h` is git-ignored, so it won't get pushed to GitHub.
4. Open `firmware/esp32_dht21/esp32_dht21.ino` and set which board you're flashing:
   ```cpp
   #define NODE_ID 1   // 1 for the first board, 2 for the second
   ```
   The sensor pin follows automatically: node 1 reads GPIO32, node 2 reads GPIO23.
5. Close the Serial Monitor, select **ESP32 Dev Module** and the board's COM port, and upload.
6. Serial Monitor at **115200** baud should show:
   ```
   ESP32 DHT21 logger starting - node 1
   [node 1] Temp: 27.3 °C  Humidity: 55.1 %  Heat index: 28.4 °C
   Uploaded, entry #1
   ```
7. Change `NODE_ID` to `2`, plug in the second board, and upload again.

## 4. Dashboard on GitHub Pages

1. Edit `index.html` and list your nodes near the top of the `<script>`:
   ```js
   const NODES = [
     { name: "Node 1", channel: "3618799", readKey: "" },
     { name: "Node 2", channel: "1234567", readKey: "" },  // node 2's channel ID
   ];
   ```
   Rename the nodes to where they are (e.g. "Bedroom", "Lab") if you like.
2. Commit and push to `main`.
3. On GitHub: **Settings → Pages → Build and deployment → Source: Deploy from a branch**,
   Branch **main**, folder **/ (root)** → Save.
4. After a minute the site is live at
   **https://zain-ansari10.github.io/IoTLAB/**

The page shows a card per node with its own Live / Offline status, and both nodes on
the same temperature and humidity charts. Add `?demo` to the URL to preview the layout
with simulated data.

## Troubleshooting

| Symptom | Fix |
|---|---|
| No COM port; Device Manager shows "Unknown USB Device (Device Descriptor Request Failed)" | Bad or charge-only USB cable, a flaky port, or a wiring short. Unplug the sensor, try another cable and port. |
| Upload fails: "Could not open COM3, the port is busy" | Close the Arduino Serial Monitor, then upload again. |
| `Failed to read DHT21 - check wiring on GPIOxx` | Check the DATA wire is on that pin (node 1: G32, node 2: D23), add the pull-up, and confirm `NODE_ID` matches the board. |
| `Upload failed (… reply "0")` | Wrong Write API key for this `NODE_ID`, or two boards using the same channel. |
| Dashboard: "channel … is private or doesn't exist" | Make that channel public, or put its **Read** API key in its `readKey`. |
| Node card says "Offline" | No reading from that node for 2 min. Check its power and Wi-Fi. |

> If you use a private channel, its Read API key in `index.html` is visible to anyone
> who opens the page. It can only read data, but a public channel is simpler.
