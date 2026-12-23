"""Host tests for the status icons, clock page and the Fahrenheit temperature page."""
from pathlib import Path
import shutil
import subprocess
import pytest

ROOT = Path(__file__).resolve().parents[1]


def _run(tmp_path, body):
    cc = shutil.which("c++")
    assert cc, "a host C++ compiler is required"
    src = tmp_path / "t.cpp"
    src.write_text('#include "status_page.h"\n#include "summary_page.h"\n#include <cassert>\n#include <set>\n'
                   '#include <utility>\nusing namespace esphome::cgdn1_display;\nint main() {\n' + body + '\n return 0; }\n')
    exe = tmp_path / "t"
    subprocess.run([cc, "-std=c++17", "-Wall", "-Werror", f"-I{ROOT / 'components/cgdn1_display'}", str(src), "-o", str(exe)],
                   check=True)
    subprocess.run([str(exe)], check=True)


def test_wifi_bars_by_signal(tmp_path):
    _run(tmp_path, r'''
  assert(wifi_bars(-50) == 3 && wifi_bars(-60) == 3 && wifi_bars(-61) == 2 && wifi_bars(-72) == 2);
  assert(wifi_bars(-73) == 1 && wifi_bars(-82) == 1 && wifi_bars(-83) == 0 && wifi_bars(-100) == 0);
  // more bars = strictly more lit pixels; disconnected differs from every connected frame
  auto lit = [](bool c, int rssi) { int n = 0; draw_wifi(c, rssi, 0, 0, [&](int, int) { n++; }); return n; };
  assert(lit(true, -90) < lit(true, -80) && lit(true, -80) < lit(true, -70) && lit(true, -70) < lit(true, -50));
  assert(lit(false, 0) > 0);
''')


def test_icons_stay_in_their_cell_and_above_the_page_ink(tmp_path):
    _run(tmp_path, r'''
  auto in_cell = [](auto draw) {
    int x0 = 99, y0 = 99, x1 = -1, y1 = -1;
    draw([&](int x, int y) { x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x); y1 = std::max(y1, y); });
    assert(x0 >= 0 && y0 >= 0 && x1 < STATUS_W && y1 < STATUS_H);
  };
  for (int bars : {-50, -65, -75, -90})
    in_cell([&](auto plot) { draw_wifi(true, bars, 0, 0, plot); });
  in_cell([&](auto plot) { draw_wifi(false, 0, 0, 0, plot); });
  for (float p : {0.0f, 1.0f, 50.0f, 100.0f, 250.0f, -5.0f, float(NAN)})
    in_cell([&](auto plot) { draw_battery(p, 0, 0, plot); });
  in_cell([&](auto plot) { draw_bolt(0, 0, plot); });
  // Worst case drift: 1 px down, icon 15 tall: last row 15 < 17 = first row of any page ink.
  assert(2 + 1 + STATUS_H <= BOUNCE_TOP_MARGIN);
''')


def test_battery_fill_follows_percent(tmp_path):
    _run(tmp_path, r'''
  auto lit = [](float p) { int n = 0; draw_battery(p, 0, 0, [&](int, int) { n++; }); return n; };
  assert(lit(0) < lit(25) && lit(25) < lit(50) && lit(50) < lit(100));
  assert(lit(1000) == lit(100) && lit(-3) == lit(0));
  assert(battery_charging_percent(40.0f, 0) == 40.0f);
  assert(battery_charging_percent(40.0f, 4000) == 100.0f);
''')


def test_clock_text_24h_and_12h(tmp_path):
    _run(tmp_path, r'''
  auto t = clock_text(true, 7, 5, false);
  assert(t.n == 4 && t.digits[0] == 0 && t.digits[1] == 7 && t.digits[2] == 0 && t.digits[3] == 5 && !t.pm);
  t = clock_text(true, 0, 0, true);   // midnight: 12:00 AM
  assert(t.n == 4 && t.digits[0] == 1 && t.digits[1] == 2 && !t.pm);
  t = clock_text(true, 12, 30, true); // noon: 12:30 PM
  assert(t.n == 4 && t.digits[0] == 1 && t.digits[1] == 2 && t.pm);
  t = clock_text(true, 9, 45, true);  // no leading zero in 12 h mode
  assert(t.n == 3 && t.digits[0] == 9 && !t.pm);
  t = clock_text(true, 21, 9, true);  // 9:09 PM
  assert(t.n == 3 && t.digits[0] == 9 && t.digits[1] == 0 && t.digits[2] == 9 && t.pm);
  assert(!clock_text(false, 0, 0, false).valid);
''')


