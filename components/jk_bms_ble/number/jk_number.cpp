#include "jk_number.h"
#include "esphome/core/log.h"
#include <cstring>

// Fallback for ESPHome < 2026.10.0
#ifndef ESPHOME_LOG_TAG
#define ESPHOME_LOG_TAG(name, tag) static const char *const name = tag
#endif

namespace esphome::jk_bms_ble {

ESPHOME_LOG_TAG(TAG, "jk_bms_ble.number");

// JK04 ADC reference voltage: voltage_calibration shows the battery voltage and writes the Vref that makes the BMS
// measure it
static const uint8_t JK04_REGISTER_ADC_VREF = 0x44;

void JkNumber::dump_config() { LOG_NUMBER("", "JkBmsBle Number", this); }

void JkNumber::control(float value) {
  if (this->parent_->get_protocol_version() == PROTOCOL_VERSION_JK04 && this->jk04_holding_register_) {
    float jk04_value = value;
    if (this->jk04_holding_register_ == JK04_REGISTER_ADC_VREF) {
      auto vref = this->parent_->jk04_vref_for_battery_voltage(value);
      if (!vref.has_value())
        return;
      jk04_value = *vref;
    }
    uint32_t payload = JkBmsBle::encode_jk04_payload(jk04_value, this->jk04_length_, this->factor_);
    if (this->parent_->write_register(this->jk04_holding_register_, payload, this->jk04_length_, this->verify_)) {
      this->publish_state(value);
    }
    return;
  }

  if (this->parent_->get_protocol_version() == PROTOCOL_VERSION_JK02_24S && this->jk02_holding_register_) {
    uint32_t payload = (uint32_t) (int32_t) (value * this->factor_);
    if (this->parent_->write_register(this->jk02_holding_register_, payload, this->length_, this->verify_)) {
      this->publish_state(value);
    }
    return;
  }

  if (this->parent_->get_protocol_version() == PROTOCOL_VERSION_JK02_32S && this->jk02_32s_holding_register_) {
    uint32_t payload = (uint32_t) (int32_t) (value * this->factor_);
    if (this->parent_->write_register(this->jk02_32s_holding_register_, payload, this->length_, this->verify_)) {
      this->publish_state(value);
    }
    return;
  }

  ESP_LOGE(TAG, "This number entity isn't supported by the selected protocol version");
}

}  // namespace esphome::jk_bms_ble
