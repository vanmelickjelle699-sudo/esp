// Hardware-laag voor de ESP32-2432S028: opslag, backlight, speaker, lichtsensor, wifi, tijd, weer en Claude.
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>
#include <string>
#include <vector>
#include "hal.h"
#include "secrets.h"

#define PIN_BL 21
#define PIN_SPK 26
#define PIN_LDR 34

static Preferences prefs;

/* ------------------------------------------------------------ opslag */
std::string hal_get(const char* k, const char* def) { String s = prefs.getString(k, def); return std::string(s.c_str()); }
void hal_set(const char* k, const std::string& v) { prefs.putString(k, v.c_str()); }
int hal_geti(const char* k, int def) { return prefs.getInt(k, def); }
void hal_seti(const char* k, int v) { prefs.putInt(k, v); }
void hal_reset_all() { prefs.clear(); delay(100); ESP.restart(); }

/* ------------------------------------------------------------ backlight, speaker, sensor */
void hal_backlight(int p) { if (p < 0) p = 0; if (p > 100) p = 100; ledcWrite(0, p * 255 / 100); }
void hal_beep(int ms, int hz) { ledcWriteTone(1, hz); delay(ms); ledcWriteTone(1, 0); ledcWrite(1, 0); }
int hal_ldr() { return analogRead(PIN_LDR); }

