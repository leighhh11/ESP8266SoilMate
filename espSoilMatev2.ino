#include <ESP8266WiFi.h>
#include "time.h"

// ====== Wi-Fi credentials ======
const char* ssid = "Mama Nelle";
const char* password = "allyouneedisdebayninlife";

// ====== MAX CLIENTS ======
#define MAX_CLIENTS 10
WiFiServer server(80);
WiFiClient clients[MAX_CLIENTS];

// ====== Soil Moisture Sensor ======
#define MOIST_PIN A0

// Calibration values
const int MOIST_RAW_WET = 300;
const int MOIST_RAW_DRY = 1023;

// ====== Send Interval ======
unsigned long lastSend = 0;
unsigned long sendInterval = 1000; // 1 second

// ====== NTP / Time ======
const char* ntpServer = "pool.ntp.org";
const long gmtOffset_sec = 8 * 3600;  // GMT+8 for Philippines
const int daylightOffset_sec = 0;

const char* daysOfTheWeek[7] = {
  "Sunday", "Monday", "Tuesday", "Wednesday",
  "Thursday", "Friday", "Saturday"
};

// ====== Function prototypes ======
String readSerialLineNonBlocking();
String processTemperatureField(const String &input);
int computeSoilMoisturePercent(int raw);
void sendSensorPacket(WiFiClient &c, const String &msg);

void setup() {
    Serial.begin(9600);
    delay(200);

    Serial.println("\nStarting ESP8266 TCP Server...");

    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, password);

    while (WiFi.status() != WL_CONNECTED) {
        delay(200);
        Serial.print(".");
        yield();
    }

    Serial.println("\nWiFi Connected!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());

    // Start TCP server
    server.begin();
    server.setNoDelay(true);

    // Configure NTP time
    configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
}

void loop() {
    // ============================================================
    // 1. Assign NEW client into ANY empty slot
    // ============================================================
    WiFiClient incoming = server.available();
    if (incoming) {
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (!clients[i] || !clients[i].connected()) {
                clients[i].stop();
                clients[i] = incoming;
                Serial.println("New client connected.");
                break;
            }
        }
    }

    // ============================================================
    // 2. Read incoming sensor line from Arduino (non-blocking)
    // ============================================================
    String incomingData = readSerialLineNonBlocking();
    incomingData.trim();

    // Only process after receiving a full line
    String fullData = "";
    if (incomingData.length() > 0) {
        incomingData = processTemperatureField(incomingData);

        int moistRaw = analogRead(MOIST_PIN);
        int soilMoist = computeSoilMoisturePercent(moistRaw);

        fullData = incomingData;
        if (fullData.length() > 0 && fullData.charAt(fullData.length() - 1) != ';')
            fullData += ";";

        fullData += " MOIST:" + String(soilMoist) + "%";

        // Add current NTP time
        struct tm timeinfo;
        if (getLocalTime(&timeinfo)) {
            fullData += " TIME:" + String(timeinfo.tm_hour) + ":"
                        + String(timeinfo.tm_min) + ":"
                        + String(timeinfo.tm_sec);
            fullData += " DAY:" + String(daysOfTheWeek[timeinfo.tm_wday]);
        } else {
            fullData += " TIME:Unavailable";
        }
    }

    // ============================================================
    // 3. Loop through client array and send data
    // ============================================================
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i] && !clients[i].connected()) {
            clients[i].stop();
        }

        if (clients[i] && clients[i].connected()) {
            if (millis() - lastSend >= sendInterval) {
                if (fullData.length() > 0)
                    sendSensorPacket(clients[i], fullData);
            }
        }
    }

    if (millis() - lastSend >= sendInterval)
        lastSend = millis();

    yield();
    delay(3);
}

// ============================================================
// Helper functions
// ============================================================
String readSerialLineNonBlocking() {
    String line = "";
    bool sawAny = false;

    while (Serial.available()) {
        sawAny = true;
        char c = Serial.read();
        if (c == '\r') continue;
        if (c == '\n') break;
        line += c;
        if (line.length() > 1024) break;
    }

    if (!sawAny) return "";
    line.trim();
    return line;
}

String processTemperatureField(const String &input) {
    if (input.length() == 0) return input;

    String lower = input;
    lower.toLowerCase();

    int idx = lower.indexOf("temp");
    if (idx < 0) return input;

    int len = input.length();
    int numStart = -1;

    for (int i = idx; i < len; i++) {
        char c = input.charAt(i);
        if ((c >= '0' && c <= '9') || c == '-' || c == '.') {
            numStart = i;
            break;
        }
    }

    if (numStart < 0) return input;

    int numEnd = numStart;
    for (int i = numStart; i < len; i++) {
        char c = input.charAt(i);
        if (!((c >= '0' && c <= '9') || c == '.' || c == '-'))
            break;
        numEnd = i;
    }

    numEnd++;
    String numStr = input.substring(numStart, numEnd);
    numStr.replace("°", "");
    numStr.replace("C", "");
    numStr.replace("c", "");

    float t = numStr.toFloat();
    int tC = round(t);

    String replacement = String(tC) + "C";
    return input.substring(0, numStart) + replacement + input.substring(numEnd);
}

int computeSoilMoisturePercent(int raw) {
    if (MOIST_RAW_DRY == MOIST_RAW_WET) return 0;
    long percent = map(constrain(raw, 0, 1023),
                       MOIST_RAW_DRY, MOIST_RAW_WET, 
                       0, 100);
    return constrain(percent, 0, 100);
}

void sendSensorPacket(WiFiClient &c, const String &msg) {
    c.println(msg);
    yield();
}

