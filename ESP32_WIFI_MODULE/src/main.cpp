#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <LittleFS.h>

WebServer server(80);
DNSServer dns;
String latest = "";   // latest message from the ATmega
String buf = "";      // collects characters until a message is complete

void setup() {
  Serial.begin(115200);
  Serial2.begin(9600, SERIAL_8N1, 26, 17);   // RX = IO26 (from ATmega), 9600 baud
  delay(500);

  if (!LittleFS.begin(true)) {
    Serial.println("LittleFS failed to start");
  }

  WiFi.softAP("Team49-ESP32", "esp32pass");  
  Serial.println("WiFi network 'Team49-ESP32' started!");
  Serial.print("Website address: http://");
  Serial.println(WiFi.softAPIP());           


  dns.start(53, "*", WiFi.softAPIP());

  server.on("/", [] {
    File f = LittleFS.open("/index.html", "r");
    if (!f) {
      server.send(404, "text/plain", "index.html not found - run Upload Filesystem Image");
      return;
    }
    server.streamFile(f, "text/html");
    f.close();
  });
  server.serveStatic("/style.css", LittleFS, "/style.css");
  server.serveStatic("/script.js", LittleFS, "/script.js");

  server.on("/value", [] {
    server.send(200, "text/plain", latest);
  });


  server.onNotFound([] {
    server.sendHeader("Location", "http://192.168.4.1/", true);
    server.send(302, "text/plain", "");
  });

  server.begin();
}

void loop() {
  dns.processNextRequest();
  server.handleClient();

  static unsigned long lastByte = 0;
  while (Serial2.available()) {
    char c = Serial2.read();
    lastByte = millis();
    if (c == '\n' || c == '\r') {                 // newline = end of message
      if (buf.length() > 0) {
        latest = buf;
        buf = "";
        Serial.println(latest);
      }
    } else if (c >= 32 && c <= 126) {             // normal text character
      buf += c;
    } else {                                      // raw byte: show its number, e.g. [200]
      buf += "[" + String((uint8_t)c) + "]";
    }
  }

  // No newline from the ATmega? A 50 ms pause also ends a message
  if (buf.length() > 0 && millis() - lastByte > 50) {
    latest = buf;
    buf = "";
    Serial.println(latest);
  }
}