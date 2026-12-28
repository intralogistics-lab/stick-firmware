// 모드 로직을 PC 에서 돌려 보는 시험. 브로커 대신 보낸 메시지를 목록에 모아 확인한다.
//   g++ -std=c++17 -Istubs -I../../src -I<ArduinoJson>/src host_test.cpp ../../src/robot.cpp ../../src/sensor.cpp -o host_test && ./host_test
#include <ArduinoJson.h>
#include <M5Unified.h>
#include <Wire.h>
#include <vector>
#include "link.h"
#include "modes.h"
#include "settings.h"
#include "ui.h"

uint32_t fakeMillis = 1000;
SerialStub Serial;
m5::M5Stub M5;
TwoWire Wire;
namespace fonts { int efontKR_16, Font0; }
M5Canvas canvas;
Settings cfg;

/* ---- settings · ui · link 를 흉내 ---- */
static String savedNode;
String settingsLastNode() { return savedNode.length() ? savedNode : cfg.startNode; }
void settingsSaveLastNode(const String& n) { savedNode = n; }
void uiTopBar(const char*, uint16_t) {}
void uiHoldBar(float, const char*) {}
String isoNow() { return "2027-04-05T14:02:11.503+09:00"; }

struct Sent { String topic, payload; bool retain; int qos; };
static std::vector<Sent> sent;
static std::vector<String> subscribed;
static LinkConnected onConnected;
static LinkMessage onMessage;
static String willTopic, will;
static bool up = false;
void linkBegin(const String& wt, String (*wp)(), LinkConnected oc, LinkMessage om) { willTopic = wt; will = wp(); onConnected = oc; onMessage = om; }
void linkLoop() {}
void linkGoodbye(const String& t, const String& p) { sent.push_back({t, p, true, 1}); up = false; }
bool linkWifi() { return true; }
bool linkMqtt() { return up; }
const char* linkProblem() { return ""; }
bool linkPublish(const String& t, const String& p, bool retain, int qos) { if (!up) return false; sent.push_back({t, p, retain, qos}); return true; }
void linkSubscribe(const String& t, int) { subscribed.push_back(t); }

/* ---- 시험 도구 ---- */
static int passed = 0, failed = 0;
static void check(bool ok, const char* name) {
  printf("%s %s\n", ok ? "  ok  " : " FAIL ", name);
  ok ? passed++ : failed++;
}
static JsonDocument lastOn(const char* suffix) {
  JsonDocument d;
  for (int i = (int)sent.size() - 1; i >= 0; i--) {
    if (sent[i].topic.endsWith(suffix)) { deserializeJson(d, sent[i].payload.c_str()); break; }
  }
  return d;
}
static void runFor(uint32_t ms, void (*loop)()) {
  for (uint32_t t = 0; t < ms; t += 50) { fakeMillis += 50; loop(); }
}
static String order(const char* id, int update, std::vector<const char*> ids, int releasedCount, const char* actionAt = nullptr, const char* actionId = "a-1") {
  JsonDocument d;
  d["orderId"] = id;
  d["orderUpdateId"] = update;
  JsonArray ns = d["nodes"].to<JsonArray>(), es = d["edges"].to<JsonArray>();
  for (size_t i = 0; i < ids.size(); i++) {
    JsonObject n = ns.add<JsonObject>();
    n["nodeId"] = ids[i];
    n["sequenceId"] = (int)i * 2;
    n["released"] = (int)i < releasedCount;
    n["nodePosition"]["x"] = (int)i;
    n["nodePosition"]["y"] = 0;
    n["nodePosition"]["mapId"] = "mini";
    JsonArray as = n["actions"].to<JsonArray>();
    if (actionAt && !strcmp(actionAt, ids[i])) {
      JsonObject a = as.add<JsonObject>();
      a["actionId"] = actionId;
      a["actionType"] = "pick";
    }
    if (i > 0) {
      JsonObject e = es.add<JsonObject>();
      e["edgeId"] = (String("E-") + String((int)i)).c_str();
      e["sequenceId"] = (int)i * 2 - 1;
      e["released"] = (int)i < releasedCount;
    }
  }
  String out;
  serializeJson(d, out);
  return out;
}
static String instant(const char* id, const char* type) {
  return String("{\"actions\":[{\"actionId\":\"") + id + "\",\"actionType\":\"" + type + "\"}]}";
}
static bool hasError(JsonDocument& st, const char* type, const char* level) {
  for (JsonObject e : st["errors"].as<JsonArray>()) {
    if (!strcmp(e["errorType"] | "", type) && !strcmp(e["errorLevel"] | "", level)) return true;
  }
  return false;
}

