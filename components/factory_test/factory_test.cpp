#include "factory_test.h"
#include "esphome/core/application.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"
#include <algorithm>
#include <cmath>

#ifdef USE_IMPROV_BLE
#include "esphome/components/improv_ble/improv_ble_component.h"
#endif

namespace esphome::factory_test {

ESPHOME_LOG_TAG(TAG, "factory_test");

// Spread is (max - min) / mean of the buffered samples
static constexpr float PASS_SPREAD = 0.02f;
static constexpr float WARN_SPREAD = 0.05f;
static constexpr uint32_t WARN_AFTER_MS = 10'000;
static constexpr uint32_t MEASURE_TIMEOUT_MS = 20'000;
static constexpr float SCALE_TOLERANCE = 0.10f;
static constexpr uint32_t RESULT_HOLD_MS = 15'000;
static constexpr uint32_t FAST_BLINK_MS = 250;
static constexpr uint32_t SLOW_BLINK_MS = 500;

static bool within(float value, float target, float tolerance) {
  return std::fabs(value - target) <= target * tolerance;
}

static constexpr float SCALE_STEP = 0.005f;

static float round_scale(float value) { return std::round(value / SCALE_STEP) * SCALE_STEP; }

static bool blink(uint32_t now, uint32_t half_period) { return (now / half_period) % 2 == 0; }

struct Range {
  float min{INFINITY};
  float max{-INFINITY};
  float sum{0};
  size_t count{0};

