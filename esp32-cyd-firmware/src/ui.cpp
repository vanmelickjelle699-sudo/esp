// Interface voor het 320x240 touchscreen: slaapstand, startscherm, apps, bestuurscentrum.
#include "lvgl.h"
#include "hal.h"
#include "ui.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <string>
#include <vector>

/* ------------------------------------------------------------------ instellingen */
struct Cfg { int bright = 80, timeout = 30, rot = 0, h24 = 1, sound = 1, night = 0, air = 0, wifi = 1; };
static Cfg cfg;
static const int TIMEOUTS[] = {15, 30, 60, 120, 300, 0};

static void cfg_load() {
  cfg.bright = hal_geti("bright", 80); cfg.timeout = hal_geti("tmo", 30); cfg.rot = hal_geti("rot", 0);
  cfg.h24 = hal_geti("h24", 1); cfg.sound = hal_geti("snd", 1); cfg.night = hal_geti("night", 0);
  cfg.air = hal_geti("air", 0); cfg.wifi = hal_geti("wifi", 1);
}
static void cfg_save() {
  hal_seti("bright", cfg.bright); hal_seti("tmo", cfg.timeout); hal_seti("rot", cfg.rot); hal_seti("h24", cfg.h24);
  hal_seti("snd", cfg.sound); hal_seti("night", cfg.night); hal_seti("air", cfg.air); hal_seti("wifi", cfg.wifi);
}
static void apply_bright() { int b = cfg.night ? cfg.bright * 35 / 100 : cfg.bright; if (b < 5) b = 5; hal_backlight(b); }
static void apply_net() { hal_wifi_enable(!cfg.air && cfg.wifi); }

/* ------------------------------------------------------------------ globale toestand */
static lv_obj_t *scr, *home, *appl, *appbody, *sleepl, *kb, *strip, *scrim;
static lv_obj_t *lbl_time, *lbl_big, *lbl_date, *lbl_wx, *lbl_net;
static int W, H;
static bool is_asleep = false;
static WeatherData wx;
static time_t tmr_end = 0;          // eindtijd van de timer (0 = uit)
static int cur_app = -1;
static lv_timer_t *app_timer = nullptr;

static const char* DAG[] = {"zondag", "maandag", "dinsdag", "woensdag", "donderdag", "vrijdag", "zaterdag"};
static const char* MND[] = {"januari", "februari", "maart", "april", "mei", "juni", "juli", "augustus", "september", "oktober", "november", "december"};
static lv_color_t hex(uint32_t c) { return lv_color_hex(c); }

static void fmt_time(char* b, size_t n) {
  struct tm t; if (!hal_time(t)) { snprintf(b, n, "--:--"); return; }
  if (cfg.h24) snprintf(b, n, "%02d:%02d", t.tm_hour, t.tm_min); else snprintf(b, n, "%d:%02d", t.tm_hour % 12 ? t.tm_hour % 12 : 12, t.tm_min);
}
static void fmt_date(char* b, size_t n) {
  struct tm t; if (!hal_time(t)) { snprintf(b, n, "tijd wordt opgehaald..."); return; }
  snprintf(b, n, "%s %d %s", DAG[t.tm_wday], t.tm_mday, MND[t.tm_mon]);
}
static const char* wcode(int c) {
  return c == 0 ? "Helder" : c <= 2 ? "Half bewolkt" : c == 3 ? "Bewolkt" : c <= 48 ? "Mist" : c <= 57 ? "Motregen" : c <= 67 ? "Regen" : c <= 77 ? "Sneeuw" : c <= 82 ? "Buien" : c <= 86 ? "Sneeuwbuien" : "Onweer";
}

/* ------------------------------------------------------------------ bouwstenen */
static lv_obj_t* box(lv_obj_t* p, int w, int h) {
  lv_obj_t* o = lv_obj_create(p); lv_obj_remove_style_all(o); lv_obj_set_size(o, w, h); lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE); return o;
}
static lv_obj_t* rect(lv_obj_t* p, int x, int y, int w, int h, uint32_t col, int r = 0) {
  lv_obj_t* o = box(p, w, h); lv_obj_set_pos(o, x, y); lv_obj_set_style_bg_color(o, hex(col), 0); lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0); lv_obj_set_style_radius(o, r, 0); return o;
}
static lv_obj_t* label(lv_obj_t* p, const char* txt, const lv_font_t* f, uint32_t col = 0xffffff) {
  lv_obj_t* l = lv_label_create(p); lv_label_set_text(l, txt); lv_obj_set_style_text_font(l, f, 0); lv_obj_set_style_text_color(l, hex(col), 0); return l;
}
static lv_obj_t* button(lv_obj_t* p, const char* txt, int w, int h, uint32_t col, lv_event_cb_t cb, void* ud = nullptr) {
  lv_obj_t* b = lv_btn_create(p); lv_obj_set_size(b, w, h); lv_obj_set_style_bg_color(b, hex(col), 0); lv_obj_set_style_radius(b, 8, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_t* l = label(b, txt, &lv_font_montserrat_14); lv_obj_center(l);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud); return b;
}
static void beep_ok() { if (cfg.sound) hal_beep(15, 1500); }

/* ------------------------------------------------------------------ iconen (getekend uit vormen) */
enum { A_KLOK, A_AGENDA, A_WEER, A_CALC, A_NOTES, A_TAKEN, A_METEN, A_AI, A_SET, A_COUNT };
static const char* APPNAME[] = {"Klok", "Agenda", "Weer", "Rekenm.", "Notities", "Taken", "Meten", "Assistent", "Instell."};
static const char* APPTITLE[] = {"Klok", "Agenda", "Weer", "Rekenmachine", "Notities", "Taken", "Meten", "Assistent", "Instellingen"};

static void make_icon(lv_obj_t* t, int id) {            // t is 44x44
  static lv_point_t h1[] = {{22, 22}, {22, 10}}, h2[] = {{22, 22}, {31, 27}};
  switch (id) {
    case A_KLOK: { lv_obj_set_style_bg_color(t, hex(0x1b1d21), 0); rect(t, 4, 4, 36, 36, 0xf4f1e8, 18);
      lv_obj_t* a = lv_line_create(t); lv_line_set_points(a, h1, 2); lv_obj_set_style_line_width(a, 3, 0); lv_obj_set_style_line_color(a, hex(0x1b1d21), 0); lv_obj_set_style_line_rounded(a, true, 0);
      lv_obj_t* b = lv_line_create(t); lv_line_set_points(b, h2, 2); lv_obj_set_style_line_width(b, 3, 0); lv_obj_set_style_line_color(b, hex(0x1b1d21), 0); lv_obj_set_style_line_rounded(b, true, 0);
      rect(t, 20, 20, 4, 4, 0xff9f0a, 2); break; }
    case A_AGENDA: { lv_obj_set_style_bg_color(t, hex(0xffffff), 0); rect(t, 0, 0, 44, 13, 0xee4b4b);
      struct tm tm; char b[8] = "5"; const char* d = "WO"; if (hal_time(tm)) { snprintf(b, sizeof b, "%d", tm.tm_mday); static const char* k[] = {"ZO", "MA", "DI", "WO", "DO", "VR", "ZA"}; d = k[tm.tm_wday]; }
      lv_obj_t* l1 = label(t, d, &lv_font_montserrat_10); lv_obj_align(l1, LV_ALIGN_TOP_MID, 0, 1);
      lv_obj_t* l2 = label(t, b, &lv_font_montserrat_20, 0x1b1d21); lv_obj_align(l2, LV_ALIGN_BOTTOM_MID, 0, -3); break; }
    case A_WEER: { lv_obj_set_style_bg_color(t, hex(0x2f86e0), 0); lv_obj_set_style_bg_grad_color(t, hex(0x4aa8f0), 0); lv_obj_set_style_bg_grad_dir(t, LV_GRAD_DIR_VER, 0);
      rect(t, 6, 5, 20, 20, 0xffd23f, 10); rect(t, 8, 24, 32, 14, 0xffffff, 7); rect(t, 15, 17, 18, 18, 0xffffff, 9); break; }
    case A_CALC: { lv_obj_set_style_bg_color(t, hex(0x1c1c1e), 0); rect(t, 5, 5, 34, 9, 0x3a3a3c, 2);
      for (int i = 0; i < 12; i++) rect(t, 5 + (i % 4) * 9, 18 + (i / 4) * 8, 7, 6, (i % 4 == 3) ? 0xff9f0a : (i < 3 ? 0xa5a5a5 : 0x555557), 2); break; }
    case A_NOTES: { lv_obj_set_style_bg_color(t, hex(0xfff9e0), 0); rect(t, 0, 0, 44, 11, 0xffd60a);
      for (int i = 0; i < 3; i++) rect(t, 6, 18 + i * 8, 32, 2, 0xd8cc99); break; }
    case A_TAKEN: { lv_obj_set_style_bg_color(t, hex(0xf7f8fa), 0);
      rect(t, 6, 6, 9, 9, 0x2d9cf0, 5); rect(t, 20, 9, 18, 3, 0x9aa3ad, 2);
      lv_obj_t* c2 = rect(t, 6, 18, 9, 9, 0xf7f8fa, 5); lv_obj_set_style_border_width(c2, 2, 0); lv_obj_set_style_border_color(c2, hex(0xb6bdc6), 0); rect(t, 20, 21, 18, 3, 0x2a323a, 2);
      lv_obj_t* c3 = rect(t, 6, 30, 9, 9, 0xf7f8fa, 5); lv_obj_set_style_border_width(c3, 2, 0); lv_obj_set_style_border_color(c3, hex(0xb6bdc6), 0); rect(t, 20, 33, 12, 3, 0x2a323a, 2); break; }
    case A_METEN: { lv_obj_set_style_bg_color(t, hex(0xf0b429), 0); rect(t, 3, 14, 38, 16, 0xfff4cc, 3);
      for (int i = 0; i < 8; i++) rect(t, 7 + i * 4, 14, 2, i % 2 ? 6 : 9, 0x7a5a00); break; }
    case A_AI: { lv_obj_set_style_bg_color(t, hex(0xd97757), 0); rect(t, 6, 8, 32, 22, 0xffffff, 6); rect(t, 12, 28, 8, 8, 0xffffff, 2);
      for (int i = 0; i < 3; i++) rect(t, 12 + i * 9, 17, 5, 5, 0xd97757, 3); break; }
    default: { lv_obj_set_style_bg_color(t, hex(0x5b636d), 0); lv_obj_t* l = label(t, LV_SYMBOL_SETTINGS, &lv_font_montserrat_28); lv_obj_center(l); }
  }
}