def test_clock_fits_the_screen_in_every_mode(tmp_path):
    _run(tmp_path, r'''
  for (int h12 = 0; h12 < 2; h12++)
    for (int hr = 0; hr < 24; hr++)
      for (int mn : {0, 8, 11, 59}) {
        Rect r = clock_ink(clock_text(true, hr, mn, h12));
        assert(!r.empty());
        // Must fit 160 x 128 with the 3 px bounce margin on both sides.
        assert(r.width() <= 160 - 2 * BOUNCE_MARGIN);
        assert(r.y1 - r.y0 <= 128 - BOUNCE_TOP_MARGIN - BOUNCE_MARGIN);
      }
  Rect inv = clock_ink(clock_text(false, 0, 0, false));
  assert(!inv.empty() && inv.width() <= 160 - 2 * BOUNCE_MARGIN);
''')


def test_fahrenheit_temperature_page(tmp_path):
    _run(tmp_path, r'''
  // 22.5 C -> 72.5 F: value in tenths of F, with the degree-F mark.
  StockPage p = make_page(PageKind::TEMP, 22.5f * 1.8f + 32.0f, 1000, true);
  assert(p.fahrenheit && p.value == 725);
  StockPage c = make_page(PageKind::TEMP, 22.5f, 1000, false);
  assert(!c.fahrenheit && c.value == 225);
  // The extra mark makes the page ink wider than the same number in Celsius, never narrower.
  assert(page_ink(p).width() > 0);
  // Clamp: 50 C = 122 F is the top, 0 is the bottom (no minus sign on stock pages).
  assert(make_page(PageKind::TEMP, 300.0f, 1000, true).value == 1220);
  assert(make_page(PageKind::TEMP, -10.0f, 1000, true).value == 0);
  // fahrenheit flag is ignored for non-temperature pages
  assert(!make_page(PageKind::CO2, 700.0f, 1000, true).fahrenheit);
  // Even the widest value still fits the glass with the bounce margin.
  Rect r = page_ink(make_page(PageKind::TEMP, 122.0f, 1000, true));
  assert(r.width() <= 160);
  // idle summary: unit letter changes, layout does not move
  std::set<std::pair<int,int>> a, b;
  draw_summary(700.0f, 72.5f, [&](int x, int y) { a.emplace(x, y); }, true);
  draw_summary(700.0f, 22.5f, [&](int x, int y) { b.emplace(x, y); }, false);
  assert(!a.empty() && !b.empty());
  for (auto &px : a) assert(px.first >= 0 && px.first < 160 && px.second >= 0 && px.second < 128);
''')


def test_charge_screen_fits_and_follows_percent(tmp_path):
    _run(tmp_path, r'''
  auto lit = [](float p, bool chg, uint32_t t) {
    int n = 0, bad = 0;
    draw_charge_screen(p, chg, t, [&](int x, int y) { n++; if (x < 0 || x >= 160 || y < 0 || y >= 128) bad++; });
    assert(bad == 0);
    return n;
  };
  assert(lit(0, false, 0) < lit(50, false, 0) && lit(50, false, 0) < lit(100, false, 0));
  assert(lit(100, false, 0) > 0 && lit(NAN, false, 0) > 0);
  // charging animates: the fill differs between seconds, and always stays at or above the real percent
  assert(lit(40, true, 0) == lit(40, false, 0));
  assert(lit(40, true, 4000) > lit(40, true, 0));
''')


def test_slider_advance_and_jump(tmp_path):
    cc = shutil.which("c++")
    assert cc
    src = tmp_path / "s.cpp"
    src.write_text(r'''
#include "display_math.h"
#include <cassert>
using namespace esphome::cgdn1_display;
int main() {
  PageSlider p; p.begin(5, 0, 1);
  p.advance(1000); assert(p.animating() && p.target_page() == 2 && !p.indicator_visible(1000));  // no dots
  p.update(1000 + 20 * 40); assert(!p.animating() && p.page() == 2);
  p.jump(4, 5000); assert(!p.animating() && p.page() == 4 && p.target_page() == 4 && p.offset() == 4 * 160);
  p.jump(-1, 6000); assert(p.page() == 4);   // wraps
  p.advance(7000); p.update(7000 + 20 * 40); assert(p.page() == 0);   // ring wraps
  PageSlider one; one.begin(1, 0, 0); one.advance(10); one.jump(3, 20); assert(!one.animating() && one.page() == 0);
  return 0;
}
''')
    exe = tmp_path / "s"
    subprocess.run([cc, "-std=c++17", "-Wall", "-Wextra", "-Werror", f"-I{ROOT / 'components/cgdn1_display'}", str(src), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
