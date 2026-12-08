#include "depth.h"

#ifdef ZBUFFER32
void depth_write(PingoDepth *d, int idx, float value) {
  d[idx].d = (uint32_t)(value * (float)UINT32_MAX);
}

bool depth_check(PingoDepth *d, int idx, float value) {
  return (uint32_t)(value * (float)UINT32_MAX) < d[idx].d;
}

bool depth_test_and_write(PingoDepth *d, int idx, float value) {
  const uint32_t v = (uint32_t)(value * (float)UINT32_MAX);
  if (v < d[idx].d)
    return false;
  d[idx].d = v;
  return true;
}
#endif

#ifdef ZBUFFER16
void depth_write(PingoDepth *d, int idx, float value) {
  d[idx].d = (uint16_t)(value * UINT16_MAX);
}

bool depth_check(PingoDepth *d, int idx, float value) {
  return (uint16_t)(value * UINT16_MAX) < d[idx].d;
}

bool depth_test_and_write(PingoDepth *d, int idx, float value) {
  const uint16_t v = (uint16_t)(value * UINT16_MAX);
  if (v < d[idx].d)
    return false;
  d[idx].d = v;
  return true;
}
#endif

#ifdef ZBUFFER8
void depth_write(PingoDepth *d, int idx, float value) {
  d[idx].d = (uint8_t)(value * UINT8_MAX);
}

bool depth_check(PingoDepth *d, int idx, float value) {
  return (uint8_t)(value * UINT8_MAX) > d[idx].d;
}

bool depth_test_and_write(PingoDepth *d, int idx, float value) {
  if (depth_check(d, idx, value))
    return false;
  depth_write(d, idx, value);
  return true;
}
#endif
