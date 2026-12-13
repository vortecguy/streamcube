// Force-included in the ESP8266 build. U8g2 only places its fonts in flash on AVR; on the ESP8266
// they would otherwise be copied into RAM (about 20 KB here), leaving too little for TLS.
#pragma once
#if defined(ESP8266)
#include <pgmspace.h>
#define U8X8_FONT_SECTION(name) __attribute__((section(".irom.text." name)))
#define u8x8_pgm_read(adr) pgm_read_byte(adr)
#endif