/* ------------------------------------------------------------------ toetsenbord */
static lv_obj_t* kb_ta = nullptr;
static void kb_hide() {
  if (!kb) return; lv_keyboard_set_textarea(kb, NULL); lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
  if (appbody) lv_obj_set_height(appbody, H - 30);
  if (strip) lv_obj_clear_flag(strip, LV_OBJ_FLAG_HIDDEN);
  kb_ta = nullptr;
}
static void kb_show(lv_obj_t* ta) {
  kb_ta = ta; lv_keyboard_set_textarea(kb, ta); lv_obj_clear_flag(kb, LV_OBJ_FLAG_HIDDEN); lv_obj_move_foreground(kb);
  if (strip) lv_obj_add_flag(strip, LV_OBJ_FLAG_HIDDEN);
  if (appbody) { lv_obj_set_height(appbody, H - 30 - lv_obj_get_height(kb)); lv_obj_scroll_to_view_recursive(ta, LV_ANIM_OFF); }
}
static void ta_cb(lv_event_t* e) {
  lv_event_code_t c = lv_event_get_code(e); lv_obj_t* ta = lv_event_get_target(e);
  if (c == LV_EVENT_FOCUSED || c == LV_EVENT_CLICKED) kb_show(ta);
  else if (c == LV_EVENT_DEFOCUSED) kb_hide();
}
static void kb_cb(lv_event_t* e) {
  lv_event_code_t c = lv_event_get_code(e);
  if (c == LV_EVENT_READY || c == LV_EVENT_CANCEL) { lv_obj_t* ta = kb_ta; kb_hide(); if (ta) lv_obj_clear_state(ta, LV_STATE_FOCUSED); }
  else if (c == LV_EVENT_VALUE_CHANGED) beep_ok();
}
static lv_obj_t* make_ta(lv_obj_t* p, int w, int h, const char* ph, bool one) {
  lv_obj_t* ta = lv_textarea_create(p); lv_obj_set_size(ta, w, h); lv_textarea_set_one_line(ta, one); lv_textarea_set_placeholder_text(ta, ph);
  lv_obj_set_style_bg_color(ta, hex(0x141a21), 0); lv_obj_set_style_text_color(ta, hex(0xffffff), 0); lv_obj_set_style_border_color(ta, hex(0x26303a), 0);
  lv_obj_set_style_text_font(ta, &lv_font_montserrat_14, 0); lv_obj_add_event_cb(ta, ta_cb, LV_EVENT_ALL, nullptr); return ta;
}

/* ------------------------------------------------------------------ hulpjes voor opslag */
static std::vector<std::string> split(const std::string& s, char sep) {
  std::vector<std::string> v; std::string cur;
  for (char c : s) { if (c == sep) { v.push_back(cur); cur.clear(); } else cur += c; }
  if (!cur.empty()) v.push_back(cur); return v;
}
static std::string join(const std::vector<std::string>& v, char sep) { std::string s; for (size_t i = 0; i < v.size(); i++) { if (i) s += sep; s += v[i]; } return s; }
static std::string clean(const char* t) { std::string s = t ? t : ""; for (auto& c : s) if (c == '|' || c == '\x1e') c = ' '; return s; }

/* ------------------------------------------------------------------ melding (wekker / timer / agenda) */
static lv_obj_t* alert_o = nullptr;
static void alert_close(lv_event_t*) { if (alert_o) { lv_obj_del(alert_o); alert_o = nullptr; } }
static void show_alert(const std::string& msg) {
  if (alert_o) lv_obj_del(alert_o);
  alert_o = rect(lv_layer_top(), 0, 0, W, H, 0x000000); lv_obj_set_style_bg_opa(alert_o, LV_OPA_80, 0); lv_obj_add_flag(alert_o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t* l = label(alert_o, msg.c_str(), &lv_font_montserrat_20); lv_obj_set_width(l, W - 30); lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP); lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0); lv_obj_align(l, LV_ALIGN_CENTER, 0, -24);
  lv_obj_t* b = button(alert_o, "OK", 100, 40, 0xe0505a, alert_close); lv_obj_align(b, LV_ALIGN_CENTER, 0, 36);
  hal_beep(200, 880);
}

/* ------------------------------------------------------------------ app: Klok + Timer */
static int tmr_min = 5; static lv_obj_t *kl_time, *kl_date, *kl_tm, *kl_go;
static void kl_update(lv_timer_t*) {
  char b[24]; fmt_time(b, sizeof b); lv_label_set_text(kl_time, b); fmt_date(b, sizeof b); lv_label_set_text(kl_date, b);
  if (tmr_end) { long left = (long)(tmr_end - time(NULL)); if (left < 0) left = 0; snprintf(b, sizeof b, "%02ld:%02ld", left / 60, left % 60); lv_label_set_text(kl_tm, b); lv_label_set_text(lv_obj_get_child(kl_go, 0), "Stop"); }
  else { snprintf(b, sizeof b, "%d min", tmr_min); lv_label_set_text(kl_tm, b); lv_label_set_text(lv_obj_get_child(kl_go, 0), "Start"); }
}
static void kl_btn(lv_event_t* e) {
  intptr_t k = (intptr_t)lv_event_get_user_data(e);
  if (k == 0 && tmr_min > 1 && !tmr_end) tmr_min--; else if (k == 1 && tmr_min < 120 && !tmr_end) tmr_min++;
  else if (k == 2) tmr_end = tmr_end ? 0 : time(NULL) + tmr_min * 60;
  kl_update(nullptr);
}
static void app_klok(lv_obj_t* b) {
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN); lv_obj_set_flex_align(b, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER); lv_obj_set_style_pad_gap(b, 4, 0);
  kl_time = label(b, "--:--", &lv_font_montserrat_40); kl_date = label(b, "", &lv_font_montserrat_14, 0x8b95a1);
  lv_obj_t* s = label(b, "TIMER", &lv_font_montserrat_12, 0x8b95a1); lv_obj_set_style_pad_top(s, 10, 0);
  lv_obj_t* r = box(b, W - 20, 44); lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW); lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  button(r, "-", 36, 36, 0x2b333b, kl_btn, (void*)0); kl_tm = label(r, "5 min", &lv_font_montserrat_28); button(r, "+", 36, 36, 0x2b333b, kl_btn, (void*)1);
  kl_go = button(b, "Start", 110, 38, 0x1a73e8, kl_btn, (void*)2);
  app_timer = lv_timer_create(kl_update, 500, nullptr); kl_update(nullptr);
}

/* ------------------------------------------------------------------ app: Agenda */
struct Ev { std::string d, t, n; };
static std::vector<Ev> ev_load() {
  std::vector<Ev> v; for (auto& ln : split(hal_get("events"), '\n')) { auto p = split(ln, '|'); if (p.size() >= 3) v.push_back({p[0], p[1], p[2]}); } return v;
}
static void ev_save(const std::vector<Ev>& v) { std::vector<std::string> l; for (auto& e : v) l.push_back(e.d + "|" + e.t + "|" + e.n); hal_set("events", join(l, '\n')); }
static std::string dstr(int y, int m, int d) { char b[16]; snprintf(b, sizeof b, "%04d-%02d-%02d", y, m, d); return b; }

