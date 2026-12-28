#pragma once
#include <Arduino.h>

enum : uint16_t { TFT_BLACK = 0, TFT_WHITE = 0xFFFF, TFT_RED = 0xF800, TFT_GREEN = 0x07E0, TFT_YELLOW = 0xFFE0, TFT_CYAN = 0x07FF,
                  TFT_ORANGE = 0xFDA0, TFT_MAGENTA = 0xF81F, TFT_DARKGREY = 0x7BEF, TFT_LIGHTGREY = 0xD69A };
namespace fonts { extern int efontKR_16, Font0; }

struct M5Canvas {
  template <class... A> M5Canvas(A...) {}
  template <class... A> void fillScreen(A...) {}
  template <class... A> void fillRect(A...) {}
  template <class... A> void drawRect(A...) {}
  template <class... A> void fillRoundRect(A...) {}
  template <class... A> void drawRoundRect(A...) {}
  template <class... A> void fillTriangle(A...) {}
  template <class... A> void drawLine(A...) {}
  template <class... A> void drawPixel(A...) {}
  template <class... A> void drawCircle(A...) {}
  template <class... A> void fillCircle(A...) {}
  template <class... A> void fillArc(A...) {}
  template <class... A> void setTextSize(A...) {}
  template <class... A> void setTextColor(A...) {}
  template <class... A> void setCursor(A...) {}
  template <class... A> void setFont(A...) {}
  template <class... A> void print(A...) {}
  template <class... A> void printf(A...) {}
  template <class... A> void pushSprite(A...) {}
  uint16_t color565(int, int, int) { return 0; }
};

namespace m5 {
struct Power_Class {
  enum is_charging_t { is_discharging, is_charging, charge_unknown };
  bool charging = false;
  int level = 87;
  is_charging_t isCharging() { return charging ? is_charging : is_discharging; }
  int getVBUSVoltage() { return charging ? 5000 : 0; }
  int getBatteryLevel() { return level; }
  void setExtOutput(bool) {}
};
struct Imu_Class {
  float ax = 0, ay = 0, az = 1;
  bool isEnabled() { return true; }
  bool getAccel(float* x, float* y, float* z) { *x = ax; *y = ay; *z = az; return true; }
};
struct Speaker_Class { void tone(int, int) {} void setVolume(int) {} };
struct M5Stub {
  Power_Class Power;
  Imu_Class Imu;
  Speaker_Class Speaker;
};
}
extern m5::M5Stub M5;
