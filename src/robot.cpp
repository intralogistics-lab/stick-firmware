// 로봇 모드: VDA 5050 3.0 축소 프로파일. 1초마다, 그리고 바뀔 때마다 state 를 보낸다.
//  - 허가(released)된 노드까지만 간다. A 버튼 한 번에 한 칸, 2.5초가 걸린다.
//  - 같은 오더의 더 큰 orderUpdateId 는 허가를 늘린다. 현재 위치는 그대로다. 작거나 같으면 무시한다.
//  - 새 오더의 첫 노드는 지금 있는 노드여야 하고, 하던 오더가 남아 있으면 새 오더를 받지 않는다.
//  - 노드에 액션이 있으면 도착해서 RUNNING 이 되고, B 버튼을 길게 눌러 FINISHED 가 되어야 다음 칸으로 간다.
#include "modes.h"
#include "settings.h"
#include "link.h"
#include "ui.h"
#include <ArduinoJson.h>

static const uint32_t STATE_MS = 1000, MOVE_MS = 2500, WARNING_MS = 10000;
static const int MAX_NODES = 80, MAX_EDGES = 80, MAX_ACTIONS = 16;

struct Node { char id[20]; int seq; bool released; float x, y; char map[16]; };
struct Edge { char id[20]; int seq; bool released; };
enum ActionStatus : uint8_t { A_WAITING, A_RUNNING, A_FINISHED, A_FAILED };
static const char* ACTION_STATUS[] = {"WAITING", "RUNNING", "FINISHED", "FAILED"};
struct Action { char id[48]; char type[24]; ActionStatus status; int nodeSeq; };
struct Instant { char id[48]; char type[24]; bool ok; };
struct Warning { char type[28]; char text[72]; char orderId[48]; uint32_t until; };

static String base;
static uint32_t headerId = 0, connectionHeaderId = 0;

static String orderId;
static int orderUpdateId = 0;
static Node nodes[MAX_NODES], incoming[MAX_NODES];
static int nodeCount = 0;
static Edge edges[MAX_EDGES];
static int edgeCount = 0;
static Action actions[MAX_ACTIONS];
static int actionCount = 0;
static Instant instants[5];
static int instantCount = 0;
static char seenInstant[32][48];
static int seenCount = 0, seenNext = 0;
static Warning warnings[4];
static int warningCount = 0;

static String lastNodeId;
static int lastNodeSequenceId = 0;
static float posX = 0, posY = 0;
static String mapId;

static bool driving = false, paused = false, usb = false, tilted = false;
static Node target;                       // 가고 있는 노드
static uint32_t driveStart = 0, orderGeneration = 0, targetGeneration = 0;
static uint32_t lastState = 0, tiltSince = 0, hintUntil = 0;
static const char* hint = "";

/* ---------- 찾기 ---------- */

static Node* current() {
  for (int i = 0; i < nodeCount; i++) {
    if (nodes[i].seq == lastNodeSequenceId) return &nodes[i];
  }
  return nullptr;
}

static Node* next() {
  for (int i = 0; i < nodeCount; i++) {
    if (nodes[i].seq > lastNodeSequenceId) return &nodes[i];
  }
  return nullptr;
}

static Action* running() {
  for (int i = 0; i < actionCount; i++) {
    if (actions[i].status == A_RUNNING) return &actions[i];
  }
  return nullptr;
}

// 가야 할 노드나 끝나지 않은 액션이 남아 있는가
static bool active() {
  if (driving || next()) return true;
  for (int i = 0; i < actionCount; i++) {
    if (actions[i].status != A_FINISHED && actions[i].status != A_FAILED) return true;
  }
  return false;
}

/* ---------- 보내는 메시지 ---------- */

static String connectionBody(const char* state) {
  JsonDocument d;
  d["headerId"] = connectionHeaderId++;
  d["timestamp"] = isoNow();
  d["version"] = "3.0.0";
  d["manufacturer"] = cfg.team();
  d["serialNumber"] = cfg.deviceId;
  d["connectionState"] = state;
  String out;
  serializeJson(d, out);
  return out;
}

static String willBody() { return connectionBody("CONNECTION_BROKEN"); }

