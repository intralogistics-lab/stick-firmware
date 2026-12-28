// 센서 모드: 2초마다 telemetry, 명령(command)을 받으면 실행하고 ack.
#include "modes.h"
#include "settings.h"
#include "link.h"
#include "ui.h"
#include <ArduinoJson.h>
#include <Wire.h>
#include <M5UnitENV.h>

static const uint32_t SAMPLE_MS = 500, TELEMETRY_MS = 2000;
static const float TEMP_LINE = 28.0f, HUMI_LINE = 70.0f;     // 화면의 점선. 과제의 기본 임계값과 같다

static String base;
static uint32_t seq = 0;
static float temp = NAN, humi = NAN, pressure = NAN;
static bool haveSht = false, haveQmp = false;
static QMP6988 qmp;
static bool shtLogged = true;
static int sdaPin = 9, sclPin = 10;                         // Grove 단자
static float histT[60], histH[60];
static int histN = 0;
static uint32_t lastSample = 0, lastTelemetry = 0, lastProbe = 0;
static int failCount = 0;

static uint16_t bandColor = 0;                              // 0 = 꺼짐
static String shownText;

// 처리한 명령. 같은 commandId 가 다시 오면 실행하지 않고 그때의 결과만 다시 알린다.
struct Done { char id[48]; bool ok; };
static Done done[50];
static int doneCount = 0, doneNext = 0;

/* ---------- 센서 ---------- */

