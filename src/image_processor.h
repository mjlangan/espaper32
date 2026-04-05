#pragma once

#include <Arduino.h>
#include "driver.h"
#include "TFT_eSPI.h"

#ifdef EPAPER_ENABLE
extern EPaper epaper;
#endif

// Image format detection
enum ImageFormat {
    IMG_UNKNOWN,
    IMG_JPEG,
    IMG_PNG,
    IMG_BMP,
    IMG_GIF
};

// Detect image format from magic bytes
ImageFormat detectImageFormat(const uint8_t* data, size_t len);

// Main entry point: decode image from buffer, dither, and write to epaper sprite.
// Returns true on success. The caller should call epaper.update() after.
bool processImage(const uint8_t* data, size_t len);
