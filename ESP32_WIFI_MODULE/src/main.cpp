#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include "secrets.h"

WebServer server(80);
int count = 0;

void setup(){
  Serial.begin(115200);
  delay(500);


if(!LittleFS.begin(true)){
  Serial.println("LittleFS failed to start");
}

  Serial.print("Connecting to WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nConnected!");
  Serial.print("Open this in your browser: http://");
  Serial.println(WiFi.localIP());


    server.on("/", [] {
    File f = LittleFS.open("/index.html", "r");
    server.streamFile(f, "text/html");
    f.close();
  });
  server.serveStatic("/style.css", LittleFS, "/style.css");
  server.serveStatic("/script.js", LittleFS, "/script.js");

  server.on("/value", [] {
    server.send(200, "text/plain", String(count));
  });

  server.begin();
}

void loop() {
  server.handleClient();

  static unsigned long last = 0;
  if (millis() - last >= 1000) {
    last = millis();
    count++;
  }
}
