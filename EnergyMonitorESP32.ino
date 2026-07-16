#include <WiFi.h>
#include <PZEM004Tv30.h>
#include <Firebase_ESP_Client.h>
#include <DHT.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "time.h"
#include "config.h"   // WIFI_SSID, WIFI_PASSWORD, API_KEY, DATABASE_URL, DEVICE_PATH — see config.h.example

// ---------- Pins ----------
#define PZEM_RX_PIN 16
#define PZEM_TX_PIN 17
#define DHTPIN      4
#define DHTTYPE     DHT11
#define RED_LED     25
#define BLUE_LED    2
#define RELAY_PIN   13

// ---------- Limits ----------
const float MAX_POWER_LIMIT = 2500.0;

// ---------- OLED Pages ----------
#define TOTAL_PAGES   4
#define PAGE_DURATION 4000

// ---------- Objects ----------
Adafruit_SSD1306 display(128, 64, &Wire, -1);
PZEM004Tv30 pzem(Serial2, PZEM_RX_PIN, PZEM_TX_PIN);
DHT dht(DHTPIN, DHTTYPE);

FirebaseData fbdo;
FirebaseData fbdoHistory;
FirebaseAuth auth;
FirebaseConfig config;

// ---------- State ----------
bool signupOK         = false;
bool lastUploadOK     = false;
String lastUploadTime = "--:--";

unsigned long prevSensorMillis = 0;
unsigned long prevPageMillis   = 0;
int currentPage = 0;

float v = NAN, amps = NAN, p = NAN, e = NAN, freq = NAN, pf = NAN;
float temp = NAN, hum = NAN;
bool pzemOK = false;
bool dhtOK  = false;

// ---------- Helpers ----------
void blinkBlueLED(int times) {
  for (int i = 0; i < times; i++) {
    digitalWrite(BLUE_LED, HIGH); delay(100);
    digitalWrite(BLUE_LED, LOW);  delay(100);
  }
}

// ── GARBAGE FILTER ───────────────────────────────────────────────────────────
bool isValidReading() {
  if (pzemOK) {
    if (v    < 100.0  || v    > 260.0)   { Serial.println("[FILTER] Voltage out of range: "   + String(v));    pzemOK = false; return false; }
    if (amps < 0.0    || amps > 100.0)   { Serial.println("[FILTER] Current out of range: "   + String(amps)); pzemOK = false; return false; }
    if (p    < 0.0    || p    > 23000.0) { Serial.println("[FILTER] Power out of range: "     + String(p));    pzemOK = false; return false; }
    if (freq < 45.0   || freq > 65.0)    { Serial.println("[FILTER] Frequency out of range: " + String(freq)); pzemOK = false; return false; }
    if (pf   < 0.0    || pf   > 1.0)    { Serial.println("[FILTER] PF out of range: "        + String(pf));   pzemOK = false; return false; }
  }
  if (dhtOK) {
    if (temp < -10.0 || temp > 80.0)    { Serial.println("[FILTER] Temp out of range: "      + String(temp)); dhtOK = false;  return false; }
    if (hum  < 0.0   || hum  > 100.0)   { Serial.println("[FILTER] Humidity out of range: "  + String(hum));  dhtOK = false;  return false; }
  }
  return true;
}