static lv_obj_t *ag_cal, *ag_list, *ag_form, *ag_ta, *ag_rh, *ag_rm;
static int sel_y, sel_m, sel_d; static lv_calendar_date_t ag_hl[40];
static void ag_fill() {
  lv_obj_clean(ag_list); auto ev = ev_load(); std::string k = dstr(sel_y, sel_m, sel_d); int n = 0;
  char b[40]; snprintf(b, sizeof b, "%d %s", sel_d, MND[sel_m - 1]); label(ag_list, b, &lv_font_montserrat_14, 0xee4b4b);
  for (size_t i = 0; i < ev.size(); i++) if (ev[i].d == k) { n++;
    lv_obj_t* row = box(ag_list, lv_obj_get_width(ag_list) - 4, 22); lv_obj_set_style_bg_color(row, hex(0x141a21), 0); lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0); lv_obj_set_style_radius(row, 5, 0);
    std::string t = ev[i].t + " " + ev[i].n; lv_obj_t* l = label(row, t.c_str(), &lv_font_montserrat_12); lv_label_set_long_mode(l, LV_LABEL_LONG_DOT); lv_obj_set_width(l, lv_obj_get_width(row) - 28); lv_obj_align(l, LV_ALIGN_LEFT_MID, 4, 0);
    lv_obj_t* x = lv_btn_create(row); lv_obj_set_size(x, 20, 20); lv_obj_align(x, LV_ALIGN_RIGHT_MID, 0, 0); lv_obj_set_style_bg_opa(x, LV_OPA_TRANSP, 0); lv_obj_set_style_shadow_width(x, 0, 0);
    lv_obj_t* xl = label(x, "x", &lv_font_montserrat_12, 0x8b95a1); lv_obj_center(xl);
    lv_obj_add_event_cb(x, [](lv_event_t* e) { auto v = ev_load(); std::string key = dstr(sel_y, sel_m, sel_d); int idx = (int)(intptr_t)lv_event_get_user_data(e), c = 0;
      for (size_t j = 0; j < v.size(); j++) if (v[j].d == key) { if (c == idx) { v.erase(v.begin() + j); break; } c++; } ev_save(v); ag_fill(); }, LV_EVENT_CLICKED, (void*)(intptr_t)(n - 1)); }
  if (!n) label(ag_list, "Geen afspraken", &lv_font_montserrat_12, 0x8b95a1);
  int hn = 0; for (auto& e : ev) { int y, m, d; if (sscanf(e.d.c_str(), "%d-%d-%d", &y, &m, &d) == 3 && hn < 40) { ag_hl[hn].year = y; ag_hl[hn].month = m; ag_hl[hn].day = d; hn++; } }
  lv_calendar_set_highlighted_dates(ag_cal, ag_hl, hn);
}
static void ag_form_close(lv_event_t*) { kb_hide(); if (ag_form) { lv_obj_del(ag_form); ag_form = nullptr; } }
static void ag_form_save(lv_event_t*) {
  auto v = ev_load(); char t[8]; snprintf(t, sizeof t, "%02d:%02d", (int)lv_roller_get_selected(ag_rh), (int)lv_roller_get_selected(ag_rm) * 5);
  std::string n = clean(lv_textarea_get_text(ag_ta)); if (n.empty()) n = "Afspraak"; v.push_back({dstr(sel_y, sel_m, sel_d), t, n}); ev_save(v); ag_form_close(nullptr); ag_fill();
}
static void ag_add(lv_event_t*) {
  ag_form = rect(appl, 0, 30, W, H - 30, 0x0b0f14); lv_obj_clear_flag(ag_form, LV_OBJ_FLAG_SCROLLABLE);
  ag_ta = make_ta(ag_form, W - 16, 34, "Wat staat er gepland?", true); lv_obj_set_pos(ag_ta, 8, 6);
  static char hh[160], mm[80]; hh[0] = 0; mm[0] = 0; for (int i = 0; i < 24; i++) { char b[8]; snprintf(b, sizeof b, i ? "\n%02d" : "%02d", i); strcat(hh, b); } for (int i = 0; i < 12; i++) { char b[8]; snprintf(b, sizeof b, i ? "\n%02d" : "%02d", i * 5); strcat(mm, b); }
  ag_rh = lv_roller_create(ag_form); lv_roller_set_options(ag_rh, hh, LV_ROLLER_MODE_NORMAL); lv_roller_set_visible_row_count(ag_rh, 3); lv_obj_set_width(ag_rh, 60); lv_obj_set_pos(ag_rh, 8, 48); lv_roller_set_selected(ag_rh, 9, LV_ANIM_OFF);
  ag_rm = lv_roller_create(ag_form); lv_roller_set_options(ag_rm, mm, LV_ROLLER_MODE_NORMAL); lv_roller_set_visible_row_count(ag_rm, 3); lv_obj_set_width(ag_rm, 60); lv_obj_set_pos(ag_rm, 76, 48);
  lv_obj_t* b1 = button(ag_form, "Opslaan", 90, 34, 0x1a73e8, ag_form_save); lv_obj_set_pos(b1, W - 100, 52); lv_obj_t* b2 = button(ag_form, "Annuleer", 90, 34, 0x2b333b, ag_form_close); lv_obj_set_pos(b2, W - 100, 92);
}
static void app_agenda(lv_obj_t* b) {
  struct tm t; if (!hal_time(t)) { time_t n = time(NULL); localtime_r(&n, &t); }
  sel_y = t.tm_year + 1900; sel_m = t.tm_mon + 1; sel_d = t.tm_mday;
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_ROW_WRAP); lv_obj_add_flag(b, LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_style_pad_all(b, 4, 0); lv_obj_set_style_pad_gap(b, 4, 0);
  bool land = W > H; int cw = land ? 200 : W - 8, ch = land ? H - 40 : 168;
  ag_cal = lv_calendar_create(b); lv_obj_set_size(ag_cal, cw, ch); lv_calendar_set_today_date(ag_cal, sel_y, sel_m, sel_d); lv_calendar_set_showed_date(ag_cal, sel_y, sel_m);
  lv_calendar_header_arrow_create(ag_cal); { static const char* dn[7] = {"Zo", "Ma", "Di", "Wo", "Do", "Vr", "Za"}; lv_calendar_set_day_names(ag_cal, dn); } lv_obj_set_style_text_font(ag_cal, &lv_font_montserrat_12, 0); lv_obj_set_style_bg_color(ag_cal, hex(0x0b0f14), 0); lv_obj_set_style_text_color(ag_cal, hex(0xe8edf2), 0); lv_obj_set_style_border_width(ag_cal, 0, 0);
  lv_obj_add_event_cb(ag_cal, [](lv_event_t* e) { lv_calendar_date_t d; if (lv_calendar_get_pressed_date(lv_event_get_target(e), &d) == LV_RES_OK) { sel_y = d.year; sel_m = d.month; sel_d = d.day; ag_fill(); } }, LV_EVENT_VALUE_CHANGED, nullptr);
  int lw = land ? W - cw - 20 : W - 8;
  lv_obj_t* col = box(b, lw, land ? H - 40 : 130); lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN); lv_obj_set_style_pad_gap(col, 4, 0);
  ag_list = box(col, lw, land ? H - 40 - 36 : 94); lv_obj_set_flex_flow(ag_list, LV_FLEX_FLOW_COLUMN); lv_obj_add_flag(ag_list, LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_style_pad_gap(ag_list, 3, 0);
  button(col, "+ Afspraak", lw, 30, 0x1a73e8, ag_add);
  ag_fill();
}

/* ------------------------------------------------------------------ app: Weer */
static lv_obj_t *wx_big, *wx_sub, *wx_det, *wx_days;
static void wx_update(lv_timer_t*) {
  char b[96];
  if (!wx.ok) { lv_label_set_text(wx_big, "--"); lv_label_set_text(wx_sub, hal_wifi_connected() ? "Weer laden..." : "Geen wifi - zet wifi aan in Instellingen"); lv_label_set_text(wx_det, ""); lv_label_set_text(wx_days, ""); return; }
  snprintf(b, sizeof b, "%d C", (int)lroundf(wx.temp)); lv_label_set_text(wx_big, b); lv_label_set_text(wx_sub, wcode(wx.code));
  snprintf(b, sizeof b, "Voelt als %d C  |  Wind %d km/u  |  Vocht %d%%", (int)lroundf(wx.feels), (int)lroundf(wx.wind), wx.hum); lv_label_set_text(wx_det, b);
  std::string s; struct tm t; if (!hal_time(t)) { time_t n = time(NULL); localtime_r(&n, &t); }
  for (int i = 0; i < 5; i++) { snprintf(b, sizeof b, "%-4s %3d / %3d C   %s\n", i ? DAG[(t.tm_wday + i) % 7] : "nu", (int)lroundf(wx.tmax[i]), (int)lroundf(wx.tmin[i]), wcode(wx.dcode[i])); s += b; }
  lv_label_set_text(wx_days, s.c_str());
}
static void app_weer(lv_obj_t* b) {
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN); lv_obj_set_style_pad_all(b, 8, 0); lv_obj_set_style_pad_gap(b, 4, 0); lv_obj_add_flag(b, LV_OBJ_FLAG_SCROLLABLE);
  wx_big = label(b, "--", &lv_font_montserrat_28); wx_sub = label(b, "", &lv_font_montserrat_16, 0x4aa8f0); wx_det = label(b, "", &lv_font_montserrat_12, 0x8b95a1);
  lv_obj_t* d = label(b, "", &lv_font_unscii_8, 0xe8edf2); wx_days = d; lv_obj_set_style_pad_top(d, 8, 0); lv_obj_set_style_text_line_space(d, 4, 0);
  button(b, "Verversen", 110, 32, 0x2b333b, [](lv_event_t*) { hal_weather_request(); }); 
  app_timer = lv_timer_create(wx_update, 1000, nullptr); wx_update(nullptr);
}

