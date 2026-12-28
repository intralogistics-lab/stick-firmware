#include "settings.h"
#include <Preferences.h>
#include <WiFi.h>

Settings cfg;
static Preferences prefs;

String settingsDefaultId() {
  String mac = WiFi.macAddress();            // AA:BB:CC:DD:EE:FF
  String id = "STICK-" + mac.substring(9, 11) + mac.substring(12, 14) + mac.substring(15, 17);
  id.toUpperCase();
  return id;
}

bool settingsValidId(const String& id) {
  if (id.length() < 2 || id.length() > 32) return false;
  for (size_t i = 0; i < id.length(); i++) {
    char c = id[i];
    if (!(isalnum((unsigned char)c) || c == '-' || c == '_')) return false;
  }
  return true;
}

void settingsLoad() {
  static bool opened = false;
  if (!opened) opened = prefs.begin("stick", false);
  cfg.ssid = prefs.getString("ssid", "");
  cfg.wifiPass = prefs.getString("wpass", "");
  for (int i = 0; i < 2; i++) {
    String k = "b" + String(i);
    cfg.broker[i].host = prefs.getString((k + "h").c_str(), "");
    cfg.broker[i].port = prefs.getUShort((k + "p").c_str(), 1883);
    cfg.broker[i].user = prefs.getString((k + "u").c_str(), "t01");
    cfg.broker[i].pass = prefs.getString((k + "w").c_str(), "t01-pass");
  }
  cfg.active = prefs.getUChar("bact", 0) > 1 ? 0 : prefs.getUChar("bact", 0);
  cfg.deviceId = prefs.getString("name", "");
  if (!settingsValidId(cfg.deviceId)) cfg.deviceId = settingsDefaultId();
  cfg.mode = prefs.getUChar("mode", MODE_SENSOR) == MODE_ROBOT ? MODE_ROBOT : MODE_SENSOR;
  cfg.startNode = prefs.getString("start", "N-0001");
}

void settingsSave() {
  prefs.putString("ssid", cfg.ssid);
  prefs.putString("wpass", cfg.wifiPass);
  for (int i = 0; i < 2; i++) {
    String k = "b" + String(i);
    prefs.putString((k + "h").c_str(), cfg.broker[i].host);
    prefs.putUShort((k + "p").c_str(), cfg.broker[i].port);
    prefs.putString((k + "u").c_str(), cfg.broker[i].user);
    prefs.putString((k + "w").c_str(), cfg.broker[i].pass);
  }
  prefs.putUChar("bact", cfg.active);
  prefs.putString("name", cfg.deviceId);
  prefs.putUChar("mode", (uint8_t)cfg.mode);
  prefs.putString("start", cfg.startNode);
}

String settingsLastNode() {
  String n = prefs.getString("lastNode", "");
  return n.length() ? n : cfg.startNode;
}

void settingsSaveLastNode(const String& nodeId) {
  if (prefs.getString("lastNode", "") != nodeId) prefs.putString("lastNode", nodeId);
}