void drawStatusBar() {
  bool wifiConnected = (WiFi.status() == WL_CONNECTED);
  if (wifiConnected) {
    display.drawCircle(6, 6, 5, SSD1306_WHITE);
    display.drawCircle(6, 6, 3, SSD1306_WHITE);
    display.fillCircle(6, 6, 1, SSD1306_WHITE);
  } else {
    display.drawLine(2, 2, 10, 10, SSD1306_WHITE);
    display.drawLine(10, 2, 2, 10, SSD1306_WHITE);
  }

  if (lastUploadOK) {
    display.fillCircle(22, 5, 3, SSD1306_WHITE);
    display.fillCircle(27, 4, 4, SSD1306_WHITE);
    display.fillCircle(32, 5, 3, SSD1306_WHITE);
    display.fillRect(20, 5, 14, 5, SSD1306_WHITE);
    display.drawLine(27, 10, 27, 13, SSD1306_WHITE);
    display.drawLine(25, 12, 27, 10, SSD1306_WHITE);
    display.drawLine(29, 12, 27, 10, SSD1306_WHITE);
  } else {
    display.drawCircle(22, 5, 3, SSD1306_WHITE);
    display.drawCircle(27, 4, 4, SSD1306_WHITE);
    display.drawCircle(32, 5, 3, SSD1306_WHITE);
    display.drawRect(20, 5, 14, 5, SSD1306_WHITE);
    display.drawLine(25, 10, 29, 14, SSD1306_WHITE);
    display.drawLine(29, 10, 25, 14, SSD1306_WHITE);
  }

  display.setTextSize(1);
  display.setCursor(40, 0);
  display.print("P:");
  display.print(pzemOK ? "OK" : "--");
  display.print(" D:");
  display.print(dhtOK  ? "OK" : "--");

  int dotStartX = 44;
  for (int i = 0; i < TOTAL_PAGES; i++) {
    int dx = dotStartX + i * 12;
    if (i == currentPage) {
      display.fillRect(dx, 9, 8, 3, SSD1306_WHITE);
    } else {
      display.drawRect(dx, 9, 8, 3, SSD1306_WHITE);
    }
  }
  display.drawLine(0, 13, 127, 13, SSD1306_WHITE);
}

void drawPagePower() {
  display.setCursor(0, 16);
  display.setTextSize(1);

  if (!pzemOK) {
    display.println("  PZEM SENSOR");
    display.println("  NOT WORKING");
    display.println("");
    display.println("  Check wiring");
    return;
  }

  display.print("V: "); display.print(v, 1); display.println(" V");
  display.print("I: "); display.print(amps, 2); display.println(" A");

  if (p > MAX_POWER_LIMIT) {
    display.setCursor(0, 40);
    display.print("P: "); display.print(p, 0); display.print("W");
    display.setCursor(0, 52);
    display.print("!! OVERLOAD !!");
  } else {
    display.print("P: "); display.print(p, 1); display.println(" W");
    display.print("Status: Normal");
  }
}

void drawPageEnergy() {
  display.setCursor(0, 16);
  display.setTextSize(1);

  if (!pzemOK) {
    display.println("  PZEM SENSOR");
    display.println("  NOT WORKING");
    display.println("");
    display.println("  Check wiring");
    return;
  }

  display.print("Energy: "); display.print(e, 3); display.println(" kWh");
  display.print("Freq  : "); display.print(freq, 1); display.println(" Hz");
  display.print("PF    : "); display.println(pf, 2);
  display.print("Relay : ");
  display.println((!isnan(p) && p > MAX_POWER_LIMIT) ? "CUT OFF" : "ON");
}

void drawPageEnv() {
  display.setCursor(0, 16);
  display.setTextSize(1);

  if (!dhtOK) {
    display.println("  DHT SENSOR");
    display.println("  NOT WORKING");
    display.println("");
    display.println("  Check pin 4");
    return;
  }

  display.setTextSize(2);
  display.setCursor(0, 18);
  display.print(temp, 1);
  display.print((char)247);
  display.print("C");

  display.setTextSize(1);
  display.setCursor(0, 42);
  display.print("Humidity : ");
  display.print(hum, 1);
  display.println(" %");

  if (temp > 35.0) {
    display.print("! High temp warn");
  } else if (temp < 10.0) {
    display.print("! Low temp warn");
  } else {
    display.print("Temp: Normal");
  }
}

void drawPageStatus() {
  display.setCursor(0, 16);
  display.setTextSize(1);

  display.print("WiFi: ");
  if (WiFi.status() == WL_CONNECTED) {
    display.print("OK  RSSI:");
    display.println(WiFi.RSSI());
  } else {
    display.println("DISCONNECTED");
  }

  display.print("Cloud: ");
  display.println(lastUploadOK ? "Uploaded OK" : "Upload FAIL");

  display.print("Last : ");
  display.println(lastUploadTime);

  display.print("Sens : ");
  display.print(pzemOK ? "PZEM[OK] " : "PZEM[--] ");
  display.println(dhtOK  ? "DHT[OK]"  : "DHT[--]");
}

