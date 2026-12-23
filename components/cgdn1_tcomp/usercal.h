#pragma once
// User calibration of a reading (stock *_offset / *_zoom): out = x + offset, or with a non-zero zoom
// x * (1 + zoom / 1000) (the zoom replaces the offset, like stock's temperature/humidity zoom).
// NaN stays NaN; the result is clamped to [lo, hi]. Pure, host-tested (tests/test_usercal.py).
#include <cmath>

namespace tcomp {

inline float apply_user_cal(float x, float offset, float zoom, float lo, float hi) {
  if (std::isnan(x))
    return x;
  const float off = std::isnan(offset) ? 0.0f : offset;
  const float z = std::isnan(zoom) ? 0.0f : zoom;
  float y = z != 0.0f ? x + x * z / 1000.0f : x + off;
  return y < lo ? lo : y > hi ? hi : y;
}

}  // namespace tcomp
