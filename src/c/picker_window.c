// SPDX-FileCopyrightText: 2024 Google LLC
// SPDX-License-Identifier: Apache-2.0
//
// Adapted from PebbleOS selection_layer.c and time_selection_window.c to use
// only the public SDK. Adds backward movement and faster stepping while held.

#include "picker_window.h"

// Layout
//
// See "Layout" in the README. The fields are at fixed positions. The text above
// and below them is positioned from its measured height.
//
// The numbers after each font are its line height and the blank space above its
// capitals and digits.

#if defined(PBL_PLATFORM_EMERY) || defined(PBL_PLATFORM_GABBRO)
// High resolution

#define LABEL_FONT FONT_KEY_GOTHIC_24_BOLD
#define LABEL_FONT_SIZE 24
#define LABEL_FONT_TOP 10

// In the firmware but not listed in the SDK, so named by its string
#define CELL_FONT "RESOURCE_ID_GOTHIC_36_BOLD"
#define CELL_FONT_SIZE 36
#define CELL_FONT_TOP 14

#define INFORMATION_HEADER_FONT FONT_KEY_GOTHIC_18_BOLD
#define INFORMATION_HEADER_FONT_SIZE 18
#define INFORMATION_HEADER_FONT_TOP 7

#define INFORMATION_BODY_FONT FONT_KEY_GOTHIC_24_BOLD
#define INFORMATION_BODY_FONT_SIZE 24
#define INFORMATION_BODY_FONT_TOP 10

#else
// Low resolution

#define LABEL_FONT FONT_KEY_GOTHIC_18_BOLD
#define LABEL_FONT_SIZE 18
#define LABEL_FONT_TOP 7

#define CELL_FONT FONT_KEY_GOTHIC_28_BOLD
#define CELL_FONT_SIZE 28
#define CELL_FONT_TOP 10

#define INFORMATION_HEADER_FONT FONT_KEY_GOTHIC_14_BOLD
#define INFORMATION_HEADER_FONT_SIZE 14
#define INFORMATION_HEADER_FONT_TOP 5

#define INFORMATION_BODY_FONT FONT_KEY_GOTHIC_18_BOLD
#define INFORMATION_BODY_FONT_SIZE 18
#define INFORMATION_BODY_FONT_TOP 7

#endif

#if defined(PBL_PLATFORM_CHALK)
// Small round: 180x180
#define CELL_WIDTH 40
#define CELL_AM_PM_WIDTH 50
#define CELL_HEIGHT 40
#define CELL_PADDING 4
#define CELL_CORNER_RADIUS 19
#define CELL_CORNERS GCornersAll
#define PICKER_Y 70       // (180 - CELL_HEIGHT) / 2
#define TEXT_INSET 16       // left and right margin of the text

#elif defined(PBL_PLATFORM_EMERY)
// Large rectangle: 200x228
#define CELL_WIDTH 56
#define CELL_AM_PM_WIDTH 56
#define CELL_HEIGHT 54
#define CELL_PADDING 6
#define CELL_CORNER_RADIUS 1
#define CELL_CORNERS GCornerNone
#define PICKER_Y 87       // (228 - CELL_HEIGHT) / 2
#define TEXT_INSET 0       // left and right margin of the text

#elif defined(PBL_PLATFORM_GABBRO)
// Large round: 260x260
#define CELL_WIDTH 56
#define CELL_AM_PM_WIDTH 56
#define CELL_HEIGHT 54
#define CELL_PADDING 6
#define CELL_CORNER_RADIUS 26
#define CELL_CORNERS GCornersAll
#define PICKER_Y 103       // (260 - CELL_HEIGHT) / 2
#define TEXT_INSET 24       // left and right margin of the text

#else
// Small rectange: 144x168
#define CELL_WIDTH 40
#define CELL_AM_PM_WIDTH 40
#define CELL_HEIGHT 34
#define CELL_PADDING 4
#define CELL_CORNER_RADIUS 1
#define CELL_CORNERS GCornerNone
#define PICKER_Y 67       // (168 - CELL_HEIGHT) / 2
#define TEXT_INSET 0       // left and right margin of the text

#endif

// Text wraps to at most this many lines
#define TEXT_MAX_LINES 2

#define INACTIVE_COLOR GColorDarkGray
#define TEXT_COLOR GColorWhite

