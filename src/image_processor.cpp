#include "image_processor.h"

#ifdef EPAPER_ENABLE

#include <TJpg_Decoder.h>
#include <PNGdec.h>
#include <AnimatedGIF.h>

// --- 6-color palette (RGB888) ---
// Order: Black, White, Green, Blue, Red, Yellow
// Matching the TFT_xxx constants for the Spectra 6 display
static const uint8_t PALETTE_RGB[6][3] = {
    {  0,   0,   0},   // Black  -> TFT_BLACK (0x0F)
    {255, 255, 255},   // White  -> TFT_WHITE (0x00)
    {  0, 255,   0},   // Green  -> TFT_GREEN (0x02)
    {  0,   0, 255},   // Blue   -> TFT_BLUE  (0x0D)
    {255,   0,   0},   // Red    -> TFT_RED   (0x06)
    {255, 255,   0},   // Yellow -> TFT_YELLOW(0x0B)
};

// Map palette index to the 4bpp TFT color constant used by the EPaper sprite
static const uint8_t PALETTE_4BPP[6] = {
    0x0F,  // Black
    0x00,  // White
    0x02,  // Green
    0x0D,  // Blue
    0x06,  // Red
    0x0B,  // Yellow
};

// --- Intermediate RGB buffer in PSRAM ---
static uint8_t* rgbBuffer = nullptr;
static int imgWidth = 0;
static int imgHeight = 0;

// Forward declarations
static void freeRGBBuffer();

// Allocate RGB buffer for decoded image (fit to display)
static bool allocRGBBuffer(int w, int h) {
    freeRGBBuffer();
    imgWidth = w;
    imgHeight = h;
    size_t size = (size_t)w * h * 3;
    rgbBuffer = (uint8_t*)ps_malloc(size);
    if (!rgbBuffer) {
        Serial.printf("Failed to allocate RGB buffer: %u bytes\n", size);
        return false;
    }
    // Fill with white
    memset(rgbBuffer, 255, size);
    return true;
}

static void freeRGBBuffer() {
    if (rgbBuffer) {
        free(rgbBuffer);
        rgbBuffer = nullptr;
    }
    imgWidth = 0;
    imgHeight = 0;
}

// Set pixel in RGB buffer
static inline void setRGBPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b) {
    if (x < 0 || x >= imgWidth || y < 0 || y >= imgHeight) return;
    size_t idx = ((size_t)y * imgWidth + x) * 3;
    rgbBuffer[idx]     = r;
    rgbBuffer[idx + 1] = g;
    rgbBuffer[idx + 2] = b;
}

// --- JPEG decoder callback ---
// TJpg_Decoder outputs MCU blocks; we copy them into our RGB buffer
static int jpgOffsetX = 0;
static int jpgOffsetY = 0;

static bool jpgBlockCallback(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t* bitmap) {
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            int dx = jpgOffsetX + x + i;
            int dy = jpgOffsetY + y + j;
            if (dx >= 0 && dx < imgWidth && dy >= 0 && dy < imgHeight) {
                uint16_t rgb565 = bitmap[j * w + i];
                uint8_t r = ((rgb565 >> 11) & 0x1F) * 255 / 31;
                uint8_t g = ((rgb565 >> 5) & 0x3F) * 255 / 63;
                uint8_t b = (rgb565 & 0x1F) * 255 / 31;
                setRGBPixel(dx, dy, r, g, b);
            }
        }
    }
    return true;
}

// --- Scale calculation ---
struct ScaleInfo {
    int srcW, srcH;    // Source dimensions
    int dstW, dstH;    // Scaled dimensions (fit within display)
    int offsetX, offsetY; // Centering offset
};

static ScaleInfo calcFit(int srcW, int srcH) {
    ScaleInfo s;
    s.srcW = srcW;
    s.srcH = srcH;

    float scaleX = (float)EPD_WIDTH / srcW;
    float scaleY = (float)EPD_HEIGHT / srcH;
    float scale = min(scaleX, scaleY);

    if (scale > 1.0f) scale = 1.0f; // Don't upscale

    s.dstW = (int)(srcW * scale);
    s.dstH = (int)(srcH * scale);
    s.offsetX = (EPD_WIDTH - s.dstW) / 2;
    s.offsetY = (EPD_HEIGHT - s.dstH) / 2;
    return s;
}

