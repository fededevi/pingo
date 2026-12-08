#include "pixel.h"

#ifdef PINGO_PIXEL_UINT8

extern Pixel pixelRandom() { return (Pixel){(uint8_t)rand()}; }

uint8_t pixelToUInt8(Pixel *p) { return p->g; }

extern Pixel pixelFromUInt8(uint8_t g) { return (Pixel){g}; }

extern Pixel pixelMul(Pixel p, float f) { return (Pixel){p.g * f}; }

extern Pixel pixelFromRGBA(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  (void)a;
  return (Pixel){((r + g + b) / 3)};
}

extern void pixelToRGB(Pixel p, uint8_t *r, uint8_t *g, uint8_t *b) {
  *r = *g = *b = p.g;
}

extern Pixel pixelScale(Pixel p, uint16_t f) {
  return (Pixel){(uint8_t)((p.g * f) >> 8)};
}
#endif

#ifdef PINGO_PIXEL_RGB565
// The word in native order, with red in the high bits.
static inline uint16_t rgb565Load(Pixel p) {
#ifdef PINGO_PIXEL_RGB565_BIG_ENDIAN
  return (uint16_t)((p.rgb >> 8) | (p.rgb << 8));
#else
  return p.rgb;
#endif
}

static inline Pixel rgb565Store(uint16_t v) {
#ifdef PINGO_PIXEL_RGB565_BIG_ENDIAN
  return (Pixel){(uint16_t)((v >> 8) | (v << 8))};
#else
  return (Pixel){v};
#endif
}

extern Pixel pixelFromRGBA(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  (void)a;
  return rgb565Store((uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)));
}

// Expands each channel to 8 bits and copies the high bits into the low bits,
// so that full intensity gives 255 and not 248 or 252.
extern void pixelToRGB(Pixel p, uint8_t *r, uint8_t *g, uint8_t *b) {
  uint16_t v = rgb565Load(p);
  uint8_t r5 = (v >> 11) & 0x1F, g6 = (v >> 5) & 0x3F, b5 = v & 0x1F;
  *r = (uint8_t)((r5 << 3) | (r5 >> 2));
  *g = (uint8_t)((g6 << 2) | (g6 >> 4));
  *b = (uint8_t)((b5 << 3) | (b5 >> 2));
}

extern Pixel pixelRandom() { return rgb565Store((uint16_t)rand()); }

extern Pixel pixelFromUInt8(uint8_t g) { return pixelFromRGBA(g, g, g, 255); }

extern uint8_t pixelToUInt8(Pixel *p) {
  uint8_t r, g, b;
  pixelToRGB(*p, &r, &g, &b);
  return (uint8_t)((r + g + b) / 3);
}

// Scales the 5- and 6-bit channels directly, with no 8-bit round trip.
// f is in [0, 1], as for the other formats.
extern Pixel pixelMul(Pixel p, float f) {
  uint16_t v = rgb565Load(p);
  uint16_t r = (uint16_t)(((v >> 11) & 0x1F) * f);
  uint16_t g = (uint16_t)(((v >> 5) & 0x3F) * f);
  uint16_t b = (uint16_t)((v & 0x1F) * f);
  return rgb565Store((uint16_t)((r << 11) | (g << 5) | b));
}
extern Pixel pixelScale(Pixel p, uint16_t f) {
  uint16_t v = rgb565Load(p);
  uint32_t r = ((uint32_t)((v >> 11) & 0x1F) * f) >> 8;
  uint32_t g = ((uint32_t)((v >> 5) & 0x3F) * f) >> 8;
  uint32_t b = ((uint32_t)(v & 0x1F) * f) >> 8;
  return rgb565Store((uint16_t)((r << 11) | (g << 5) | b));
}
#endif

#ifdef PINGO_PIXEL_RGB888
extern Pixel pixelRandom() {
  return (Pixel){(uint8_t)rand(), (uint8_t)rand(), (uint8_t)rand()};
}

extern Pixel pixelMul(Pixel p, float f) {
  return (Pixel){p.r * f, p.g * f, p.b * f};
}

extern Pixel pixelFromUInt8(uint8_t g) { return (Pixel){g, g, g}; }

extern uint8_t pixelToUInt8(Pixel *p) { return (p->r + p->g + p->b) / 3; }

extern Pixel pixelFromRGBA(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  (void)a;
  return (Pixel){r, g, b};
}
extern void pixelToRGB(Pixel p, uint8_t *r, uint8_t *g, uint8_t *b) {
  *r = p.r;
  *g = p.g;
  *b = p.b;
}


extern Pixel pixelScale(Pixel p, uint16_t f) {
  return (Pixel){(uint8_t)((p.r * f) >> 8), (uint8_t)((p.g * f) >> 8),
                 (uint8_t)((p.b * f) >> 8)};
}
#endif

#ifdef PINGO_PIXEL_RGBA8888
extern Pixel pixelRandom() {
  return (Pixel){(uint8_t)rand(), (uint8_t)rand(), (uint8_t)rand(), 255};
}

extern Pixel pixelFromUInt8(uint8_t g) { return (Pixel){g, g, g, 255}; }
extern uint8_t pixelToUInt8(Pixel *p) { return (p->r + p->g + p->b) / 3; }

extern Pixel pixelFromRGBA(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  return (Pixel){r, g, b, a};
}

extern Pixel pixelMul(Pixel p, float f) {
  return (Pixel){p.r * f, p.g * f, p.b * f, p.a};
}

extern void pixelToRGB(Pixel p, uint8_t *r, uint8_t *g, uint8_t *b) {
  *r = p.r;
  *g = p.g;
  *b = p.b;
}


extern Pixel pixelScale(Pixel p, uint16_t f) {
  return (Pixel){(uint8_t)((p.r * f) >> 8), (uint8_t)((p.g * f) >> 8),
                 (uint8_t)((p.b * f) >> 8), p.a};
}
#endif

#ifdef PINGO_PIXEL_BGRA8888
extern Pixel pixelRandom() {
  return (Pixel){(uint8_t)rand(), (uint8_t)rand(), (uint8_t)rand(), 255};
}

extern Pixel pixelFromUInt8(uint8_t g) { return (Pixel){g, g, g, 255}; }

extern uint8_t pixelToUInt8(Pixel *p) { return (p->r + p->g + p->b) / 3; }

extern Pixel pixelFromRGBA(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  return (Pixel){b, g, r, a};
}

extern Pixel pixelMul(Pixel p, float f) {
  return (Pixel){p.b * f, p.g * f, p.r * f, p.a};
}

extern void pixelToRGB(Pixel p, uint8_t *r, uint8_t *g, uint8_t *b) {
  *r = p.r;
  *g = p.g;
  *b = p.b;
}


extern Pixel pixelScale(Pixel p, uint16_t f) {
  return (Pixel){(uint8_t)((p.b * f) >> 8), (uint8_t)((p.g * f) >> 8),
                 (uint8_t)((p.r * f) >> 8), p.a};
}
#endif
