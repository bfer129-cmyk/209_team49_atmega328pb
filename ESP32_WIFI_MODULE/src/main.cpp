#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <LittleFS.h>

WebServer server(80);
DNSServer dns;
int count = 0;

void setup() {
  Serial.begin(115200);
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
    server.send(200, "text/plain", String(count));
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

  static unsigned long last = 0;
  if (millis() - last >= 1000) {
    last = millis();
    count++;
  }
}