static void robotTests() {
  printf("[robot]\n");
  const String T = "uagv/v3/t01/AMR-HONG";
  cfg.deviceId = "AMR-HONG";
  cfg.broker[0].host = "192.168.0.10";
  cfg.mode = MODE_ROBOT;
  robotBegin();
  check(willTopic == T + "/connection" && will.indexOf("CONNECTION_BROKEN") > 0, "will = connection CONNECTION_BROKEN");
  up = true;
  onConnected();
  check(sent[0].topic == T + "/connection" && sent[0].retain && sent[0].qos == 1 && sent[0].payload.indexOf("\"ONLINE\"") > 0, "connect -> ONLINE (retain, QoS 1)");
  check(subscribed.size() == 2 && subscribed[0] == T + "/order" && subscribed[1] == T + "/instantActions", "subscribes order and instantActions");
  JsonDocument st = lastOn("/state");
  check(st["headerId"] == 0 && st["lastNodeId"] == "N-0001" && st["lastNodeSequenceId"] == 0 && st["orderId"] == "" && st["driving"] == false
        && st["operatingMode"] == "AUTOMATIC" && st["version"] == "3.0.0" && st["manufacturer"] == "t01" && st["serialNumber"] == "AMR-HONG"
        && st["powerSupply"]["stateOfCharge"] == 87 && st["powerSupply"]["charging"] == false && st["mobileRobotPosition"]["localized"] == false
        && st["nodeStates"].size() == 0 && st["errors"].size() == 0 && st["loads"].is<JsonArray>() && st["instantActionStates"].is<JsonArray>(),
        "first state has the documented fields, headerId 0");

  size_t before = sent.size();
  runFor(3000, robotLoop);
  int states = 0;
  for (size_t i = before; i < sent.size(); i++) states += sent[i].topic.endsWith("/state");
  st = lastOn("/state");
  check(states == 3 && st["headerId"] == 3, "state every second, headerId +1 each");

  robotButtonA();
  check(lastOn("/state")["driving"] == false, "A without an order does not move");

  onMessage(T + "/order", order("o-1", 0, {"N-0009", "N-0002"}, 2));
  st = lastOn("/state");
  check(hasError(st, "START_NODE_OUT_OF_RANGE", "WARNING") && st["orderId"] == "", "order from another node -> START_NODE_OUT_OF_RANGE warning");
  runFor(10500, robotLoop);
  check(lastOn("/state")["errors"].size() == 0, "warning disappears after 10 s");

  onMessage(T + "/order", order("o-1", 0, {"N-0001", "N-0002", "N-0003", "N-0004", "N-0005"}, 3));
  st = lastOn("/state");
  check(st["orderId"] == "o-1" && st["orderUpdateId"] == 0 && st["nodeStates"].size() == 4 && st["edgeStates"].size() == 4
        && st["nodeStates"][1]["released"] == true && st["nodeStates"][2]["released"] == false && st["mobileRobotPosition"]["mapId"] == "mini",
        "order accepted: 4 nodes ahead, 2 released");

  robotButtonA();
  check(lastOn("/state")["driving"] == true && lastOn("/state")["lastNodeId"] == "N-0001", "A -> driving, still at N-0001");
  runFor(2000, robotLoop);
  check(lastOn("/state")["lastNodeId"] == "N-0001", "not arrived after 2.0 s");
  runFor(600, robotLoop);
  st = lastOn("/state");
  check(st["driving"] == false && st["lastNodeId"] == "N-0002" && st["lastNodeSequenceId"] == 2 && st["nodeStates"].size() == 3 && st["mobileRobotPosition"]["x"] == 1,
        "arrives at N-0002 after 2.5 s");
  robotButtonA();
  runFor(2600, robotLoop);
  check(lastOn("/state")["lastNodeId"] == "N-0003", "second A -> N-0003");
  robotButtonA();
  runFor(2600, robotLoop);
  check(lastOn("/state")["lastNodeId"] == "N-0003" && lastOn("/state")["driving"] == false, "A does not enter an unreleased node");

  onMessage(T + "/order", order("o-1", 0, {"N-0001", "N-0002", "N-0003", "N-0004", "N-0005"}, 5));
  check(lastOn("/state")["nodeStates"][0]["released"] == false, "same orderUpdateId again is ignored");
  onMessage(T + "/order", order("o-1", 1, {"N-0001", "N-0002", "N-0003", "N-0004", "N-0005"}, 4));
  st = lastOn("/state");
  check(st["orderUpdateId"] == 1 && st["lastNodeId"] == "N-0003" && st["lastNodeSequenceId"] == 4 && st["nodeStates"][0]["released"] == true && st["nodeStates"][1]["released"] == false,
        "orderUpdateId 1 extends the release, position kept");
  onMessage(T + "/order", order("o-1", 0, {"N-0001", "N-0002", "N-0003"}, 3));
  check(lastOn("/state")["orderUpdateId"] == 1 && lastOn("/state")["nodeStates"].size() == 2, "smaller orderUpdateId is ignored");
  onMessage(T + "/order", order("o-2", 0, {"N-0003", "N-0004"}, 2));
  st = lastOn("/state");
  check(hasError(st, "OTHER_ORDER_ACTIVE", "WARNING") && st["orderId"] == "o-1", "new order while one is active -> OTHER_ORDER_ACTIVE");
  onMessage(T + "/order", order("o-1", 2, {"N-0004", "N-0005"}, 2));
  st = lastOn("/state");
  check(hasError(st, "VALIDATION_ERROR", "WARNING") && st["orderUpdateId"] == 1, "update without the current node -> VALIDATION_ERROR");
  onMessage(T + "/order", String("{\"orderId\":\"\",\"nodes\":[]}"));
  check(lastOn("/state")["orderId"] == "o-1", "order without orderId/nodes is rejected");
  onMessage(T + "/order", String("{\"orderId\": "));
  check(lastOn("/state")["orderId"] == "o-1", "broken JSON is ignored");

  // 정지 · 기울임 · 충전
  onMessage(T + "/instantActions", instant("i-1", "startPause"));
  st = lastOn("/state");
  check(st["paused"] == true && st["instantActionStates"][0]["actionStatus"] == "FINISHED", "startPause -> paused, FINISHED");
  robotButtonA();
  check(lastOn("/state")["driving"] == false, "A does not move while paused");
  onMessage(T + "/instantActions", instant("i-2", "stopPause"));
  onMessage(T + "/instantActions", instant("i-1", "startPause"));
  check(lastOn("/state")["paused"] == false && lastOn("/state")["instantActionStates"].size() == 2, "same actionId is executed once");
  onMessage(T + "/instantActions", instant("i-3", "dance"));
  check(lastOn("/state")["instantActionStates"][2]["actionStatus"] == "FAILED", "unknown instant action -> FAILED");

  M5.Imu.az = 0.5f; M5.Imu.ax = 0.87f;          // 60도
  runFor(300, robotLoop);
  st = lastOn("/state");
  check(!hasError(st, "TILT", "FATAL"), "tilt shorter than 0.4 s is not an error yet");
  runFor(300, robotLoop);
  st = lastOn("/state");
  check(hasError(st, "TILT", "FATAL"), "tilted over 45 degrees -> FATAL TILT");
  robotButtonA();
  check(lastOn("/state")["driving"] == false, "A does not move while FATAL");
  M5.Imu.az = 1; M5.Imu.ax = 0;
  runFor(600, robotLoop);
  st = lastOn("/state");
  check(!hasError(st, "TILT", "FATAL"), "laid flat -> error cleared");
  M5.Power.charging = true;
  runFor(100, robotLoop);
  check(lastOn("/state")["powerSupply"]["charging"] == true, "USB plugged -> charging true at once");
  M5.Power.charging = false;
  runFor(100, robotLoop);

  // 끝까지 가서 새 오더 (액션 포함)
  onMessage(T + "/order", order("o-1", 2, {"N-0001", "N-0002", "N-0003", "N-0004", "N-0005"}, 5));
  robotButtonA();
  runFor(1000, robotLoop);
  onMessage(T + "/order", order("o-1", 3, {"N-0001", "N-0002", "N-0003", "N-0004", "N-0005"}, 5));
  check(lastOn("/state")["driving"] == true && lastOn("/state")["orderUpdateId"] == 3, "update while driving keeps driving");
  runFor(1600, robotLoop);
  robotButtonA();
  runFor(2600, robotLoop);
  st = lastOn("/state");
  check(st["lastNodeId"] == "N-0005" && st["lastNodeSequenceId"] == 8 && st["nodeStates"].size() == 0 && st["edgeStates"].size() == 0, "reaches the last node");
  check(savedNode == "N-0005", "last node is saved for the next boot");

  onMessage(T + "/order", order("o-2", 0, {"N-0005", "N-0006", "N-0007"}, 3, "N-0006"));
  st = lastOn("/state");
  check(st["orderId"] == "o-2" && st["lastNodeSequenceId"] == 0 && st["actionStates"][0]["actionStatus"] == "WAITING", "finished order -> next order accepted, action WAITING");
  robotButtonBLong();
  check(lastOn("/state")["actionStates"][0]["actionStatus"] == "WAITING", "B long with no running action changes nothing");
  robotButtonA();
  runFor(2600, robotLoop);
  check(lastOn("/state")["actionStates"][0]["actionStatus"] == "RUNNING" && lastOn("/state")["actionStates"][0]["actionType"] == "pick", "arriving at the node starts its action");
  robotButtonA();
  check(lastOn("/state")["driving"] == false, "A waits for the action");
  robotButtonBLong();
  check(lastOn("/state")["actionStates"][0]["actionStatus"] == "FINISHED", "B long -> action FINISHED");
  robotButtonA();
  runFor(1000, robotLoop);
  onMessage(T + "/instantActions", instant("i-4", "cancelOrder"));
  st = lastOn("/state");
  check(st["orderId"] == "" && st["nodeStates"].size() == 0 && st["actionStates"].size() == 0 && st["driving"] == true, "cancelOrder clears the order");
  runFor(1600, robotLoop);
  st = lastOn("/state");
  check(st["driving"] == false && st["lastNodeId"] == "N-0007", "the move in progress still ends at its node");
  onMessage(T + "/order", order("o-3", 0, {"N-0007", "N-0008"}, 1));
  check(lastOn("/state")["orderId"] == "o-3" && lastOn("/state")["lastNodeSequenceId"] == 0, "after cancel a new order from that node is accepted");

  std::vector<const char*> many;
  static char names[81][8];
  for (int i = 0; i < 81; i++) { snprintf(names[i], 8, "X-%d", i); many.push_back(names[i]); }
  onMessage(T + "/instantActions", instant("i-5", "cancelOrder"));
  many[0] = "N-0007";
  onMessage(T + "/order", order("o-big", 0, many, 81));
  st = lastOn("/state");
  check(hasError(st, "VALIDATION_ERROR", "WARNING"), "81 nodes -> rejected");
  many.pop_back();
  onMessage(T + "/order", order("o-big", 0, many, 80));
  st = lastOn("/state");
  check(st["orderId"] == "o-big" && st["nodeStates"].size() == 79, "80 nodes -> accepted");
  for (auto look : {0, 1}) { (void)look; robotDraw(); }
  check(true, "screen draws without crashing");

  up = false;
  before = sent.size();
  uint32_t header = lastOn("/state")["headerId"];
  runFor(3000, robotLoop);
  up = true;
  runFor(1100, robotLoop);
  uint32_t after = lastOn("/state")["headerId"];
  check(after > header && after <= header + 2, "headerId does not jump while the broker is away");
  robotGoodbye();
  check(sent.back().payload.indexOf("\"OFFLINE\"") > 0 && sent.back().retain, "leaving on purpose -> OFFLINE (retain)");
}