static bool probe(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

static void busBegin() {
  for (int attempt = 0; attempt < 2; attempt++) {
    Wire.end();
    delay(10);
    Wire.begin(sdaPin, sclPin, 100000U);
    haveSht = probe(0x44);
    haveQmp = probe(0x70);
    if (haveSht || haveQmp) break;
    int t = sdaPin; sdaPin = sclPin; sclPin = t;            // 케이블 선 순서가 반대인 경우
  }
  if (haveQmp) haveQmp = qmp.begin(&Wire, QMP6988_SLAVE_ADDRESS_L, sdaPin, sclPin, 100000U);
  if (haveSht != shtLogged) {
    shtLogged = haveSht;
    Serial.printf("[env] SHT30 %s, QMP6988 %s\n", haveSht ? "ok" : "none", haveQmp ? "ok" : "none");
  }
}

// SHT30 한 번 측정
static bool readSht30(float& t, float& h) {
  Wire.beginTransmission(0x44);
  Wire.write(0x24);
  Wire.write(0x00);
  if (Wire.endTransmission() != 0) return false;
  delay(20);
  if (Wire.requestFrom((uint8_t)0x44, (uint8_t)6) != 6) return false;
  uint8_t b[6];
  for (int i = 0; i < 6; i++) b[i] = Wire.read();
  t = -45.0f + 175.0f * (((b[0] << 8) | b[1]) / 65535.0f);
  h = 100.0f * (((b[3] << 8) | b[4]) / 65535.0f);
  return true;
}

static void sample() {
  float t, h;
  if (haveSht) {
    if (readSht30(t, h)) {
      failCount = 0;
      temp = t;
      humi = h;
      if (haveQmp && qmp.update()) pressure = qmp.pressure / 100.0f;
    } else if (++failCount >= 4) {                          // 2초 동안 답이 없으면 빠진 것으로 본다
      haveSht = haveQmp = false;
      pressure = NAN;
      M5.Speaker.tone(400, 200);
    } else {
      return;                                               // 이번 측정만 실패: 앞의 값을 그대로 둔다
    }
  }
  if (!haveSht) {
    if (millis() - lastProbe >= 2000) {                     // 켠 뒤에 꽂아도 알아채도록 2초마다 다시 찾는다
      lastProbe = millis();
      busBegin();
      if (haveSht) {
        failCount = 0;
        histN = 0;
        M5.Speaker.tone(2600, 120);
        return;
      }
    }
    temp = humi = pressure = NAN;                           // 센서가 없는 동안은 아무 값도 보내지 않는다
    return;
  }
  if (histN < 60) {
    histT[histN] = temp;
    histH[histN] = humi;
    histN++;
  } else {
    memmove(histT, histT + 1, 59 * sizeof(float));
    memmove(histH, histH + 1, 59 * sizeof(float));
    histT[59] = temp;
    histH[59] = humi;
  }
}

/* ---------- 보내는 메시지 ---------- */

static String connectionBody(const char* state) {
  JsonDocument d;
  d["serial"] = cfg.deviceId;
  d["connectionState"] = state;
  d["ts"] = isoNow();
  String out;
  serializeJson(d, out);
  return out;
}

static String willBody() { return connectionBody("CONNECTION_BROKEN"); }

static void publishTelemetry() {
  if (isnan(temp) || isnan(humi)) return;
  seq++;
  JsonDocument d;
  d["serial"] = cfg.deviceId;
  d["seq"] = seq;
  d["ts"] = isoNow();
  d["temp"] = serialized(String(temp, 1));
  d["humi"] = serialized(String(constrain(humi, 0.0f, 100.0f), 1));
  if (!isnan(pressure)) d["pressure"] = serialized(String(pressure, 1));
  d["battery"] = constrain((int)M5.Power.getBatteryLevel(), 0, 100);
  d["uptime"] = (uint32_t)(millis() / 1000);
  String out;
  serializeJson(d, out);
  linkPublish(base + "/telemetry", out, false, 0);
}

/* ---------- 받는 메시지 ---------- */

static bool execute(JsonDocument& cmd) {
  const char* name = cmd["cmd"] | "";
  JsonVariant args = cmd["args"];
  if (!strcmp(name, "beep")) {
    M5.Speaker.tone(2600, 120);
    return true;
  }
  if (!strcmp(name, "text") && args["text"].is<const char*>()) {
    shownText = args["text"].as<String>();
    M5.Speaker.tone(2000, 40);
    return true;
  }
  if (!strcmp(name, "band") && args["color"].is<const char*>()) {
    String c = args["color"].as<String>();
    if (c == "RED") bandColor = TFT_RED;
    else if (c == "GREEN") bandColor = TFT_GREEN;
    else if (c == "YELLOW") bandColor = TFT_YELLOW;
    else if (c == "OFF") bandColor = 0;
    else return false;
    return true;
  }
  return false;
}

static void onMessage(const String& topic, const String& payload) {
  if (topic != base + "/command") return;
  JsonDocument cmd;
  if (deserializeJson(cmd, payload)) {
    Serial.println("[command] not JSON");
    return;
  }
  String id = cmd["commandId"] | "";
  if (id.isEmpty() || id.length() >= sizeof(done[0].id)) {
    Serial.println("[command] ignored: bad commandId");
    return;
  }
  int found = -1;
  for (int i = 0; i < doneCount; i++) {
    if (id == done[i].id) found = i;
  }
  bool ok;
  if (found >= 0) {
    ok = done[found].ok;                                    // 다시 실행하지 않는다
    Serial.printf("[command] %s again -> ack only\n", id.c_str());
  } else {
    ok = execute(cmd);
    strlcpy(done[doneNext].id, id.c_str(), sizeof(done[0].id));
    done[doneNext].ok = ok;
    doneNext = (doneNext + 1) % 50;
    if (doneCount < 50) doneCount++;
    Serial.printf("[command] %s -> %s\n", id.c_str(), ok ? "DONE" : "FAILED");
  }
  JsonDocument ack;
  ack["commandId"] = id;
  ack["status"] = ok ? "DONE" : "FAILED";
  ack["seq"] = seq;
  String out;
  serializeJson(ack, out);
  linkPublish(base + "/ack", out, false, 1);
}

static void onConnected() {
  linkPublish(base + "/connection", connectionBody("ONLINE"), true, 1);
  linkSubscribe(base + "/command", 1);
  M5.Speaker.tone(2500, 80);
}

/* ---------- main 이 부르는 것 ---------- */

void sensorBegin() {
  base = "lab/" + cfg.team() + "/device/" + cfg.deviceId;
  M5.Power.setExtOutput(true);                              // Grove 단자의 5V 를 켠다
  delay(300);
  busBegin();
  linkBegin(base + "/connection", willBody, onConnected, onMessage);
}

void sensorGoodbye() { linkGoodbye(base + "/connection", connectionBody("OFFLINE")); }

void sensorLoop() {
  uint32_t now = millis();
  if (now - lastSample >= SAMPLE_MS) {
    lastSample = now;
    sample();
  }
  if (linkMqtt() && now - lastTelemetry >= TELEMETRY_MS) {
    lastTelemetry = now;
    publishTelemetry();
  }
}

void sensorDraw() {
  canvas.fillScreen(TFT_BLACK);
  uiTopBar(haveSht ? "SENSOR" : "NO SENSOR", bandColor ? bandColor : haveSht ? 0x2D7F : TFT_ORANGE);
  if (bandColor) canvas.fillRect(0, 30, 240, 4, bandColor);  // 색 띠 (band 명령)
  if (!haveSht) {                                            // 센서가 없으면 꽂으라는 안내만 보여 준다
    canvas.setTextSize(3);
    canvas.setTextColor(TFT_ORANGE, TFT_BLACK);
    canvas.setCursor(38, 44);
    canvas.print("NO SENSOR");
    canvas.setTextSize(1);
    canvas.setFont(&fonts::efontKR_16);
    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    canvas.setCursor(20, 78);
    canvas.print("센서 케이블을 꽂아 주세요");
    canvas.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    canvas.setCursor(20, 98);
    canvas.print("꽂을 때까지 값을 보내지 않음");
    canvas.setFont(&fonts::Font0);
    canvas.setTextColor(TFT_DARKGREY, TFT_BLACK);
    canvas.setCursor(4, 126);
    canvas.print("B 5s: setup");
    return;
  }

  // 왼쪽: 지금 값
  canvas.setTextSize(3);
  canvas.setTextColor(temp > TEMP_LINE ? TFT_RED : TFT_YELLOW, TFT_BLACK);
  canvas.setCursor(4, 40);
  if (isnan(temp)) canvas.print("--.-"); else canvas.printf("%4.1f", temp);
  canvas.setTextSize(1);
  canvas.setCursor(78, 54);
  canvas.print("C");
  canvas.setTextSize(3);
  canvas.setTextColor(humi > HUMI_LINE ? TFT_RED : TFT_CYAN, TFT_BLACK);
  canvas.setCursor(4, 68);
  if (isnan(humi)) canvas.print("--.-"); else canvas.printf("%4.1f", humi);
  canvas.setTextSize(1);
  canvas.setCursor(78, 82);
  canvas.print("%");
  canvas.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  canvas.setCursor(4, 96);
  if (!isnan(pressure)) {
    canvas.printf("%.1f hPa", pressure);
  }

  // 오른쪽: 최근 30초 추이 (온도 18~32, 습도 30~80)
  const int X0 = 100, Y0 = 38, W = 134, H = 62;
  auto ty = [&](float v) { return Y0 + H - (int)constrain((v - 18.0f) / 14.0f * H, 0.0f, (float)H); };
  auto hy = [&](float v) { return Y0 + H - (int)constrain((v - 30.0f) / 50.0f * H, 0.0f, (float)H); };
  auto px = [&](int i) { return X0 + i * (W - 1) / 59; };
  canvas.fillRect(X0, Y0, W, H, 0x0841);
  int tLine = ty(TEMP_LINE), hLine = hy(HUMI_LINE);
  for (int x = X0; x < X0 + W; x += 4) {
    canvas.drawPixel(x, tLine, TFT_RED);
    canvas.drawPixel(x + 2, hLine, 0x7BEF);
  }
  for (int i = 1; i < histN; i++) canvas.drawLine(px(i - 1), hy(histH[i - 1]), px(i), hy(histH[i]), 0x05FF);
  for (int i = 1; i < histN; i++) {
    uint16_t c = histT[i] > TEMP_LINE ? TFT_RED : TFT_YELLOW;
    canvas.drawLine(px(i - 1), ty(histT[i - 1]), px(i), ty(histT[i]), c);
    canvas.drawLine(px(i - 1), ty(histT[i - 1]) + 1, px(i), ty(histT[i]) + 1, c);
  }
  canvas.drawRect(X0 - 1, Y0 - 1, W + 2, H + 2, 0x4208);

  // 아래: 글자(text 명령) 또는 보낸 번호
  canvas.setCursor(4, 110);
  if (shownText.length()) {
    canvas.setFont(&fonts::efontKR_16);
    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    canvas.setCursor(4, 108);
    canvas.print(shownText.substring(0, 40));
    canvas.setFont(&fonts::Font0);
  } else {
    canvas.setTextColor(TFT_DARKGREY, TFT_BLACK);
    canvas.printf("seq %lu   every 2s", (unsigned long)seq);
  }
  canvas.setTextColor(TFT_DARKGREY, TFT_BLACK);
  canvas.setCursor(4, 126);
  canvas.print("B 5s: setup");
}
