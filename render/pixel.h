#pragma once

#include "fwd.h"

#include <stdint.h>
#include <stdlib.h>

// Pixel format. Select one with a compile definition, for example
// -DPINGO_PIXEL_RGB565 (CMake: -DPINGO_PIXEL_FORMAT=RGB565).
// With no definition, the format is BGRA8888.
//   PINGO_PIXEL_UINT8     8-bit gray
//   PINGO_PIXEL_RGB565    16-bit color. Also define PINGO_PIXEL_RGB565_BIG_ENDIAN
//                         to store the high byte first, which is the order that
//                         SPI LCD controllers (ST7789, ILI9341) read, so that a
//                         frame can go to the display with DMA and no conversion.
//   PINGO_PIXEL_RGB888    24-bit color
//   PINGO_PIXEL_RGBA8888  32-bit color
//   PINGO_PIXEL_BGRA8888  32-bit color (default)
#if !defined(PINGO_PIXEL_UINT8) && !defined(PINGO_PIXEL_RGB565) &&             \
    !defined(PINGO_PIXEL_RGB888) && !defined(PINGO_PIXEL_RGBA8888) &&          \
    !defined(PINGO_PIXEL_BGRA8888)
#define PINGO_PIXEL_BGRA8888
#endif

// Formats definitions:
#ifdef PINGO_PIXEL_UINT8
struct Pixel {
  uint8_t g;
};
#define PIXELBLACK                                                             \
  (Pixel) { 0 }
#define PIXELWHITE                                                             \
  (Pixel) { 255 }
#endif

#ifdef PINGO_PIXEL_RGB565
// One 16-bit word: red in bits 15-11, green in bits 10-5, blue in bits 4-0.
// With PINGO_PIXEL_RGB565_BIG_ENDIAN the two bytes of the word are swapped.
struct Pixel {
  uint16_t rgb;
};
#define PIXELBLACK                                                             \
  (Pixel) { 0 }
#define PIXELWHITE                                                             \
  (Pixel) { 0xFFFF }
#endif

#ifdef PINGO_PIXEL_RGB888
struct Pixel {
  uint8_t r;
  uint8_t g;
  uint8_t b;
};

#define PIXELBLACK                                                             \
  (Pixel) { 0, 0, 0 }
#define PIXELWHITE                                                             \
  (Pixel) { 255, 255, 255 }
#endif

#ifdef PINGO_PIXEL_RGBA8888
struct Pixel {
  uint8_t r;
  uint8_t g;
  uint8_t b;
  uint8_t a;
};

#define PIXELBLACK                                                             \
  (Pixel) { 0, 0, 0, 255 }
#define PIXELWHITE                                                             \
  (Pixel) { 255, 255, 255, 255 }
#endif

#ifdef PINGO_PIXEL_BGRA8888
struct Pixel {
  uint8_t b;
  uint8_t g;
  uint8_t r;
  uint8_t a;
};

#define PIXELBLACK                                                             \
  (Pixel) { 0, 0, 0, 255 }
#define PIXELWHITE                                                             \
  (Pixel) { 255, 255, 255, 255 }
#endif

// Interface
extern Pixel pixelRandom();
extern Pixel pixelFromUInt8(uint8_t);
extern uint8_t pixelToUInt8(Pixel *);
extern Pixel pixelFromRGBA(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
extern Pixel pixelMul(Pixel p, float f);
// Scales the color by f / 256 (8.8 fixed point, 256 = 1.0), with integer
// math only. Faster than pixelMul() on CPUs with a slow FPU.
extern Pixel pixelScale(Pixel p, uint16_t f);
// Gives the color as 8-bit red, green and blue, in all formats.
extern void pixelToRGB(Pixel p, uint8_t *r, uint8_t *g, uint8_t *b);