void updateOLED() {
  display.clearDisplay();
  drawStatusBar();
  switch (currentPage) {
    case 0: drawPagePower();  break;
    case 1: drawPageEnergy(); break;
    case 2: drawPageEnv();    break;
    case 3: drawPageStatus(); break;
  }
  display.display();
}

void advancePage() {
  int tries = 0;
  do {
    currentPage = (currentPage + 1) % TOTAL_PAGES;
    tries++;
    bool pageOK = true;
    if ((currentPage == 0 || currentPage == 1) && !pzemOK && dhtOK)  pageOK = false;
    if ( currentPage == 2                       && !dhtOK  && pzemOK) pageOK = false;
    if (pageOK) break;
  } while (tries < TOTAL_PAGES);
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  dht.begin();

  pinMode(RED_LED,   OUTPUT);
  pinMode(BLUE_LED,  OUTPUT);
  pinMode(RELAY_PIN, OUTPUT);

  digitalWrite(RELAY_PIN, HIGH);
  digitalWrite(RED_LED,   LOW);
  digitalWrite(BLUE_LED,  LOW);

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("[OLED] FAILED");
  }
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(10, 10);
  display.println("  Energy Monitor");
  display.setCursor(20, 26);
  display.println("Connecting WiFi..");
  display.display();

  Serial.print("[WiFi] Connecting");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  int retry = 0;
  while (WiFi.status() != WL_CONNECTED && retry < 20) {
    delay(500); Serial.print("."); retry++;
    display.print("."); display.display();
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n[WiFi] Connected: " + WiFi.localIP().toString());
  } else {
    Serial.println("\n[WiFi] FAILED — continuing offline");
  }

  configTime(19800, 0, "pool.ntp.org");

  config.api_key      = API_KEY;
  config.database_url = DATABASE_URL;
  if (Firebase.signUp(&config, &auth, "", "")) {
    signupOK = true;
    Serial.println("[Firebase] Sign-up OK");
  } else {
    Serial.println("[Firebase] Sign-up FAILED: " + String(config.signer.signupError.message.c_str()));
  }
  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);

  display.clearDisplay();
  display.setCursor(20, 24);
  display.println("  System Ready!");
  display.display();
  delay(1200);

  Serial.println("[Setup] Done.\n");
}

