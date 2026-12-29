// SPDX-License-Identifier: Apache-2.0
//
// Demo app which shows the time picker by default, or the number or duration
// picker by changing what code is commented out.
//
// Everything in this file belongs to the app. The picker itself is in
// picker_window.c and picker_window.h.

#include "picker_window.h"

// Time Picker

// Time Picker app App Code (runs outside of the picker)

#define SMART_ALARM_RANGE_MIN 30
#define MIN_PER_DAY (24 * 60)

static void prv_format_time(char *buffer, size_t size, int minute_of_day) {
  const int hour = minute_of_day / 60;
  const int minute = minute_of_day % 60;
  if (clock_is_24h_style()) {
    snprintf(buffer, size, "%d:%02d", hour, minute);
  } else {
    snprintf(buffer, size, "%d:%02d %s", (hour % 12) ? hour % 12 : 12, minute,
             (hour < 12) ? "AM" : "PM");
  }
}

// Called as the time changes, showing th range around the picked time
static void prv_time_get_information(const picker_result *result, char *information_header,
                                     char *information_body, size_t size, void *context) {
  const int end = result->hour * 60 + result->minute;
  const int start = (end - SMART_ALARM_RANGE_MIN + MIN_PER_DAY) % MIN_PER_DAY;

  char start_text[20];
  char end_text[20];
  prv_format_time(start_text, sizeof(start_text), start);
  prv_format_time(end_text, sizeof(end_text), end);

  snprintf(information_body, size, "%s - %s", start_text, end_text);
}

// Called when the user finishes, so you can do something with the result
static void prv_time_complete(const picker_result *result, void *context) {
  APP_LOG(APP_LOG_LEVEL_INFO, "Picked %d:%02d", result->hour, result->minute);
  window_stack_pop(true);
}

// Time Picker Setup

__attribute__((unused))  // only one of the three is used
static picker_window *prv_create_time_picker(void) {
  const time_t now = time(NULL);
  const struct tm *local = localtime(&now);

  return picker_window_create(&(picker_config) {
    .type = picker_type_time,
    .start = { .hour = local->tm_hour, .minute = local->tm_min },
    .label = "Set Alarm",
    .information_header = "Wake up between",
    .color = GColorPictonBlue,
    .get_information = prv_time_get_information,
    .complete = prv_time_complete,
  });
}

// Number Picker (not shown by default)

// Number Picker App Code (runs outside of the picker)

// Example called as the number changes, doubles the picked number
static void prv_number_get_information(const picker_result *result, char *information_header,
                                       char *information_body, size_t size, void *context) {
  snprintf(information_body, size, "%d", 2 * result->number);
}

// Called when the user finished picking a number
static void prv_number_complete(const picker_result *result, void *context) {
  APP_LOG(APP_LOG_LEVEL_INFO, "Picked %d", result->number);
  window_stack_pop(true);
}

// Number Picker Setup

__attribute__((unused))  // only one of the three is used
static picker_window *prv_create_number_picker(void) {
  return picker_window_create(&(picker_config) {
    .type = picker_type_number,
    .start = { .number = 95 },
    .min = 0,
    .max = 10000,
    .label = "Choose Amount",
    .information_header = "Twice that is",
    .color = GColorJaegerGreen,
    .get_information = prv_number_get_information,
    .complete = prv_number_complete,
  });
}

// Duration Picker (not shown by default)

// Duration Picker App Code (runs outside of the picker)

// Called as the duration changes, showing it in seconds
static void prv_duration_get_information(const picker_result *result, char *information_header,
                                         char *information_body, size_t size, void *context) {
  snprintf(information_body, size, "%d", result->duration);
}

// Called when the user finished picking a duration
static void prv_duration_complete(const picker_result *result, void *context) {
  APP_LOG(APP_LOG_LEVEL_INFO, "Picked %d seconds", result->duration);
  window_stack_pop(true);
}

// Duration Picker Setup

__attribute__((unused))  // only one of the three is used
static picker_window *prv_create_duration_picker(void) {
  return picker_window_create(&(picker_config) {
    .type = picker_type_duration,
    .start = { .duration = 5 * SECONDS_PER_MINUTE },
    .label = "Set Timer",
    .information_header = "Total seconds",
    .color = GColorJaegerGreen,
    .get_information = prv_duration_get_information,
    .complete = prv_duration_complete,
  });
}

// Example App

int main(void) {
  //picker_window *picker = prv_create_time_picker();
  picker_window *picker = prv_create_number_picker();
  //picker_window *picker = prv_create_duration_picker();

  picker_window_push(picker, true);
  app_event_loop();
  picker_window_destroy(picker);
}
