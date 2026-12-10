#pragma once

#include <array>
#include <string>

#include "esphome/core/automation.h"
#include "esphome/core/component.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/number/number.h"
#include "esphome/components/output/binary_output.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/switch/switch.h"
#include "esphome/components/wifi/wifi_component.h"

namespace esphome::factory_test {

/// Calibrates against the factory jig's reference load: armed by the factory SSID soon after boot, started by a press.
class FactoryTestComponent final : public Component, public wifi::WiFiScanResultsListener {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;

  void on_wifi_scan_results(const wifi::wifi_scan_vector_t<wifi::WiFiScanResult> &results) override;

  bool is_active() const { return this->state_ == State::ARMED || this->state_ == State::MEASURE; }

  void set_ssid(const std::string &ssid) { this->ssid_ = ssid; }
  void set_detect_timeout(uint32_t timeout) { this->detect_timeout_ = timeout; }
  void set_arm_timeout(uint32_t timeout) { this->arm_timeout_ = timeout; }
  void set_reference_voltage(float voltage) { this->reference_voltage_ = voltage; }
  void set_reference_power(float power) { this->reference_power_ = power; }
  void set_design_voltage_divider(float divider) { this->design_voltage_divider_ = divider; }
  void set_design_current_resistor(float resistor) { this->design_current_resistor_ = resistor; }
  void set_button(binary_sensor::BinarySensor *button) { this->button_ = button; }
  void set_relay(switch_::Switch *relay) { this->relay_ = relay; }
  void set_pass_led(output::BinaryOutput *led) { this->pass_led_ = led; }
  void set_fail_led(output::BinaryOutput *led) { this->fail_led_ = led; }
  void set_voltage_sensor(sensor::Sensor *sensor) { this->voltage_sensor_ = sensor; }
  void set_power_sensor(sensor::Sensor *sensor) { this->power_sensor_ = sensor; }
  void set_voltage_divider_number(number::Number *number) { this->voltage_divider_number_ = number; }
  void set_current_resistor_number(number::Number *number) { this->current_resistor_number_ = number; }

 protected:
  enum class State : uint8_t { WAITING, ARMED, MEASURE, PASS, WARN, FAIL, OFF };

  // About 2 s of HLW8032 frames
  static constexpr size_t SAMPLE_COUNT = 40;

  struct Sample {
    float voltage{0};
    float power{0};
  };

  void arm_();
  void disarm_();
  void start_();
  void stop_();
  bool calibrate_(float voltage, float power);
  void finish_(State result);
  void hold_improv_();
  void release_improv_();
  void update_leds_(uint32_t now);

  std::string ssid_{"FACTORY_TEST"};
  uint32_t detect_timeout_{120000};
  uint32_t arm_timeout_{15000};
  float reference_voltage_{230.0f};
  float reference_power_{230.0f * 230.0f / 560.0f};
  float design_voltage_divider_{0};
  float design_current_resistor_{0};  // mΩ

  binary_sensor::BinarySensor *button_{nullptr};
  switch_::Switch *relay_{nullptr};
  output::BinaryOutput *pass_led_{nullptr};
  output::BinaryOutput *fail_led_{nullptr};
  sensor::Sensor *voltage_sensor_{nullptr};
  sensor::Sensor *power_sensor_{nullptr};
  number::Number *voltage_divider_number_{nullptr};
  number::Number *current_resistor_number_{nullptr};

  State state_{State::WAITING};
  uint32_t state_start_{0};
  std::array<Sample, SAMPLE_COUNT> samples_{};
  size_t sample_index_{0};
  float voltage_{0};
  switch_::SwitchRestoreMode relay_restore_mode_{};
  bool improv_held_{false};
};

template<typename... Ts>
class IsActiveCondition final : public Condition<Ts...>, public Parented<FactoryTestComponent> {
 public:
  bool check(const Ts &...) override { return this->parent_->is_active(); }
};

}  // namespace esphome::factory_test
