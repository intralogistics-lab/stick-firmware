#pragma once
#include <Arduino.h>
// 흉내 낸 I2C. present 가 true 면 0x44 자리에 SHT30 이 있는 것처럼 답한다 (23.4도, 48.2%).
struct TwoWire {
  bool present = false;
  uint8_t addr = 0;
  int at = 0;
  void begin(int, int, uint32_t) {}
  void end() {}
  void beginTransmission(uint8_t a) { addr = a; }
  int endTransmission() { return present && addr == 0x44 ? 0 : 2; }
  void write(uint8_t) {}
  int requestFrom(uint8_t a, uint8_t n) { at = 0; return present && a == 0x44 ? n : 0; }
  int read() {
    static const uint8_t data[6] = {0x64, 0x0F, 0, 0x7B, 0x64, 0};   // (23.4 + 45) / 175 * 65535, 48.2 / 100 * 65535
    return data[at++ % 6];
  }
};
extern TwoWire Wire;
