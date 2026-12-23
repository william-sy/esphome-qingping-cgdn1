#pragma once
// Time zones selectable at runtime ("Time zone" select, packages/clock_sntp.yaml). ESPHome parses
// zone strings at build time only, so the zones are listed here as POSIX-style rules and applied
// with time::set_global_tz() from the select's action. Pure: no ESPHome includes, host-tested
// (tests/test_timezones.py) against Python's zoneinfo for 2026-2027.
//
// Offsets are POSIX style: seconds WEST of UTC (CET = -3600). A rule "Mm.w.d/s" is month m, week w
// (5 = last), weekday d (0 = Sunday), at s seconds local time before the change.
#include <cstdint>
#include <cstring>

namespace esphome::cgdn1_night {

struct TzRule {
  uint8_t month, week, dow;
  int32_t secs;
};
struct Zone {
  const char *name;
  int32_t std_off, dst_off;  // seconds west of UTC; dst_off unused without DST
  bool dst;
  TzRule start, end;  // DST start (local standard time) and end (local DST time)
};

static constexpr TzRule EU_CET_S{3, 5, 0, 7200}, EU_CET_E{10, 5, 0, 10800};
static constexpr TzRule EU_GMT_S{3, 5, 0, 3600}, EU_GMT_E{10, 5, 0, 7200};
static constexpr TzRule EU_EET_S{3, 5, 0, 10800}, EU_EET_E{10, 5, 0, 14400};
static constexpr TzRule US_S{3, 2, 0, 7200}, US_E{11, 1, 0, 7200};
static constexpr TzRule AU_S{10, 1, 0, 7200}, AU_E{4, 1, 0, 10800};
static constexpr TzRule NZ_S{9, 5, 0, 7200}, NZ_E{4, 1, 0, 10800};
static constexpr TzRule NONE_R{0, 0, 0, 0};

#define CGDN1_CET(n) {n, -3600, -7200, true, EU_CET_S, EU_CET_E}
#define CGDN1_EET(n) {n, -7200, -10800, true, EU_EET_S, EU_EET_E}
#define CGDN1_GMT(n) {n, 0, -3600, true, EU_GMT_S, EU_GMT_E}
#define CGDN1_US(n, off) {n, off, off - 3600, true, US_S, US_E}
#define CGDN1_FIXED(n, off) {n, off, off, false, NONE_R, NONE_R}

static constexpr Zone ZONES[] = {
    CGDN1_FIXED("UTC", 0),
    CGDN1_GMT("Europe/London"),
    CGDN1_GMT("Europe/Dublin"),
    CGDN1_GMT("Europe/Lisbon"),
    CGDN1_CET("Europe/Amsterdam"),
    CGDN1_CET("Europe/Berlin"),
    CGDN1_CET("Europe/Brussels"),
    CGDN1_CET("Europe/Copenhagen"),
    CGDN1_CET("Europe/Madrid"),
    CGDN1_CET("Europe/Oslo"),
    CGDN1_CET("Europe/Paris"),
    CGDN1_CET("Europe/Prague"),
    CGDN1_CET("Europe/Rome"),
    CGDN1_CET("Europe/Stockholm"),
    CGDN1_CET("Europe/Vienna"),
    CGDN1_CET("Europe/Warsaw"),
    CGDN1_CET("Europe/Zurich"),
    CGDN1_EET("Europe/Athens"),
    CGDN1_EET("Europe/Helsinki"),
    CGDN1_EET("Europe/Kyiv"),
    CGDN1_FIXED("Europe/Istanbul", -10800),
    CGDN1_FIXED("Europe/Moscow", -10800),
    CGDN1_US("America/New_York", 18000),
    CGDN1_US("America/Toronto", 18000),
    CGDN1_US("America/Chicago", 21600),
    CGDN1_US("America/Denver", 25200),
    CGDN1_FIXED("America/Phoenix", 25200),
    CGDN1_US("America/Los_Angeles", 28800),
    CGDN1_US("America/Anchorage", 32400),
    CGDN1_FIXED("Pacific/Honolulu", 36000),
    CGDN1_FIXED("America/Sao_Paulo", 10800),
    CGDN1_FIXED("America/Argentina/Buenos_Aires", 10800),
    CGDN1_FIXED("America/Mexico_City", 21600),
    CGDN1_FIXED("Africa/Lagos", -3600),
    CGDN1_FIXED("Africa/Johannesburg", -7200),
    CGDN1_FIXED("Africa/Nairobi", -10800),
    CGDN1_FIXED("Asia/Dubai", -14400),
    CGDN1_FIXED("Asia/Kolkata", -19800),
    CGDN1_FIXED("Asia/Bangkok", -25200),
    CGDN1_FIXED("Asia/Singapore", -28800),
    CGDN1_FIXED("Asia/Shanghai", -28800),
    CGDN1_FIXED("Asia/Hong_Kong", -28800),
    CGDN1_FIXED("Asia/Tokyo", -32400),
    CGDN1_FIXED("Asia/Seoul", -32400),
    CGDN1_FIXED("Australia/Perth", -28800),
    CGDN1_FIXED("Australia/Brisbane", -36000),
    {"Australia/Sydney", -36000, -39600, true, AU_S, AU_E},
    {"Australia/Melbourne", -36000, -39600, true, AU_S, AU_E},
    {"Australia/Adelaide", -34200, -37800, true, AU_S, AU_E},
    {"Pacific/Auckland", -43200, -46800, true, NZ_S, NZ_E},
};
static constexpr int ZONE_COUNT = sizeof(ZONES) / sizeof(ZONES[0]);

inline const Zone *find_zone(const char *name) {
  for (const Zone &z : ZONES)
    if (std::strcmp(z.name, name) == 0)
      return &z;
  return nullptr;
}

// ---- reference evaluator (host tests only compare it with zoneinfo; the firmware uses ESPHome's own)

/// Days since 1970-01-01 of a civil date (Howard Hinnant's algorithm).
inline int64_t days_from_civil(int64_t y, int m, int d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}
inline int year_of(int64_t epoch) {
  int64_t z = (epoch >= 0 ? epoch / 86400 : (epoch - 86399) / 86400) + 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t y = yoe + era * 400;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  const int m = (int) (mp < 10 ? mp + 3 : mp - 9);
  return (int) (y + (m <= 2));
}
/// Local wall-clock seconds-since-epoch of the rule in `year` (day-of-month by rule).
inline int64_t rule_local_secs(const TzRule &r, int year) {
  const int64_t first = days_from_civil(year, r.month, 1);
  const int first_dow = (int) (((first % 7) + 11) % 7);  // 1970-01-01 was a Thursday (4)
  int day = 1 + ((r.dow - first_dow + 7) % 7) + (r.week - 1) * 7;
  static constexpr int mdays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
  const int dim = mdays[r.month - 1] + (r.month == 2 && leap ? 1 : 0);
  while (day > dim)
    day -= 7;
  return (first + day - 1) * 86400 + r.secs;
}
/// UTC offset in seconds EAST of UTC at `utc_epoch`.
inline int32_t utc_offset_east(const Zone &z, int64_t utc_epoch) {
  if (!z.dst)
    return -z.std_off;
  const int year = year_of(utc_epoch + (-z.std_off));
  const int64_t start_utc = rule_local_secs(z.start, year) + z.std_off;  // local std -> UTC
  const int64_t end_utc = rule_local_secs(z.end, year) + z.dst_off;      // local DST -> UTC
  const bool in_dst = start_utc < end_utc ? (utc_epoch >= start_utc && utc_epoch < end_utc)
                                          : (utc_epoch >= start_utc || utc_epoch < end_utc);
  return in_dst ? -z.dst_off : -z.std_off;
}

}  // namespace esphome::cgdn1_night
