#pragma once
// WiFi / battery status icons (top corners of the sensor pages) and the clock page. Pure: drawing
// goes through a plot(x, y) callback, so the host tests (tests/test_status_page.py) compile this
// with plain g++ and can render it as text.
//
// Both icons are drawn here: the stock WiFi bitmap (oled_gui_draw_wifi_ico) is 24 x 15, larger than
// wanted and unusable scaled down, and the stock battery bitmap could not be recovered from the
// app image. WiFi: a dot and three arcs; battery: an outline with a terminal and a fill that
// follows the percent.
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "stock_page.h"

namespace esphome::cgdn1_display {

/// Both icons live in a 16 x 10 cell. (The stock WiFi bitmap is 24 x 15 and its thin arcs turn to
/// blobs when scaled down, so the icon is drawn here: a dot and three arcs like stock's.)
static constexpr int STATUS_W = 16, STATUS_H = 10;

/// Number of arcs lit for a link: 0 = dot only .. 3 = full. RSSI thresholds are ours.
inline int wifi_bars(int rssi_dbm) { return rssi_dbm >= -60 ? 3 : rssi_dbm >= -72 ? 2 : rssi_dbm >= -82 ? 1 : 0; }

/// WiFi at (x, y) in the 16 x 10 cell, drawn in a 15 x 10 box: dot at the bottom centre, arcs
/// above it (inner, middle, outer), `bars` of them lit; not connected = an X.
template<typename Plot> void draw_wifi(bool connected, int rssi_dbm, int x, int y, Plot plot) {
  static constexpr const char *outer[4] = {"....#######....", "..##.......##..", ".#...........#.", "#.............#"};
  static constexpr const char *middle[3] = {".....#####.....", "...##.....##...", "..#.........#.."};
  static constexpr const char *inner[2] = {"......###......", ".....#...#....."};
  auto row = [&](const char *r, int dy) {
    for (int c = 0; c < 15; c++)
      if (r[c] == '#')
        plot(x + c, y + dy);
  };
  if (!connected) {
    for (int i = 0; i < 8; i++) {
      plot(x + 4 + i, y + 1 + i);
      plot(x + 11 - i, y + 1 + i);
    }
    return;
  }
  const int bars = wifi_bars(rssi_dbm);
  plot(x + 7, y + 9);  // the dot
  if (bars >= 1)
    for (int i = 0; i < 2; i++)
      row(inner[i], 7 + i);
  if (bars >= 2)
    for (int i = 0; i < 3; i++)
      row(middle[i], 4 + i);
  if (bars >= 3)
    for (int i = 0; i < 4; i++)
      row(outer[i], i);
}

/// Battery in the 16 x 10 cell at (x, y): body 14 x 8 with a 2 x 4 terminal on the right, the
/// inside filled left to right in proportion to `percent` (0..100; NaN draws an empty body with a
/// dash). While charging the caller passes a rising animated percent.
template<typename Plot> void draw_battery(float percent, int x, int y, Plot plot) {
  const int top = y + 1;
  for (int c = 0; c < 14; c++) {
    plot(x + c, top);
    plot(x + c, top + 7);
  }
  for (int r = 0; r < 8; r++) {
    plot(x, top + r);
    plot(x + 13, top + r);
  }
  for (int r = 0; r < 4; r++) {
    plot(x + 14, top + 2 + r);
    plot(x + 15, top + 2 + r);
  }
  if (std::isnan(percent)) {
    for (int c = 5; c < 9; c++)
      plot(x + c, top + 4);
    return;
  }
  const float pc = percent < 0.0f ? 0.0f : percent > 100.0f ? 100.0f : percent;
  const int fill = (int) std::lround(pc * 10.0f / 100.0f);  // inside is 10 x 4 with a 1 px gap
  for (int c = 0; c < fill; c++)
    for (int r = 0; r < 4; r++)
      plot(x + 2 + c, top + 2 + r);
}

/// Charging bolt, 5 x 9, top-left at (x, y): shown next to the battery while mains / USB is present.
template<typename Plot> void draw_bolt(int x, int y, Plot plot) {
  static constexpr const char *rows[9] = {"...##", "..##.", ".##..", "#####", "..##.", ".##..", "##...", "#....", "....."};
  for (int r = 0; r < 8; r++)
    for (int c = 0; c < 5; c++)
      if (rows[r][c] == '#')
        plot(x + c, y + r);
}

/// Percent to draw while charging: the fill steps up from `percent` to full, one step a second.
inline float battery_charging_percent(float percent, uint32_t now_ms) {
  const float p = std::isnan(percent) ? 0.0f : percent;
  const int steps = 5;
  const float span = 100.0f - p;
  return p + span * (float) ((now_ms / 1000) % steps) / (float) (steps - 1);
}

// ---- Charge screen (stock "shut down and charge") ----------------------------------------------

/// Big battery with its percent, for the "power off" on USB: outline 114 x 46 with a terminal, the
/// fill in proportion to `percent` (rising in steps while charging), the number in the stock HUGE
/// digits below it with the stock "%" glyph. Page origin (0, 0), 160 x 128.
template<typename Plot> void draw_charge_screen(float percent, bool charging, uint32_t now_ms, Plot plot) {
  const float shown = charging ? battery_charging_percent(percent, now_ms) : percent;
  const int x0 = 20, y0 = 8, w = 114, h = 46;
  for (int c = 0; c < w; c++)
    for (int t = 0; t < 2; t++) {
      plot(x0 + c, y0 + t);
      plot(x0 + c, y0 + h - 1 - t);
    }
  for (int r = 0; r < h; r++)
    for (int t = 0; t < 2; t++) {
      plot(x0 + t, y0 + r);
      plot(x0 + w - 1 - t, y0 + r);
    }
  for (int r = 14; r < h - 14; r++)
    for (int t = 0; t < 6; t++)
      plot(x0 + w + t, y0 + r);
  if (!std::isnan(shown)) {
    const float pc = shown < 0.0f ? 0.0f : shown > 100.0f ? 100.0f : shown;
    const int fill = (int) std::lround(pc * (w - 10) / 100.0f);
    for (int c = 0; c < fill; c++)
      for (int r = 5; r < h - 5; r++)
        plot(x0 + 5 + c, y0 + r);
  }
  const int value = std::isnan(percent) ? 0 : (int) std::lround(percent < 0 ? 0 : percent > 100 ? 100 : percent);
  const HugeNumber hn = huge_number(value, false);
  const int oy = 68 - HUGE_Y;
  for (int i = 0; i < hn.n; i++)
    draw_stock_icon(*hn.parts[i].icon, hn.parts[i].x, oy + HUGE_Y, plot);
  draw_stock_icon(ICON_PERCENT, 80 + (hn.width >> 1), oy + PERCENT_Y, plot);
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
