// Dunne laag tussen de interface (ui.cpp) en de hardware (hal_esp.cpp).
#pragma once
#include <string>
#include <time.h>

struct WeatherData {
  bool ok = false;
  float temp = 0, feels = 0, wind = 0;
  int hum = 0, code = 0;
  float tmax[5] = {0}, tmin[5] = {0};
  int dcode[5] = {0};
};

std::string hal_get(const char* key, const char* def = "");
void hal_set(const char* key, const std::string& val);
int  hal_geti(const char* key, int def);
void hal_seti(const char* key, int val);
void hal_reset_all();                       // wist opgeslagen gegevens en herstart

void hal_backlight(int percent);            // 0..100
void hal_beep(int ms, int hz);              // pieptoon via de luidspreker
int  hal_ldr();                             // lichtsensor 0..4095
bool hal_time(struct tm& t);                // false zolang de tijd niet bekend is

void hal_wifi_enable(bool on);
bool hal_wifi_connected();
void hal_wifi_connect(const char* ssid, const char* pass);
std::string hal_wifi_ssid();

void hal_weather_request();
bool hal_weather_poll(WeatherData& out);    // true als er nieuwe data is

void hal_ai_request(const std::string& prompt);
bool hal_ai_poll(std::string& out);         // true als het antwoord klaar is

void hal_apply_rotation(int rot);           // 0 = liggend, 1 = staand