static void publishState() {
  JsonDocument d;
  d["headerId"] = headerId;
  d["timestamp"] = isoNow();
  d["version"] = "3.0.0";
  d["manufacturer"] = cfg.team();
  d["serialNumber"] = cfg.deviceId;
  d["orderId"] = orderId;
  d["orderUpdateId"] = orderUpdateId;
  d["lastNodeId"] = lastNodeId;
  d["lastNodeSequenceId"] = lastNodeSequenceId;
  d["driving"] = driving;
  d["paused"] = paused;
  d["operatingMode"] = "AUTOMATIC";
  JsonArray ns = d["nodeStates"].to<JsonArray>();
  for (int i = 0; i < nodeCount; i++) {
    if (nodes[i].seq <= lastNodeSequenceId) continue;
    JsonObject o = ns.add<JsonObject>();
    o["nodeId"] = nodes[i].id;
    o["sequenceId"] = nodes[i].seq;
    o["released"] = nodes[i].released;
  }
  JsonArray es = d["edgeStates"].to<JsonArray>();
  for (int i = 0; i < edgeCount; i++) {
    if (edges[i].seq <= lastNodeSequenceId) continue;
    JsonObject o = es.add<JsonObject>();
    o["edgeId"] = edges[i].id;
    o["sequenceId"] = edges[i].seq;
    o["released"] = edges[i].released;
  }
  JsonArray as = d["actionStates"].to<JsonArray>();
  for (int i = 0; i < actionCount; i++) {
    JsonObject o = as.add<JsonObject>();
    o["actionId"] = actions[i].id;
    o["actionType"] = actions[i].type;
    o["actionStatus"] = ACTION_STATUS[actions[i].status];
  }
  JsonArray is = d["instantActionStates"].to<JsonArray>();
  for (int i = 0; i < instantCount; i++) {
    JsonObject o = is.add<JsonObject>();
    o["actionId"] = instants[i].id;
    o["actionType"] = instants[i].type;
    o["actionStatus"] = instants[i].ok ? "FINISHED" : "FAILED";
  }
  d["powerSupply"]["stateOfCharge"] = constrain((int)M5.Power.getBatteryLevel(), 0, 100);
  d["powerSupply"]["charging"] = usb;
  JsonArray errs = d["errors"].to<JsonArray>();
  for (int i = 0; i < warningCount; i++) {
    JsonObject e = errs.add<JsonObject>();
    e["errorType"] = warnings[i].type;
    e["errorLevel"] = "WARNING";
    e["errorDescription"] = warnings[i].text;
    JsonObject ref = e["errorReferences"].to<JsonArray>().add<JsonObject>();
    ref["referenceKey"] = "orderId";
    ref["referenceValue"] = warnings[i].orderId;
  }
  if (tilted) {
    JsonObject e = errs.add<JsonObject>();
    e["errorType"] = "TILT";
    e["errorLevel"] = "FATAL";
    e["errorDescription"] = "tilted more than 45 degrees";
    e["errorReferences"].to<JsonArray>();
  }
  d["loads"].to<JsonArray>();
  JsonObject pos = d["mobileRobotPosition"].to<JsonObject>();
  pos["x"] = posX;
  pos["y"] = posY;
  pos["theta"] = 0;
  pos["mapId"] = mapId;
  pos["localized"] = false;                 // 기기는 자기 위치를 재지 못한다. 위치는 lastNodeId 로 본다
  String out;
  serializeJson(d, out);
  if (linkPublish(base + "/state", out, false, 0)) headerId++;
  lastState = millis();
}

/* ---------- 오더 ---------- */

static void reject(const char* errorType, const String& why, const String& id) {
  Serial.printf("[order] rejected (%s): %s\n", errorType, why.c_str());
  if (warningCount == 4) {
    memmove(warnings, warnings + 1, 3 * sizeof(Warning));
    warningCount = 3;
  }
  Warning& w = warnings[warningCount++];
  strlcpy(w.type, errorType, sizeof(w.type));
  strlcpy(w.text, why.c_str(), sizeof(w.text));
  strlcpy(w.orderId, id.c_str(), sizeof(w.orderId));
  w.until = millis() + WARNING_MS;
  M5.Speaker.tone(400, 200);
  publishState();
}

static void startActions(const Node& node) {
  for (int i = 0; i < actionCount; i++) {
    if (actions[i].nodeSeq == node.seq && actions[i].status == A_WAITING) {
      actions[i].status = A_RUNNING;        // 한 번에 하나씩
      Serial.printf("[action] %s started\n", actions[i].type);
      return;
    }
  }
}

