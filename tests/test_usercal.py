"""tcomp::apply_user_cal: offset, zoom (replaces the offset), clamps, NaN."""
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_user_cal(tmp_path):
    cc = shutil.which("c++")
    assert cc
    src = tmp_path / "t.cpp"
    src.write_text(r'''
#include "usercal.h"
#include <cassert>
#include <cmath>
using tcomp::apply_user_cal;
int main() {
  assert(apply_user_cal(500, 0, 0, 0, 10000) == 500);
  assert(apply_user_cal(500, 25, 0, 0, 10000) == 525);          // offset
  assert(apply_user_cal(500, 25, 100, 0, 10000) == 550);        // zoom 100 = +10 %, replaces the offset
  assert(apply_user_cal(500, 0, -50, 0, 10000) == 475);
  assert(apply_user_cal(5, -20, 0, 0, 1000) == 0);              // clamp at 0
  assert(apply_user_cal(990, 0, 100, 0, 1000) == 1000);         // clamp at the top
  assert(std::isnan(apply_user_cal(NAN, 5, 5, 0, 10)));
  assert(apply_user_cal(100, NAN, NAN, 0, 1000) == 100);        // unset settings change nothing
  return 0;
}
''')
    exe = tmp_path / "t"
    subprocess.run([cc, "-std=c++17", "-Wall", "-Wextra", "-Werror", f"-I{ROOT / 'components/cgdn1_tcomp'}", str(src), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
