#pragma once
// WiFi / battery status icons (top corners of the sensor pages) and the clock page. Pure: drawing
// goes through a plot(x, y) callback, so the host tests (tests/test_status_page.py) compile this
// with plain g++ and can render it as text.
//
// The WiFi frames are the stock bitmaps (oled_gui_draw_wifi_ico, stock_icons.h). The stock battery
// bitmap could not be recovered from the app image, so the battery is drawn here: an outline with
// a terminal and a fill that follows the percent.
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "stock_page.h"

namespace esphome::cgdn1_display {

/// Both icons live in a 24 x 15 cell.
static constexpr int STATUS_W = 24, STATUS_H = 15;

/// WiFi frame for the link: nullptr (draws nothing) is never returned; "not connected" is the
/// crossed-out stock frame, connected maps the RSSI to 1..3 bars (stock draws bars + a dot).
inline const StockIcon &wifi_frame(bool connected, int rssi_dbm) {
  if (!connected)
    return ICON_WIFI_ERROR;
  const int bars = rssi_dbm >= -60 ? 3 : rssi_dbm >= -72 ? 2 : rssi_dbm >= -82 ? 1 : 0;
  return *WIFI_LEVELS[bars];
}

template<typename Plot> void draw_wifi(bool connected, int rssi_dbm, int x, int y, Plot plot) {
  draw_stock_icon(wifi_frame(connected, rssi_dbm), x, y, plot);
}

/// Battery in the 24 x 15 cell at (x, y): body 21 x 11 with a 2 x 5 terminal on the right, the
/// inside filled left to right in proportion to `percent` (0..100; NaN draws an empty body with a
/// dash). While charging the caller passes a rising animated percent.
template<typename Plot> void draw_battery(float percent, int x, int y, Plot plot) {
  const int top = y + 2;
  for (int c = 0; c < 21; c++) {
    plot(x + c, top);
    plot(x + c, top + 10);
  }
  for (int r = 0; r < 11; r++) {
    plot(x, top + r);
    plot(x + 20, top + r);
  }
  for (int r = 0; r < 5; r++) {
    plot(x + 21, top + 3 + r);
    plot(x + 22, top + 3 + r);
  }
  if (std::isnan(percent)) {
    for (int c = 7; c < 14; c++)
      plot(x + c, top + 5);
    return;
  }
  const float pc = percent < 0.0f ? 0.0f : percent > 100.0f ? 100.0f : percent;
  const int fill = (int) std::lround(pc * 16.0f / 100.0f);  // inside is 17 x 7 with a 1 px gap
  for (int c = 0; c < fill; c++)
    for (int r = 0; r < 7; r++)
      plot(x + 2 + c, top + 2 + r);
}

/// Percent to draw while charging: the fill steps up from `percent` to full, one step a second.
inline float battery_charging_percent(float percent, uint32_t now_ms) {
  const float p = std::isnan(percent) ? 0.0f : percent;
  const int steps = 5;
  const float span = 100.0f - p;
  return p + span * (float) ((now_ms / 1000) % steps) / (float) (steps - 1);
}

// ---- Clock page ---------------------------------------------------------------------------

struct ClockText {
  int digits[4];
  int n;          // 3 or 4 digits (12 h mode drops the leading zero of the hour)
  bool pm;        // 12 h mode only
  bool h12;
  bool valid;
};

inline ClockText clock_text(bool valid, int hour, int minute, bool h12) {
  ClockText t{};
  t.valid = valid;
  t.h12 = h12;
  if (!valid)
    return t;
  int h = hour;
  if (h12) {
    t.pm = h >= 12;
    h = h % 12;
    if (h == 0)
      h = 12;
  }
  int n = 0;
  if (!h12 || h >= 10)
    t.digits[n++] = h / 10;
  t.digits[n++] = h % 10;
  t.digits[n++] = minute / 10;
  t.digits[n++] = minute % 10;
  t.n = n;
  return t;
}

/// Digit cell width (the HUGE glyphs are 32 wide, "1" 16), and the colon gap.
static constexpr int CLOCK_CELL = 34, CLOCK_COLON_W = 10;

/// HH:MM in the HUGE digits, centred on x = 80 at the stock digit row, page origin (ox, oy).
/// Invalid time: "--:--" as 12 px dashes in the same cells.
template<typename Plot> void draw_clock(const ClockText &t, int ox, int oy, Plot plot) {
  const int n = t.valid ? t.n : 4;
  const int total = n * CLOCK_CELL + CLOCK_COLON_W;
  int x = ox + 80 - total / 2;
  const int hour_digits = n - 2;
  for (int i = 0; i < n; i++) {
    if (i == hour_digits) {  // colon: two 4 x 4 squares
      const int cx = x + (CLOCK_COLON_W - 4) / 2;
      for (int dy = 0; dy < 4; dy++)
        for (int dx = 0; dx < 4; dx++) {
          plot(cx + dx, oy + HUGE_Y + 16 + dy);
          plot(cx + dx, oy + HUGE_Y + 36 + dy);
        }
      x += CLOCK_COLON_W;
    }
    if (t.valid) {
      const StockIcon &g = *HUGE_DIGITS[t.digits[i]];
      draw_stock_icon(g, x + (CLOCK_CELL - 2 - g.width) / 2, oy + HUGE_Y, plot);
    } else {
      for (int dy = 0; dy < 4; dy++)
        for (int dx = 0; dx < 18; dx++)
          plot(x + 7 + dx, oy + HUGE_Y + 26 + dy);
    }
    x += CLOCK_CELL;
  }
  if (t.valid && t.h12) {  // "AM" / "PM" below the digits, 5x7 glyphs at 2x, centred
    static constexpr uint8_t A[5] = {0x7E, 0x11, 0x11, 0x11, 0x7E}, P[5] = {0x7F, 0x09, 0x09, 0x09, 0x06},
                             M[5] = {0x7F, 0x02, 0x0C, 0x02, 0x7F};
    const uint8_t *g[2] = {t.pm ? P : A, M};
    for (int i = 0; i < 2; i++)
      for (int c = 0; c < 5; c++)
        for (int r = 0; r < 7; r++)
          if (g[i][c] & (1 << r))
            for (int dx = 0; dx < 2; dx++)
              for (int dy = 0; dy < 2; dy++)
                plot(ox + 80 - 11 + i * 12 + c * 2 + dx, oy + HUGE_Y + 62 + r * 2 + dy);
  }
}

/// Ink box of the clock page for the bounce range (includes AM/PM in 12 h mode).
inline Rect clock_ink(const ClockText &t) {
  Rect r;
  bool any = false;
  draw_clock(t, 0, 0, [&](int x, int y) {
    const Rect px{x, y, x + 1, y + 1};
    r = any ? r.united(px) : px;
    any = true;
  });
  return r;
}

}  // namespace esphome::cgdn1_display
