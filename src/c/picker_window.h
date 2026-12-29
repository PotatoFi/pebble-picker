// SPDX-FileCopyrightText: 2024 Google LLC
// SPDX-License-Identifier: Apache-2.0
//
// A full-screen picker. From top to bottom:
//   status_bar   the clock
//   label        the text above the picker
//   picker       a time, a number, or a duration
//   information  the text below the picker, usually a preview of the result

#pragma once

#include <pebble.h>

#define PICKER_INFORMATION_LENGTH 64

typedef struct picker_window picker_window;

typedef enum picker_type {
  picker_type_time,    // hour and minute, with AM/PM if needed
  picker_type_number,  // a whole number from min to max
  picker_type_duration,  // hours, minutes and seconds, under 24 hours
} picker_type;

typedef struct picker_result {
  int hour;    // picker_type_time: 0 to 23, also on a 12h watch
  int minute;  // picker_type_time: 0 to 59
  int number;  // picker_type_number
  int duration;  // picker_type_duration: total seconds, 0 to 86399
} picker_result;

typedef struct picker_config {
  picker_type type;
  picker_result start;  // the value shown first
  int min;              // picker_type_number only
  int max;              // picker_type_number only

  // Text and color
  // Any string may be left out
  // They must outlive the picker
  const char *label;               // above the picker
  const char *information_header;  // below the picker
  const char *information_body;    // below the header
  GColor color;                    // selected field color

  void *context;  // passed to both callbacks

  // Optional, for information that changes with the value, such as a preview of
  // the result. Called with both buffers holding the strings above; overwrite
  // either one.
  void (*get_information)(const picker_result *result, char *information_header,
                          char *information_body, size_t size, void *context);
  // Select was pressed on the last field.
  void (*complete)(const picker_result *result, void *context);
} picker_config;

// The config is copied, but not the strings it points to. The picker keeps its
// value until it is destroyed.
picker_window *picker_window_create(const picker_config *config);
void picker_window_destroy(picker_window *picker);
void picker_window_push(picker_window *picker, bool animated);
