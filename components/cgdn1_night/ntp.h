#pragma once
// Change the SNTP server at runtime ("NTP server" text entity, packages/clock_sntp.yaml). ESPHome's
// sntp component sets its servers once at boot; the underlying ESP-IDF client lets us restart it with
// a new first server. lwIP keeps the pointer it is given, so the name lives in a static string.
#include <string>

#include "esp_sntp.h"

namespace cgdn1_night {

/// Use `server` first, then the public pool servers as fallbacks. Empty names are ignored.
inline bool set_ntp_server(const std::string &server) {
  static std::string current;  // outlives the call: lwIP stores the pointer
  if (server.empty() || server.size() > 63)
    return false;
  current = server;
  esp_sntp_stop();
  esp_sntp_setservername(0, current.c_str());
  esp_sntp_setservername(1, "0.pool.ntp.org");  // string literals: static storage
  esp_sntp_setservername(2, "1.pool.ntp.org");
  esp_sntp_init();
  return true;
}

}  // namespace cgdn1_night