// --- Simple nearest-neighbor resize from source buffer to display-sized buffer ---
static bool resizeToDisplay(uint8_t* srcBuf, int srcW, int srcH) {
    ScaleInfo fit = calcFit(srcW, srcH);

    if (!allocRGBBuffer(EPD_WIDTH, EPD_HEIGHT)) return false;

    for (int y = 0; y < fit.dstH; y++) {
        int srcY = y * srcH / fit.dstH;
        for (int x = 0; x < fit.dstW; x++) {
            int srcX = x * srcW / fit.dstW;
            size_t srcIdx = ((size_t)srcY * srcW + srcX) * 3;
            setRGBPixel(fit.offsetX + x, fit.offsetY + y,
                        srcBuf[srcIdx], srcBuf[srcIdx + 1], srcBuf[srcIdx + 2]);
        }
    }
    return true;
}

// --- JPEG decoding ---
static bool decodeJPEG(const uint8_t* data, size_t len) {
    TJpgDec.setCallback(jpgBlockCallback);

    // Get JPEG dimensions
    uint16_t jw, jh;
    TJpgDec.getJpgSize(&jw, &jh, data, len);
    Serial.printf("JPEG: %dx%d\n", jw, jh);

    // Calculate best scale factor (1, 2, 4, 8)
    int scale = 1;
    while (scale < 8 && (jw / (scale * 2) >= EPD_WIDTH || jh / (scale * 2) >= EPD_HEIGHT)) {
        scale *= 2;
    }
    TJpgDec.setJpgScale(scale);

    int scaledW = jw / scale;
    int scaledH = jh / scale;

    // Allocate buffer at display size, centered
    if (!allocRGBBuffer(EPD_WIDTH, EPD_HEIGHT)) return false;

    ScaleInfo fit = calcFit(scaledW, scaledH);
    jpgOffsetX = fit.offsetX;
    jpgOffsetY = fit.offsetY;

    // For the case where scaled JPEG is still larger than display, we need
    // a temp buffer. But typically the scale factor brings it close enough.
    // TJpg_Decoder will output into our callback with the offset applied.

    JRESULT res = TJpgDec.drawJpg(0, 0, data, len);
    if (res != JDR_OK) {
        Serial.printf("JPEG decode failed: %d\n", res);
        freeRGBBuffer();
        return false;
    }

    // If the decoded size doesn't match display exactly, we already handled
    // centering via jpgOffsetX/Y. If it's still too large, crop is acceptable.
    return true;
}

// --- PNG decoding ---
static PNG png;
static uint8_t* pngTempBuf = nullptr;
static int pngW = 0, pngH = 0;

static int pngDrawCallback(PNGDRAW* pDraw) {
    if (!pngTempBuf || pDraw->y >= pngH) return 0;

    // Get RGB pixels from the PNG line
    uint16_t rgb565[EPD_WIDTH * 2]; // Oversized for safety
    uint8_t alpha[EPD_WIDTH * 2];
    int pixels = min(pDraw->iWidth, pngW);

    png.getLineAsRGB565(pDraw, rgb565, PNG_RGB565_BIG_ENDIAN, 0xFFFFFFFF);
    bool hasAlpha = (pDraw->iHasAlpha != 0);
    if (hasAlpha) {
        png.getAlphaMask(pDraw, alpha, 128); // threshold
    }

    for (int x = 0; x < pixels; x++) {
        uint16_t c = rgb565[x];
        uint8_t r = ((c >> 11) & 0x1F) * 255 / 31;
        uint8_t g = ((c >> 5) & 0x3F) * 255 / 63;
        uint8_t b = (c & 0x1F) * 255 / 31;

        // Composite alpha onto white background
        if (hasAlpha && !(alpha[x / 8] & (0x80 >> (x & 7)))) {
            r = g = b = 255; // transparent -> white
        }

        size_t idx = ((size_t)pDraw->y * pngW + x) * 3;
        pngTempBuf[idx]     = r;
        pngTempBuf[idx + 1] = g;
        pngTempBuf[idx + 2] = b;
    }
    return 0;
}

