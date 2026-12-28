#include "ui.h"
#include "settings.h"
#include "link.h"

M5Canvas canvas(&M5.Display);

void uiTopBar(const char* label, uint16_t color) {
  canvas.fillRect(0, 0, 240, 16, color);
  canvas.setTextColor(TFT_BLACK, color);
  canvas.setTextSize(1);
  canvas.setCursor(4, 4);
  canvas.printf("%-9s %s", label, cfg.deviceId.c_str());
  int bat = M5.Power.getBatteryLevel();
  canvas.drawRect(206, 3, 28, 10, TFT_BLACK);
  canvas.fillRect(234, 5, 2, 6, TFT_BLACK);
  canvas.fillRect(208, 5, (24 * constrain(bat, 0, 100)) / 100, 6, bat < 20 ? TFT_RED : TFT_BLACK);

  bool wifi = linkWifi(), mq = linkMqtt();
  canvas.setCursor(4, 20);
  canvas.setTextColor(wifi ? TFT_GREEN : TFT_RED, TFT_BLACK);
  canvas.print(wifi ? "WiFi " : "WiFi? ");
  canvas.setTextColor(mq ? TFT_GREEN : TFT_RED, TFT_BLACK);
  canvas.print(mq ? "MQTT " : "MQTT? ");
  canvas.setTextColor(TFT_DARKGREY, TFT_BLACK);
  if (mq) canvas.printf("%s %s", cfg.active == 0 ? "PC" : "LIVE", cfg.team().c_str());
  else if (wifi) {
    canvas.setTextColor(TFT_ORANGE, TFT_BLACK);
    canvas.printf("%s %s", linkProblem(), cfg.current().host.c_str());
  }
}

void uiHoldBar(float progress, const char* caption) {
  canvas.fillRect(20, 52, 200, 34, TFT_BLACK);
  canvas.drawRect(20, 52, 200, 34, TFT_WHITE);
  canvas.setTextSize(1);
  canvas.setTextColor(TFT_WHITE, TFT_BLACK);
  canvas.setCursor(28, 58);
  canvas.print(caption);
  canvas.drawRect(28, 70, 184, 10, TFT_DARKGREY);
  canvas.fillRect(30, 72, (int)(180 * constrain(progress, 0.0f, 1.0f)), 6, progress >= 1.0f ? TFT_GREEN : TFT_YELLOW);
}
