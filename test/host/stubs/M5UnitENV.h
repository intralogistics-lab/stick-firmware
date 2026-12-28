#pragma once
#include <Wire.h>
#define QMP6988_SLAVE_ADDRESS_L 0x70
struct QMP6988 {
  float pressure = 0;
  bool begin(TwoWire*, uint8_t, int, int, uint32_t) { return false; }
  bool update() { return false; }
};