static bool decodePNG(const uint8_t* data, size_t len) {
    int rc = png.openRAM((uint8_t*)data, len, pngDrawCallback);
    if (rc != PNG_SUCCESS) {
        Serial.printf("PNG open failed: %d\n", rc);
        return false;
    }

    pngW = png.getWidth();
    pngH = png.getHeight();
    Serial.printf("PNG: %dx%d\n", pngW, pngH);

    // Allocate temp buffer for full decoded PNG
    size_t tempSize = (size_t)pngW * pngH * 3;
    pngTempBuf = (uint8_t*)ps_malloc(tempSize);
    if (!pngTempBuf) {
        Serial.printf("Failed to allocate PNG temp buffer: %u bytes\n", tempSize);
        png.close();
        return false;
    }
    memset(pngTempBuf, 255, tempSize);

    rc = png.decode(NULL, 0);
    png.close();

    if (rc != PNG_SUCCESS) {
        Serial.printf("PNG decode failed: %d\n", rc);
        free(pngTempBuf);
        pngTempBuf = nullptr;
        return false;
    }

    // Resize to display
    bool ok = resizeToDisplay(pngTempBuf, pngW, pngH);
    free(pngTempBuf);
    pngTempBuf = nullptr;
    return ok;
}

// --- BMP decoding ---
static bool decodeBMP(const uint8_t* data, size_t len) {
    if (len < 54) return false;

    // Check BM header
    if (data[0] != 'B' || data[1] != 'M') return false;

    uint32_t dataOffset = *(uint32_t*)(data + 10);
    int32_t bmpW = *(int32_t*)(data + 18);
    int32_t bmpH = *(int32_t*)(data + 22);
    uint16_t bpp = *(uint16_t*)(data + 28);
    uint32_t compression = *(uint32_t*)(data + 30);

    // Only support uncompressed 24-bit and 32-bit
    if (compression != 0 || (bpp != 24 && bpp != 32)) {
        Serial.printf("BMP: unsupported format (bpp=%d, comp=%d)\n", bpp, compression);
        return false;
    }

    bool bottomUp = (bmpH > 0);
    if (!bottomUp) bmpH = -bmpH;

    Serial.printf("BMP: %dx%d, %dbpp\n", bmpW, bmpH, bpp);

    // Allocate temp buffer
    size_t tempSize = (size_t)bmpW * bmpH * 3;
    uint8_t* tempBuf = (uint8_t*)ps_malloc(tempSize);
    if (!tempBuf) {
        Serial.printf("Failed to allocate BMP temp buffer\n");
        return false;
    }
    memset(tempBuf, 255, tempSize);

    int bytesPerPixel = bpp / 8;
    int rowSize = ((bmpW * bytesPerPixel + 3) / 4) * 4; // BMP rows are 4-byte aligned

    for (int y = 0; y < bmpH; y++) {
        int srcRow = bottomUp ? (bmpH - 1 - y) : y;
        size_t rowOffset = dataOffset + (size_t)srcRow * rowSize;
        if (rowOffset + bmpW * bytesPerPixel > len) break;

        const uint8_t* rowData = data + rowOffset;
        for (int x = 0; x < bmpW; x++) {
            // BMP stores BGR
            uint8_t b = rowData[x * bytesPerPixel];
            uint8_t g = rowData[x * bytesPerPixel + 1];
            uint8_t r = rowData[x * bytesPerPixel + 2];
            size_t idx = ((size_t)y * bmpW + x) * 3;
            tempBuf[idx]     = r;
            tempBuf[idx + 1] = g;
            tempBuf[idx + 2] = b;
        }
    }

    bool ok = resizeToDisplay(tempBuf, bmpW, bmpH);
    free(tempBuf);
    return ok;
}

// --- GIF decoding ---
static AnimatedGIF gif;
static uint8_t* gifTempBuf = nullptr;
static int gifW = 0, gifH = 0;

