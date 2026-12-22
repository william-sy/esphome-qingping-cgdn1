#pragma once
// Streams the inactive OTA partition (the stock firmware before the first ESPHome-over-ESPHome
// OTA) once, to the first client that sends the shared token, then shuts the listener down.
// Fail closed: refused unless the slot's app descriptor is readable and differs from the running
// image's project name (a previous ESPHome build there would carry the same credentials).
#include "esphome/core/component.h"
#include "esphome/core/log.h"

#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lwip/sockets.h>
#include <cstring>

namespace esphome::cgdn1_dump {

class Cgdn1Dump : public Component {
 public:
  void set_port(uint16_t port) { port_ = port; }
  void set_token(const std::string &token) { token_ = token; }
  void set_expect_project(const std::string &name) { expect_project_ = name; }
  float get_setup_priority() const override { return setup_priority::LATE; }
  void setup() override {
    xTaskCreate(&Cgdn1Dump::task_, "cgdn1_dump", 4096, this, 1, nullptr);
  }
  void dump_config() override { ESP_LOGCONFIG("cgdn1_dump", "Inactive-slot dump on TCP port %u", port_); }

 protected:
  static void task_(void *arg) {
    auto *self = static_cast<Cgdn1Dump *>(arg);
    // Wait for the network to be up (lwip accepts a bind before, but be explicit about it).
    vTaskDelay(pdMS_TO_TICKS(15000));
    int srv = lwip_socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    lwip_setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(self->port_);
    if (srv < 0 || lwip_bind(srv, (sockaddr *) &addr, sizeof(addr)) != 0 || lwip_listen(srv, 1) != 0) {
      ESP_LOGE("cgdn1_dump", "cannot listen on port %u", self->port_);
      vTaskDelete(nullptr);
      return;
    }
    for (;;) {
      int c = lwip_accept(srv, nullptr, nullptr);
      if (c < 0) continue;
      if (!self->authorised_(c)) { lwip_close(c); continue; }
      const esp_partition_t *part = esp_ota_get_next_update_partition(nullptr);  // never the running one
      esp_app_desc_t desc{}, mine{};
      if (part == nullptr || part == esp_ota_get_running_partition() ||
          esp_ota_get_partition_description(part, &desc) != ESP_OK ||
          esp_ota_get_partition_description(esp_ota_get_running_partition(), &mine) != ESP_OK ||
          !self->project_ok_(desc, mine)) {
        ESP_LOGE("cgdn1_dump", "inactive slot unreadable or not a different firmware, refusing");
        lwip_close(c);
        continue;
      }
      ESP_LOGI("cgdn1_dump", "inactive slot holds \"%.32s\" %.32s", desc.project_name, desc.version);
      static uint8_t buf[2048];
      bool ok = true;
      for (uint32_t off = 0; off < part->size && ok; off += sizeof(buf)) {
        const size_t n = std::min<size_t>(sizeof(buf), part->size - off);
        if (esp_partition_read(part, off, buf, n) != ESP_OK) { ok = false; break; }
        for (size_t sent = 0; sent < n;) {
          const int w = lwip_send(c, buf + sent, n - sent, 0);
          if (w <= 0) { ok = false; break; }
          sent += w;
        }
        vTaskDelay(1);  // let the main loop and WiFi breathe
      }
      ESP_LOGI("cgdn1_dump", "dump %s", ok ? "complete" : "aborted");
      lwip_close(c);
      if (ok) break;  // one-shot: stop listening after a complete dump
    }
    lwip_close(srv);
    ESP_LOGI("cgdn1_dump", "done, listener closed (reboot to dump again)");
    vTaskDelete(nullptr);
  }
  // First line from the client must equal the token (constant-time compare, 5 s to send it).
  bool authorised_(int c) {
    // One overall 5 s deadline for the whole line, and a hard cap on every received byte.
    const TickType_t start = xTaskGetTickCount(), limit = pdMS_TO_TICKS(5000);
    char line[65] = {};
    size_t n = 0, seen = 0;
    while (seen < 80) {
      const TickType_t used = xTaskGetTickCount() - start;
      if (used >= limit) return false;
      const uint32_t left_ms = (limit - used) * portTICK_PERIOD_MS;
      timeval tv{int(left_ms / 1000), int(left_ms % 1000) * 1000};
      lwip_setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
      char ch;
      if (lwip_recv(c, &ch, 1, 0) != 1) return false;
      seen++;
      if (ch == '\n') break;
      if (ch == '\r') continue;
      if (n >= sizeof(line) - 1) return false;
      line[n++] = ch;
    }
    if (seen >= 80) return false;
    unsigned diff = unsigned(n ^ token_.size());
    for (size_t i = 0; i < token_.size() && i < sizeof(line) - 1; i++) diff |= unsigned(line[i] ^ token_[i]);
    return diff == 0 && !token_.empty();
  }
  // Allowlist when `expect_project` is set (exact match, fail closed). Without it, the best that can
  // be done before the stock name is known: refuse the running project's name and anything "esphome*".
  bool project_ok_(const esp_app_desc_t &desc, const esp_app_desc_t &mine) const {
    if (!expect_project_.empty())
      return std::strncmp(desc.project_name, expect_project_.c_str(), sizeof(desc.project_name)) == 0;
    return std::strncmp(desc.project_name, mine.project_name, sizeof(desc.project_name)) != 0 &&
           std::strncmp(desc.project_name, "esphome", 7) != 0;
  }
  std::string token_, expect_project_;
  uint16_t port_{8266};
};

}  // namespace esphome::cgdn1_dump
