# Host-side tests and screen previews. Run `pio pkg install` once first so the libraries are in .pio/libdeps.
ROOT := ../..
LIBS := $(ROOT)/.pio/libdeps/weather_clock
GFX := $(LIBS)/Adafruit GFX Library
U8 := $(LIBS)/U8g2_for_Adafruit_GFX/src
JSON := $(LIBS)/ArduinoJson/src
QR := $(ROOT)/lib/QRCode/src
JPG := $(ROOT)/lib/tjpgd/src
CXX ?= c++
CXXFLAGS := -DARDUINO=100 -DARDUINOJSON_ENABLE_PROGMEM=0 -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 -std=c++17 -O1 -Wall -Wno-unused-function -Istubs -I"$(GFX)" -I"$(U8)" -I"$(JSON)" -I"$(QR)" -I"$(JPG)" -I$(ROOT)/src -I$(ROOT)/include

.PHONY: test preview
test: build/test_live
	./build/test_live

preview: build/preview
	./build/preview
	cd build && for f in *.ppm; do sips -s format png "$$f" --out "$${f%.ppm}.png" >/dev/null; done

build/test_live: test_live.cpp $(ROOT)/src/Live.h | build
	$(CXX) $(CXXFLAGS) test_live.cpp -o $@

build/preview: preview.cpp $(ROOT)/src/Render.cpp $(ROOT)/src/Render.h $(ROOT)/src/Live.h $(ROOT)/src/Thumb.cpp $(ROOT)/src/Thumb.h | build
	cc -O1 -I"$(U8)" -c "$(U8)/u8g2_fonts.c" -o build/u8g2_fonts.o
	cc -O1 -I"$(QR)" -c "$(QR)/qrcode.c" -o build/qrcode.o
	cc -O1 -I"$(JPG)" -c "$(JPG)/tjpgd.c" -o build/tjpgd.o
	$(CXX) $(CXXFLAGS) preview.cpp $(ROOT)/src/Render.cpp $(ROOT)/src/Thumb.cpp "$(GFX)/Adafruit_GFX.cpp" "$(U8)/U8g2_for_Adafruit_GFX.cpp" build/u8g2_fonts.o build/qrcode.o build/tjpgd.o -o $@

build:
	mkdir -p build