/* ------------------------------------------------------------ wifi + tijd */
static bool wifi_on = false; static bool ntp_set = false;
static void wifi_begin() {
  std::string ss = hal_get("ssid", WIFI_SSID), pw = hal_get("pass", WIFI_PASS);
  if (ss.empty()) return;
  WiFi.mode(WIFI_STA); WiFi.setAutoReconnect(true); WiFi.begin(ss.c_str(), pw.c_str());
}
void hal_wifi_enable(bool on) {
  if (on == wifi_on) return; wifi_on = on;
  if (on) wifi_begin(); else { WiFi.disconnect(true); WiFi.mode(WIFI_OFF); ntp_set = false; }
}
bool hal_wifi_connected() { return wifi_on && WiFi.status() == WL_CONNECTED; }
void hal_wifi_connect(const char* ssid, const char* pass) {
  hal_set("ssid", ssid); hal_set("pass", pass); WiFi.disconnect(); wifi_on = true; wifi_begin();
}
std::string hal_wifi_ssid() { return hal_get("ssid", WIFI_SSID); }
bool hal_time(struct tm& t) {
  if (hal_wifi_connected() && !ntp_set) { configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.nist.gov"); ntp_set = true; }
  if (!getLocalTime(&t, 0)) return false;
  return t.tm_year > 120;
}

/* ------------------------------------------------------------ weer (Open-Meteo) */
static volatile int wx_state = 0;        // 0 niets, 1 bezig, 2 klaar
static WeatherData wx_data;
static void wx_task(void*) {
  HTTPClient http; String url = String("http://api.open-meteo.com/v1/forecast?latitude=") + WEATHER_LAT + "&longitude=" + WEATHER_LON +
    "&current=temperature_2m,apparent_temperature,relative_humidity_2m,wind_speed_10m,weather_code&daily=weather_code,temperature_2m_max,temperature_2m_min&timezone=auto&forecast_days=5";
  http.setTimeout(8000); WeatherData d;
  if (http.begin(url) && http.GET() == 200) {
    String raw = http.getString(); JsonDocument doc; if (!deserializeJson(doc, raw)) {
      d.ok = true; d.temp = doc["current"]["temperature_2m"] | 0.0f; d.feels = doc["current"]["apparent_temperature"] | 0.0f; d.wind = doc["current"]["wind_speed_10m"] | 0.0f;
      d.hum = doc["current"]["relative_humidity_2m"] | 0; d.code = doc["current"]["weather_code"] | 0;
      for (int i = 0; i < 5; i++) { d.tmax[i] = doc["daily"]["temperature_2m_max"][i] | 0.0f; d.tmin[i] = doc["daily"]["temperature_2m_min"][i] | 0.0f; d.dcode[i] = doc["daily"]["weather_code"][i] | 0; }
    }
  }
  http.end(); if (d.ok) { wx_data = d; wx_state = 2; } else wx_state = 0;
  vTaskDelete(NULL);
}
void hal_weather_request() { if (wx_state == 1 || !hal_wifi_connected()) return; wx_state = 1; xTaskCreatePinnedToCore(wx_task, "wx", 10240, NULL, 1, NULL, 0); }
bool hal_weather_poll(WeatherData& out) { if (wx_state != 2) return false; out = wx_data; wx_state = 0; return true; }

/* ------------------------------------------------------------ Claude (Anthropic Messages API) */
static volatile int ai_state = 0; static std::string ai_result; static std::string ai_prompt;
struct Msg { bool user; std::string text; }; static std::vector<Msg> ai_hist;

static std::string ascii_only(const std::string& in) {     // het scherm heeft alleen ASCII-letters
  static const char* from[] = {"\xC3\xA9", "\xC3\xA8", "\xC3\xAA", "\xC3\xAB", "\xC3\xA1", "\xC3\xA0", "\xC3\xA2", "\xC3\xA4", "\xC3\xAD", "\xC3\xAF", "\xC3\xB3", "\xC3\xB6", "\xC3\xB4", "\xC3\xBA", "\xC3\xBC", "\xC3\xA7", "\xC3\xB1", "\xE2\x80\x99", "\xE2\x80\x9C", "\xE2\x80\x9D", "\xE2\x80\x93", "\xE2\x80\x94", "\xE2\x82\xAC", "\xC2\xB0"};
  static const char* to[] = {"e", "e", "e", "e", "a", "a", "a", "a", "i", "i", "o", "o", "o", "u", "u", "c", "n", "'", "\"", "\"", "-", "-", "EUR", " gr"};
  std::string s = in, out;
  for (size_t i = 0; i < s.size();) {
    bool hit = false;
    for (size_t k = 0; k < sizeof(from) / sizeof(from[0]); k++) { size_t n = strlen(from[k]); if (s.compare(i, n, from[k]) == 0) { out += to[k]; i += n; hit = true; break; } }
    if (hit) continue;
    unsigned char c = s[i]; if (c < 0x80) { out += (char)c; i++; } else { i++; while (i < s.size() && ((unsigned char)s[i] & 0xC0) == 0x80) i++; }
  }
  return out;
}
static void ai_task(void*) {
  std::string reply;
  if (strlen(ANTHROPIC_KEY) == 0) reply = "Geen API-sleutel ingesteld. Zet je sleutel in include/secrets.h en flash opnieuw.";
  else if (!hal_wifi_connected()) reply = "Geen wifi. Verbind eerst via Instellingen.";
  else {
    JsonDocument body; body["model"] = ANTHROPIC_MODEL; body["max_tokens"] = 300;
    body["system"] = "Je bent een behulpzame assistent op een klein touchscreen. Antwoord kort (maximaal 3 zinnen) in het Nederlands, zonder opmaak of opsommingen.";
    JsonArray msgs = body["messages"].to<JsonArray>();
    for (auto& m : ai_hist) { JsonObject o = msgs.add<JsonObject>(); o["role"] = m.user ? "user" : "assistant"; o["content"] = m.text; }
    String payload; serializeJson(body, payload);
    WiFiClientSecure client; client.setInsecure(); HTTPClient http; http.setTimeout(25000);
    if (http.begin(client, "https://api.anthropic.com/v1/messages")) {
      http.addHeader("content-type", "application/json"); http.addHeader("x-api-key", ANTHROPIC_KEY); http.addHeader("anthropic-version", "2023-06-01");
      int code = http.POST(payload); String resp = http.getString(); http.end();
      JsonDocument r; if (!deserializeJson(r, resp) && code == 200) reply = r["content"][0]["text"] | "(leeg antwoord)";
      else { const char* em = nullptr; if (!deserializeJson(r, resp)) em = r["error"]["message"]; reply = std::string("Fout ") + std::to_string(code) + (em ? std::string(": ") + em : std::string()); }
    } else reply = "Kon geen verbinding maken.";
  }
  reply = ascii_only(reply);
  if (reply.rfind("Fout", 0) != 0 && reply.rfind("Geen", 0) != 0 && reply.rfind("Kon", 0) != 0) ai_hist.push_back({false, reply}); else if (!ai_hist.empty()) ai_hist.pop_back();
  while (ai_hist.size() > 8) ai_hist.erase(ai_hist.begin());
  ai_result = reply; ai_state = 2; vTaskDelete(NULL);
}
void hal_ai_request(const std::string& prompt) {
  if (ai_state == 1) return; ai_hist.push_back({true, prompt}); ai_state = 1; xTaskCreatePinnedToCore(ai_task, "ai", 16384, NULL, 1, NULL, 0);
}
bool hal_ai_poll(std::string& out) { if (ai_state != 2) return false; out = ai_result; ai_state = 0; return true; }

/* ------------------------------------------------------------ start */
void hal_init() {
  prefs.begin("esp", false);
  ledcSetup(0, 5000, 8); ledcAttachPin(PIN_BL, 0);
  ledcSetup(1, 2000, 8); ledcAttachPin(PIN_SPK, 1);
  pinMode(PIN_LDR, INPUT);
}
