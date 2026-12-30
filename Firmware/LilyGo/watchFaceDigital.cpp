#include <lvgl.h>
#include <LilyGoLib.h>
#include <cmath>

#include "watchFace.h"
#include "dataCollection.h"
#include "icons.h"
#include "accellData.h"
#include "alertData.h"
#include "powerData.h"
#include "locationData.h"
#include "weatherData.h"
#include "config.h"
#include "settings.h"
#include "timerEvent.h"
#include "watchFaceDigital.h"

extern lv_color_t color_bg;
extern lv_color_t color_text;

static lv_obj_t *screen;

extern lv_style_t styleMicro;
extern lv_style_t styleSmall;
extern lv_style_t styleMedium;
extern lv_style_t styleLarge;

void drawTime(tm timeinfo) {
  // Create a label on the active screen
  lv_obj_t *label = lv_label_create(screen);

  // Assign the style to the label
  lv_obj_add_style(label, &styleLarge, LV_PART_MAIN);

  // position the label
  lv_obj_align(label, LV_ALIGN_TOP_LEFT, 10, 5);

  // set text color according to schema
  lv_obj_set_style_text_color(label, GetTheme(THEME_TIME_DATA), 0);

  char buf[6];
  snprintf(buf, sizeof(buf), "%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min);
  lv_label_set_text(label, buf);
}

void drawDate(tm timeinfo) {
  const char *month_names[] = {
    "Jan", "Feb", "Mar", "Apr",
    "May", "Jun", "Jul", "Aug",
    "Sep", "Oct", "Nov", "Dec"
  };

  const char *weekday_names[] = {
    "Sunday", "Monday", "Tuesday", "Wednesday",
    "Thursday", "Friday", "Saturday"
  };

  lv_obj_t *labelDay = lv_label_create(screen);
  lv_obj_t *labelMonth = lv_label_create(screen);
  lv_obj_t *labelDayWeek = lv_label_create(screen);

  lv_obj_add_style(labelDay, &styleMedium, LV_PART_MAIN);
  lv_obj_add_style(labelMonth, &styleSmall, LV_PART_MAIN);
  lv_obj_add_style(labelDayWeek, &styleMicro, LV_PART_MAIN);

  lv_obj_set_style_text_color(labelDay, GetTheme(THEME_DATE_DATA), 0);
  lv_obj_set_style_text_color(labelMonth, GetTheme(THEME_DATE_DATA), 0);
  lv_obj_set_style_text_color(labelDayWeek, GetTheme(THEME_DATE_DATA), 0);

  char buf[4];
  int day = timeinfo.tm_mday;  // 1–31
  snprintf(buf, sizeof(buf), "%d", day);
  lv_label_set_text(labelDay, buf);

  int month = timeinfo.tm_mon;  // 0–11
  lv_label_set_text(labelMonth, month_names[month]);

  int wday = timeinfo.tm_wday;  // 0–6
  lv_label_set_text(labelDayWeek, weekday_names[wday]);

  lv_obj_align(labelDayWeek, LV_ALIGN_TOP_LEFT, 10, 68);
  lv_obj_align(labelDay, LV_ALIGN_TOP_RIGHT, -180, 93);
  lv_obj_align(labelMonth, LV_ALIGN_TOP_LEFT, 65, 95);
}

void drawDigitalClock(tm timeinfo) {
  Serial.printf("Digital -> hour:%d minute:%d\n", timeinfo.tm_hour, timeinfo.tm_min);

  screen = lv_screen_active();

  drawDate(timeinfo);
  drawTime(timeinfo);
}