// ---------- Loop ----------
void loop() {
  unsigned long now = millis();

  // ── PAGE AUTO-ADVANCE ────────────────────────────────────────
  if (now - prevPageMillis >= PAGE_DURATION) {
    prevPageMillis = now;
    advancePage();
    updateOLED();
  }

  // ── SENSOR READ + UPLOAD (every 5s) ─────────────────────────
  if (now - prevSensorMillis < 5000) return;
  prevSensorMillis = now;

  Serial.println("\n========== NEW READING ==========");

  // Read PZEM
  v    = pzem.voltage();
  amps = pzem.current();
  p    = pzem.power();
  e    = pzem.energy();
  freq = pzem.frequency();
  pf   = pzem.pf();
  pzemOK = !(isnan(v) || isnan(amps) || isnan(p));

  // Read DHT
  temp  = dht.readTemperature();
  hum   = dht.readHumidity();
  dhtOK = !(isnan(temp) || isnan(hum));

  // Serial print ALL values
  Serial.println("[PZEM]");
  Serial.println("  Voltage   : " + (isnan(v)    ? String("NaN") : String(v, 2)    + " V"));
  Serial.println("  Current   : " + (isnan(amps) ? String("NaN") : String(amps, 3) + " A"));
  Serial.println("  Power     : " + (isnan(p)    ? String("NaN") : String(p, 1)    + " W"));
  Serial.println("  Energy    : " + (isnan(e)    ? String("NaN") : String(e, 3)    + " kWh"));
  Serial.println("  Frequency : " + (isnan(freq) ? String("NaN") : String(freq, 1) + " Hz"));
  Serial.println("  PwrFactor : " + (isnan(pf)   ? String("NaN") : String(pf, 2)));
  Serial.println("[DHT]");
  Serial.println("  Temp      : " + (isnan(temp) ? String("NaN") : String(temp, 1) + " C"));
  Serial.println("  Humidity  : " + (isnan(hum)  ? String("NaN") : String(hum, 1)  + " %"));
  Serial.println("[Sensors] PZEM=" + String(pzemOK ? "OK" : "FAIL") +
                 "  DHT=" + String(dhtOK ? "OK" : "FAIL"));

  // ── RELAY ────────────────────────────────────────────────────
  if (pzemOK && p > MAX_POWER_LIMIT) {
    digitalWrite(RELAY_PIN, LOW);
    Serial.println("[RELAY] OVERLOAD — CUT OFF");
  } else {
    digitalWrite(RELAY_PIN, HIGH);
    Serial.println("[RELAY] Normal — ON");
  }

  // ── LED STATUS ───────────────────────────────────────────────
  if (!pzemOK && !dhtOK) {
    digitalWrite(RED_LED,  HIGH);
    digitalWrite(BLUE_LED, LOW);
    Serial.println("[LED] All sensors fail — Red ON");
  } else if (!pzemOK || !dhtOK) {
    for (int i = 0; i < 3; i++) {
      digitalWrite(RED_LED, HIGH); delay(150);
      digitalWrite(RED_LED, LOW);  delay(150);
    }
    Serial.println("[LED] Partial sensor fail — Red blink");
  } else {
    digitalWrite(RED_LED, LOW);
  }

  // ── GARBAGE FILTER ───────────────────────────────────────────
  if (!isValidReading()) {
    Serial.println("[FILTER] ⚠️ Garbage reading — upload skipped");
    lastUploadOK = false;
    updateOLED();
    Serial.println("=================================");
    return;
  }
  Serial.println("[FILTER] ✅ Reading passed validation");

  // ── FIREBASE UPLOAD ──────────────────────────────────────────
  digitalWrite(BLUE_LED, LOW);

  if (Firebase.ready() && signupOK && (pzemOK || dhtOK)) {
    time_t nowT = time(nullptr);

    FirebaseJson json;
    json.add("voltage",     pzemOK ? v    : 0.0f);
    json.add("current",     pzemOK ? amps : 0.0f);
    json.add("power",       pzemOK ? p    : 0.0f);
    json.add("energy",      pzemOK ? e    : 0.0f);
    json.add("frequency",   pzemOK ? freq : 0.0f);
    json.add("powerFactor", pzemOK ? pf   : 0.0f);
    json.add("temperature", dhtOK  ? temp : 0.0f);
    json.add("humidity",    dhtOK  ? hum  : 0.0f);
    json.add("pzemOK",      pzemOK);
    json.add("dhtOK",       dhtOK);
    json.add("timestamp",   (int)nowT);

    String path = DEVICE_PATH;

    Serial.print("[Firebase] Uploading /latest ... ");
    if (Firebase.RTDB.setJSON(&fbdo, (path + "/latest").c_str(), &json)) {
      lastUploadOK = true;

      struct tm ti;
      if (getLocalTime(&ti)) {
        char buf[6];
        strftime(buf, sizeof(buf), "%H:%M", &ti);
        lastUploadTime = String(buf);
      }

      digitalWrite(BLUE_LED, HIGH);
      Serial.println("OK at " + lastUploadTime);

      Serial.print("[Firebase] Pushing /history  ... ");
      if (Firebase.RTDB.pushJSON(&fbdoHistory, (path + "/history").c_str(), &json)) {
        Serial.println("OK — key: " + fbdoHistory.pushName());
      } else {
        Serial.println("FAILED: " + String(fbdoHistory.errorReason().c_str()));
      }

    } else {
      lastUploadOK = false;
      blinkBlueLED(5);
      Serial.println("FAILED: " + String(fbdo.errorReason().c_str()));
    }

  } else if (!pzemOK && !dhtOK) {
    Serial.println("[Firebase] Skipped — no sensor data");
    lastUploadOK = false;
  } else if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[WiFi] Offline — reconnecting...");
    WiFi.reconnect();
  }

  updateOLED();
  Serial.println("=================================");
}