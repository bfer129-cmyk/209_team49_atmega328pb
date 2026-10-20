#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <LittleFS.h>

WebServer server(80);
DNSServer dns;

String latest = "waiting...";   // latest raw message from the ATmega
String buf = "";                // collects characters until a message is complete
unsigned long lastDataMs = 0;   // when the last message arrived

// Values from the ATmega
String rV = "--", pV = "--", rC = "--", pC = "--", rP = "--", fq = "--", th = "--";

// ---------- History: saved on the ESP32, so it records even when nobody is watching ----------
const int HIST_SIZE = 720;                  // 720 samples...
const unsigned long HIST_EVERY_MS = 5000;   // ...one every 5 s = the last 60 minutes
float histP[HIST_SIZE], histV[HIST_SIZE], histI[HIST_SIZE], histK[HIST_SIZE];   // power, Vrms, Irms, Ipk
int histCount = 0;                          // how many samples are stored
int histHead = 0;                           // where the next sample goes
unsigned long lastHistMs = 0;

// Splits "rV: 11.33V" into name "rV" and value "11.33V", and stores it
void handleMessage(String msg) {
  latest = msg;
  lastDataMs = millis();
  Serial.println(msg);
  msg.trim();
  int colon = msg.indexOf(':');
  if (colon < 0) return;               // no ":"? ignore it
  String key = msg.substring(0, colon);
  String value = msg.substring(colon + 1);
  value.trim();

  if (key == "rV") rV = value;
  else if (key == "pV") pV = value;
  else if (key == "rC") rC = value;
  else if (key == "pC") pC = value;
  else if (key == "rP") rP = value;
  else if (key == "fq") fq = value;
  else if (key == "th") th = value;
}

// Save one sample into the history (NAN = no data at that moment)
void saveHistory() {
  bool fresh = (lastDataMs > 0) && (millis() - lastDataMs < HIST_EVERY_MS);
  histP[histHead] = fresh ? rP.toFloat() : NAN;
  histV[histHead] = fresh ? rV.toFloat() : NAN;
  histI[histHead] = fresh ? rC.toFloat() : NAN;
  histK[histHead] = fresh ? pC.toFloat() : NAN;
  histHead = (histHead + 1) % HIST_SIZE;
  if (histCount < HIST_SIZE) histCount++;
}

// One history list as JSON, oldest first, e.g. [2.30,2.31,null,...]
void addList(String& out, float* data) {
  out += "[";
  for (int k = 0; k < histCount; k++) {
    int idx = (histHead - histCount + k + HIST_SIZE) % HIST_SIZE;
    if (k) out += ",";
    if (isnan(data[idx])) out += "null";
    else out += String(data[idx], 2);
  }
  out += "]";
}

void setup() {
  Serial.begin(115200);
  Serial2.begin(9600, SERIAL_8N1, 26, 17);   // RX = IO26 (from ATmega), 9600 baud
  delay(500);

  if (!LittleFS.begin(true)) {
    Serial.println("LittleFS failed to start");
  }

  // ESP32 makes its own WiFi network
  WiFi.softAP("Team49-ESP32", "esp32pass");
  Serial.print("WiFi 'Team49-ESP32' started -> http://");
  Serial.println(WiFi.softAPIP());
  dns.start(53, "*", WiFi.softAPIP());

  // Website files
  server.on("/", [] {
    File f = LittleFS.open("/index.html", "r");
    if (!f) {
      server.send(404, "text/plain", "index.html not found - run Upload Filesystem Image");
      return;
    }
    server.streamFile(f, "text/html");
    f.close();
  });
  // The other pages and files (each one needs a line here)
  server.serveStatic("/index.html",    LittleFS, "/index.html");
  server.serveStatic("/advanced.html", LittleFS, "/advanced.html");
  server.serveStatic("/history.html",  LittleFS, "/history.html");
  server.serveStatic("/energy.html",   LittleFS, "/energy.html");
  server.serveStatic("/home.css",      LittleFS, "/home.css");
  server.serveStatic("/home.js",       LittleFS, "/home.js");
  server.serveStatic("/style.css",     LittleFS, "/style.css");
  server.serveStatic("/script.js",     LittleFS, "/script.js");

  // Latest raw message
  server.on("/value", [] {
    server.send(200, "text/plain", latest);
  });

  // All live values at once
  server.on("/data", [] {
    String json = "{\"rV\":\"" + rV + "\",\"pV\":\"" + pV +
                  "\",\"rC\":\"" + rC + "\",\"pC\":\"" + pC +
                  "\",\"rP\":\"" + rP + "\",\"fq\":\"" + fq +
                  "\",\"th\":\"" + th + "\"}";
    server.send(200, "application/json", json);
  });

  // The saved history
  server.on("/history", [] {
    String json;
    json.reserve(histCount * 28 + 100);
    json = "{\"every\":" + String(HIST_EVERY_MS / 1000) + ",\"p\":";
    addList(json, histP);
    json += ",\"v\":";
    addList(json, histV);
    json += ",\"i\":";
    addList(json, histI);
    json += ",\"k\":";
    addList(json, histK);
    json += "}";
    server.send(200, "application/json", json);
  });

  // Any other address goes to the main page (makes the pop-up work)
  server.onNotFound([] {
    server.sendHeader("Location", "/", true);
    server.send(302, "text/plain", "");
  });

  server.begin();
}

void loop() {
  dns.processNextRequest();
  server.handleClient();

  // Read data from the ATmega
  static unsigned long lastByte = 0;
  while (Serial2.available()) {
    char c = Serial2.read();
    lastByte = millis();
    if (c == '\n' || c == '\r') {                 // newline = end of message
      if (buf.length() > 0) {
        handleMessage(buf);
        buf = "";
      }
    } else if (c >= 32 && c <= 126) {             // normal text character
      buf += c;
    } else {                                      // raw byte: show its number
      buf += "[" + String((uint8_t)c) + "]";
    }
  }

  // No newline? A 50 ms pause also ends a message
  if (buf.length() > 0 && millis() - lastByte > 50) {
    handleMessage(buf);
    buf = "";
  }

  // Save a history sample every 5 seconds
  if (millis() - lastHistMs >= HIST_EVERY_MS) {
    lastHistMs = millis();
    saveHistory();
  }
}
