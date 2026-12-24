#pragma once
#include <Arduino.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
constexpr const char *kBroker = "x1d96692.ala.cn-shenzhen.emqxsl.cn";
constexpr uint16_t kBrokerPort = 8883;
constexpr const char *kTopic = "plant-v1/e0-5a-1b-c7-e4-f4/sample";
#ifndef PLANT_MQTT_USER
#define PLANT_MQTT_USER ""
#endif
#ifndef PLANT_MQTT_PASSWORD
#define PLANT_MQTT_PASSWORD ""
#endif
WiFiClientSecure cloudTls;
PubSubClient cloudMqtt(cloudTls);
uint32_t cloudLastTry = 0;
constexpr uint32_t kCloudPublishPeriodMs = 60000;
uint32_t cloudLastPublish = 0;
bool cloudPublishPending = true;
bool cloudOnline = false;
inline void cloudReport(const char *state) { Serial.printf("{\"type\":\"mqtt\",\"state\":\"%s\",\"broker\":\"%s\"}\n", state, kBroker); }
inline void cloudBegin() { cloudTls.setInsecure(); cloudMqtt.setServer(kBroker, kBrokerPort); cloudMqtt.setBufferSize(512); }
inline void cloudTick() {
  if (WiFi.status() != WL_CONNECTED) { cloudOnline = false; return; }
  if (!cloudMqtt.connected()) {
    cloudOnline = false;
    const uint32_t now = millis();
    if (now - cloudLastTry < 10000) return;
    cloudLastTry = now;
    const String clientId = String("plant-") + String((uint32_t)ESP.getEfuseMac(), HEX);
    if (cloudMqtt.connect(clientId.c_str(), PLANT_MQTT_USER, PLANT_MQTT_PASSWORD)) { cloudOnline = true; cloudPublishPending = true; cloudReport("online"); }
    else Serial.printf("{\"type\":\"mqtt\",\"state\":\"connect_failed\",\"code\":%d,\"broker\":\"%s\"}\n", cloudMqtt.state(), kBroker);
    return;
  }
  cloudMqtt.loop();
}
inline void cloudPublish(int raw, float lux, int pct) {
  if (!cloudMqtt.connected()) return;
  const uint32_t now = millis();
  if (!cloudPublishPending && uint32_t(now - cloudLastPublish) < kCloudPublishPeriodMs) return;
  char payload[256];
  const int n=snprintf(payload,sizeof(payload),"{\"ms\":%lu,\"soil_raw\":%d,\"soil_pct\":%s,\"lux\":%s,\"calibrated\":%s}",millis(),raw,pct<0?"null":String(pct).c_str(),lux<0?"null":String(lux,1).c_str(),pct>=0?"true":"false");
  if(n>0&&n<(int)sizeof(payload) && cloudMqtt.publish(kTopic,payload,false)) {
    cloudLastPublish = now;
    cloudPublishPending = false;
  }
}
