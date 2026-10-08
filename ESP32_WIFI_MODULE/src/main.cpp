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


}