// 설정 포털에서 받아 기기에 저장해 두는 값. 펌웨어를 다시 설치해도 남는다.
#pragma once
#include <Arduino.h>

enum Mode : uint8_t { MODE_SENSOR = 0, MODE_ROBOT = 1 };

struct Broker {
  String host;
  uint16_t port = 1883;
  String user = "t01";
  String pass = "t01-pass";
};

struct Settings {
  String ssid, wifiPass;
  Broker broker[2];          // 0 = 내 PC, 1 = 라이브 세션
  uint8_t active = 0;        // 지금 쓰는 브로커
  String deviceId;           // 기기 ID (토픽과 메시지에 들어간다)
  Mode mode = MODE_SENSOR;
  String startNode = "N-0001";

  const Broker& current() const { return broker[active]; }
  const String& team() const { return broker[active].user; }      // 토픽의 팀 자리 = 브로커 계정 이름
  bool ready() const { return ssid.length() > 0 && broker[active].host.length() > 0 && deviceId.length() >= 2; }
};

extern Settings cfg;

void settingsLoad();
void settingsSave();
String settingsDefaultId();                // MAC 뒤 여섯 자리로 만든 기본 기기 ID
bool settingsValidId(const String& id);    // 영문·숫자·-·_ 2~32자
String settingsLastNode();                 // 로봇이 마지막으로 있던 노드
void settingsSaveLastNode(const String& nodeId);
