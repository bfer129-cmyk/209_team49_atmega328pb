#include <Arduino.h>

const int LED_PIN = 2;   // optional external LED on GPIO2
int count = 0;

void setup() {
  Serial.begin(115200);          // USB serial to your Mac
  pinMode(LED_PIN, OUTPUT);
  delay(500);
  Serial.println("ESP32 is alive!");
}

void loop() {
  digitalWrite(LED_PIN, HIGH);
  delay(500);
  digitalWrite(LED_PIN, LOW);
  delay(500);

  count++;
  Serial.print("Tick ");
  Serial.println(count);
}