// A field widens to keep at least this much space around its text, in total
#define CELL_TEXT_MARGIN PBL_IF_ROUND_ELSE(20, 16)

// Time fields, in order. A number has a single field.
#define FIELD_HOUR 0
#define FIELD_MINUTE 1
#define FIELD_AM_PM 2
// Duration fields start with the same hour and minute
#define FIELD_SECOND 2
#define FIELD_TEXT_LENGTH 12  // the longest int and the terminator

// Behavior and animation timing

#define REPEAT_INTERVAL_MS 100
#define FAST_STEP_AFTER_REPEATS 10
#define FAST_STEP 2

#define BUMP_TEXT_DURATION_MS 107
#define BUMP_SETTLE_DURATION_MS 214
#define SETTLE_HEIGHT_DIFF 6
#define SLIDE_DURATION_MS 107
#define SLIDE_SETTLE_DURATION_MS 179

struct picker_window {
  picker_config config;

  Window *window;
  StatusBarLayer *status_bar;
  TextLayer *label_layer;
  TextLayer *information_header_layer;
  TextLayer *information_body_layer;
  Layer *cells_layer;

  char information_header[PICKER_INFORMATION_LENGTH];
  char information_body[PICKER_INFORMATION_LENGTH];

  picker_result result;
  int num_fields;
  int selected;
  int number_width;  // picker_type_number, measured when the value changes

  // Value change ("bump") animation
  Animation *bump_animation;
  int pending_delta;    // applied when the text reaches the cell edge
  bool bump_is_upwards;
  int bump_text_progress;    // 0 to 100
  int bump_settle_progress;  // 0 to 100

  // Field change ("slide") animation
  Animation *slide_animation;
  int pending_move;     // -1 or +1 while sliding
  int slide_direction;
  int slide_progress;         // 0 to 100
  int slide_settle_progress;  // 100 to 0
};

static int prv_percent(AnimationProgress progress) {
  return (100 * progress) / ANIMATION_NORMALIZED_MAX;
}

// ---------------------------------------------------------------------------
// Value

static int prv_wrap(int64_t value, int min, int max) {
  const int64_t range = (int64_t)max - min + 1;
  return (int)((((value - min) % range) + range) % range + min);
}

static void prv_get_field_text(const picker_window *picker, int field, char *buffer,
                               size_t size) {
  if (picker->config.type == picker_type_number) {
    snprintf(buffer, size, "%d", picker->result.number);
  } else if (picker->config.type == picker_type_duration) {
    const int duration = picker->result.duration;
    const int part = (field == FIELD_HOUR)     ? duration / SECONDS_PER_HOUR
                     : (field == FIELD_MINUTE) ? (duration / SECONDS_PER_MINUTE) % 60
                                               : duration % SECONDS_PER_MINUTE;
    snprintf(buffer, size, "%02d", part);
  } else if (field == FIELD_HOUR) {
    int hour = picker->result.hour;
    if (!clock_is_24h_style()) {
      hour = (hour % 12) ? hour % 12 : 12;
    }
    snprintf(buffer, size, "%02d", hour);
  } else if (field == FIELD_MINUTE) {
    snprintf(buffer, size, "%02d", picker->result.minute);
  } else {
    snprintf(buffer, size, "%s", (picker->result.hour < 12) ? "AM" : "PM");
  }
}

// Steps one field of a duration. It wraps without carrying into its neighbor.
static int prv_step_duration(int duration, int field, int delta) {
  const int unit = (field == FIELD_HOUR)     ? SECONDS_PER_HOUR
                   : (field == FIELD_MINUTE) ? SECONDS_PER_MINUTE
                                             : 1;
  const int count = (field == FIELD_HOUR) ? 24 : 60;
  const int part = (duration / unit) % count;
  return duration + (prv_wrap(part + delta, 0, count - 1) - part) * unit;
}

static void prv_step_result(picker_window *picker, int delta) {
  picker_result *result = &picker->result;
  if (picker->config.type == picker_type_number) {
    result->number = prv_wrap((int64_t)result->number + delta, picker->config.min,
                             picker->config.max);
  } else if (picker->config.type == picker_type_duration) {
    result->duration = prv_step_duration(result->duration, picker->selected, delta);
  } else if (picker->selected == FIELD_HOUR) {
    result->hour = prv_wrap(result->hour + delta, 0, 23);
  } else if (picker->selected == FIELD_MINUTE) {
    result->minute = prv_wrap(result->minute + delta, 0, 59);
  } else {
    result->hour = (result->hour + 12) % 24;  // any step switches AM and PM
  }
}