static void sensorTests() {
  printf("[sensor]\n");
  sent.clear();
  subscribed.clear();
  const String T = "lab/t01/device/AMR-HONG";
  cfg.mode = MODE_SENSOR;
  Wire.present = true;
  sensorBegin();
  check(willTopic == T + "/connection" && will.indexOf("CONNECTION_BROKEN") > 0, "will = connection CONNECTION_BROKEN");
  up = true;
  onConnected();
  JsonDocument c = lastOn("/connection");
  check(c["serial"] == "AMR-HONG" && c["connectionState"] == "ONLINE" && c["ts"].is<const char*>() && sent.back().retain, "connect -> ONLINE (retain)");
  check(subscribed.size() == 1 && subscribed[0] == T + "/command", "subscribes command");
  runFor(6100, sensorLoop);
  int n = 0;
  for (auto& s : sent) n += s.topic.endsWith("/telemetry");
  JsonDocument t = lastOn("/telemetry");
  check(n == 4 && t["seq"] == 4, "telemetry every 2 s, seq from 1");
  check(t["temp"] == 23.4f && t["humi"] == 48.2f && !t["pressure"].is<float>(), "values come from the sensor (no pressure sensor -> no pressure field)");
  float temp = t["temp"], humi = t["humi"];
  check(t["serial"] == "AMR-HONG" && temp > -40 && temp < 125 && humi >= 0 && humi <= 100 && t["battery"] == 87 && t["uptime"].is<int>() && t["ts"].is<const char*>(),
        "telemetry has the documented fields");
  String raw = sent.back().payload;
  int p = raw.indexOf(String("\"temp\":"));
  String num = raw.substring(p + 7, raw.indexOf(String(",\"humi\"")));
  check(num.indexOf(String(".")) == (int)num.length() - 2, "temp is sent with one decimal");

  onMessage(T + "/command", String("{\"commandId\":\"c-1\",\"cmd\":\"band\",\"args\":{\"color\":\"RED\"}}"));
  JsonDocument a = lastOn("/ack");
  check(a["commandId"] == "c-1" && a["status"] == "DONE" && a["seq"] == 4 && sent.back().qos == 1, "band RED -> ack DONE (QoS 1)");
  size_t count = sent.size();
  onMessage(T + "/command", String("{\"commandId\":\"c-1\",\"cmd\":\"band\",\"args\":{\"color\":\"RED\"}}"));
  check(sent.size() == count + 1 && lastOn("/ack")["status"] == "DONE", "same commandId again -> ack only");
  onMessage(T + "/command", String("{\"commandId\":\"c-2\",\"cmd\":\"band\",\"args\":{\"color\":\"PINK\"}}"));
  check(lastOn("/ack")["commandId"] == "c-2" && lastOn("/ack")["status"] == "FAILED", "unknown colour -> FAILED");
  onMessage(T + "/command", String("{\"commandId\":\"c-2\",\"cmd\":\"band\",\"args\":{\"color\":\"GREEN\"}}"));
  check(lastOn("/ack")["status"] == "FAILED", "a failed commandId keeps its result");
  onMessage(T + "/command", String("{\"commandId\":\"c-3\",\"cmd\":\"text\",\"args\":{\"text\":\"HELLO\"}}"));
  check(lastOn("/ack")["status"] == "DONE", "text -> DONE");
  onMessage(T + "/command", String("{\"commandId\":\"c-4\",\"cmd\":\"beep\",\"args\":{}}"));
  check(lastOn("/ack")["status"] == "DONE", "beep -> DONE");
  onMessage(T + "/command", String("{\"commandId\":\"c-5\",\"cmd\":\"fly\"}"));
  check(lastOn("/ack")["status"] == "FAILED", "unknown command -> FAILED");
  count = sent.size();
  onMessage(T + "/command", String("{\"cmd\":\"beep\"}"));
  onMessage(T + "/command", String("not json"));
  check(sent.size() == count, "no commandId / broken JSON -> no ack");
  sensorDraw();

  Wire.present = false;                         // 쓰는 중에 케이블이 빠짐
  runFor(2600, sensorLoop);
  count = sent.size();
  runFor(6000, sensorLoop);
  check(sent.size() == count, "sensor unplugged -> nothing is sent (no made-up values)");
  check(linkMqtt(), "still connected while the sensor is missing");
  sensorDraw();
  Wire.present = true;                          // 다시 꽂음
  runFor(5000, sensorLoop);
  n = 0;
  for (size_t i = count; i < sent.size(); i++) n += sent[i].topic.endsWith("/telemetry");
  uint32_t lastSeq = lastOn("/telemetry")["seq"];
  check(n >= 1 && lastOn("/telemetry")["temp"] == 23.4f && lastSeq > 4, "plugged back in -> telemetry resumes within a few seconds, seq continues");
  sensorGoodbye();
  check(lastOn("/connection")["connectionState"] == "OFFLINE", "leaving on purpose -> OFFLINE");
}

int main() {
  robotTests();
  sensorTests();
  printf("\n%d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
