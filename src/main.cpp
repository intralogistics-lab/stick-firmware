// 실습 기기 펌웨어. 설정 포털에서 고른 모드(센서 / 로봇) 하나로 돈다.
//  버튼 A(앞면)        : 로봇 모드에서 다음 허가된 노드로 이동
//  버튼 B(옆면) 1초 이상: 로봇 모드에서 하던 액션을 끝냄 (5초가 되기 전에 뗀다)
//  버튼 B 5초          : 설정 포털
#include <M5Unified.h>
#include "settings.h"
#include "link.h"
#include "portal.h"
#include "ui.h"
#include "modes.h"

static const uint32_t LONG_MS = 1000, PORTAL_MS = 5000;
static uint32_t bDownAt = 0;

static void splash() {
  auto& d = M5.Display;
  d.fillScreen(TFT_BLACK);
  d.setTextSize(2);
  d.setTextColor(TFT_CYAN, TFT_BLACK);
  d.setCursor(8, 30);
  d.print(cfg.deviceId);
  d.setTextSize(1);
  d.setTextColor(TFT_WHITE, TFT_BLACK);
  d.setCursor(8, 62);
  d.printf("mode   %s", cfg.mode == MODE_ROBOT ? "ROBOT" : "SENSOR");
  d.setCursor(8, 76);
  d.printf("broker %s:%u (%s)", cfg.current().host.c_str(), cfg.current().port, cfg.active == 0 ? "PC" : "LIVE");
  d.setCursor(8, 90);
  d.printf("user   %s", cfg.team().c_str());
  d.setTextColor(TFT_DARKGREY, TFT_BLACK);
  d.setCursor(8, 118);
  d.print("hold B 5s = setup");
  delay(1500);
}

void setup() {
  auto m5cfg = M5.config();
  M5.begin(m5cfg);
  Serial.begin(115200);
  M5.Display.setRotation(1);
  M5.Speaker.setVolume(96);
  settingsLoad();
  M5.update();
  if (!cfg.ready() || M5.BtnB.isPressed()) portalRun();    // 설정이 없거나 B 를 누른 채 켰으면 포털부터
  canvas.setColorDepth(16);
  canvas.createSprite(240, 135);
  splash();
  Serial.printf("id=%s mode=%s broker=%s:%u user=%s\n", cfg.deviceId.c_str(), cfg.mode == MODE_ROBOT ? "ROBOT" : "SENSOR",
                cfg.current().host.c_str(), cfg.current().port, cfg.team().c_str());
  if (cfg.mode == MODE_ROBOT) robotBegin(); else sensorBegin();
  M5.Speaker.tone(2000, 120);
}

void loop() {
  M5.update();
  linkLoop();

  // B 버튼은 뗄 때 판정한다: 1초 이상 5초 미만 = 길게, 5초를 채우면 설정 포털
  float hold = -1;
  if (M5.BtnB.wasPressed()) bDownAt = millis();
  if (bDownAt && M5.BtnB.isPressed()) {
    uint32_t held = millis() - bDownAt;
    if (held >= PORTAL_MS) {
      if (cfg.mode == MODE_ROBOT) robotGoodbye(); else sensorGoodbye();
      canvas.deleteSprite();
      portalRun();
    }
    if (held >= LONG_MS) hold = held / (float)PORTAL_MS;
  }
  if (bDownAt && M5.BtnB.wasReleased()) {
    uint32_t held = millis() - bDownAt;
    bDownAt = 0;
    if (held >= LONG_MS && held < PORTAL_MS && cfg.mode == MODE_ROBOT) robotButtonBLong();
  }

  if (cfg.mode == MODE_ROBOT) {
    if (M5.BtnA.wasPressed()) robotButtonA();
    robotLoop();
    robotDraw();
  } else {
    sensorLoop();
    sensorDraw();
  }
  if (hold >= 0) uiHoldBar(hold, cfg.mode == MODE_ROBOT ? "release: finish action / 5s: setup" : "keep holding 5s: setup");
  canvas.pushSprite(0, 0);
  delay(30);
}