// Text placement

// Number of lines the text takes, 0 if it is empty
static int prv_line_count(const char *text, const char *font_key, int font_size, int width) {
  if (!text[0]) {
    return 0;
  }
  const GSize size = graphics_text_layout_get_content_size(
      text, fonts_get_system_font(font_key), GRect(0, 0, width, TEXT_MAX_LINES * font_size),
      GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter);
  const int lines = size.h / font_size;
  return (lines < 1) ? 1 : lines;
}

static void prv_set_text_frame(TextLayer *text_layer, int y, int width, int lines,
                               int font_size) {
  // The extra half line leaves room for descenders
  layer_set_frame(text_layer_get_layer(text_layer),
                  GRect(TEXT_INSET, y, width, lines * font_size + font_size / 2));
}

static int prv_text_width(const picker_window *picker) {
  return layer_get_bounds(window_get_root_layer(picker->window)).size.w - 2 * TEXT_INSET;
}

// Centered between the status bar and the top of the fields
static void prv_place_label(picker_window *picker) {
  const int center = (STATUS_BAR_LAYER_HEIGHT + PICKER_Y) / 2;
  const int width = prv_text_width(picker);
  const int lines = prv_line_count(picker->config.label, LABEL_FONT, LABEL_FONT_SIZE, width);
  // From the top of the first line's capitals to the last baseline
  const int visible = lines * LABEL_FONT_SIZE - LABEL_FONT_TOP;

  prv_set_text_frame(picker->label_layer, center - visible / 2 - LABEL_FONT_TOP, width, lines,
                     LABEL_FONT_SIZE);
}

// The header and body are centered as one block between the bottom of the fields
// and the bottom of the screen. Round screens keep a margin there the height of
// the status bar, to match the top.
static void prv_place_information(picker_window *picker) {
  const int screen_height = layer_get_bounds(window_get_root_layer(picker->window)).size.h;
  const int bottom = screen_height - PBL_IF_ROUND_ELSE(STATUS_BAR_LAYER_HEIGHT, 0);
  const int center = (PICKER_Y + CELL_HEIGHT + bottom) / 2;
  const int width = prv_text_width(picker);

  const int header_lines = prv_line_count(picker->information_header, INFORMATION_HEADER_FONT,
                                          INFORMATION_HEADER_FONT_SIZE, width);
  const int body_lines = prv_line_count(picker->information_body, INFORMATION_BODY_FONT,
                                        INFORMATION_BODY_FONT_SIZE, width);
  const int header_height = header_lines * INFORMATION_HEADER_FONT_SIZE;
  const int body_height = body_lines * INFORMATION_BODY_FONT_SIZE;

  const int first_top = header_lines ? INFORMATION_HEADER_FONT_TOP : INFORMATION_BODY_FONT_TOP;
  const int visible = header_height + body_height - first_top;
  const int y = center - visible / 2 - first_top;

  prv_set_text_frame(picker->information_header_layer, y, width, header_lines,
                     INFORMATION_HEADER_FONT_SIZE);
  prv_set_text_frame(picker->information_body_layer, y + header_height, width, body_lines,
                     INFORMATION_BODY_FONT_SIZE);
}

// A number's field grows with its digits, up to the width of the screen
static int prv_measure_number_width(const picker_window *picker) {
  char text[FIELD_TEXT_LENGTH];
  prv_get_field_text(picker, 0, text, sizeof(text));
  const int screen_width = layer_get_bounds(window_get_root_layer(picker->window)).size.w;
  const GSize size = graphics_text_layout_get_content_size(
      text, fonts_get_system_font(CELL_FONT), GRect(0, 0, 2 * screen_width, CELL_HEIGHT),
      GTextOverflowModeFill, GTextAlignmentCenter);
  const int width = size.w + CELL_TEXT_MARGIN;
  if (width > screen_width) {
    return screen_width;
  }
  return (width > CELL_WIDTH) ? width : CELL_WIDTH;
}