static void onOrder(JsonDocument& msg) {
  String id = msg["orderId"] | "";
  id.trim();
  JsonArray raw = msg["nodes"].as<JsonArray>();
  if (id.isEmpty() || raw.isNull() || raw.size() == 0) {
    reject("VALIDATION_ERROR", "orderId and nodes are required", id);
    return;
  }
  if ((int)raw.size() > MAX_NODES) {
    reject("VALIDATION_ERROR", "too many nodes (max 80)", id);
    return;
  }
  int updateId = msg["orderUpdateId"] | 0;
  int n = 0;
  for (JsonVariant v : raw) {
    if (!v.is<JsonObject>() || !v["nodeId"].is<const char*>()) {
      reject("VALIDATION_ERROR", "bad nodes format", id);
      return;
    }
    Node& node = incoming[n];
    strlcpy(node.id, v["nodeId"] | "", sizeof(node.id));
    node.seq = v["sequenceId"] | (n * 2);
    node.released = v["released"].is<bool>() && v["released"].as<bool>();
    node.x = v["nodePosition"]["x"] | 0.0f;
    node.y = v["nodePosition"]["y"] | 0.0f;
    strlcpy(node.map, v["nodePosition"]["mapId"] | "", sizeof(node.map));
    n++;
  }

  if (id == orderId) {
    if (updateId <= orderUpdateId) {
      if (updateId < orderUpdateId) Serial.printf("[order] update %d ignored (now %d)\n", updateId, orderUpdateId);
      return;
    }
    bool here = false;
    for (int i = 0; i < n; i++) {
      if (incoming[i].seq == lastNodeSequenceId && lastNodeId == incoming[i].id) here = true;
    }
    if (!here) {
      reject("VALIDATION_ERROR", "update does not contain the current node", id);
      return;
    }
  } else {
    if (active()) {
      reject("OTHER_ORDER_ACTIVE", "order " + orderId + " is not finished", id);
      return;
    }
    if (lastNodeId != incoming[0].id) {
      reject("START_NODE_OUT_OF_RANGE", String("first node ") + incoming[0].id + " is not " + lastNodeId, id);
      return;
    }
    orderId = id;
    lastNodeSequenceId = incoming[0].seq;
    actionCount = 0;
    orderGeneration++;
  }
  orderUpdateId = updateId;
  memcpy(nodes, incoming, n * sizeof(Node));
  nodeCount = n;
  edgeCount = 0;
  for (JsonVariant v : msg["edges"].as<JsonArray>()) {
    if (!v.is<JsonObject>() || edgeCount >= MAX_EDGES) continue;
    Edge& e = edges[edgeCount++];
    strlcpy(e.id, v["edgeId"] | "", sizeof(e.id));
    e.seq = v["sequenceId"] | -1;
    e.released = v["released"].is<bool>() && v["released"].as<bool>();
  }
  warningCount = 0;
  int index = 0;
  for (JsonVariant v : raw) {
    int seq = nodes[index++].seq;
    for (JsonVariant a : v["actions"].as<JsonArray>()) {
      if (!a["actionId"].is<const char*>()) continue;
      const char* actionId = a["actionId"];
      bool known = false;
      for (int i = 0; i < actionCount; i++) {
        if (!strcmp(actions[i].id, actionId)) known = true;
      }
      if (known || actionCount >= MAX_ACTIONS) continue;
      Action& act = actions[actionCount++];
      strlcpy(act.id, actionId, sizeof(act.id));
      strlcpy(act.type, a["actionType"] | "", sizeof(act.type));
      act.status = A_WAITING;
      act.nodeSeq = seq;
    }
  }
  Node* here = current();
  if (here) {
    posX = here->x;
    posY = here->y;
    mapId = here->map;
    if (!driving) startActions(*here);
  }
  Serial.printf("[order] %s update %d, %d nodes\n", orderId.c_str(), orderUpdateId, nodeCount);
  M5.Speaker.tone(3000, 60);
  publishState();
}