static void gifDrawCallback(GIFDRAW* pDraw) {
    if (!gifTempBuf) return;

    int y = pDraw->iY + pDraw->y;
    if (y >= gifH) return;

    uint8_t* palette = (uint8_t*)pDraw->pPalette;
    uint8_t* src = pDraw->pPixels;

    for (int x = 0; x < pDraw->iWidth; x++) {
        int dx = pDraw->iX + x;
        if (dx >= gifW) break;

        uint8_t colorIdx = src[x];

        // Handle transparency
        if (pDraw->ucHasTransparency && colorIdx == pDraw->ucTransparent) continue;

        // GIF palette is RGB888
        uint16_t rgb565 = palette[colorIdx]; // Actually pPalette is uint16_t*
        // AnimatedGIF stores palette as RGB565 in pPalette
        uint16_t* pal16 = (uint16_t*)pDraw->pPalette;
        uint16_t c = pal16[colorIdx];
        uint8_t r = ((c >> 11) & 0x1F) * 255 / 31;
        uint8_t g = ((c >> 5) & 0x3F) * 255 / 63;
        uint8_t b = (c & 0x1F) * 255 / 31;

        size_t idx = ((size_t)y * gifW + dx) * 3;
        gifTempBuf[idx]     = r;
        gifTempBuf[idx + 1] = g;
        gifTempBuf[idx + 2] = b;
    }
}

static bool decodeGIF(const uint8_t* data, size_t len) {
    if (!gif.open((uint8_t*)data, len, gifDrawCallback)) {
        Serial.println("GIF open failed");
        return false;
    }

    gifW = gif.getCanvasWidth();
    gifH = gif.getCanvasHeight();
    Serial.printf("GIF: %dx%d\n", gifW, gifH);

    size_t tempSize = (size_t)gifW * gifH * 3;
    gifTempBuf = (uint8_t*)ps_malloc(tempSize);
    if (!gifTempBuf) {
        Serial.printf("Failed to allocate GIF temp buffer\n");
        gif.close();
        return false;
    }
    memset(gifTempBuf, 255, tempSize);

    // Decode first frame only
    gif.playFrame(false, NULL);
    gif.close();

    bool ok = resizeToDisplay(gifTempBuf, gifW, gifH);
    free(gifTempBuf);
    gifTempBuf = nullptr;
    return ok;
}

// --- Floyd-Steinberg dithering ---
// Find nearest palette color using Euclidean distance in RGB space
static int findNearest(int r, int g, int b) {
    int bestIdx = 0;
    int bestDist = INT_MAX;
    for (int i = 0; i < 6; i++) {
        int dr = r - PALETTE_RGB[i][0];
        int dg = g - PALETTE_RGB[i][1];
        int db = b - PALETTE_RGB[i][2];
        int dist = dr * dr + dg * dg + db * db;
        if (dist < bestDist) {
            bestDist = dist;
            bestIdx = i;
        }
    }
    return bestIdx;
}