static void prv_update_number_width(picker_window *picker) {
  if (picker->config.type == picker_type_number) {
    picker->number_width = prv_measure_number_width(picker);
  }
}

static void prv_update_information(picker_window *picker) {
  snprintf(picker->information_header, PICKER_INFORMATION_LENGTH, "%s",
           picker->config.information_header);
  snprintf(picker->information_body, PICKER_INFORMATION_LENGTH, "%s",
           picker->config.information_body);
  if (picker->config.get_information) {
    picker->config.get_information(&picker->result, picker->information_header,
                                   picker->information_body,
                                   PICKER_INFORMATION_LENGTH,
                                   picker->config.context);
  }
  text_layer_set_text(picker->information_header_layer, picker->information_header);
  text_layer_set_text(picker->information_body_layer, picker->information_body);
  prv_place_information(picker);
}

static void prv_step(picker_window *picker, int delta) {
  prv_step_result(picker, delta);
  prv_update_number_width(picker);
  prv_update_information(picker);
  layer_mark_dirty(picker->cells_layer);
}

static void prv_apply_pending_delta(picker_window *picker) {
  if (picker->pending_delta) {
    const int delta = picker->pending_delta;
    picker->pending_delta = 0;
    prv_step(picker, delta);
  }
}

static void prv_apply_pending_move(picker_window *picker) {
  picker->selected += picker->pending_move;
  picker->pending_move = 0;
}

// Jump to the end state of any running animation
static void prv_finish_animations(picker_window *picker) {
  prv_apply_pending_delta(picker);
  prv_apply_pending_move(picker);
  animation_unschedule(picker->bump_animation);
  animation_unschedule(picker->slide_animation);
  picker->bump_text_progress = 0;
  picker->bump_settle_progress = 0;
  picker->slide_progress = 0;
  picker->slide_settle_progress = 0;
  layer_mark_dirty(picker->cells_layer);
}

// Drawing

static int prv_cell_width(const picker_window *picker, int index) {
  if (picker->config.type == picker_type_number) {
    return picker->number_width;
  }
  if (picker->config.type == picker_type_time && index == FIELD_AM_PM) {
    return CELL_AM_PM_WIDTH;
  }
  return CELL_WIDTH;
}

// The fields are centered horizontally as a group
static int prv_cell_x(const picker_window *picker, int width, int index) {
  int total = -CELL_PADDING;
  int offset = 0;
  for (int i = 0; i < picker->num_fields; i++) {
    total += prv_cell_width(picker, i) + CELL_PADDING;
    if (i < index) {
      offset += prv_cell_width(picker, i) + CELL_PADDING;
    }
  }
  return (width - total) / 2 + offset;
}

// Extra cell height while a value change settles
static int prv_bump_offset(const picker_window *picker) {
  if (!picker->bump_settle_progress) {
    return 0;
  }
  return SETTLE_HEIGHT_DIFF - (SETTLE_HEIGHT_DIFF * picker->bump_settle_progress) / 100;
}

static void prv_fill_cell(GContext *ctx, GRect rect, GColor color) {
  graphics_context_set_fill_color(ctx, color);
  graphics_fill_rect(ctx, rect, CELL_CORNER_RADIUS, CELL_CORNERS);
}

static void prv_draw_backgrounds(picker_window *picker, GContext *ctx, int width) {
  for (int i = 0; i < picker->num_fields; i++) {
    const bool selected = (i == picker->selected);
    GRect rect = GRect(prv_cell_x(picker, width, i), 0, prv_cell_width(picker, i), CELL_HEIGHT);
    if (selected) {
      // Going up, the top jumps and the bottom stays; going down, the reverse
      rect.size.h += prv_bump_offset(picker);
      if (picker->bump_is_upwards) {
        rect.origin.y -= prv_bump_offset(picker);
      }
    }
    const bool highlighted = selected && !picker->slide_progress;
    prv_fill_cell(ctx, rect, highlighted ? picker->config.color : INACTIVE_COLOR);
  }
}

