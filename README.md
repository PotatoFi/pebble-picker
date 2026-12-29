# About

I was a bit dissatisfied that the number picker in the built-in PebbleOS Alarms application, the official Pebble Timer app, and my own Punchdown application don't quite share the same layout and behavior (mostly in layout/styling).

This library exists to make it easy to build a standardized, consistent time and number picker into your app. It supports all Pebble hardware platforms, and aims to mimic the built-in "Alarms" app as much as possible. It's also customizable and can be live-updated from outside of the library.

Pebble Classic and Pebble Steel:

![Aplite](assets/aplite.jpeg)

Pebble Time:

![Basalt](assets/basalt.png)

Pebble Time Round:

![Chalk](assets/chalk.png)

Pebble Time 2:

![Emery](assets/emery.png)

Pebble Round 2:

![Gabbro](assets/gabbro.png)

# AI Disclaimer

I deeply apologize; this was slop-coded with Claude Sonnet 5.6. I'm not a real developer, especially with C. I do however have an eye for design, and want my user interfaces to be consistent and predictable. If you want to improve the code, please feel free to open PRs.

# Picker Example App

![Example Picker](assets/example_picker.png)

![Example Time](assets/example_time.png)

![Example Number](assets/example_number.png)

Near the end of `main.c`, comment/uncomment these to switch between the time, number, and duration pickers:

```c
  picker_window *picker = prv_create_time_picker();
  //picker_window *picker = prv_create_number_picker();
  //picker_window *picker = prv_create_duration_picker();
```

## Building and Running

To build and install it in an emulator:

```bash
pebble build
pebble install --emulator emery
```

You can of course choose the emulator:
* `aplite` for Pebble Classic and Pebble Steel
* `basalt` for Pebble Time
* `chalk` for Pebble Time Round
* `diorite` for Pebble 2
* `emery` for Pebble Time 2
* `flint` for Pebble 2 Duo
* `gabbro` for Pebble Round 2

If you need to switch the emulator to 12-hour time:

```bash
pebble emu-time-format --format 12h --emulator emery
```

# Customization

## Parts of the Picker

| Name | Description | In the code |
|---|---|---|
| Label | The text above the picker. | `picker_config.label` |
| Type | Switches between time, integer number, or duration pickers. | `picker_config.type`, can be `time`, `number`, or `duration`. |
| Start | A struct that defines where the picker starts. Works for all types. | See examples below.
| Min and Max | When using a number picker, defines how high, and how low it can go. It wraps around. | `picker_config.min`, `picker_config.max` |
| Information Header | The label for the text below the picker, a slightly smaller font. | `picker_config.information_header`|
| Information Body | The text below the picker, usually a preview of the result or similar. | `picker_config.information_body` |
| Color | On color watches, the color of the active picker (black on 1-bit displays). | `picker_config.color`

## Use it in your app

Copy `src/c/picker_window.c` and `src/c/picker_window.h`, then fill in a
`picker_config`. See `src/c/main.c` for examples.

A time, shown with AM/PM if the watch is set to 12 hour time:

```c
.type = picker_type_time,
.start = { .hour = 7, .minute = 0 },
```

A number, whose field widens as it gains digits:

```c
.type = picker_type_number,
.start = { .number = 5 },
.min = 0,
.max = 120,
```

A duration of up to 23:59:59, shown as hours, minutes and seconds. Each field
wraps on its own, and `min` and `max` are ignored:

```c
.type = picker_type_duration,
.start = { .duration = 5 * SECONDS_PER_MINUTE },
```

Text contents and selection color:

```c
.label = "New Alarm",
.information_header = "Wake up between",
.information_body = "6:30 AM - 7:00 AM",
.color = GColorJaegerGreen,
```

The result arrives in `complete`, when Select is pressed on the last field:

```c
static void prv_complete(const picker_result *result, void *context) {
  // result->hour and result->minute, result->number, or result->duration
  window_stack_pop(true);
}
```

### Showing your own calculation

To fill `information_body` with something calculated from the picked value, set
`get_information`. The picker calls it when it opens and each time the value
changes.

In this example, the user picks a number of minutes, and the body shows the time
when they will be up:

```c
// Your calculation. It knows nothing about the picker.
static time_t prv_end_time(int minutes) {
  return time(NULL) + minutes * SECONDS_PER_MINUTE;
}

// Passes the picked value to your calculation, and writes the answer into
// information_body
static void prv_get_information(const picker_result *result, char *information_header,
                                char *information_body, size_t size, void *context) {
  const time_t end = prv_end_time(result->number);
  strftime(information_body, size, clock_is_24h_style() ? "%H:%M" : "%I:%M %p",
           localtime(&end));
}
```

Then pass the function to the picker:

```c
picker_window *picker = picker_window_create(&(picker_config) {
  .type = picker_type_number,
  .start = { .number = 30 },
  .min = 1,
  .max = 120,
  .label = "Minutes",
  .information_header = "Ready at",
  .get_information = prv_get_information,
  .color = GColorJaegerGreen,
});
picker_window_push(picker, true);
```

Write at most `size` bytes, including the terminator. `snprintf` and `strftime`
do this for you. `information_header` can be overwritten in the same way.

## Differences from Alarms

Currently, the Alarms app on Pebble and Core Devices hardware works a bit differently than this library:

- Back returns to the previous field.
- Holding up or down steps by 2 after 10 repeats.
- A button press finishes the running animation first.

These changes could be merged into Pebble 2 Duo, Pebble Time 2, and Pebble Round 2 firmwares. We'll see.

## Layout

The layout and styling has been designed to be as consistent as possible with the Alarms app on each watch, to be as consistent as possible:

High-resolution watches (Emery, Gabbro):
* Label font is Gothic 24 Bold.
* Digits font is Gothic 36 Bold.
* `information_header` font is Gothic 18 Bold.
* `information_body` font is Gothic 24 Bold.

Low-resolution watches (Aplite, Basalt, Chalk, Diorite, Flint):
* Label font is Gothic 18 Bold.
* Digits font is Gothic 28 Bold.
* `information_header` font is Gothic 14 Bold.
* `information_body` font is Gothic 18 Bold.

Round watches (Chalk, Gabbro):
* Digits use round styling.
* Digits are vertically centered, statically set.
* Label is vertically centered between the top edge of the digit circles and the bottom edge of the statusbar.
* Information (including both `information_header` and `information_body`) is vertically centered between the bottom edge of the digit circles and a line one `status_bar` height above the bottom edge of the screen.
* `status_bar` has no dotted separator line.

Rectangular watches (Aplite, Basalt, Diorite, Emery, Flint):
* Digits use square styling.
* Digits are vertically centered, statically set.
* Label is vertically centered between the top edge of the digit squares and the bottom edge of the statusbar.
* Information (including both information_header and information_body) is vertically centered between the bottom edge of the digit squares and the bottom edge of the screen.

Color, rectangular watches (Basalt, Emery):
* `status_bar` has dotted separator line.

Black and white, square watches (Aplite, Diorite, Flint):
* `status_bar` has a black background with white text.

## License

Apache-2.0. The picker is adapted from PebbleOS, copyright Google LLC.
