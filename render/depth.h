#pragma once

#include "fwd.h"

#include <stdbool.h>
#include <stdint.h>

// Depth buffer format. Select one with a compile definition (-DZBUFFER16,
// CMake: -DPINGO_DEPTH_FORMAT=ZBUFFER16). With no definition, it is ZBUFFER32.
#if !defined(ZBUFFER32) && !defined(ZBUFFER16) && !defined(ZBUFFER8)
#define ZBUFFER32
#endif

#ifdef ZBUFFER32
struct PingoDepth {
  uint32_t d;
};
#endif

#ifdef ZBUFFER16
struct PingoDepth {
  uint16_t d;
};
#endif

#ifdef ZBUFFER8
struct PingoDepth {
  uint8_t d;
};
#endif

void depth_write(PingoDepth *d, int idx, float value);
bool depth_check(PingoDepth *d, int idx, float value);
// The same as !depth_check() followed by depth_write(), with one conversion.
// Returns true, and writes the value, if the new value is not behind the
// stored one.
bool depth_test_and_write(PingoDepth *d, int idx, float value);