// The highlight moving to a neighbor, overshooting by the cell padding
static void prv_draw_slide(picker_window *picker, GContext *ctx, int width) {
  const int start = prv_cell_x(picker, width, picker->selected);
  const int from = prv_cell_width(picker, picker->selected);
  const int to = prv_cell_width(picker, picker->selected + picker->slide_direction);
  const int distance = (picker->slide_direction > 0) ? from + CELL_PADDING
                                                     : to + 2 * CELL_PADDING;
  const int x = start + picker->slide_direction * (distance * picker->slide_progress) / 100;
  const int cell_width = from + ((to - from + CELL_PADDING) * picker->slide_progress) / 100;
  prv_fill_cell(ctx, GRect(x, 0, cell_width, CELL_HEIGHT), picker->config.color);
}

// The overshoot receding after a slide
static void prv_draw_slide_settle(picker_window *picker, GContext *ctx, int width) {
  const int extra = (CELL_PADDING * picker->slide_settle_progress) / 100;
  int x = prv_cell_x(picker, width, picker->selected);
  if (picker->slide_direction < 0) {
    x -= extra;
  }
  prv_fill_cell(ctx, GRect(x, 0, prv_cell_width(picker, picker->selected) + extra, CELL_HEIGHT),
                picker->config.color);
}

