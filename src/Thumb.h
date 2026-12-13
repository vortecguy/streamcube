// The stream's live frame as a small picture: YouTube's 320x180 thumbnail JPEG, decoded straight from
// any byte source (the network on the cube, a file in the host preview) and shrunk to W x H pixels.
// The picture is handed over a row at a time and read back a row at a time, so it never has to sit
// in RAM whole: the cube keeps it in flash.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace thumb {

constexpr int16_t W = 112;  // 16:9
constexpr int16_t H = 63;
constexpr size_t ROW_BYTES = W * sizeof(uint16_t);

// Reads up to `n` bytes into `buf` and returns how many it read; `buf` is null when the decoder
// only wants them skipped.
using ReadFn = size_t (*)(void* ctx, uint8_t* buf, size_t n);
// Takes picture row `y` (W pixels, RGB565). Rows come in order, top to bottom. False stops the decode.
using RowFn = bool (*)(void* ctx, int16_t y, const uint16_t* px);

// Decodes a baseline JPEG and hands over its W x H rows. False if it is not one the decoder handles
// or a row could not be taken. Needs about 4 KB of heap while it runs.
bool decode(ReadFn read, void* readCtx, RowFn row, void* rowCtx);

// Where the screen reads the picture from.
class Source {
public:
    virtual ~Source() = default;
    // Fills `px` with row `y`; false when it can't.
    virtual bool row(int16_t y, uint16_t* px) const = 0;
};

}  // namespace thumb
