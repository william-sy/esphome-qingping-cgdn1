"""The runtime time-zone table (components/cgdn1_night/timezones.h) against Python's zoneinfo, and
the "Time zone" select options in packages/clock_sntp.yaml against the table."""
from datetime import datetime, timezone
from pathlib import Path
import re
import shutil
import subprocess

import pytest

try:
    from zoneinfo import ZoneInfo
except ImportError:  # pragma: no cover
    ZoneInfo = None

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "components/cgdn1_night/timezones.h"


def _zone_names():
    return re.findall(r'CGDN1_(?:CET|EET|GMT|US|FIXED)\("([^"]+)"|\{"([^"]+)", -', HEADER.read_text())


def _names():
    return [a or b for a, b in _zone_names()]


def test_table_is_not_empty_and_has_unique_names():
    names = _names()
    assert len(names) > 40 and len(names) == len(set(names))


def test_select_options_match_the_table():
    yaml_text = (ROOT / "packages/clock_sntp.yaml").read_text()
    opts = re.search(r"options:\n((?:\s+- .*\n)+)", yaml_text).group(1)
    listed = [o.strip()[2:].strip().strip('"') for o in opts.strip().splitlines()]
    assert listed[0] == "Build default"
    assert listed[1:] == _names()


@pytest.mark.skipif(ZoneInfo is None, reason="zoneinfo missing")
def test_offsets_match_zoneinfo_through_2026_and_2027(tmp_path):
    cc = shutil.which("c++")
    assert cc
    src = tmp_path / "t.cpp"
    src.write_text(r'''
#include "timezones.h"
#include <cstdio>
using namespace esphome::cgdn1_night;
int main() {
  for (const Zone &z : ZONES)
    for (int64_t t = 1767225600; t < 1830297600; t += 3 * 3600 + 7 * 60)  // 2026-01-01 .. 2028-01-01
      std::printf("%s %lld %d\n", z.name, (long long) t, (int) utc_offset_east(z, t));
}''')
    exe = tmp_path / "t"
    subprocess.run([cc, "-std=c++17", "-Wall", "-Werror", f"-I{HEADER.parent}", str(src), "-o", str(exe)], check=True)
    out = subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout.splitlines()
    zones = {}
    bad = []
    for line in out:
        name, t, off = line.rsplit(" ", 2)
        z = zones.setdefault(name, ZoneInfo(name))
        want = int(datetime.fromtimestamp(int(t), tz=timezone.utc).astimezone(z).utcoffset().total_seconds())
        if want != int(off):
            bad.append((name, t, off, want))
    assert not bad, bad[:5]
