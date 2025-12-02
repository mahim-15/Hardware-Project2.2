/**********************************************************************************
 * ESP32 + HC-SR04 + Blynk + SH1106 OLED + Relay Motor Control
 *
 * Relay / Motor behavior:
 *  - Motor ON when water level < triggerPer (10%)
 *  - Motor OFF when water level >= 100%
 *  - Notifications sent immediately via Blynk
 **********************************************************************************/

#define BLYNK_TEMPLATE_ID "TMPL6wsD7jOZv"
#define BLYNK_TEMPLATE_NAME "ESP32 Waterlevel2"
#define BLYNK_AUTH_TOKEN "K3X2isn2oiq-cu2okC42AC7sBei612c_"

// === WiFi credentials ===
char ssid[] = "ki??";
char pass[] = "1234mahim";

// Tank calibration (cm)
int emptyTankDistance = 16;  // sensor reading when empty
int fullTankDistance  = 5;  // sensor reading when full
int triggerPer = 10;         // alarm when percent < triggerPer

// ---- includes ----
#include <Wire.h>
#include <WiFi.h>
#include <BlynkSimpleEsp32.h>
#include <U8g2lib.h>
#include <AceButton.h>
using namespace ace_button;

// ---- pins ----
#define TRIGPIN    27
#define ECHOPIN    26
#define wifiLed    2
#define ButtonPin1 12
#define BuzzerPin  13
#define GreenLed   14
#define RelayPin   15   // Motor Relay Pin

// Blynk virtual pins
#define VPIN_LEVEL V1
#define VPIN_DIST  V2

// --- Display
U8G2_SH1106_128X64_NONAME_F_HW_I2C display(U8G2_R0, U8X8_PIN_NONE);

// Variables
volatile float duration_us = 0;
float distance_cm = 0;
int waterLevelPer = 0;
bool toggleBuzzer = true;

ButtonConfig config1;
AceButton button1(&config1);

BlynkTimer timer;
bool blynkConnected = false;

// Notification flags
bool lowLevelNotified = false;
bool fullLevelNotified = false;

// Relay state memory
bool relayState = false; // false = OFF, true = ON

// Remote display
int remoteWaterLevel = -1;
String remoteDistanceStr = "";

// Forward declaration
void button1Handler(AceButton*, uint8_t, uint8_t);

// ===== Blynk handlers =====
BLYNK_WRITE(VPIN_LEVEL) {
  remoteWaterLevel = param.asInt();
}

BLYNK_WRITE(VPIN_DIST) {
  remoteDistanceStr = param.asStr();
}

// ===== Check Blynk status =====
void checkBlynkStatus() {
  blynkConnected = Blynk.connected();
  digitalWrite(wifiLed, blynkConnected ? HIGH : LOW);
}

// ===== Draw OLED =====
void drawOLED(int percentValue, float distValue, bool showRemote) {
  char buf[40];

  display.clearBuffer();

  display.setFont(u8g2_font_fub30_tf);
  snprintf(buf, sizeof(buf), "%d%%", percentValue);
  display.drawStr(6, 46, buf);

  display.setFont(u8g2_font_ncenB08_tr);
  snprintf(buf, sizeof(buf), "Dist: %.1f cm", distValue);
  display.drawStr(6, 58, buf);

  if (remoteWaterLevel >= 0 && showRemote) {
    char rbuf[24];
    snprintf(rbuf, sizeof(rbuf), "Blynk: %d%%", remoteWaterLevel);
    display.setFont(u8g2_font_6x10_tr);
    display.drawStr(80, 12, rbuf);
  }

  display.setFont(u8g2_font_6x10_tr);
  display.drawStr(2, 12, WiFi.status() == WL_CONNECTED ? "WiFi:OK" : "WiFi:--");
  display.drawStr(2, 24, blynkConnected ? "Blynk:OK" : "Blynk:--");

  // Show relay state on OLED
  display.drawStr(80, 24, relayState ? "Motor:ON" : "Motor:OFF");

  display.sendBuffer();
}

