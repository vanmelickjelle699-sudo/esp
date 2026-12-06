// ESP32-2432S028 (CYD): scherm + aanraking + LVGL aan elkaar knopen.
#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <lvgl.h>
#include "hal.h"
#include "ui.h"

void hal_init();   // in hal_esp.cpp

// ---- aanraking: pas deze waarden aan als de aanraking verkeerd/gespiegeld is ----
#define TOUCH_X_MIN 200
#define TOUCH_X_MAX 3700
#define TOUCH_Y_MIN 240
#define TOUCH_Y_MAX 3800
#define TOUCH_MIN_PRESSURE 200

static TFT_eSPI tft;
static SPIClass touchSPI(VSPI);
static XPT2046_Touchscreen ts(33, 36);       // CS, IRQ
static lv_disp_draw_buf_t draw_buf;
static lv_color_t buf1[320 * 30];
static lv_disp_drv_t disp_drv;
static lv_disp_t* disp;
static int scr_w = 320, scr_h = 240;

static void flush_cb(lv_disp_drv_t* d, const lv_area_t* a, lv_color_t* c) {
  uint32_t w = a->x2 - a->x1 + 1, h = a->y2 - a->y1 + 1;
  tft.startWrite(); tft.setAddrWindow(a->x1, a->y1, w, h); tft.pushColors((uint16_t*)&c->full, w * h, true); tft.endWrite();
  lv_disp_flush_ready(d);
}
static void touch_cb(lv_indev_drv_t*, lv_indev_data_t* data) {
  if (ts.tirqTouched() && ts.touched()) {
    TS_Point p = ts.getPoint();
    if (p.z >= TOUCH_MIN_PRESSURE) {
      int x = map(p.x, TOUCH_X_MIN, TOUCH_X_MAX, 0, scr_w), y = map(p.y, TOUCH_Y_MIN, TOUCH_Y_MAX, 0, scr_h);
      data->point.x = constrain(x, 0, scr_w - 1); data->point.y = constrain(y, 0, scr_h - 1); data->state = LV_INDEV_STATE_PRESSED; return;
    }
  }
  data->state = LV_INDEV_STATE_RELEASED;
}

void hal_apply_rotation(int rot) {               // 0 = liggend, 1 = staand
  int r = rot ? 0 : 1; tft.setRotation(r); ts.setRotation(r); tft.fillScreen(TFT_BLACK);
  scr_w = rot ? 240 : 320; scr_h = rot ? 320 : 240;
  disp_drv.hor_res = scr_w; disp_drv.ver_res = scr_h; if (disp) lv_disp_drv_update(disp, &disp_drv);
}

void setup() {
  Serial.begin(115200);
  hal_init();
  tft.init(); tft.fillScreen(TFT_BLACK);
  touchSPI.begin(25, 39, 32, 33); ts.begin(touchSPI);
  lv_init();
  lv_disp_draw_buf_init(&draw_buf, buf1, NULL, 320 * 30);
  lv_disp_drv_init(&disp_drv); disp_drv.flush_cb = flush_cb; disp_drv.draw_buf = &draw_buf; disp_drv.hor_res = 320; disp_drv.ver_res = 240;
  disp = lv_disp_drv_register(&disp_drv);
  hal_apply_rotation(hal_geti("rot", 0));
  static lv_indev_drv_t indev; lv_indev_drv_init(&indev); indev.type = LV_INDEV_TYPE_POINTER; indev.read_cb = touch_cb; lv_indev_drv_register(&indev);
  ui_init();
}

void loop() {
  static uint32_t last = millis(); uint32_t now = millis(); lv_tick_inc(now - last); last = now;
  lv_timer_handler();
  delay(5);
}
