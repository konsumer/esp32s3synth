// The screen board's I2C bus (2.8" or 4"): each address that answers, and what it likely is.
#include <Arduino.h>
#include <Wire.h>

static const char* name(uint8_t a) {
  switch (a) {
    case 0x10:
      return "ES8388 (this host board's codec)";
    case 0x18:
      return "ES8311 (the screen board's codec)";
    case 0x38:
      return "FT6336 (the screen board's touch panel)";
    default:
      return "?";
  }
}

static void scan(const char* label, int sda, int scl) {
  Wire.begin(sda, scl, 100000);
  Serial.printf("%s (SDA IO%d, SCL IO%d):", label, sda, scl);
  int n = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      Serial.printf("\n  0x%02X %s", a, name(a));
      n++;
    }
  }
  Serial.printf(n ? "\n" : " nothing\n");
  Wire.end();
}

void setup() {
  Serial.begin(115200);
  delay(1500);
}

void loop() {
  scan("I2C bus", 16, 15);
  Serial.println();
  delay(3000);
}
