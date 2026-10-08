#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include "secrets.h"

WebServer server(80);
int count = 0;

void setup(){
  Serial.begin(115200);
  delay(500);
}

if(!LittleFS.begin(true)){
  Serial.println("LittleFS failed to start")
}