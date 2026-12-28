#include "link.h"
#include "settings.h"
#include <WiFi.h>
#include <MQTT.h>
#include <sys/time.h>
#include <time.h>
#include <vector>

static WiFiClient net;
static MQTTClient mqtt(16384);               // 긴 order(노드 수십 개)를 받고 긴 state 를 보낼 수 있는 크기
static String willTopic;
static String (*willPayload)() = nullptr;
static LinkConnected onConnected = nullptr;
static LinkMessage onMessage = nullptr;
static uint32_t lastTry = 0;
static const char* problem = "";

// 받은 메시지는 여기 모아 두었다가 mqtt.loop() 밖에서 처리한다.
// 수신 콜백 안에서 바로 발행하면 응답을 기다리다 멈출 수 있다.
struct Incoming { String topic, payload; };
static std::vector<Incoming> inbox;

static void received(String& topic, String& payload) {
  if (inbox.size() < 8) inbox.push_back({topic, payload});
}

void linkBegin(const String& wt, String (*wp)(), LinkConnected oc, LinkMessage om) {
  willTopic = wt;
  willPayload = wp;
  onConnected = oc;
  onMessage = om;
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(cfg.ssid.c_str(), cfg.wifiPass.c_str());
  configTzTime("KST-9", "pool.ntp.org", "time.google.com");       // 인터넷이 되면 시각을 맞춘다
  mqtt.begin(cfg.current().host.c_str(), cfg.current().port, net);
  mqtt.onMessage(received);
  mqtt.setKeepAlive(15);
  mqtt.setCleanSession(true);
  mqtt.setTimeout(2000);
}

static void tryConnect() {
  if (mqtt.connected() || millis() - lastTry < 3000) return;
  lastTry = millis();
  String will = willPayload ? willPayload() : String();
  mqtt.setWill(willTopic.c_str(), will.c_str(), true, 1);         // 유언: retain, QoS 1
  const Broker& b = cfg.current();
  if (mqtt.connect(cfg.deviceId.c_str(), b.user.c_str(), b.pass.c_str())) {
    problem = "";
    Serial.printf("[mqtt] connected %s:%u as %s\n", b.host.c_str(), b.port, b.user.c_str());
    if (onConnected) onConnected();
    return;
  }
  lwmqtt_return_code_t rc = mqtt.returnCode();
  problem = (rc == LWMQTT_BAD_USERNAME_OR_PASSWORD || rc == LWMQTT_NOT_AUTHORIZED) ? "ACCOUNT?" : "BROKER?";
  Serial.printf("[mqtt] connect failed err=%d rc=%d\n", (int)mqtt.lastError(), (int)rc);
}

void linkLoop() {
  if (WiFi.status() != WL_CONNECTED) {
    problem = "WIFI?";
    return;
  }
  if (!mqtt.connected()) tryConnect();
  mqtt.loop();
  if (!inbox.empty()) {
    std::vector<Incoming> batch;
    batch.swap(inbox);
    for (auto& m : batch) {
      if (onMessage) onMessage(m.topic, m.payload);
    }
  }
}

void linkGoodbye(const String& topic, const String& payload) {
  if (!mqtt.connected()) return;
  mqtt.publish(topic.c_str(), payload.c_str(), true, 1);
  mqtt.disconnect();
}

bool linkWifi() { return WiFi.status() == WL_CONNECTED; }
bool linkMqtt() { return mqtt.connected(); }
const char* linkProblem() { return problem; }

bool linkPublish(const String& topic, const String& payload, bool retain, int qos) {
  if (!mqtt.connected()) return false;
  return mqtt.publish(topic.c_str(), payload.c_str(), retain, qos);
}

void linkSubscribe(const String& topic, int qos) {
  mqtt.subscribe(topic.c_str(), qos);
}

String isoNow() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  struct tm t;
  localtime_r(&tv.tv_sec, &t);                                    // 시각을 못 맞췄으면 1970년부터 센 값이 나간다
  char buf[40];
  snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02d.%03d+09:00", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
           t.tm_hour, t.tm_min, t.tm_sec, (int)(tv.tv_usec / 1000));
  return String(buf);
}
