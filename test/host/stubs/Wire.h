#pragma once
#include <Arduino.h>
struct TwoWire {
  void begin(int, int, uint32_t) {}
  void end() {}
  void beginTransmission(uint8_t) {}
  int endTransmission() { return 2; }      // 센서 없음
  void write(uint8_t) {}
  int requestFrom(uint8_t, uint8_t) { return 0; }
  int read() { return 0; }
};
extern TwoWire Wire;
