#include "portal.h"
#include "settings.h"
#include <M5Unified.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>

static WebServer server(80);
static DNSServer dns;
static String networks;        // <option> 목록
static String notice;
static String startField;   // 로봇이 지금 서 있는 노드. 저장하면 이 값이 위치가 된다

String portalApName() {
  String mac = WiFi.macAddress();
  String name = "STICK-" + mac.substring(12, 14) + mac.substring(15, 17);
  name.toUpperCase();
  return name;
}

static String esc(const String& s) {
  String o;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '&') o += "&amp;";
    else if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '"') o += "&quot;";
    else o += c;
  }
  return o;
}

static void scan() {
  networks = "";
  int n = WiFi.scanNetworks();
  for (int i = 0; i < n && i < 20; i++) {
    String s = WiFi.SSID(i);
    if (s.isEmpty() || networks.indexOf("\"" + esc(s) + "\"") >= 0) continue;
    networks += "<option value=\"" + esc(s) + "\"" + (s == cfg.ssid ? " selected" : "") + ">" + esc(s) + " (" + String(WiFi.RSSI(i)) + "dBm)</option>";
  }
  WiFi.scanDelete();
}

static const char PAGE_HEAD[] PROGMEM = R"HTML(<!DOCTYPE html><html lang="ko"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>기기 설정</title><style>
body{font:15px/1.5 -apple-system,"Malgun Gothic",sans-serif;margin:0;background:#f4f5f7;color:#1c2128}
main{max-width:460px;margin:0 auto;padding:16px}h1{font-size:19px;margin:6px 0 2px}p.s{color:#6b7280;margin:0 0 12px}
fieldset{border:1px solid #dfe2e7;border-radius:8px;background:#fff;margin:0 0 12px;padding:10px 14px 14px}
legend{font-weight:600;padding:0 6px}label{display:block;margin-top:8px;color:#6b7280;font-size:13px}
input[type=text],input[type=password],input[type=number],select{width:100%;box-sizing:border-box;padding:8px;border:1px solid #cfd4dc;border-radius:6px;font:inherit}
.r{display:flex;gap:14px;margin-top:6px}.r label{display:flex;gap:6px;align-items:center;margin:0;color:#1c2128;font-size:15px}
.two{display:grid;grid-template-columns:2fr 1fr;gap:8px}button{width:100%;padding:12px;border:0;border-radius:8px;background:#2563eb;color:#fff;font:inherit;font-weight:600}
.n{background:#fdecec;color:#d12f2f;border-radius:8px;padding:10px 14px;margin-bottom:12px}small{color:#6b7280}
</style></head><body><main>)HTML";

static String brokerFields(int i, const char* title, const char* hint) {
  const Broker& b = cfg.broker[i];
  String k = "b" + String(i);
  String h = "<fieldset><legend>" + String(title) + "</legend><small>" + hint + "</small><div class=\"two\"><div><label>주소</label>";
  h += "<input type=\"text\" name=\"" + k + "h\" value=\"" + esc(b.host) + "\" placeholder=\"192.168.0.10\" autocapitalize=\"off\"></div>";
  h += "<div><label>포트</label><input type=\"number\" name=\"" + k + "p\" value=\"" + String(b.port) + "\"></div></div>";
  h += "<div class=\"two\"><div><label>계정</label><input type=\"text\" name=\"" + k + "u\" value=\"" + esc(b.user) + "\" autocapitalize=\"off\"></div>";
  h += "<div><label>비밀번호</label><input type=\"text\" name=\"" + k + "w\" value=\"" + esc(b.pass) + "\" autocapitalize=\"off\"></div></div></fieldset>";
  return h;
}

static void sendForm() {
  String h = FPSTR(PAGE_HEAD);
  h += "<h1>기기 설정</h1><p class=\"s\">" + esc(portalApName()) + " · 저장하면 기기가 다시 켜집니다</p>";
  if (notice.length()) h += "<div class=\"n\">" + esc(notice) + "</div>";
  h += "<form method=\"post\" action=\"/save\">";
  h += "<fieldset><legend>Wi-Fi</legend><small>2.4GHz 만 됩니다. 5GHz 전용 이름은 목록에 나오지 않습니다.</small>";
  h += "<label>이름</label><select name=\"ssid\"><option value=\"\">직접 입력</option>" + networks + "</select>";
  h += "<label>직접 입력 (목록에 없을 때)</label><input type=\"text\" name=\"ssid2\" value=\"" + (networks.indexOf(" selected") < 0 ? esc(cfg.ssid) : String()) + "\" autocapitalize=\"off\">";
  h += "<label>비밀번호</label><input type=\"password\" name=\"wpass\" value=\"" + esc(cfg.wifiPass) + "\"></fieldset>";
  h += brokerFields(0, "브로커 1 · 내 PC", "주소에는 PC 의 IP 를 적습니다 (localhost 는 안 됩니다).");
  h += brokerFields(1, "브로커 2 · 라이브 세션", "수업에서 알려 주는 공용 브로커. 비워 두어도 됩니다.");
  h += "<fieldset><legend>지금 쓸 브로커</legend><div class=\"r\">";
  h += String("<label><input type=\"radio\" name=\"bact\" value=\"0\"") + (cfg.active == 0 ? " checked" : "") + ">내 PC</label>";
  h += String("<label><input type=\"radio\" name=\"bact\" value=\"1\"") + (cfg.active == 1 ? " checked" : "") + ">라이브 세션</label></div></fieldset>";
  h += "<fieldset><legend>기기</legend><label>기기 ID (영문·숫자·-·_ 2~32자)</label>";
  h += "<input type=\"text\" name=\"name\" value=\"" + esc(cfg.deviceId) + "\" autocapitalize=\"characters\">";
  h += "<label>모드</label><div class=\"r\">";
  h += String("<label><input type=\"radio\" name=\"mode\" value=\"0\"") + (cfg.mode == MODE_SENSOR ? " checked" : "") + ">센서</label>";
  h += String("<label><input type=\"radio\" name=\"mode\" value=\"1\"") + (cfg.mode == MODE_ROBOT ? " checked" : "") + ">로봇</label></div>";
  h += "<label>지금 서 있는 노드 (로봇 모드의 시작 노드)</label><input type=\"text\" name=\"start\" value=\"" + esc(startField) + "\" autocapitalize=\"characters\"></fieldset>";
  h += "<button type=\"submit\">저장하고 다시 켜기</button></form></main></body></html>";
  server.send(200, "text/html; charset=utf-8", h);
}

static void save() {
  Settings next = cfg;
  String ssid = server.arg("ssid");
  if (ssid.isEmpty()) ssid = server.arg("ssid2");
  ssid.trim();
  next.ssid = ssid;
  next.wifiPass = server.arg("wpass");
  for (int i = 0; i < 2; i++) {
    String k = "b" + String(i);
    next.broker[i].host = server.arg(k + "h");
    next.broker[i].host.trim();
    int port = server.arg(k + "p").toInt();
    next.broker[i].port = (port > 0 && port < 65536) ? port : 1883;
    next.broker[i].user = server.arg(k + "u");
    next.broker[i].user.trim();
    next.broker[i].pass = server.arg(k + "w");
  }
  next.active = server.arg("bact") == "1" ? 1 : 0;
  next.deviceId = server.arg("name");
  next.deviceId.trim();
  next.mode = server.arg("mode") == "1" ? MODE_ROBOT : MODE_SENSOR;
  next.deviceId.toUpperCase();
  next.startNode = server.arg("start");
  next.startNode.trim();
  if (next.startNode.isEmpty()) next.startNode = "N-0001";
  startField = next.startNode;

  notice = "";
  if (next.ssid.isEmpty()) notice = "Wi-Fi 이름을 고르거나 적어 주세요.";
  else if (!settingsValidId(next.deviceId)) notice = "기기 ID 는 영문·숫자·-·_ 2~32자입니다.";
  else if (next.current().host.isEmpty()) notice = "지금 쓸 브로커의 주소가 비어 있습니다.";
  else if (next.current().host == "localhost" || next.current().host == "127.0.0.1") notice = "브로커 주소에는 PC 의 IP 를 적어 주세요. localhost 는 기기 자신을 가리킵니다.";
  else if (next.current().user.isEmpty()) notice = "지금 쓸 브로커의 계정이 비어 있습니다.";
  if (notice.length()) {
    Settings saved = cfg;
    cfg = next;              // 적은 값은 화면에 남긴다 (저장은 하지 않음)
    sendForm();
    cfg = saved;
    return;
  }
  cfg = next;
  settingsSave();
  settingsSaveLastNode(cfg.startNode);
  String h = FPSTR(PAGE_HEAD);
  h += "<h1>저장했습니다</h1><p class=\"s\">기기가 다시 켜지며 " + esc(cfg.ssid) + " 에 붙습니다. 이 창은 닫아도 됩니다.</p></main></body></html>";
  server.send(200, "text/html; charset=utf-8", h);
  delay(1200);
  ESP.restart();
}

// 기기 화면의 안내: Wi-Fi 에 먼저 연결하고 브라우저를 열면 설정 화면이 뜬다
static void drawScreen(const String& ap) {
  auto& d = M5.Display;
  d.fillScreen(TFT_BLACK);
  d.fillRect(0, 0, 240, 18, 0x2D7F);
  d.setTextSize(1);
  d.setFont(&fonts::efontKR_16);
  d.setTextColor(TFT_BLACK, 0x2D7F);
  d.setCursor(4, 1);
  d.print("설정");
  d.setTextColor(TFT_WHITE, TFT_BLACK);
  d.setCursor(4, 22);
  d.print("1. 이 Wi-Fi 에 먼저 연결");
  d.setCursor(4, 60);
  d.print("2. 브라우저를 열면 설정 화면");
  d.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  d.setCursor(4, 78);
  d.print("   안 뜨면 주소창에");
  d.setFont(&fonts::Font0);
  d.setTextSize(2);
  d.setTextColor(TFT_YELLOW, TFT_BLACK);
  d.setCursor(28, 41);
  d.print(ap);
  d.setTextColor(TFT_CYAN, TFT_BLACK);
  d.setCursor(28, 98);
  d.print("192.168.4.1");
  d.setTextSize(1);
  d.setTextColor(TFT_DARKGREY, TFT_BLACK);
  d.setCursor(4, 124);
  d.print("2.4GHz only");
}

void portalRun() {
  String ap = portalApName();
  startField = settingsLastNode();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(ap.c_str());
  drawScreen(ap);
  scan();
  dns.start(53, "*", WiFi.softAPIP());            // 어떤 주소를 쳐도 이 기기로 온다 (접속하면 설정 화면이 저절로 뜨게)
  server.on("/", HTTP_GET, sendForm);
  server.on("/save", HTTP_POST, save);
  server.onNotFound([]() {
    server.sendHeader("Location", "http://192.168.4.1/", true);
    server.send(302, "text/plain", "");
  });
  server.begin();
  Serial.printf("[portal] AP %s  http://192.168.4.1\n", ap.c_str());
  M5.Speaker.tone(1800, 120);
  while (true) {
    dns.processNextRequest();
    server.handleClient();
    M5.update();
    delay(5);
  }
}