static void onInstantActions(JsonDocument& msg) {
  bool any = false;
  for (JsonVariant a : msg["actions"].as<JsonArray>()) {
    if (!a["actionId"].is<const char*>()) continue;
    const char* actionId = a["actionId"];
    bool seen = false;
    for (int i = 0; i < seenCount; i++) {
      if (!strcmp(seenInstant[i], actionId)) seen = true;
    }
    if (seen) continue;                      // 같은 actionId 는 한 번만 실행한다
    strlcpy(seenInstant[seenNext], actionId, sizeof(seenInstant[0]));
    seenNext = (seenNext + 1) % 32;
    if (seenCount < 32) seenCount++;

    String type = a["actionType"] | "";
    bool ok = true;
    if (type == "startPause") paused = true;
    else if (type == "stopPause") paused = false;
    else if (type == "cancelOrder") {
      orderId = "";
      orderUpdateId = 0;
      nodeCount = 0;
      edgeCount = 0;
      actionCount = 0;
      orderGeneration++;
    } else if (type == "stateRequest") {
      // 바로 아래에서 state 를 보낸다
    } else ok = false;

    if (instantCount == 5) {
      memmove(instants, instants + 1, 4 * sizeof(Instant));
      instantCount = 4;
    }
    Instant& in = instants[instantCount++];
    strlcpy(in.id, actionId, sizeof(in.id));
    strlcpy(in.type, type.c_str(), sizeof(in.type));
    in.ok = ok;
    any = true;
    Serial.printf("[instantAction] %s -> %s\n", type.c_str(), ok ? "FINISHED" : "FAILED");
  }
  if (any) {
    M5.Speaker.tone(1800, 60);
    publishState();
  }
}

static void onMessage(const String& topic, const String& payload) {
  JsonDocument msg;
  if (deserializeJson(msg, payload)) {
    Serial.printf("[mqtt] not JSON: %s\n", topic.c_str());
    return;
  }
  if (topic.endsWith("/order")) onOrder(msg);
  else if (topic.endsWith("/instantActions")) onInstantActions(msg);
}

static void onConnected() {
  linkPublish(base + "/connection", connectionBody("ONLINE"), true, 1);
  linkSubscribe(base + "/order", 1);
  linkSubscribe(base + "/instantActions", 1);
  M5.Speaker.tone(2500, 80);
  publishState();
}

/* ---------- 움직임 ---------- */

static void say(const char* text) {
  hint = text;
  hintUntil = millis() + 2000;
  M5.Speaker.tone(500, 80);
}

void robotButtonA() {
  if (driving) return say("MOVING");
  if (tilted) return say("ERROR: lay it flat");
  if (paused) return say("PAUSED by server");
  if (running()) return say("ACTION: hold B 1s");
  Node* to = next();
  if (!to) return say(orderId.isEmpty() ? "NO ORDER" : "LAST NODE");
  if (!to->released) return say("NEXT NOT RELEASED");
  driving = true;
  target = *to;
  targetGeneration = orderGeneration;
  driveStart = millis();
  M5.Speaker.tone(2200, 40);
  publishState();
}

static void arrive() {
  driving = false;
  lastNodeId = target.id;
  settingsSaveLastNode(lastNodeId);
  if (targetGeneration == orderGeneration) {            // 가는 동안 오더가 취소되지 않았다
    lastNodeSequenceId = target.seq;
    posX = target.x;
    posY = target.y;
    mapId = target.map;
    Node* here = current();
    if (here) startActions(*here);
  }
  M5.Speaker.tone(next() ? 2600 : 3200, next() ? 60 : 200);
  publishState();
}

void robotButtonBLong() {
  Action* a = running();
  if (!a) return say("NO ACTION");
  a->status = A_FINISHED;
  Serial.printf("[action] %s finished\n", a->type);
  Node* here = current();
  if (here && !driving) startActions(*here);
  M5.Speaker.tone(3000, 100);
  publishState();
}

// 45도 넘게 기울었는가. 책상에 눕혀 둔 자세(화면이 위)가 기준이다.
static void readTilt() {
  float ax, ay, az;
  if (!M5.Imu.isEnabled() || !M5.Imu.getAccel(&ax, &ay, &az)) return;
  float g = sqrtf(ax * ax + ay * ay + az * az);
  if (g < 0.5f) return;
  float angle = acosf(constrain(fabsf(az) / g, 0.0f, 1.0f)) * 57.2958f;
  bool want = tilted ? angle > 35.0f : angle > 45.0f;    // 경계에서 떨지 않게 돌아올 때는 35도
  if (want == tilted) {
    tiltSince = 0;
    return;
  }
  if (!tiltSince) tiltSince = millis();
  if (millis() - tiltSince >= 400) {                     // 0.4초 이어져야 바뀐다
    tilted = want;
    tiltSince = 0;
    M5.Speaker.tone(tilted ? 300 : 3500, 200);
    publishState();
  }
}

