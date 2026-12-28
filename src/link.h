// Wi-Fi, 시각 맞추기, MQTT 브로커 연결.
#pragma once
#include <Arduino.h>

typedef void (*LinkConnected)();                                  // 브로커에 붙을 때마다 (다시 붙었을 때 포함)
typedef void (*LinkMessage)(const String& topic, const String& payload);

// willTopic 에는 비정상으로 끊겼을 때 브로커가 대신 보낼 메시지(유언)가 걸린다.
void linkBegin(const String& willTopic, String (*willPayload)(), LinkConnected onConnected, LinkMessage onMessage);
void linkLoop();
void linkGoodbye(const String& topic, const String& payload);     // OFFLINE 을 남기고 곱게 끊는다

bool linkWifi();
bool linkMqtt();
const char* linkProblem();                                        // 화면에 보여 줄 한 단어. 문제없으면 ""

bool linkPublish(const String& topic, const String& payload, bool retain = false, int qos = 0);
void linkSubscribe(const String& topic, int qos = 1);

String isoNow();                                                  // 2027-03-31T10:21:05.120+09:00