// ===== Measure distance =====
void measureDistanceTask() {
  // Trigger pulse
  digitalWrite(TRIGPIN, LOW);
  delayMicroseconds(3);
  digitalWrite(TRIGPIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIGPIN, LOW);

  unsigned long dur = pulseIn(ECHOPIN, HIGH, 40000); // timeout 40 ms
  if (dur == 0) {
    Serial.println("Echo timeout");
    return;
  }

  distance_cm = (dur * 0.0343f) / 2.0f;

  // Limit readings
  if (distance_cm < 2.0f) distance_cm = 2.0f;
  if (distance_cm > 400.0f) distance_cm = 400.0f;

  // Calculate water level %
  if (distance_cm >= fullTankDistance && distance_cm <= emptyTankDistance) {
    waterLevelPer = map((int)distance_cm, emptyTankDistance, fullTankDistance, 0, 100);
    waterLevelPer = constrain(waterLevelPer, 0, 100);
  } else if (distance_cm < fullTankDistance) {
    waterLevelPer = 100;
  } else {
    waterLevelPer = 0;
  }

  // Send to Blynk
  if (blynkConnected) {
    Blynk.virtualWrite(VPIN_LEVEL, waterLevelPer);
    Blynk.virtualWrite(VPIN_DIST, String(distance_cm, 1) + " cm");
  }

  // ===== MOTOR RELAY & NOTIFICATION LOGIC =====

  // LOW WATER (<10%)
  if (waterLevelPer < triggerPer) {

    digitalWrite(GreenLed, HIGH);
    if (toggleBuzzer) digitalWrite(BuzzerPin, HIGH);

    if (!relayState) {              // Motor ON
      digitalWrite(RelayPin, HIGH);
      relayState = true;
      Serial.println("MOTOR ON - Water Low");
    }

    if (!lowLevelNotified && blynkConnected) {
      Blynk.logEvent("low_water", "⚠️ Water Low (Below 10%) → Motor ON");
      lowLevelNotified = true;
      fullLevelNotified = false;
    }
  }

  // FULL TANK (100%)
  else if (waterLevelPer >= 100) {

    digitalWrite(GreenLed, HIGH);
    if (toggleBuzzer) digitalWrite(BuzzerPin, HIGH);

    if (relayState) {              // Motor OFF
      digitalWrite(RelayPin, LOW);
      relayState = false;
      Serial.println("MOTOR OFF - Tank Full");
    }

    if (!fullLevelNotified && blynkConnected) {
      Blynk.logEvent("tank_full", "🟢 Tank Full (100%) → Motor OFF");
      fullLevelNotified = true;
      lowLevelNotified = false;
    }
  }

  // NORMAL RANGE
  else {
    digitalWrite(GreenLed, LOW);
    digitalWrite(BuzzerPin, LOW);
    toggleBuzzer = true;

    lowLevelNotified = false;
    fullLevelNotified = false;
  }

  drawOLED(waterLevelPer, distance_cm, true);

  Serial.print("Distance: ");
  Serial.print(distance_cm, 2);
  Serial.print(" cm  Level: ");
  Serial.print(waterLevelPer);
  Serial.print("%  Motor: ");
  Serial.println(relayState ? "ON" : "OFF");
}

// ===== Setup =====
void setup() {
  Serial.begin(115200);
  delay(50);

  pinMode(TRIGPIN, OUTPUT);
  pinMode(ECHOPIN, INPUT);
  pinMode(wifiLed, OUTPUT);
  pinMode(GreenLed, OUTPUT);
  pinMode(BuzzerPin, OUTPUT);
  pinMode(ButtonPin1, INPUT_PULLUP);
  pinMode(RelayPin, OUTPUT);

  digitalWrite(wifiLed, LOW);
  digitalWrite(GreenLed, LOW);
  digitalWrite(BuzzerPin, LOW);
  digitalWrite(RelayPin, LOW);
  relayState = false;

  display.begin();
  display.clearBuffer();
  display.setFont(u8g2_font_ncenB14_tr);
  display.drawStr(8, 30, "Starting...");
  display.sendBuffer();

  config1.setEventHandler(button1Handler);
  button1.init(ButtonPin1);

  WiFi.begin(ssid, pass);
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);

  // Faster measurement for instant notifications
  timer.setInterval(150L, measureDistanceTask);
  timer.setInterval(2000L, checkBlynkStatus);

  measureDistanceTask();
}

// ===== Loop =====
void loop() {
  Blynk.run();
  timer.run();
  button1.check();
}

// ===== Button handler =====
void button1Handler(AceButton* , uint8_t eventType, uint8_t ) {
  if (eventType == AceButton::kEventReleased) {
    digitalWrite(BuzzerPin, LOW);
    toggleBuzzer = false;
  }
}