/* ------------------------------------------------------------------ app: Rekenmachine */
static lv_obj_t *c_num, *c_ex; static std::string c_cur = "0"; static double c_acc = 0; static char c_op = 0; static bool c_fresh = true; static std::string c_expr;
static std::string numstr(double v) { if (!isfinite(v)) return "Fout"; char b[32]; snprintf(b, sizeof b, "%.9g", v); return b; }
static double calcop(double a, double b, char o) { return o == '+' ? a + b : o == '-' ? a - b : o == 'x' ? a * b : o == '/' ? a / b : b; }
static void c_draw() { lv_label_set_text(c_num, c_cur.c_str()); lv_label_set_text(c_ex, c_expr.c_str()); }
static void c_press(const char* k) {
  if (c_cur == "Fout" && strcmp(k, "C")) return;
  if (k[0] >= '0' && k[0] <= '9') { if (c_fresh) { c_cur = k; c_fresh = false; } else if (c_cur.size() < 10) c_cur = (c_cur == "0") ? k : c_cur + k; }
  else if (!strcmp(k, ".")) { if (c_fresh) { c_cur = "0."; c_fresh = false; } else if (c_cur.find('.') == std::string::npos) c_cur += "."; }
  else if (!strcmp(k, "C")) { c_cur = "0"; c_acc = 0; c_op = 0; c_fresh = true; c_expr = ""; }
  else if (!strcmp(k, "<")) { if (!c_fresh) c_cur = (c_cur.size() > 1 && !(c_cur.size() == 2 && c_cur[0] == '-')) ? c_cur.substr(0, c_cur.size() - 1) : "0"; }
  else if (!strcmp(k, "+/-")) { if (c_cur != "0") c_cur = c_cur[0] == '-' ? c_cur.substr(1) : "-" + c_cur; }
  else if (!strcmp(k, "%")) { c_cur = numstr(atof(c_cur.c_str()) / 100); c_fresh = true; }
  else if (!strcmp(k, "=")) { if (c_op) { double b = atof(c_cur.c_str()), r = calcop(c_acc, b, c_op); c_expr = numstr(c_acc) + " " + c_op + " " + numstr(b) + " ="; c_cur = numstr(r); c_op = 0; c_fresh = true; } }
  else { if (c_op && !c_fresh) { c_acc = calcop(c_acc, atof(c_cur.c_str()), c_op); c_cur = numstr(c_acc); } else c_acc = atof(c_cur.c_str()); c_op = k[0]; c_fresh = true; c_expr = numstr(c_acc) + " " + k; }
  c_draw();
}
static void app_calc(lv_obj_t* b) {
  c_cur = "0"; c_acc = 0; c_op = 0; c_fresh = true; c_expr = "";
  c_ex = label(b, "", &lv_font_montserrat_12, 0x8b95a1); lv_obj_align(c_ex, LV_ALIGN_TOP_RIGHT, -10, 2);
  c_num = label(b, "0", &lv_font_montserrat_28); lv_obj_align(c_num, LV_ALIGN_TOP_RIGHT, -10, 16);
  static const char* map[] = {"C", "+/-", "%", "/", "\n", "7", "8", "9", "x", "\n", "4", "5", "6", "-", "\n", "1", "2", "3", "+", "\n", "0", "<", ".", "=", ""};
  lv_obj_t* m = lv_btnmatrix_create(b); lv_btnmatrix_set_map(m, map); lv_obj_set_size(m, W - 8, H - 30 - 56); lv_obj_align(m, LV_ALIGN_BOTTOM_MID, 0, -2);
  lv_obj_set_style_bg_opa(m, LV_OPA_TRANSP, 0); lv_obj_set_style_border_width(m, 0, 0); lv_obj_set_style_pad_all(m, 0, 0); lv_obj_set_style_pad_gap(m, 4, 0);
  lv_obj_set_style_bg_color(m, hex(0x2b333b), LV_PART_ITEMS); lv_obj_set_style_text_color(m, hex(0xffffff), LV_PART_ITEMS); lv_obj_set_style_text_font(m, &lv_font_montserrat_20, LV_PART_ITEMS);
  lv_obj_set_style_border_width(m, 0, LV_PART_ITEMS); lv_obj_set_style_shadow_width(m, 0, LV_PART_ITEMS);
  lv_obj_add_event_cb(m, [](lv_event_t* e) { lv_obj_t* o = lv_event_get_target(e); uint32_t id = lv_btnmatrix_get_selected_btn(o); if (id != LV_BTNMATRIX_BTN_NONE) { beep_ok(); c_press(lv_btnmatrix_get_btn_text(o, id)); } }, LV_EVENT_VALUE_CHANGED, nullptr);
  lv_obj_add_event_cb(m, [](lv_event_t* e) { lv_obj_draw_part_dsc_t* d = (lv_obj_draw_part_dsc_t*)lv_event_get_param(e); if (d->class_p == &lv_btnmatrix_class && d->type == LV_BTNMATRIX_DRAW_PART_BTN) {
      const char* t = lv_btnmatrix_get_btn_text(lv_event_get_target(e), d->id); if (strchr("/x-+=", t[0]) && t[1] == 0) d->rect_dsc->bg_color = hex(0xff9f0a); else if (!strcmp(t, "C") || !strcmp(t, "+/-") || !strcmp(t, "%")) d->rect_dsc->bg_color = hex(0x59626d); } }, LV_EVENT_DRAW_PART_BEGIN, nullptr);
}