  void add(float value) {
    this->min = std::min(this->min, value);
    this->max = std::max(this->max, value);
    this->sum += value;
    this->count++;
  }
  float mean() const { return this->sum / this->count; }
  // A zeroed slot means the buffer is not full yet
  float spread() const { return this->min > 0 ? (this->max - this->min) / this->mean() : INFINITY; }
};

void FactoryTestComponent::setup() {
  wifi::global_wifi_component->add_scan_results_listener(this);
  this->set_timeout("detect", this->detect_timeout_, [this]() {
    if (this->state_ == State::WAITING)
      this->state_ = State::OFF;
  });

  this->button_->add_on_state_callback([this](bool pressed) {
    if (pressed && this->state_ == State::ARMED)
      this->start_();
  });

  this->disable_loop();
}

void FactoryTestComponent::on_wifi_scan_results(const wifi::wifi_scan_vector_t<wifi::WiFiScanResult> &results) {
  if (this->state_ != State::WAITING)
    return;
  for (const auto &scan : results) {
    if (scan.get_ssid() == this->ssid_) {
      this->arm_();
      return;
    }
  }
}

void FactoryTestComponent::arm_() {
  ESP_LOGI(TAG, "Found '%s', press the button within %" PRIu32 " s to start the factory test", this->ssid_.c_str(),
           this->arm_timeout_ / 1000);
  this->cancel_timeout("detect");
  this->hold_improv_();
  this->state_ = State::ARMED;
  this->enable_loop();
  this->set_timeout("arm", this->arm_timeout_, [this]() { this->disarm_(); });
}

void FactoryTestComponent::disarm_() {
  if (this->state_ != State::ARMED)
    return;
  ESP_LOGI(TAG, "No button press, skipping the factory test");
  this->stop_();
}

void FactoryTestComponent::stop_() {
  ESP_LOGD(TAG, "Factory test done, handing back the LEDs and button");
  this->state_ = State::OFF;
  this->disable_loop();
  this->release_improv_();
}

void FactoryTestComponent::start_() {
  ESP_LOGI(TAG, "Starting factory test");
  this->cancel_timeout("arm");

  // Keep the test's relay changes out of the restored state
  this->relay_restore_mode_ = this->relay_->restore_mode;
  this->relay_->set_restore_mode(
      static_cast<switch_::SwitchRestoreMode>(this->relay_restore_mode_ & ~switch_::RESTORE_MODE_PERSISTENT_MASK));
  this->relay_->turn_on();
  this->state_ = State::MEASURE;
  this->state_start_ = App.get_loop_component_start_time();

  // Added only once a test starts, as callbacks cannot be removed; voltage arrives before power in each frame
  this->voltage_sensor_->add_on_raw_state_callback([this](float voltage) { this->voltage_ = voltage; });
  this->power_sensor_->add_on_raw_state_callback([this](float power) {
    if (this->state_ != State::MEASURE)
      return;
    this->samples_[this->sample_index_] = {this->voltage_, power};
    this->sample_index_ = (this->sample_index_ + 1) % SAMPLE_COUNT;
  });
}

void FactoryTestComponent::loop() {
  const uint32_t now = App.get_loop_component_start_time();

  if (this->state_ == State::MEASURE) {
    Range voltage;
    Range power;
    for (const auto &sample : this->samples_) {
      voltage.add(sample.voltage);
      power.add(sample.power);
    }
    const float spread = std::max(voltage.spread(), power.spread());
    const uint32_t elapsed = now - this->state_start_;
    State result = State::MEASURE;
    if (spread <= PASS_SPREAD) {
      result = State::PASS;
    } else if (elapsed >= WARN_AFTER_MS && spread <= WARN_SPREAD) {
      result = State::WARN;
    } else if (elapsed >= MEASURE_TIMEOUT_MS) {
      result = State::FAIL;
    }

    if (result != State::MEASURE) {
      ESP_LOGI(TAG, "Readings after %.1f s: %.2f to %.2f V, %.2f to %.2f W, spread %.1f%%", elapsed / 1000.0f,
               voltage.min, voltage.max, power.min, power.max, spread * 100);
      if (result != State::FAIL && !this->calibrate_(voltage.mean(), power.mean()))
        result = State::FAIL;
      this->finish_(result);
    }
  }

  this->update_leds_(now);
}

bool FactoryTestComponent::calibrate_(float voltage, float power) {
  const float old_divider = this->voltage_divider_number_->state;
  const float old_resistor = this->current_resistor_number_->state;

  // Solved against the rounded divider, so only the resistor's own rounding reaches power
  const float divider = round_scale(old_divider * this->reference_voltage_ / voltage);
  const float power_at_new_divider = power * divider / old_divider;
  const float resistor = round_scale(old_resistor * power_at_new_divider / this->reference_power_);

  ESP_LOGI(TAG,
           "Measured %.2f V, %.2f W against %.1f V, %.2f W\n"
           "  Voltage Divider: %.4f -> %.3f (design %.3f)\n"
           "  Current Resistor: %.4f -> %.3f mΩ (design %.3f)",
           voltage, power, this->reference_voltage_, this->reference_power_, old_divider, divider,
           this->design_voltage_divider_, old_resistor, resistor, this->design_current_resistor_);

  if (!within(divider, this->design_voltage_divider_, SCALE_TOLERANCE)) {
    ESP_LOGW(TAG, "Voltage Divider %.4f is more than %.0f%% from design", divider, SCALE_TOLERANCE * 100);
    return false;
  }
  if (!within(resistor, this->design_current_resistor_, SCALE_TOLERANCE)) {
    ESP_LOGW(TAG, "Current Resistor %.4f mΩ is more than %.0f%% from design", resistor, SCALE_TOLERANCE * 100);
    return false;
  }

  auto divider_call = this->voltage_divider_number_->make_call();
  divider_call.set_value(divider);
  divider_call.perform();
  auto resistor_call = this->current_resistor_number_->make_call();
  resistor_call.set_value(resistor);
  resistor_call.perform();
  return true;
}

void FactoryTestComponent::finish_(State result) {
  this->relay_->turn_off();
  this->relay_->set_restore_mode(this->relay_restore_mode_);
  this->state_ = result;

  if (result == State::FAIL) {
    ESP_LOGE(TAG, "Factory test failed");
  } else {
    // The unit is about to lose power
    global_preferences->sync();
    if (result == State::WARN) {
      ESP_LOGW(TAG, "Factory test passed, but the readings only settled loosely");
    } else {
      ESP_LOGI(TAG, "Factory test passed");
    }
  }

  this->set_timeout("result", RESULT_HOLD_MS, [this]() { this->stop_(); });
}

void FactoryTestComponent::hold_improv_() {
#ifdef USE_IMPROV_BLE
  auto *improv = improv_ble::global_improv_component;
  if (improv == nullptr || !(improv->is_active() || improv->should_start()))
    return;
  improv->stop();
  this->improv_held_ = true;
#endif
}

void FactoryTestComponent::release_improv_() {
#ifdef USE_IMPROV_BLE
  if (!this->improv_held_)
    return;
  this->improv_held_ = false;
  improv_ble::global_improv_component->start();
#endif
}

void FactoryTestComponent::update_leds_(uint32_t now) {
  bool pass;
  bool fail;
  switch (this->state_) {
    case State::ARMED:
      pass = blink(now, FAST_BLINK_MS);
      fail = false;
      break;
    case State::MEASURE:
      pass = blink(now, SLOW_BLINK_MS);
      fail = false;
      break;
    case State::PASS:
      pass = true;
      fail = false;
      break;
    case State::WARN:
      pass = true;
      fail = true;
      break;
    case State::FAIL:
      pass = false;
      fail = blink(now, FAST_BLINK_MS);
      break;
    default:
      return;
  }
  // Rewritten every loop, as other automations share these LEDs
  this->pass_led_->set_state(pass);
  this->fail_led_->set_state(fail);
}

void FactoryTestComponent::dump_config() {
  ESP_LOGCONFIG(TAG,
                "Factory Test:\n"
                "  SSID: '%s'\n"
                "  Detect Timeout: %" PRIu32 " s\n"
                "  Arm Timeout: %" PRIu32 " s\n"
                "  Reference: %.1f V, %.2f W\n"
                "  Design Voltage Divider: %.3f\n"
                "  Design Current Resistor: %.3f mΩ",
                this->ssid_.c_str(), this->detect_timeout_ / 1000, this->arm_timeout_ / 1000,
                this->reference_voltage_, this->reference_power_, this->design_voltage_divider_,
                this->design_current_resistor_);
}

}  // namespace esphome::factory_test
