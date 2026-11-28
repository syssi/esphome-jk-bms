#pragma once

#include "../jk_bms_ble.h"
#include "esphome/core/component.h"
#include "esphome/components/number/number.h"

namespace esphome::jk_bms_ble {

class JkBmsBle;

class JkNumber : public number::Number, public Component {
 public:
  void set_parent(JkBmsBle *parent) { this->parent_ = parent; };
  void set_jk04_holding_register(uint8_t jk04_holding_register) {
    this->jk04_holding_register_ = jk04_holding_register;
  };
  void set_jk04_length(uint8_t jk04_length) { this->jk04_length_ = jk04_length; };
  void set_jk02_holding_register(uint8_t jk02_holding_register) {
    this->jk02_holding_register_ = jk02_holding_register;
  };
  void set_jk02_32s_holding_register(uint8_t jk02_32s_holding_register) {
    this->jk02_32s_holding_register_ = jk02_32s_holding_register;
  };
  void set_factor(float factor) { this->factor_ = factor; };
  void set_length(uint8_t length) { this->length_ = length; };
  void set_verify(uint8_t verify) { this->verify_ = verify; }
  // JK04 only: the value is the battery voltage, written as the ADC Vref that makes the BMS measure it
  void set_jk04_battery_voltage_calibration(bool jk04_battery_voltage_calibration) {
    this->jk04_battery_voltage_calibration_ = jk04_battery_voltage_calibration;
  }
  void dump_config() override;

 protected:
  void control(float value) override;

  JkBmsBle *parent_;
  uint8_t jk04_holding_register_;
  uint8_t jk04_length_{0};
  uint8_t jk02_holding_register_;
  uint8_t jk02_32s_holding_register_;
  uint8_t length_;
  float factor_{1000.0f};
  uint8_t verify_{VERIFY_NONE};
  bool jk04_battery_voltage_calibration_{false};
};

}  // namespace esphome::jk_bms_ble