static void prv_draw_text(picker_window *picker, GContext *ctx, int width) {
  const GFont font = fonts_get_system_font(CELL_FONT);
  graphics_context_set_text_color(ctx, TEXT_COLOR);

  for (int i = 0; i < picker->num_fields; i++) {
    char text[FIELD_TEXT_LENGTH];
    prv_get_field_text(picker, i, text, sizeof(text));

    const bool selected = (i == picker->selected);
    const int height = CELL_HEIGHT + (selected ? prv_bump_offset(picker) : 0);
    int y = (height / 2) - ((CELL_FONT_SIZE - CELL_FONT_TOP) / 2) - CELL_FONT_TOP;
    if (selected) {
      if (picker->bump_is_upwards) {
        y -= prv_bump_offset(picker);
      }
      const int travel = (picker->bump_text_progress * CELL_FONT_TOP) / 100;
      y += picker->bump_is_upwards ? -travel : travel;
    }

    graphics_draw_text(ctx, text, font,
                       GRect(prv_cell_x(picker, width, i), y, prv_cell_width(picker, i), height),
                       GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  }
}

static void prv_cells_update_proc(Layer *layer, GContext *ctx) {
  picker_window *picker = *(picker_window **)layer_get_data(layer);
  const int width = layer_get_bounds(layer).size.w;

  prv_draw_backgrounds(picker, ctx, width);
  if (picker->slide_progress) {
    prv_draw_slide(picker, ctx, width);
  }
  if (picker->slide_settle_progress) {
    prv_draw_slide_settle(picker, ctx, width);
  }
  prv_draw_text(picker, ctx, width);
}

// Animations

static void prv_bump_text_update(Animation *animation, const AnimationProgress progress) {
  picker_window *picker = animation_get_context(animation);
  picker->bump_text_progress = prv_percent(progress);
  layer_mark_dirty(picker->cells_layer);
}

static void prv_bump_text_stopped(Animation *animation, bool finished, void *context) {
  picker_window *picker = context;
  if (finished) {
    picker->bump_text_progress = 0;
    prv_apply_pending_delta(picker);
  }
}

static void prv_bump_settle_update(Animation *animation, const AnimationProgress progress) {
  picker_window *picker = animation_get_context(animation);
  picker->bump_settle_progress = prv_percent(progress);
  layer_mark_dirty(picker->cells_layer);
}

static void prv_bump_settle_stopped(Animation *animation, bool finished, void *context) {
  picker_window *picker = context;
  picker->bump_settle_progress = 0;
}

static void prv_slide_update(Animation *animation, const AnimationProgress progress) {
  picker_window *picker = animation_get_context(animation);
  picker->slide_progress = prv_percent(progress);
  layer_mark_dirty(picker->cells_layer);
}

static void prv_slide_stopped(Animation *animation, bool finished, void *context) {
  picker_window *picker = context;
  if (finished) {
    picker->slide_progress = 0;
    prv_apply_pending_move(picker);
  }
}

static void prv_slide_settle_update(Animation *animation, const AnimationProgress progress) {
  picker_window *picker = animation_get_context(animation);
  picker->slide_settle_progress = 100 - prv_percent(progress);
  layer_mark_dirty(picker->cells_layer);
}

static void prv_slide_settle_stopped(Animation *animation, bool finished, void *context) {
  picker_window *picker = context;
  picker->slide_settle_progress = 0;
}

static const AnimationImplementation s_bump_text = { .update = prv_bump_text_update };
static const AnimationImplementation s_bump_settle = { .update = prv_bump_settle_update };
static const AnimationImplementation s_slide = { .update = prv_slide_update };
static const AnimationImplementation s_slide_settle = { .update = prv_slide_settle_update };

static Animation *prv_create_animation(picker_window *picker,
                                       const AnimationImplementation *implementation,
                                       AnimationStoppedHandler stopped, int duration_ms,
                                       AnimationCurve curve) {
  Animation *animation = animation_create();
  animation_set_implementation(animation, implementation);
  animation_set_duration(animation, duration_ms);
  animation_set_curve(animation, curve);
  animation_set_handlers(animation, (AnimationHandlers) { .stopped = stopped }, picker);
  return animation;
}

static void prv_animate_value(picker_window *picker, int delta) {
  picker->pending_delta = delta;
  picker->bump_is_upwards = (delta > 0);
  picker->bump_animation = animation_sequence_create(
      prv_create_animation(picker, &s_bump_text, prv_bump_text_stopped,
                           BUMP_TEXT_DURATION_MS, AnimationCurveEaseIn),
      prv_create_animation(picker, &s_bump_settle, prv_bump_settle_stopped,
                           BUMP_SETTLE_DURATION_MS, AnimationCurveEaseOut),
      NULL);
  animation_schedule(picker->bump_animation);
}

static void prv_animate_move(picker_window *picker, int direction) {
  picker->pending_move = direction;
  picker->slide_direction = direction;
  picker->slide_animation = animation_sequence_create(
      prv_create_animation(picker, &s_slide, prv_slide_stopped,
                           SLIDE_DURATION_MS, AnimationCurveEaseIn),
      prv_create_animation(picker, &s_slide_settle, prv_slide_settle_stopped,
                           SLIDE_SETTLE_DURATION_MS, AnimationCurveEaseOut),
      NULL);
  animation_schedule(picker->slide_animation);
}

// Buttons

static void prv_up_down_handler(ClickRecognizerRef recognizer, void *context) {
  picker_window *picker = context;
  const int direction = (click_recognizer_get_button_id(recognizer) == BUTTON_ID_UP) ? 1 : -1;

  prv_finish_animations(picker);
  if (click_recognizer_is_repeating(recognizer)) {
    // No animation while held
    const bool fast = click_number_of_clicks_counted(recognizer) > FAST_STEP_AFTER_REPEATS;
    prv_step(picker, direction * (fast ? FAST_STEP : 1));
  } else {
    prv_animate_value(picker, direction);
  }
}

static void prv_select_handler(ClickRecognizerRef recognizer, void *context) {
  picker_window *picker = context;
  prv_finish_animations(picker);
  if (picker->selected < picker->num_fields - 1) {
    prv_animate_move(picker, 1);
  } else if (picker->config.complete) {
    picker->config.complete(&picker->result, picker->config.context);
  }
}

static void prv_back_handler(ClickRecognizerRef recognizer, void *context) {
  picker_window *picker = context;
  prv_finish_animations(picker);
  if (picker->selected > 0) {
    prv_animate_move(picker, -1);
  } else {
    window_stack_pop(true);
  }
}

static void prv_click_config_provider(void *context) {
  window_single_repeating_click_subscribe(BUTTON_ID_UP, REPEAT_INTERVAL_MS, prv_up_down_handler);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, REPEAT_INTERVAL_MS,
                                          prv_up_down_handler);
  window_single_click_subscribe(BUTTON_ID_SELECT, prv_select_handler);
  window_single_click_subscribe(BUTTON_ID_BACK, prv_back_handler);
}

// Window

static TextLayer *prv_create_text_layer(Layer *parent, GRect frame, const char *font_key) {
  TextLayer *text_layer = text_layer_create(frame);
  text_layer_set_font(text_layer, fonts_get_system_font(font_key));
  text_layer_set_text_alignment(text_layer, GTextAlignmentCenter);
  text_layer_set_background_color(text_layer, GColorClear);
  text_layer_set_text_color(text_layer, GColorBlack);
  layer_add_child(parent, text_layer_get_layer(text_layer));
  return text_layer;
}