/* ------------------------------------------------------------------ app: Notities */
static std::vector<std::string> notes_load() { std::vector<std::string> v; for (auto& s : split(hal_get("notes"), '\x1e')) if (!s.empty()) v.push_back(s); return v; }
static void notes_save(const std::vector<std::string>& v) { hal_set("notes", join(v, '\x1e')); }
static lv_obj_t *nt_list, *nt_form, *nt_ta; static int nt_idx = -1;
static void nt_fill();
static void nt_close(lv_event_t*) { kb_hide(); if (nt_form) { lv_obj_del(nt_form); nt_form = nullptr; } nt_fill(); }
static void nt_save(lv_event_t*) {
  auto v = notes_load(); std::string t = clean(lv_textarea_get_text(nt_ta));
  if (t.empty()) { if (nt_idx >= 0 && nt_idx < (int)v.size()) v.erase(v.begin() + nt_idx); } else if (nt_idx >= 0 && nt_idx < (int)v.size()) v[nt_idx] = t; else v.insert(v.begin(), t);
  notes_save(v); nt_close(nullptr);
}
static void nt_del(lv_event_t*) { auto v = notes_load(); if (nt_idx >= 0 && nt_idx < (int)v.size()) v.erase(v.begin() + nt_idx); notes_save(v); nt_close(nullptr); }
static void nt_edit(int idx) {
  nt_idx = idx; auto v = notes_load();
  nt_form = rect(appl, 0, 30, W, H - 30, 0x0b0f14); nt_ta = make_ta(nt_form, W - 16, 96, "Typ hier je notitie...", false); lv_obj_set_pos(nt_ta, 8, 6);
  if (idx >= 0 && idx < (int)v.size()) lv_textarea_set_text(nt_ta, v[idx].c_str());
  lv_obj_t* a = button(nt_form, "Opslaan", 90, 32, 0x1a73e8, nt_save); lv_obj_set_pos(a, 8, 110); lv_obj_t* d = button(nt_form, "Wissen", 80, 32, 0xe0505a, nt_del); lv_obj_set_pos(d, 106, 110); lv_obj_t* c = button(nt_form, "Terug", 80, 32, 0x2b333b, nt_close); lv_obj_set_pos(c, 194, 110);
  lv_obj_add_state(nt_ta, LV_STATE_FOCUSED); kb_show(nt_ta);
}
static void nt_fill() {
  lv_obj_clean(nt_list); auto v = notes_load();
  lv_obj_t* nb = button(nt_list, "+ Nieuwe notitie", W - 16, 34, 0xe6b800, [](lv_event_t*) { nt_edit(-1); }); lv_obj_set_style_text_color(lv_obj_get_child(nb, 0), hex(0x000000), 0);
  for (size_t i = 0; i < v.size(); i++) {
    std::string first = v[i].substr(0, v[i].find('\n')); if (first.size() > 36) first = first.substr(0, 36);
    lv_obj_t* r = button(nt_list, first.c_str(), W - 16, 32, 0x141a21, [](lv_event_t* e) { nt_edit((int)(intptr_t)lv_event_get_user_data(e)); }, (void*)(intptr_t)i);
    lv_obj_set_style_border_width(r, 2, 0); lv_obj_set_style_border_side(r, LV_BORDER_SIDE_LEFT, 0); lv_obj_set_style_border_color(r, hex(0xffd60a), 0); lv_obj_t* l = lv_obj_get_child(r, 0); lv_obj_align(l, LV_ALIGN_LEFT_MID, 4, 0);
  }
}
static void app_notes(lv_obj_t* b) {
  nt_form = nullptr; nt_list = box(b, W, H - 30); lv_obj_set_flex_flow(nt_list, LV_FLEX_FLOW_COLUMN); lv_obj_set_flex_align(nt_list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_add_flag(nt_list, LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_style_pad_gap(nt_list, 5, 0); lv_obj_set_style_pad_all(nt_list, 4, 0); nt_fill();
}

/* ------------------------------------------------------------------ app: Taken */
struct Todo { bool done; std::string t; };
static std::vector<Todo> td_load() { std::vector<Todo> v; for (auto& ln : split(hal_get("todos"), '\n')) if (ln.size() > 2 && ln[1] == '|') v.push_back({ln[0] == '1', ln.substr(2)}); return v; }
static void td_save(const std::vector<Todo>& v) { std::vector<std::string> l; for (auto& t : v) l.push_back(std::string(t.done ? "1|" : "0|") + t.t); hal_set("todos", join(l, '\n')); }
static lv_obj_t *td_list, *td_ta;
static void td_fill() {
  lv_obj_clean(td_list); auto v = td_load();
  for (size_t i = 0; i < v.size(); i++) {
    lv_obj_t* r = box(td_list, W - 16, 30); lv_obj_set_style_bg_color(r, hex(0x141a21), 0); lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0); lv_obj_set_style_radius(r, 8, 0);
    lv_obj_t* cb = lv_checkbox_create(r); lv_checkbox_set_text(cb, v[i].t.c_str()); lv_obj_set_width(cb, W - 56); lv_obj_align(cb, LV_ALIGN_LEFT_MID, 6, 0); lv_obj_set_style_text_font(cb, &lv_font_montserrat_14, 0); lv_obj_set_style_text_color(cb, hex(v[i].done ? 0x8b95a1 : 0xffffff), 0);
    if (v[i].done) lv_obj_add_state(cb, LV_STATE_CHECKED);
    lv_obj_add_event_cb(cb, [](lv_event_t* e) { auto t = td_load(); size_t k = (size_t)(intptr_t)lv_event_get_user_data(e); if (k < t.size()) { t[k].done = !t[k].done; td_save(t); } td_fill(); }, LV_EVENT_VALUE_CHANGED, (void*)(intptr_t)i);
    lv_obj_t* x = lv_btn_create(r); lv_obj_set_size(x, 26, 26); lv_obj_align(x, LV_ALIGN_RIGHT_MID, -2, 0); lv_obj_set_style_bg_opa(x, LV_OPA_TRANSP, 0); lv_obj_set_style_shadow_width(x, 0, 0); lv_obj_center(label(x, "x", &lv_font_montserrat_14, 0x8b95a1));
    lv_obj_add_event_cb(x, [](lv_event_t* e) { auto t = td_load(); size_t k = (size_t)(intptr_t)lv_event_get_user_data(e); if (k < t.size()) t.erase(t.begin() + k); td_save(t); td_fill(); }, LV_EVENT_CLICKED, (void*)(intptr_t)i);
  }
  if (v.empty()) label(td_list, "Geen taken. Typ er een hierboven.", &lv_font_montserrat_12, 0x8b95a1);
}
static void td_add(lv_event_t*) {
  std::string t = clean(lv_textarea_get_text(td_ta)); if (t.empty()) return; auto v = td_load(); v.insert(v.begin(), {false, t}); td_save(v);
  lv_textarea_set_text(td_ta, ""); td_fill();
}
static void app_todo(lv_obj_t* b) {
  td_ta = make_ta(b, W - 64, 34, "Nieuwe taak...", true); lv_obj_set_pos(td_ta, 8, 4);
  lv_obj_add_event_cb(td_ta, [](lv_event_t* e) { if (lv_event_get_code(e) == LV_EVENT_READY) td_add(nullptr); }, LV_EVENT_READY, nullptr);
  button(b, "+", 44, 34, 0x1a73e8, td_add); lv_obj_set_pos(lv_obj_get_child(b, -1), W - 52, 4);
  td_list = box(b, W, H - 30 - 44); lv_obj_set_pos(td_list, 0, 44); lv_obj_set_flex_flow(td_list, LV_FLEX_FLOW_COLUMN); lv_obj_set_flex_align(td_list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_add_flag(td_list, LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_style_pad_gap(td_list, 4, 0); td_fill();
}

/* ------------------------------------------------------------------ app: Meten (stopwatch, teller, licht) */
static lv_obj_t *sw_lbl, *sw_go, *cn_lbl, *lt_bar, *lt_lbl; static bool sw_run = false; static uint32_t sw_t0 = 0, sw_acc = 0; static int cn_n = 0;
static void me_update(lv_timer_t*) {
  uint32_t ms = sw_acc + (sw_run ? lv_tick_get() - sw_t0 : 0); char b[32]; uint32_t cs = (ms / 10) % 100, s = (ms / 1000) % 60, m = ms / 60000;
  snprintf(b, sizeof b, "%02u:%02u,%02u", (unsigned)m, (unsigned)s, (unsigned)cs); if (sw_lbl) lv_label_set_text(sw_lbl, b);
  int ldr = hal_ldr(), pct = 100 - ldr * 100 / 4095; if (pct < 0) pct = 0; if (lt_bar) lv_bar_set_value(lt_bar, pct, LV_ANIM_OFF);
  snprintf(b, sizeof b, "Licht: %d%%", pct); if (lt_lbl) lv_label_set_text(lt_lbl, b);
}
static void app_meten(lv_obj_t* b) {
  sw_run = false; sw_acc = 0; cn_n = 0;
  lv_obj_t* tv = lv_tabview_create(b, LV_DIR_TOP, 28); lv_obj_set_size(tv, W, H - 30); lv_obj_set_style_bg_opa(tv, LV_OPA_TRANSP, 0);
  lv_obj_set_style_text_font(lv_tabview_get_tab_btns(tv), &lv_font_montserrat_14, 0); lv_obj_set_style_bg_color(lv_tabview_get_tab_btns(tv), hex(0x141a21), 0); lv_obj_set_style_text_color(lv_tabview_get_tab_btns(tv), hex(0xcbd5e1), 0);
  lv_obj_t *t1 = lv_tabview_add_tab(tv, "Stopwatch"), *t2 = lv_tabview_add_tab(tv, "Teller"), *t3 = lv_tabview_add_tab(tv, "Licht");
  for (lv_obj_t* t : {t1, t2, t3}) { lv_obj_set_flex_flow(t, LV_FLEX_FLOW_COLUMN); lv_obj_set_flex_align(t, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER); lv_obj_set_style_pad_gap(t, 8, 0); }
  sw_lbl = label(t1, "00:00,00", &lv_font_montserrat_40);
  lv_obj_t* r = box(t1, 220, 40); lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW); lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  sw_go = button(r, "Start", 96, 36, 0x1a73e8, [](lv_event_t*) { if (sw_run) { sw_acc += lv_tick_get() - sw_t0; sw_run = false; } else { sw_t0 = lv_tick_get(); sw_run = true; } lv_label_set_text(lv_obj_get_child(sw_go, 0), sw_run ? "Stop" : "Start"); });
  button(r, "Reset", 96, 36, 0x2b333b, [](lv_event_t*) { sw_run = false; sw_acc = 0; lv_label_set_text(lv_obj_get_child(sw_go, 0), "Start"); });
  cn_lbl = label(t2, "0", &lv_font_montserrat_40);
  lv_obj_t* cb = button(t2, "+1", 150, 56, 0x1d252d, [](lv_event_t*) { cn_n++; char s[12]; snprintf(s, sizeof s, "%d", cn_n); lv_label_set_text(cn_lbl, s); beep_ok(); });
  lv_obj_t* r2 = box(t2, 220, 36); lv_obj_set_flex_flow(r2, LV_FLEX_FLOW_ROW); lv_obj_set_flex_align(r2, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER); (void)cb;
  button(r2, "-1", 80, 32, 0x2b333b, [](lv_event_t*) { if (cn_n > 0) cn_n--; char s[12]; snprintf(s, sizeof s, "%d", cn_n); lv_label_set_text(cn_lbl, s); });
  button(r2, "Reset", 80, 32, 0x2b333b, [](lv_event_t*) { cn_n = 0; lv_label_set_text(cn_lbl, "0"); });
  lt_lbl = label(t3, "Licht", &lv_font_montserrat_28); lt_bar = lv_bar_create(t3); lv_obj_set_size(lt_bar, W - 60, 16); lv_bar_set_range(lt_bar, 0, 100); lv_obj_set_style_bg_color(lt_bar, hex(0xf0b429), LV_PART_INDICATOR);
  label(t3, "Gebruikt de lichtsensor van het bord", &lv_font_montserrat_12, 0x8b95a1);
  app_timer = lv_timer_create(me_update, 50, nullptr);
}

/* ------------------------------------------------------------------ app: Assistent (Claude) */
static lv_obj_t *ai_list, *ai_ta, *ai_wait;
static void ai_bubble(const char* txt, bool user, lv_obj_t** keep) {
  lv_obj_t* row = box(ai_list, W - 8, LV_SIZE_CONTENT); lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW); lv_obj_set_flex_align(row, user ? LV_FLEX_ALIGN_END : LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_t* l = label(row, txt, &lv_font_montserrat_14); lv_obj_set_style_bg_color(l, hex(user ? 0x1a73e8 : 0x1d252d), 0); lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0); lv_obj_set_style_radius(l, 10, 0); lv_obj_set_style_pad_all(l, 6, 0);
  { lv_point_t sz; lv_txt_get_size(&sz, txt, &lv_font_montserrat_14, 0, 0, W - 62, LV_TEXT_FLAG_NONE); lv_obj_set_width(l, sz.x + 14 > W - 48 ? W - 48 : sz.x + 14); lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP); }
  if (keep) *keep = l;
  lv_obj_update_layout(ai_list); lv_obj_scroll_to_y(ai_list, LV_COORD_MAX, LV_ANIM_ON);
}
static void ai_send(lv_event_t*) {
  std::string q = lv_textarea_get_text(ai_ta); if (q.empty() || ai_wait) return;
  ai_bubble(q.c_str(), true, nullptr); lv_textarea_set_text(ai_ta, ""); ai_bubble("...", false, &ai_wait); hal_ai_request(q);
}
static void ai_poll(lv_timer_t*) { std::string out; if (ai_wait && hal_ai_poll(out)) { lv_label_set_text(ai_wait, out.c_str()); ai_wait = nullptr; lv_obj_update_layout(ai_list); lv_obj_scroll_to_y(ai_list, LV_COORD_MAX, LV_ANIM_ON); } }
static void app_ai(lv_obj_t* b) {
  ai_wait = nullptr; ai_ta = make_ta(b, W - 64, 34, "Vraag iets...", true); lv_obj_set_pos(ai_ta, 8, 4);
  lv_obj_add_event_cb(ai_ta, [](lv_event_t*) { ai_send(nullptr); }, LV_EVENT_READY, nullptr);
  lv_obj_t* s = button(b, LV_SYMBOL_RIGHT, 44, 34, 0x1a73e8, ai_send); lv_obj_set_pos(s, W - 52, 4);
  ai_list = box(b, W, H - 30 - 44); lv_obj_set_pos(ai_list, 0, 44); lv_obj_set_flex_flow(ai_list, LV_FLEX_FLOW_COLUMN); lv_obj_add_flag(ai_list, LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_style_pad_all(ai_list, 4, 0); lv_obj_set_style_pad_gap(ai_list, 6, 0);
  ai_bubble("Hoi! Typ hierboven je vraag en druk op de pijl.", false, nullptr);
  app_timer = lv_timer_create(ai_poll, 300, nullptr);
}

/* ------------------------------------------------------------------ app: Instellingen */
static void do_rotate(void*);
static lv_obj_t* srow(lv_obj_t* p, const char* txt) {
  lv_obj_t* r = box(p, W - 16, 34); lv_obj_set_style_bg_color(r, hex(0x141a21), 0); lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0); lv_obj_set_style_radius(r, 8, 0);
  lv_obj_t* l = label(r, txt, &lv_font_montserrat_14); lv_obj_align(l, LV_ALIGN_LEFT_MID, 8, 0); return r;
}
static lv_obj_t* sswitch(lv_obj_t* p, const char* txt, bool on, int* target, bool net) {
  lv_obj_t* r = srow(p, txt); lv_obj_t* s = lv_switch_create(r); lv_obj_set_size(s, 42, 22); lv_obj_align(s, LV_ALIGN_RIGHT_MID, -8, 0); if (on) lv_obj_add_state(s, LV_STATE_CHECKED);
  lv_obj_set_user_data(s, target);
  lv_obj_add_event_cb(s, [](lv_event_t* e) { lv_obj_t* o = lv_event_get_target(e); int* t = (int*)lv_obj_get_user_data(o); *t = lv_obj_has_state(o, LV_STATE_CHECKED); cfg_save(); apply_net(); }, LV_EVENT_VALUE_CHANGED, nullptr);
  (void)net; return s;
}
static lv_obj_t *se_ssid, *se_pass, *se_stat;
static void app_set(lv_obj_t* b) {
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN); lv_obj_set_flex_align(b, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER); lv_obj_add_flag(b, LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_style_pad_all(b, 4, 0); lv_obj_set_style_pad_gap(b, 5, 0);
  lv_obj_t* r = srow(b, "Helderheid"); lv_obj_t* sl = lv_slider_create(r); lv_obj_set_size(sl, W / 2 - 20, 8); lv_obj_align(sl, LV_ALIGN_RIGHT_MID, -12, 0); lv_slider_set_range(sl, 5, 100); lv_slider_set_value(sl, cfg.bright, LV_ANIM_OFF);
  lv_obj_add_event_cb(sl, [](lv_event_t* e) { cfg.bright = lv_slider_get_value(lv_event_get_target(e)); apply_bright(); }, LV_EVENT_VALUE_CHANGED, nullptr); lv_obj_add_event_cb(sl, [](lv_event_t*) { cfg_save(); }, LV_EVENT_RELEASED, nullptr);
  r = srow(b, "Slaapstand na"); lv_obj_t* dd = lv_dropdown_create(r); lv_dropdown_set_options(dd, "15 s\n30 s\n1 min\n2 min\n5 min\nnooit"); lv_obj_set_width(dd, 90); lv_obj_align(dd, LV_ALIGN_RIGHT_MID, -4, 0);
  { int sel = 1; for (int i = 0; i < 6; i++) if (TIMEOUTS[i] == cfg.timeout) sel = i; lv_dropdown_set_selected(dd, sel); }
  lv_obj_add_event_cb(dd, [](lv_event_t* e) { cfg.timeout = TIMEOUTS[lv_dropdown_get_selected(lv_event_get_target(e))]; cfg_save(); }, LV_EVENT_VALUE_CHANGED, nullptr);
  r = srow(b, "Richting"); dd = lv_dropdown_create(r); lv_dropdown_set_options(dd, "Liggend\nStaand"); lv_obj_set_width(dd, 100); lv_obj_align(dd, LV_ALIGN_RIGHT_MID, -4, 0); lv_dropdown_set_selected(dd, cfg.rot);
  lv_obj_add_event_cb(dd, [](lv_event_t* e) { cfg.rot = lv_dropdown_get_selected(lv_event_get_target(e)); cfg_save(); lv_async_call(do_rotate, nullptr); }, LV_EVENT_VALUE_CHANGED, nullptr);
  sswitch(b, "24-uursklok", cfg.h24, &cfg.h24, false); sswitch(b, "Geluid", cfg.sound, &cfg.sound, false); sswitch(b, "Vliegtuigmodus", cfg.air, &cfg.air, true); sswitch(b, "Wifi", cfg.wifi, &cfg.wifi, true);
  se_stat = label(b, "", &lv_font_montserrat_12, 0x8b95a1);
  se_ssid = make_ta(b, W - 16, 34, "Wifi-naam", true); lv_textarea_set_text(se_ssid, hal_wifi_ssid().c_str());
  se_pass = make_ta(b, W - 16, 34, "Wachtwoord", true); lv_textarea_set_password_mode(se_pass, true);
  button(b, "Verbinden", 120, 34, 0x1a73e8, [](lv_event_t*) { hal_wifi_connect(lv_textarea_get_text(se_ssid), lv_textarea_get_text(se_pass)); cfg.wifi = 1; cfg.air = 0; cfg_save(); kb_hide(); });
  lv_obj_t* rs = button(b, "Alles wissen", 120, 34, 0xe0505a, [](lv_event_t* e) { lv_obj_t* o = lv_event_get_target(e); if (!lv_obj_get_user_data(o)) { lv_obj_set_user_data(o, (void*)1); lv_label_set_text(lv_obj_get_child(o, 0), "Zeker weten?"); } else hal_reset_all(); });
  (void)rs; label(b, "Versie 1.0 - ESP32-2432S028", &lv_font_montserrat_10, 0x5b6671);
  app_timer = lv_timer_create([](lv_timer_t*) { char s[96]; snprintf(s, sizeof s, "Wifi: %s", hal_wifi_connected() ? hal_wifi_ssid().c_str() : (cfg.air ? "vliegtuigmodus" : "niet verbonden")); lv_label_set_text(se_stat, s); }, 1000, nullptr);
}

