#include <Arduino.h>

void setup() {
  pinMode(2, OUTPUT); // Built-in LED on GPIO 2
}

void loop() {
  digitalWrite(2, HIGH);  // turn LED on
  delay(500);
  digitalWrite(2, LOW);   // turn LED off
  delay(500);
}