static bool usbConnected() {
  return M5.Power.isCharging() == m5::Power_Class::is_charging || M5.Power.getVBUSVoltage() > 4000;
}

/* ---------- main 이 부르는 것 ---------- */

void robotBegin() {
  base = "uagv/v3/" + cfg.team() + "/" + cfg.deviceId;
  lastNodeId = settingsLastNode();
  linkBegin(base + "/connection", willBody, onConnected, onMessage);
}

void robotGoodbye() { linkGoodbye(base + "/connection", connectionBody("OFFLINE")); }

void robotLoop() {
  uint32_t now = millis();
  if (driving && now - driveStart >= MOVE_MS) arrive();
  readTilt();
  bool u = usbConnected();
  if (u != usb) {
    usb = u;
    publishState();
  }
  for (int i = 0; i < warningCount;) {
    if ((int32_t)(now - warnings[i].until) >= 0) {
      memmove(warnings + i, warnings + i + 1, (warningCount - i - 1) * sizeof(Warning));
      warningCount--;
    } else i++;
  }
  if (linkMqtt() && millis() - lastState >= STATE_MS) publishState();
}

/* ---------- 화면 ---------- */

enum Look { L_IDLE, L_MOVING, L_ACTION, L_WAITING, L_ARRIVED, L_CHARGING, L_PAUSED, L_ERROR };
static const char* LOOK_NAME[] = {"IDLE", "MOVING", "ACTION", "WAITING", "ARRIVED", "CHARGING", "PAUSED", "ERROR"};
static const uint16_t LOOK_COLOR[] = {0x3C9F, TFT_GREEN, TFT_MAGENTA, TFT_ORANGE, TFT_CYAN, 0x07E0, TFT_YELLOW, TFT_RED};

static Look look() {
  if (tilted) return L_ERROR;
  if (driving) return L_MOVING;
  if (running()) return L_ACTION;
  if (paused) return L_PAUSED;
  if (usb && !next()) return L_CHARGING;
  Node* to = next();
  if (to) return to->released ? L_IDLE : L_WAITING;
  if (!orderId.isEmpty()) return L_ARRIVED;
  return usb ? L_CHARGING : L_IDLE;
}

