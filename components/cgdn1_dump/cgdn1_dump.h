#pragma once
// Streams the inactive OTA partition (the stock firmware before the first ESPHome-over-ESPHome
// OTA) to whoever connects to the TCP port, then closes. Read-only; the running slot is refused.
#include "esphome/core/component.h"
#include "esphome/core/log.h"

#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lwip/sockets.h>

namespace esphome::cgdn1_dump {

class Cgdn1Dump : public Component {
 public:
  void set_port(uint16_t port) { port_ = port; }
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
      const esp_partition_t *part = esp_ota_get_next_update_partition(nullptr);  // never the running one
      if (part == nullptr || part == esp_ota_get_running_partition()) {
        ESP_LOGE("cgdn1_dump", "no inactive OTA partition");
        lwip_close(c);
        continue;
      }
      ESP_LOGI("cgdn1_dump", "sending %s (0x%x, %u bytes)", part->label, (unsigned) part->address,
               (unsigned) part->size);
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
    }
  }
  uint16_t port_{8266};
};

}  // namespace esphome::cgdn1_dump