/* ------------------------------------------------------------------ apps openen / sluiten */
static void close_app();
static void back_cb(lv_event_t*) { close_app(); }
static void close_app() {
  if (!appl) return; kb_hide(); if (app_timer) { lv_timer_del(app_timer); app_timer = nullptr; }
  lv_obj_del(appl); appl = nullptr; appbody = nullptr; cur_app = -1; ag_form = nt_form = nullptr; kb_ta = nullptr; ai_wait = nullptr; sw_lbl = lt_bar = lt_lbl = cn_lbl = nullptr;
}
static void open_app(int id) {
  if (appl) return; cur_app = id;
  appl = rect(scr, 0, 0, W, H, 0x0b0f14); lv_obj_t* back = lv_btn_create(appl); lv_obj_set_size(back, 40, 26); lv_obj_set_pos(back, 4, 2); lv_obj_set_style_bg_color(back, hex(0x1d252d), 0); lv_obj_set_style_radius(back, 13, 0); lv_obj_set_style_shadow_width(back, 0, 0);
  lv_obj_center(label(back, LV_SYMBOL_LEFT, &lv_font_montserrat_14)); lv_obj_add_event_cb(back, back_cb, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* t = label(appl, APPTITLE[id], &lv_font_montserrat_16); lv_obj_set_pos(t, 52, 5);
  appbody = box(appl, W, H - 30); lv_obj_set_pos(appbody, 0, 30);
  switch (id) { case A_KLOK: app_klok(appbody); break; case A_AGENDA: app_agenda(appbody); break; case A_WEER: app_weer(appbody); break; case A_CALC: app_calc(appbody); break;
    case A_NOTES: app_notes(appbody); break; case A_TAKEN: app_todo(appbody); break; case A_METEN: app_meten(appbody); break; case A_AI: app_ai(appbody); break; default: app_set(appbody); }
  lv_obj_fade_in(appl, 180, 0);
}

/* ------------------------------------------------------------------ startscherm */
static void tile_cb(lv_event_t* e) { beep_ok(); open_app((int)(intptr_t)lv_event_get_user_data(e)); }
static void build_home() {
  home = box(scr, W, H); lv_obj_set_style_bg_color(home, hex(0x070a12), 0); lv_obj_set_style_bg_grad_color(home, hex(0x1a1440), 0); lv_obj_set_style_bg_grad_dir(home, LV_GRAD_DIR_VER, 0); lv_obj_set_style_bg_opa(home, LV_OPA_COVER, 0);
  lbl_time = label(home, "--:--", &lv_font_montserrat_14); lv_obj_set_pos(lbl_time, 10, 3);
  lbl_net = label(home, LV_SYMBOL_WIFI, &lv_font_montserrat_14, 0x5b6671); lv_obj_align(lbl_net, LV_ALIGN_TOP_RIGHT, -10, 3);
  lv_obj_t* card = rect(home, 8, 24, W - 16, 52, 0x161c26, 12); lv_obj_set_style_bg_opa(card, LV_OPA_80, 0);
  lbl_big = label(card, "--:--", &lv_font_montserrat_28); lv_obj_set_pos(lbl_big, 10, 3); lbl_date = label(card, "", &lv_font_montserrat_12, 0xa8b2bd); lv_obj_set_pos(lbl_date, 10, 35);
  lbl_wx = label(card, "", &lv_font_montserrat_14, 0x4aa8f0); lv_obj_set_style_text_align(lbl_wx, LV_TEXT_ALIGN_RIGHT, 0); lv_obj_align(lbl_wx, LV_ALIGN_RIGHT_MID, -10, 0);
  lv_obj_t* g = box(home, W, H - 82); lv_obj_set_pos(g, 0, 80); lv_obj_set_flex_flow(g, LV_FLEX_FLOW_ROW_WRAP); lv_obj_set_flex_align(g, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START); lv_obj_set_style_pad_row(g, 6, 0);
  for (int i = 0; i < A_COUNT; i++) {
    lv_obj_t* t = box(g, 58, 62); lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE); lv_obj_set_style_transform_zoom(t, 232, LV_STATE_PRESSED);
    lv_obj_t* ic = box(t, 44, 44); lv_obj_align(ic, LV_ALIGN_TOP_MID, 0, 0); lv_obj_set_style_radius(ic, 11, 0); lv_obj_set_style_bg_opa(ic, LV_OPA_COVER, 0); lv_obj_set_style_clip_corner(ic, true, 0); lv_obj_clear_flag(ic, LV_OBJ_FLAG_CLICKABLE);
    make_icon(ic, i); lv_obj_t* l = label(t, APPNAME[i], &lv_font_montserrat_12); lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_event_cb(t, tile_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);
  }
}

