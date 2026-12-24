#pragma once

#include <WiFi.h>
#include <Preferences.h>

class Hotspot {
  struct Network {
    char ssid[33];
    char password[64];
  } saved{}, trial{};
  Preferences *store = nullptr;
  uint32_t started = 0;
  bool online = false;

  void connect(const Network &net) {
    online = false;
    WiFi.disconnect();
    WiFi.begin(net.ssid, net.password);
    started = millis();
  }

  void report(const char *state) const {
    const String ip = online ? WiFi.localIP().toString() : String("");
    Serial.printf("{\"type\":\"wifi\",\"device\":\"plant-v1\",\"state\":\"%s\",\"ip\":\"%s\",\"rssi\":%d}\n",
                  state, ip.c_str(), online ? WiFi.RSSI() : 0);
  }

  void restore(const char *failure) {
    trial = {};
    online = false;
    if (saved.ssid[0]) connect(saved);
    else WiFi.disconnect();
    report(failure);
  }

 public:
  void begin(Preferences *prefs) {
    store = prefs;
    WiFi.persistent(false);  // Do not let the driver save unverified credentials.
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);
    if (store && store->isKey("net_v1") &&
        store->getBytes("net_v1", &saved, sizeof(saved)) == sizeof(saved) &&
        saved.ssid[0] && !saved.ssid[32] && !saved.password[63] && strlen(saved.password) >= 8) {
      connect(saved);
    } else saved = {};
  }

  bool command(const char *line) {
    if (!strcmp(line, "wifi")) {
      report(trial.ssid[0] ? "joining" : online ? "online" : saved.ssid[0] ? "retrying" : "idle");
    } else if (!strcmp(line, "forget-wifi")) {
      if (!store || (store->isKey("net_v1") && !store->remove("net_v1"))) {
        report("storage_error");
      } else {
        saved = {};
        restore("idle");
      }
    } else if (!strncmp(line, "join\t", 5)) {
      const char *ssid = line + 5;
      const char *sep = strchr(ssid, '\t');
      if (!store) report("storage_error");
      else if (trial.ssid[0]) report("busy");
      else if (!sep || sep == ssid || sep - ssid > 32 || strlen(sep + 1) < 8 ||
               strlen(sep + 1) > 63 || strchr(sep + 1, '\t')) report("invalid");
      else {
        trial = {};
        memcpy(trial.ssid, ssid, sep - ssid);
        strcpy(trial.password, sep + 1);
        connect(trial);
        report("joining");
      }
    } else return false;
    return true;
  }

  void tick() {
    if (!trial.ssid[0] && !saved.ssid[0]) return;
    const uint32_t elapsed = millis() - started;
    if (trial.ssid[0]) {
      if (elapsed >= 25000) return restore("failed");
      if (elapsed < 500 || !WiFi.isConnected() || WiFi.SSID() != trial.ssid ||
          !uint32_t(WiFi.localIP())) return;
      if (memcmp(&saved, &trial, sizeof(saved)) != 0 &&
          store->putBytes("net_v1", &trial, sizeof(trial)) != sizeof(trial)) {
        return restore("storage_error");
      }
      saved = trial;
      trial = {};
      online = true;
      report("saved");
    } else if (WiFi.isConnected()) {
      if (!online) {
        online = true;
        report("online");
      }
    } else if (online || elapsed >= 30000) {
      connect(saved);
      report("retrying");
    }
  }
};

static Hotspot hotspot;