// 메카 얼굴: 각진 헬멧 + 상태마다 다른 바이저 + 도는 코어
static void drawFace(int cx, int cy, Look s) {
  uint16_t c = LOOK_COLOR[s], dim = 0x18C3, shell = 0x2124;
  uint16_t glow = s == L_ERROR ? TFT_RED : s == L_PAUSED ? TFT_ORANGE : s == L_ARRIVED ? TFT_GREEN : s == L_ACTION ? TFT_MAGENTA : 0x07FF;
  uint32_t t = millis();
  bool tick = (t / 500) & 1;
  canvas.fillTriangle(cx - 26, cy - 10, cx - 18, cy - 26, cx + 18, cy - 26, shell);
  canvas.fillTriangle(cx - 26, cy - 10, cx + 18, cy - 26, cx + 26, cy - 10, shell);
  canvas.fillRect(cx - 26, cy - 10, 52, 22, shell);
  canvas.fillTriangle(cx - 26, cy + 12, cx + 26, cy + 12, cx, cy + 28, shell);
  canvas.drawLine(cx - 18, cy - 26, cx + 18, cy - 26, c);
  canvas.drawLine(cx - 26, cy - 10, cx - 18, cy - 26, c);
  canvas.drawLine(cx + 26, cy - 10, cx + 18, cy - 26, c);
  canvas.drawLine(cx - 26, cy - 10, cx - 26, cy + 12, c);
  canvas.drawLine(cx + 26, cy - 10, cx + 26, cy + 12, c);
  canvas.drawLine(cx - 26, cy + 12, cx, cy + 28, c);
  canvas.drawLine(cx + 26, cy + 12, cx, cy + 28, c);
  canvas.drawLine(cx - 20, cy + 4, cx - 8, cy + 4, dim);
  canvas.drawLine(cx + 8, cy + 4, cx + 20, cy + 4, dim);
  canvas.drawLine(cx, cy - 26, cx, cy - 16, dim);
  int ey = cy - 7;
  switch (s) {
    case L_MOVING: {                                     // 슬릿 위로 빛이 좌우로 지나간다
      canvas.fillRoundRect(cx - 23, ey - 5, 20, 10, 2, glow);
      canvas.fillRoundRect(cx + 3, ey - 5, 20, 10, 2, glow);
      int sx = (t / 50) % 42;
      canvas.fillRect(cx - 23 + sx, ey - 6, 4, 12, TFT_WHITE);
      break;
    }
    case L_ACTION: {                                     // 두 눈이 번갈아 켜진다
      canvas.fillRoundRect(cx - 23, ey - 5, 20, 10, 2, tick ? glow : dim);
      canvas.fillRoundRect(cx + 3, ey - 5, 20, 10, 2, tick ? dim : glow);
      break;
    }
    case L_WAITING: {                                    // 깜빡인다
      uint16_t g = ((t / 250) & 1) ? glow : dim;
      canvas.fillRoundRect(cx - 23, ey - 6, 20, 12, 2, g);
      canvas.fillRoundRect(cx + 3, ey - 6, 20, 12, 2, g);
      break;
    }
    case L_ERROR:                                        // 붉은 바이저에 X
      canvas.fillRoundRect(cx - 23, ey - 7, 46, 14, 3, tick ? TFT_RED : 0x4000);
      canvas.drawLine(cx - 19, ey - 5, cx - 9, ey + 5, TFT_WHITE);
      canvas.drawLine(cx - 19, ey + 5, cx - 9, ey - 5, TFT_WHITE);
      canvas.drawLine(cx + 9, ey - 5, cx + 19, ey + 5, TFT_WHITE);
      canvas.drawLine(cx + 9, ey + 5, cx + 19, ey - 5, TFT_WHITE);
      break;
    case L_ARRIVED:                                      // 넓은 녹색 바이저
      canvas.fillRoundRect(cx - 23, ey - 7, 46, 14, 3, glow);
      canvas.fillRect(cx - 20, ey - 5, 16, 3, TFT_WHITE);
      canvas.fillRect(cx + 4, ey - 5, 16, 3, TFT_WHITE);
      break;
    case L_PAUSED:                                       // 주황 막대 둘
      canvas.fillRoundRect(cx - 15, ey - 8, 8, 16, 2, glow);
      canvas.fillRoundRect(cx + 7, ey - 8, 8, 16, 2, glow);
      break;
    case L_CHARGING: {                                   // 바이저가 왼쪽부터 차오른다
      canvas.drawRoundRect(cx - 23, ey - 6, 46, 12, 2, TFT_GREEN);
      int w = (t / 60) % 43;
      canvas.fillRect(cx - 21, ey - 4, w, 8, TFT_GREEN);
      break;
    }
    default: {                                           // 숨 쉬듯 밝아졌다 어두워진다
      float ph = (sinf(t / 600.0f) + 1.0f) * 0.5f;
      uint8_t v = 60 + (uint8_t)(ph * 195);
      uint16_t g = canvas.color565(0, v, v);
      canvas.fillRoundRect(cx - 23, ey - 5, 20, 10, 2, g);
      canvas.fillRoundRect(cx + 3, ey - 5, 20, 10, 2, g);
      break;
    }
  }
  int ry = cy + 44;
  canvas.drawCircle(cx, ry, 10, dim);
  canvas.drawCircle(cx, ry, 6, glow);
  int a0 = (t / 8) % 360;
  canvas.fillArc(cx, ry, 11, 9, a0, a0 + 90, glow);
  canvas.fillArc(cx, ry, 11, 9, a0 + 180, a0 + 270, glow);
  canvas.fillCircle(cx, ry, 2, tick ? TFT_WHITE : glow);
}

static void drawFrame(uint16_t c) {
  const int x0 = 2, y0 = 30, x1 = 237, y1 = 132, L = 8;
  canvas.drawLine(x0, y0, x0 + L, y0, c);
  canvas.drawLine(x0, y0, x0, y0 + L, c);
  canvas.drawLine(x1, y0, x1 - L, y0, c);
  canvas.drawLine(x1, y0, x1, y0 + L, c);
  canvas.drawLine(x0, y1, x0 + L, y1, c);
  canvas.drawLine(x0, y1, x0, y1 - L, c);
  canvas.drawLine(x1, y1, x1 - L, y1, c);
  canvas.drawLine(x1, y1, x1, y1 - L, c);
}