/* ------------------------------------------------------------------ bestuurscentrum (omhoog vegen) */
static void cc_close() { if (scrim) { lv_obj_del(scrim); scrim = nullptr; } }
static void do_rotate(void*) { cc_close(); hal_apply_rotation(cfg.rot); ui_rebuild(); }
static void sleep_now();
static void cc_tile(lv_obj_t* p, const char* sym, const char* txt, bool on, int id) {
  lv_obj_t* b = lv_btn_create(p); lv_obj_set_size(b, 52, 50); lv_obj_set_style_radius(b, 12, 0); lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_bg_color(b, hex(0x3a444e), 0); lv_obj_set_style_bg_color(b, hex(0xffffff), LV_STATE_CHECKED); lv_obj_add_flag(b, LV_OBJ_FLAG_CHECKABLE); if (on) lv_obj_add_state(b, LV_STATE_CHECKED);
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN); lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER); lv_obj_set_style_pad_all(b, 2, 0); lv_obj_set_style_pad_gap(b, 1, 0);
  lv_obj_set_style_text_color(b, hex(0xffffff), 0); lv_obj_set_style_text_color(b, hex(0x111111), LV_STATE_CHECKED);
  lv_obj_t* a = lv_label_create(b); lv_label_set_text(a, sym); lv_obj_set_style_text_font(a, &lv_font_montserrat_16, 0); lv_obj_t* l = lv_label_create(b); lv_label_set_text(l, txt); lv_obj_set_style_text_font(l, &lv_font_montserrat_10, 0);
  lv_obj_add_event_cb(b, [](lv_event_t* e) { int id = (int)(intptr_t)lv_event_get_user_data(e); bool on = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);
    if (id == 0) { cfg.air = on; apply_net(); } else if (id == 1) { cfg.wifi = on; apply_net(); } else if (id == 2) { cfg.rot = on ? 1 : 0; cfg_save(); lv_async_call(do_rotate, nullptr); return; }
    else if (id == 3) { cfg.night = on; apply_bright(); } cfg_save(); }, LV_EVENT_VALUE_CHANGED, (void*)(intptr_t)id);
}
static void anim_y(void* o, int32_t v) { lv_obj_set_y((lv_obj_t*)o, (lv_coord_t)v); }
static void cc_open() {
  if (scrim || is_asleep) return; kb_hide();
  scrim = rect(lv_layer_top(), 0, 0, W, H, 0x000000); lv_obj_set_style_bg_opa(scrim, LV_OPA_50, 0); lv_obj_add_flag(scrim, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(scrim, [](lv_event_t*) { cc_close(); }, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* p = lv_obj_create(scrim); lv_obj_remove_style_all(p); lv_obj_set_width(p, W - 12); lv_obj_set_height(p, LV_SIZE_CONTENT); lv_obj_set_style_bg_color(p, hex(0x222830), 0); lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0); lv_obj_set_style_radius(p, 14, 0);
  lv_obj_set_style_pad_all(p, 8, 0); lv_obj_set_style_pad_gap(p, 5, 0); lv_obj_set_flex_flow(p, LV_FLEX_FLOW_ROW_WRAP); lv_obj_set_flex_align(p, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START); lv_obj_clear_flag(p, LV_OBJ_FLAG_SCROLLABLE);
  cc_tile(p, LV_SYMBOL_SHUFFLE, "Vliegtuig", cfg.air, 0); cc_tile(p, LV_SYMBOL_WIFI, "Wifi", cfg.wifi && !cfg.air, 1); cc_tile(p, LV_SYMBOL_REFRESH, "Staand", cfg.rot == 1, 2); cc_tile(p, LV_SYMBOL_EYE_CLOSE, "Nacht", cfg.night, 3);
  lv_obj_t* s = lv_btn_create(p); lv_obj_set_size(s, 52, 50); lv_obj_set_style_radius(s, 12, 0); lv_obj_set_style_shadow_width(s, 0, 0); lv_obj_set_style_bg_color(s, hex(0xe0505a), 0);
  lv_obj_set_flex_flow(s, LV_FLEX_FLOW_COLUMN); lv_obj_set_flex_align(s, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER); label(s, LV_SYMBOL_POWER, &lv_font_montserrat_16); label(s, "Slapen", &lv_font_montserrat_10);
  lv_obj_add_event_cb(s, [](lv_event_t*) { cc_close(); sleep_now(); }, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* sr = box(p, W - 28, 26); lv_obj_t* sl = lv_slider_create(sr); lv_obj_set_width(sl, W - 60); lv_obj_center(sl); lv_slider_set_range(sl, 5, 100); lv_slider_set_value(sl, cfg.bright, LV_ANIM_OFF);
  lv_obj_add_event_cb(sl, [](lv_event_t* e) { cfg.bright = lv_slider_get_value(lv_event_get_target(e)); apply_bright(); }, LV_EVENT_VALUE_CHANGED, nullptr); lv_obj_add_event_cb(sl, [](lv_event_t*) { cfg_save(); }, LV_EVENT_RELEASED, nullptr);
  lv_obj_update_layout(p); int ph = lv_obj_get_height(p); lv_obj_set_pos(p, 6, H);
  lv_anim_t a; lv_anim_init(&a); lv_anim_set_var(&a, p); lv_anim_set_exec_cb(&a, anim_y); lv_anim_set_values(&a, H, H - ph - 6); lv_anim_set_time(&a, 220); lv_anim_set_path_cb(&a, lv_anim_path_ease_out); lv_anim_start(&a);
}
static bool strip_fired = false; static lv_coord_t strip_y0 = 0;
static void strip_cb(lv_event_t* e) {
  lv_event_code_t c = lv_event_get_code(e); lv_point_t p; lv_indev_t* in = lv_indev_get_act(); if (in) lv_indev_get_point(in, &p); else return;
  if (c == LV_EVENT_PRESSED) { strip_y0 = p.y; strip_fired = false; }
  else if (c == LV_EVENT_PRESSING && !strip_fired && strip_y0 - p.y > 22) { strip_fired = true; cc_open(); }
}
static void build_strip() {
  strip = box(lv_layer_top(), W, 18); lv_obj_align(strip, LV_ALIGN_BOTTOM_MID, 0, 0); lv_obj_add_flag(strip, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(strip, strip_cb, LV_EVENT_ALL, nullptr);
  lv_obj_t* bar = rect(strip, 0, 0, 60, 3, 0xffffff, 2); lv_obj_set_style_bg_opa(bar, LV_OPA_40, 0); lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, -2); lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE);
}

/* ------------------------------------------------------------------ slaapstand: ASCII-oog */
static lv_obj_t* eye_lbl; static char* eye_buf = nullptr; static int eye_cols, eye_rows;
static void eye_frame(uint32_t t) {
  float cx = (eye_cols - 1) / 2.f, cy = (eye_rows - 2) / 2.f, a = eye_cols * 0.44f, bmax = eye_rows * 0.30f;
  float ph = fmodf(t / 1000.f, 5.f), blink = ph > 4.6f ? 1.f - fabsf((ph - 4.8f) / 0.2f) : 0.f; if (blink < 0) blink = 0;
  float open = 1.f - 0.92f * blink, b = bmax * open;
  float px = sinf(t / 1700.f) * a * 0.18f, py = cosf(t / 2300.f) * bmax * 0.10f, ri = fminf(a, bmax) * 0.62f, rp = ri * 0.42f; static const char* ramp = " .:-=+*#%@";
  for (int y = 0; y < eye_rows; y++) { for (int x = 0; x < eye_cols; x++) {
      float nx = (x - cx) / a, dy = y - cy, edge = b * (1.f - nx * nx); char ch = ' ';
      if (fabsf(nx) <= 1.f && edge > 0.3f) { float ad = fabsf(dy);
        if (ad > edge) ch = (ad < edge + 1.2f) ? '#' : ' ';
        else { float dx = x - cx - px, dyy = dy - py, d = sqrtf(dx * dx + dyy * dyy);
          if (d < rp) ch = '@'; else if (d < ri) ch = ramp[3 + (int)((d - rp) / (ri - rp) * 4)]; else ch = '.'; } }
      else if (fabsf(nx) <= 1.f && fabsf(dy) < 1.2f) ch = '#';
      eye_buf[y * (eye_cols + 1) + x] = ch; }
    eye_buf[y * (eye_cols + 1) + eye_cols] = '\n'; }
  char tm[16]; fmt_time(tm, sizeof tm); int n = (int)strlen(tm), row = eye_rows - 1, st = (eye_cols - n) / 2; for (int i = 0; i < n; i++) eye_buf[row * (eye_cols + 1) + st + i] = tm[i];
  eye_buf[eye_rows * (eye_cols + 1) - 1] = 0; lv_label_set_text_static(eye_lbl, eye_buf);
}
static void eye_timer(lv_timer_t*) { if (is_asleep && eye_buf) { eye_frame(lv_tick_get()); } }
static void wake_now() { if (!is_asleep) return; is_asleep = false; lv_obj_add_flag(sleepl, LV_OBJ_FLAG_HIDDEN); lv_disp_trig_activity(NULL); }
static void sleep_now() {
  if (is_asleep) return; cc_close(); close_app(); kb_hide(); is_asleep = true; eye_frame(lv_tick_get()); lv_obj_clear_flag(sleepl, LV_OBJ_FLAG_HIDDEN); lv_obj_move_foreground(sleepl);
}
static void build_sleep() {
  sleepl = rect(lv_layer_top(), 0, 0, W, H, 0x000000); lv_obj_add_flag(sleepl, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(sleepl, [](lv_event_t*) { wake_now(); }, LV_EVENT_CLICKED, nullptr);
  eye_cols = W / 8; eye_rows = H / 8; free(eye_buf); eye_buf = (char*)malloc((size_t)(eye_cols + 1) * eye_rows + 1);
  eye_lbl = label(sleepl, "", &lv_font_unscii_8, 0x7ee0a8); lv_obj_set_style_text_letter_space(eye_lbl, 0, 0); lv_obj_set_style_text_line_space(eye_lbl, 0, 0); lv_obj_set_pos(eye_lbl, (W - eye_cols * 8) / 2, 0);
  lv_obj_add_flag(sleepl, LV_OBJ_FLAG_HIDDEN);
}

/* ------------------------------------------------------------------ klok-tik (elke seconde) */
static int tick_n = 0; static std::string fired;
static void global_tick(lv_timer_t*) {
  tick_n++; char b[40];
  if (lbl_time) { fmt_time(b, sizeof b); lv_label_set_text(lbl_time, b); lv_label_set_text(lbl_big, b); fmt_date(b, sizeof b); lv_label_set_text(lbl_date, b);
    lv_obj_set_style_text_color(lbl_net, hex(hal_wifi_connected() ? 0x34c759 : 0x5b6671), 0); lv_label_set_text(lbl_net, cfg.air ? "Vliegtuig " LV_SYMBOL_SHUFFLE : LV_SYMBOL_WIFI);
    if (wx.ok) { snprintf(b, sizeof b, "%d C\n%s", (int)lroundf(wx.temp), wcode(wx.code)); lv_label_set_text(lbl_wx, b); } else lv_label_set_text(lbl_wx, ""); }
  { WeatherData w; if (hal_weather_poll(w)) wx = w; }
  if ((tick_n == 8 || tick_n % 900 == 0) && hal_wifi_connected()) hal_weather_request();
  if (tmr_end && time(NULL) >= tmr_end) { tmr_end = 0; wake_now(); show_alert("Timer klaar!"); }
  struct tm t; if (hal_time(t)) { char key[24]; snprintf(key, sizeof key, "%04d-%02d-%02d %02d:%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min);
    if (fired != key) for (auto& e : ev_load()) if (e.d + " " + e.t == key) { fired = key; wake_now(); show_alert("Agenda: " + e.n); break; } }
  if (alert_o && cfg.sound) hal_beep(120, 880);
  if (!is_asleep && !alert_o && cfg.timeout && (int)lv_disp_get_inactive_time(NULL) > cfg.timeout * 1000 && !(cur_app == A_METEN && sw_run)) sleep_now();
}

/* ------------------------------------------------------------------ opbouwen */
static lv_timer_t *eye_t = nullptr, *gt = nullptr;
static void build_all() {
  scr = lv_scr_act(); W = lv_disp_get_hor_res(NULL); H = lv_disp_get_ver_res(NULL); lv_obj_set_style_bg_color(scr, hex(0x000000), 0); lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  appl = appbody = nullptr; scrim = nullptr; alert_o = nullptr; kb_ta = nullptr; ag_form = nt_form = nullptr; cur_app = -1;
  build_home(); build_strip();
  kb = lv_keyboard_create(lv_layer_top()); lv_obj_set_size(kb, W, H * 45 / 100); lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0); lv_obj_set_style_text_font(kb, &lv_font_montserrat_14, LV_PART_ITEMS); lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_event_cb(kb, kb_cb, LV_EVENT_ALL, nullptr);
  build_sleep();
}
void ui_rebuild() {
  if (app_timer) { lv_timer_del(app_timer); app_timer = nullptr; }
  lv_obj_clean(lv_layer_top()); lv_obj_clean(lv_scr_act()); bool was = is_asleep; is_asleep = false; build_all(); if (was) sleep_now(); global_tick(nullptr);
}
void ui_init() {
  cfg_load(); apply_bright(); apply_net(); build_all();
  if (!eye_t) eye_t = lv_timer_create(eye_timer, 110, nullptr); if (!gt) gt = lv_timer_create(global_tick, 1000, nullptr);
  global_tick(nullptr);
}
