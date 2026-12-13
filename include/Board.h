// Pin map of the "Smart Weather Clock": ESP8266 (ESP-12), 4 MB flash, 240x240 ST7789, no buttons.
// Sources: the stock firmware analysis in smartclock-oss, the smalltv-mod hardware notes, and
// testing on two units. Every pin can be overridden with a build flag (for example -DGTV_TFT_DC=12)
// for clones that differ, or changed at run time through /api/panel.
#pragma once

#define GTV_BOARD_NAME "Smart Weather Clock (ESP8266)"
#ifndef GTV_TFT_SCLK
#define GTV_TFT_SCLK 14
#endif
#ifndef GTV_TFT_MOSI
#define GTV_TFT_MOSI 13
#endif
#ifndef GTV_TFT_DC
#define GTV_TFT_DC 0
#endif
#ifndef GTV_TFT_RST
#define GTV_TFT_RST 2
#endif
#ifndef GTV_BACKLIGHT
#define GTV_BACKLIGHT 5
#endif
// CS is wired to GPIO15 (stock firmware disassembly and two working open firmwares). GPIO15 is also a boot strap pin
// that must be low at reset; the board's pull-down keeps it so, and the panel idles it high only
// while the firmware runs.
#ifndef GTV_TFT_CS
#define GTV_TFT_CS 15
#endif
// The panel is mounted upside down relative to the driver's default; both test units needed
// rotation 2. Change per device at /api/panel?rot=0&save=1 if yours is upside down.
#ifndef GTV_TFT_ROTATION
#define GTV_TFT_ROTATION 2
#endif
// The ESP8266 has about 40 KB free with TLS running, so it draws 20 rows (9.6 KB) at a time.
#define GTV_BAND_ROWS 20
#define GTV_SPI_HZ 40000000

// SPI mode 3 works whether CS is wired to a GPIO or tied low (a panel without CS only syncs in
// mode 3). Mode 0 left the screen dark with the backlight on.
#ifndef GTV_SPI_MODE
#define GTV_SPI_MODE 3
#endif
// The backlight is active low.
#ifndef GTV_BACKLIGHT_ACTIVE_LOW
#define GTV_BACKLIGHT_ACTIVE_LOW 1
#endif
// The IPS panel needs color inversion on; flip it here if colors come out as negatives.
#ifndef GTV_TFT_INVERT
#define GTV_TFT_INVERT 1
#endif