static void prv_window_load(Window *window) {
  picker_window *picker = window_get_user_data(window);
  Layer *root = window_get_root_layer(window);
  const int width = layer_get_bounds(root).size.w;

  // Positioned once their text is known
  picker->label_layer = prv_create_text_layer(root, GRectZero, LABEL_FONT);
  text_layer_set_text(picker->label_layer, picker->config.label);
  prv_place_label(picker);

  picker->information_header_layer =
      prv_create_text_layer(root, GRectZero, INFORMATION_HEADER_FONT);
  picker->information_body_layer = prv_create_text_layer(root, GRectZero, INFORMATION_BODY_FONT);

  picker->cells_layer =
      layer_create_with_data(GRect(0, PICKER_Y, width, CELL_HEIGHT), sizeof(picker_window *));
  *(picker_window **)layer_get_data(picker->cells_layer) = picker;
  layer_set_clips(picker->cells_layer, false);  // the bump draws outside the frame
  layer_set_update_proc(picker->cells_layer, prv_cells_update_proc);
  layer_add_child(root, picker->cells_layer);

  picker->status_bar = status_bar_layer_create();
#if defined(PBL_COLOR) || defined(PBL_ROUND)
  status_bar_layer_set_colors(picker->status_bar, GColorClear, GColorBlack);
#else
  status_bar_layer_set_colors(picker->status_bar, GColorBlack, GColorWhite);
#endif
  // Dotted separator on color square screens only
#if defined(PBL_COLOR) && !defined(PBL_ROUND)
  status_bar_layer_set_separator_mode(picker->status_bar, StatusBarLayerSeparatorModeDotted);
#endif
  layer_add_child(root, status_bar_layer_get_layer(picker->status_bar));

  // Read the 12h or 24h setting each time the window opens
  if (picker->config.type == picker_type_number) {
    picker->num_fields = 1;
  } else if (picker->config.type == picker_type_duration) {
    picker->num_fields = 3;
  } else {
    picker->num_fields = clock_is_24h_style() ? 2 : 3;
  }
  picker->selected = 0;
  prv_update_number_width(picker);
  prv_update_information(picker);
}

static void prv_window_unload(Window *window) {
  picker_window *picker = window_get_user_data(window);
  prv_finish_animations(picker);
  status_bar_layer_destroy(picker->status_bar);
  layer_destroy(picker->cells_layer);
  text_layer_destroy(picker->information_body_layer);
  text_layer_destroy(picker->information_header_layer);
  text_layer_destroy(picker->label_layer);
}

picker_window *picker_window_create(const picker_config *config) {
  picker_window *picker = malloc(sizeof(picker_window));
  if (!picker) {
    return NULL;
  }
  *picker = (picker_window) { .config = *config };

  // Bring the starting value into range
  if (picker->config.max < picker->config.min) {
    picker->config.max = picker->config.min;
  }
  picker->result = config->start;
  picker->result.hour = prv_wrap(picker->result.hour, 0, 23);
  picker->result.minute = prv_wrap(picker->result.minute, 0, 59);
  if (picker->result.number < picker->config.min) {
    picker->result.number = picker->config.min;
  } else if (picker->result.number > picker->config.max) {
    picker->result.number = picker->config.max;
  }

  if (picker->result.duration < 0) {
    picker->result.duration = 0;
  } else if (picker->result.duration >= SECONDS_PER_DAY) {
    picker->result.duration = SECONDS_PER_DAY - 1;
  }

  // Strings left out of the config become empty
  if (!picker->config.label) {
    picker->config.label = "";
  }
  if (!picker->config.information_header) {
    picker->config.information_header = "";
  }
  if (!picker->config.information_body) {
    picker->config.information_body = "";
  }

#ifndef PBL_COLOR
  picker->config.color = GColorBlack;
#endif

  picker->window = window_create();
  window_set_user_data(picker->window, picker);
  window_set_window_handlers(picker->window, (WindowHandlers) {
    .load = prv_window_load,
    .unload = prv_window_unload,
  });
  window_set_click_config_provider_with_context(picker->window, prv_click_config_provider,
                                                picker);
  return picker;
}

void picker_window_destroy(picker_window *picker) {
  if (picker) {
    window_destroy(picker->window);
    free(picker);
  }
}

void picker_window_push(picker_window *picker, bool animated) {
  window_stack_push(picker->window, animated);
}