static void ditherAndDraw() {
    // Error diffusion buffers (current row + next row, 3 channels)
    // Using int16_t to handle negative error values
    int w = EPD_WIDTH;
    int h = EPD_HEIGHT;

    // We process the RGB buffer in-place and add error to it,
    // but need to use wider types. We'll use two rows of int16 error accumulators.
    size_t rowBytes = w * 3 * sizeof(int16_t);
    int16_t* errCurr = (int16_t*)ps_malloc(rowBytes);
    int16_t* errNext = (int16_t*)ps_malloc(rowBytes);

    if (!errCurr || !errNext) {
        Serial.println("Failed to allocate dither error buffers");
        if (errCurr) free(errCurr);
        if (errNext) free(errNext);
        return;
    }

    // Initialize first row from RGB buffer
    for (int x = 0; x < w; x++) {
        size_t idx = x * 3;
        errCurr[idx]     = rgbBuffer[idx];
        errCurr[idx + 1] = rgbBuffer[idx + 1];
        errCurr[idx + 2] = rgbBuffer[idx + 2];
    }

    for (int y = 0; y < h; y++) {
        // Load next row into errNext
        memset(errNext, 0, rowBytes);
        if (y + 1 < h) {
            size_t nextRowStart = (size_t)(y + 1) * w * 3;
            for (int x = 0; x < w; x++) {
                size_t idx = x * 3;
                errNext[idx]     = rgbBuffer[nextRowStart + idx];
                errNext[idx + 1] = rgbBuffer[nextRowStart + idx + 1];
                errNext[idx + 2] = rgbBuffer[nextRowStart + idx + 2];
            }
        }

        for (int x = 0; x < w; x++) {
            size_t idx = x * 3;

            // Clamp to 0-255
            int r = constrain(errCurr[idx],     0, 255);
            int g = constrain(errCurr[idx + 1], 0, 255);
            int b = constrain(errCurr[idx + 2], 0, 255);

            // Find nearest palette color
            int palIdx = findNearest(r, g, b);

            // Write to display
            epaper.drawPixel(x, y, PALETTE_4BPP[palIdx]);

            // Compute quantization error
            int errR = r - PALETTE_RGB[palIdx][0];
            int errG = g - PALETTE_RGB[palIdx][1];
            int errB = b - PALETTE_RGB[palIdx][2];

            // Distribute error (Floyd-Steinberg coefficients)
            // Right: 7/16
            if (x + 1 < w) {
                errCurr[(x + 1) * 3]     += errR * 7 / 16;
                errCurr[(x + 1) * 3 + 1] += errG * 7 / 16;
                errCurr[(x + 1) * 3 + 2] += errB * 7 / 16;
            }
            // Below-left: 3/16
            if (x - 1 >= 0) {
                errNext[(x - 1) * 3]     += errR * 3 / 16;
                errNext[(x - 1) * 3 + 1] += errG * 3 / 16;
                errNext[(x - 1) * 3 + 2] += errB * 3 / 16;
            }
            // Below: 5/16
            errNext[x * 3]     += errR * 5 / 16;
            errNext[x * 3 + 1] += errG * 5 / 16;
            errNext[x * 3 + 2] += errB * 5 / 16;
            // Below-right: 1/16
            if (x + 1 < w) {
                errNext[(x + 1) * 3]     += errR * 1 / 16;
                errNext[(x + 1) * 3 + 1] += errG * 1 / 16;
                errNext[(x + 1) * 3 + 2] += errB * 1 / 16;
            }
        }

        // Swap rows
        int16_t* tmp = errCurr;
        errCurr = errNext;
        errNext = tmp;
    }

    free(errCurr);
    free(errNext);
}

// --- Public API ---

ImageFormat detectImageFormat(const uint8_t* data, size_t len) {
    if (len < 4) return IMG_UNKNOWN;
    if (data[0] == 0xFF && data[1] == 0xD8) return IMG_JPEG;
    if (data[0] == 0x89 && data[1] == 'P' && data[2] == 'N' && data[3] == 'G') return IMG_PNG;
    if (data[0] == 'B' && data[1] == 'M') return IMG_BMP;
    if (data[0] == 'G' && data[1] == 'I' && data[2] == 'F') return IMG_GIF;
    return IMG_UNKNOWN;
}

bool processImage(const uint8_t* data, size_t len) {
    ImageFormat fmt = detectImageFormat(data, len);

    Serial.printf("Image format: %d, size: %u bytes\n", fmt, len);

    bool decoded = false;
    switch (fmt) {
        case IMG_JPEG: decoded = decodeJPEG(data, len); break;
        case IMG_PNG:  decoded = decodePNG(data, len);  break;
        case IMG_BMP:  decoded = decodeBMP(data, len);  break;
        case IMG_GIF:  decoded = decodeGIF(data, len);  break;
        default:
            Serial.println("Unknown image format");
            return false;
    }

    if (!decoded) {
        Serial.println("Image decode failed");
        freeRGBBuffer();
        return false;
    }

    Serial.println("Dithering...");
    epaper.fillScreen(TFT_WHITE);
    ditherAndDraw();
    freeRGBBuffer();

    Serial.println("Image processing complete");
    return true;
}

#endif // EPAPER_ENABLE
