#pragma once
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/components/pmsa003i/pmsa003i.h"
#include <cmath>

namespace esphome::cgdn1_pm {
static constexpr const char *TAG = "cgdn1_pm";

// This controls the module's physical supply, not just its polling interval.
// The stock power latch remains owned by cgdn1_boot. GPIO18 is deliberately not
// touched: the two independent CGDN1 projects disagree on its exact function.
class Cgdn1Pm : public Component {
 public:
  void set_reader(pmsa003i::PMSA003IComponent *reader) { reader_ = reader; }
  void set_enable_pin(GPIOPin *pin) { enable_pin_ = pin; }
  void set_sensors(sensor::Sensor *pm1, sensor::Sensor *pm25, sensor::Sensor *pm10) {
    sensors_[0] = pm1; sensors_[1] = pm25; sensors_[2] = pm10;
  }
  void set_warmup_time(uint32_t ms) { warmup_ms_ = ms; }
  // The template switch restores before sensor setup. Save its request without
  // cutting the supply under PMSA003I::setup(), whose failed probe is permanent.
  void set_enabled(bool enabled) {
    if (enabled_ == enabled) return;
    enabled_ = enabled;
    if (setup_done_) apply_();
  }
  /// Duty cycle: 0 = module on and polled continuously; otherwise one reading every `ms`: power on,
  /// wait the warm-up, read once, power off. The last values stay published (and `ready()` true)
  /// until 3 cycles pass without a new reading. Never shorter than twice the warm-up.
  void set_cycle_ms(uint32_t ms) {
    if (ms != 0 && ms < 2 * warmup_ms_)
      ms = 2 * warmup_ms_;
    if (cycle_ms_ == ms)
      return;
    cycle_ms_ = ms;
    if (setup_done_)
      apply_();
  }
  uint32_t cycle_ms() const { return cycle_ms_; }
  bool enabled() const { return enabled_; }
  bool ready() const { return ready_; }
  float get_setup_priority() const override { return setup_priority::DATA - 1.0f; }
  void setup() override {
    // cgdn1_boot already held the rail high for the reader's initial probe.
    // Preserve that level while configuring the output; then apply restoration.
    enable_pin_->digital_write(true);
    enable_pin_->setup();
    setup_done_ = true;
    apply_();
  }
  void dump_config() override {
    ESP_LOGCONFIG("cgdn1_pm", "PM module power: %s; readings: %s; warmup: %u ms",
                  enabled_ ? "ON" : "OFF", ready_ ? "ready" : "unavailable", (unsigned) warmup_ms_);
    LOG_PIN("  Enable pin: ", enable_pin_);
  }

 protected:
  void invalidate_() {
    // HA must see unknown/unavailable, never a convincing stale value or zero.
    for (auto *s : sensors_) if (s != nullptr) s->publish_state(NAN);
  }
  void apply_() {
    cancel_timeout("pm_warmup");
    cancel_timeout("pm_cycle");
    cancel_timeout("pm_stale");
    reader_->stop_poller();
    ready_ = false;
    invalidate_();
    if (!enabled_) {
      enable_pin_->digital_write(false);
      ESP_LOGI("cgdn1_pm", "PM module power OFF");
      reader_->status_clear_warning();  // deliberately powered off is not an I2C failure
      return;
    }
    if (cycle_ms_ != 0) {
      start_cycle_();
      return;
    }
    enable_pin_->digital_write(true);
    ESP_LOGI("cgdn1_pm", "PM module power ON (warming up)");
    // Each wake starts a new warmup. Turning off cancels it, so an old callback
    // cannot restart polling after a quick ON/OFF or ON/OFF/ON sequence.
    set_timeout("pm_warmup", warmup_ms_, [this]() {
      if (!enabled_ || cycle_ms_ != 0) return;
      if (reader_->is_failed()) {
        status_set_warning();
        ESP_LOGW("cgdn1_pm", "Reader failed its boot probe; keep readings unavailable");
        return;
      }
      ready_ = true;
      reader_->update();
      reader_->start_poller();
      status_clear_warning();
      ESP_LOGI("cgdn1_pm", "PM warmup complete; polling resumed");
    });
  }
  // One duty-cycle round: power on, warm up, one reading, power off, wait for the next round.
  void start_cycle_() {
    enable_pin_->digital_write(true);
    ESP_LOGI("cgdn1_pm", "PM cycle: power ON (warming up)");
    set_timeout("pm_warmup", warmup_ms_, [this]() {
      if (!enabled_ || cycle_ms_ == 0) return;
      if (reader_->is_failed()) {
        status_set_warning();
        ESP_LOGW("cgdn1_pm", "Reader failed its boot probe; keep readings unavailable");
        enable_pin_->digital_write(false);
        return;
      }
      reader_->update();
      ready_ = true;
      status_clear_warning();
      enable_pin_->digital_write(false);
      ESP_LOGI("cgdn1_pm", "PM cycle: read, power OFF for %u s", (unsigned) ((cycle_ms_ - warmup_ms_) / 1000));
      cancel_timeout("pm_stale");
      set_timeout("pm_stale", 3 * cycle_ms_, [this]() {
        ready_ = false;
        invalidate_();
      });
      set_timeout("pm_cycle", cycle_ms_ - warmup_ms_, [this]() {
        if (enabled_ && cycle_ms_ != 0) start_cycle_();
      });
    });
  }
  pmsa003i::PMSA003IComponent *reader_{nullptr};
  GPIOPin *enable_pin_{nullptr};
  sensor::Sensor *sensors_[3]{};
  uint32_t warmup_ms_{30000};
  uint32_t cycle_ms_{0};
  bool enabled_{true}, ready_{false}, setup_done_{false};
};
}  // namespace esphome::cgdn1_pm