// 받은 노드를 한 줄로: 지나온 곳(어두운 초록) · 허가된 곳(초록) · 아직 허가 안 된 곳(회색) · 지금 위치(세모)
static void drawRoute(Look s) {
  const int X0 = 92, Y0 = 36, W = 140;
  canvas.setTextSize(1);
  if (nodeCount == 0) {
    canvas.setTextColor(TFT_DARKGREY, TFT_BLACK);
    canvas.setCursor(X0, Y0 + 8);
    canvas.print("no order");
    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    canvas.setCursor(X0, Y0 + 24);
    canvas.printf("at %s", lastNodeId.c_str());
    return;
  }
  int cur = 0;
  for (int i = 0; i < nodeCount; i++) {
    if (nodes[i].seq <= lastNodeSequenceId) cur = i;
  }
  int show = min(nodeCount, 12), from = max(0, min(cur - 3, nodeCount - show));
  int dx = show > 1 ? W / (show - 1) : W, r = 4, y = Y0 + 16;
  for (int k = 0; k < show - 1; k++) {
    int i = from + k;
    canvas.drawLine(X0 + k * dx + r, y, X0 + (k + 1) * dx - r, y, nodes[i + 1].released ? TFT_GREEN : 0x7BEF);
  }
  for (int k = 0; k < show; k++) {
    int i = from + k, x = X0 + k * dx;
    uint16_t c = i < cur ? 0x03E0 : nodes[i].released ? TFT_GREEN : 0x7BEF;
    if (i == nodeCount - 1) {
      canvas.drawCircle(x, y, r + 1, TFT_CYAN);
      canvas.fillCircle(x, y, 2, c);
    } else canvas.fillCircle(x, y, r, c);
    if (i == cur) {
      int mx = x;
      if (driving && k < show - 1) mx += (int)(dx * min(1.0f, (millis() - driveStart) / (float)MOVE_MS));
      canvas.fillTriangle(mx - 5, y - 12, mx + 5, y - 12, mx, y - 7, LOOK_COLOR[s]);
    }
  }
  canvas.setTextColor(TFT_WHITE, TFT_BLACK);
  canvas.setCursor(X0, Y0 + 28);
  canvas.printf("at %s", lastNodeId.c_str());
  Node* to = next();
  canvas.setCursor(X0, Y0 + 40);
  if (to) {
    canvas.setTextColor(to->released ? TFT_GREEN : TFT_ORANGE, TFT_BLACK);
    canvas.printf("next %s%s", to->id, to->released ? "" : " (wait)");
  } else {
    canvas.setTextColor(TFT_CYAN, TFT_BLACK);
    canvas.print("last node");
  }
  int released = 0;
  for (int i = 0; i < nodeCount; i++) {
    if (nodes[i].seq > lastNodeSequenceId && nodes[i].released) released++;
  }
  canvas.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  canvas.setCursor(X0, Y0 + 52);
  canvas.printf("%d/%d  ahead %d  upd %d", cur + 1, nodeCount, released, orderUpdateId);
}

void robotDraw() {
  Look s = look();
  canvas.fillScreen(TFT_BLACK);
  uiTopBar(LOOK_NAME[s], LOOK_COLOR[s]);
  drawFrame(tilted ? TFT_RED : 0x07FF);
  drawFace(42, 60, s);
  drawRoute(s);
  canvas.setTextSize(1);
  canvas.setTextColor(0x07FF, TFT_BLACK);
  canvas.setCursor(92, 100);
  canvas.printf("order %s", orderId.isEmpty() ? "--" : orderId.substring(0, 16).c_str());
  canvas.setCursor(92, 111);
  Action* a = running();
  if (a) {
    canvas.setTextColor(TFT_MAGENTA, TFT_BLACK);
    canvas.printf("%s: hold B 1s", String(a->type).substring(0, 10).c_str());
  } else if (tilted) {
    canvas.setTextColor(TFT_RED, TFT_BLACK);
    canvas.print("FATAL: tilted > 45");
  } else if (warningCount) {
    canvas.setTextColor(TFT_ORANGE, TFT_BLACK);
    canvas.print(String(warnings[warningCount - 1].type).substring(0, 22));
  }
  canvas.setCursor(92, 122);
  if ((int32_t)(hintUntil - millis()) > 0) {
    canvas.setTextColor(TFT_ORANGE, TFT_BLACK);
    canvas.print(hint);
  } else {
    canvas.setTextColor(TFT_DARKGREY, TFT_BLACK);
    canvas.print("A:go B1s:done B5s:setup");   // 화면 폭(오른쪽 148px)에 들어가는 길이
  }
}
