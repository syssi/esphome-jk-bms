#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include "jk_rs485_bms.h"
#include "jk_alarms.h"

namespace esphome {
namespace jk_rs485_bms {

namespace {
// ESPHome 2026.11 removed the std::string-returning format_hex_pretty(). This
// local helper keeps the same output ("AA.BB.CC (N)") on every ESPHome version.
std::string jk_hex_dump(const uint8_t *data, size_t length) {
  static const char HEX_CHARS[] = "0123456789ABCDEF";
  if (data == nullptr || length == 0)
    return "";
  std::string out;
  out.reserve(length * 3 + 8);
  for (size_t i = 0; i < length; i++) {
    if (i > 0)
      out += '.';
    out += HEX_CHARS[(data[i] >> 4) & 0x0F];
    out += HEX_CHARS[data[i] & 0x0F];
  }
  out += " (" + std::to_string(length) + ")";
  return out;
}
}  // namespace


float uint32_to_float(const uint8_t* byteArray) {
    // Combina los bytes en un uint32_t, asumiendo formato little-endian
    uint32_t uintValue = (static_cast<uint32_t>(byteArray[0]) << 0) |
                         (static_cast<uint32_t>(byteArray[1]) << 8) |
                         (static_cast<uint32_t>(byteArray[2]) << 16) |
                         (static_cast<uint32_t>(byteArray[3]) << 24);

    // Convierte el valor combinado a float
    float floatValue = static_cast<float>(uintValue);

    return floatValue;
}

float int32_to_float(const uint8_t* byteArray) {
    // Combina los bytes en un int32_t, asumiendo formato little-endian
    int32_t intValue = (static_cast<int32_t>(byteArray[0]) << 0) |
                       (static_cast<int32_t>(byteArray[1]) << 8) |
                       (static_cast<int32_t>(byteArray[2]) << 16)|
                       (static_cast<int32_t>(byteArray[3]) << 24);

    // Convierte el valor combinado a float
    float floatValue = static_cast<float>(intValue);

    return floatValue;
}

float uint16_to_float(const uint8_t *byteArray) {
  // Combine the bytes into an int32_t
  uint16_t uintValue = (static_cast<uint16_t>(byteArray[0]) << 0) | (static_cast<uint16_t>(byteArray[1]) << 8);

  float floatValue = static_cast<float>(uintValue);

  return floatValue;
}

float int16_to_float(const uint8_t *byteArray) {
  // Combine the bytes into an int32_t
  int16_t intValue = (static_cast<int16_t>(byteArray[0]) << 0) | (static_cast<int16_t>(byteArray[1]) << 8);

  float floatValue = static_cast<float>(intValue);

  return floatValue;
}


// (JkRS485Bms::JkRS485Bms_init(void) was removed here: dead code, never
// called from anywhere. It unconditionally `new`'d a full set of
// switch/number/sensor objects for every possible entity, leaking whatever
// the Python codegen had already `set_...()`'d (no matching `delete`), and
// would have silently defeated the nullptr-means-"not configured in YAML"
// convention the rest of this file relies on - see the null checks in
// trigger_bms2sniffer_switch16_event/number16_event and
// cell_count_settings_number_ usage.)

void JkRS485Bms::set_disable_pcl_module_switch(JkRS485BmsSwitch *disable_pcl_module_switch) {this->disable_pcl_module_switch_ = disable_pcl_module_switch;}
void JkRS485Bms::set_precharging_switch(JkRS485BmsSwitch *precharging_switch) { this->precharging_switch_ = precharging_switch; }
void JkRS485Bms::set_charging_switch(JkRS485BmsSwitch *charging_switch) { this->charging_switch_ = charging_switch; }
void JkRS485Bms::set_discharging_switch(JkRS485BmsSwitch *discharging_switch) { this->discharging_switch_ = discharging_switch; }
void JkRS485Bms::set_balancing_switch(JkRS485BmsSwitch *balancer_switch) { this->balancer_switch_ = balancer_switch; }
void JkRS485Bms::set_emergency_switch(JkRS485BmsSwitch *emergency_switch) { this->emergency_switch_ = emergency_switch; }
void JkRS485Bms::set_heating_switch(JkRS485BmsSwitch *heating_switch) { this->heating_switch_ = heating_switch; }
void JkRS485Bms::set_display_always_on_switch(JkRS485BmsSwitch *display_always_on_switch) { this->display_always_on_switch_ = display_always_on_switch; }
void JkRS485Bms::set_charging_float_mode_switch(JkRS485BmsSwitch *charging_float_mode_switch) {this->charging_float_mode_switch_ = charging_float_mode_switch;}
void JkRS485Bms::set_disable_temperature_sensors_switch(JkRS485BmsSwitch *disable_temperature_sensors_switch) {this->disable_temperature_sensors_switch_ = disable_temperature_sensors_switch;}
void JkRS485Bms::set_timed_stored_data_switch(JkRS485BmsSwitch *timed_stored_data_switch) {this->timed_stored_data_switch_ = timed_stored_data_switch;}
void JkRS485Bms::set_gps_heartbeat_switch(JkRS485BmsSwitch *gps_heartbeat_switch) {this->gps_heartbeat_switch_ = gps_heartbeat_switch;}
void JkRS485Bms::set_port_selection_switch(JkRS485BmsSwitch *port_selection_switch) {this->port_selection_switch_ = port_selection_switch;}
void JkRS485Bms::set_special_charger_switch(JkRS485BmsSwitch *special_charger_switch) { this->special_charger_switch_ = special_charger_switch;}
void JkRS485Bms::set_smart_sleep_on_switch(JkRS485BmsSwitch *smart_sleep_on_switch) { this->smart_sleep_on_switch_ = smart_sleep_on_switch; }

void JkRS485Bms::set_cell_smart_sleep_voltage_number(JkRS485BmsNumber *cell_smart_sleep_voltage_number)                           { this->cell_smart_sleep_voltage_number_ = cell_smart_sleep_voltage_number; }
void JkRS485Bms::set_cell_undervoltage_protection_number(JkRS485BmsNumber *cell_undervoltage_protection_number)                   { this->cell_undervoltage_protection_number_ = cell_undervoltage_protection_number; }
void JkRS485Bms::set_cell_undervoltage_protection_recovery_number(JkRS485BmsNumber *cell_undervoltage_protection_recovery_number) { this->cell_undervoltage_protection_recovery_number_ = cell_undervoltage_protection_recovery_number; }
void JkRS485Bms::set_cell_overvoltage_protection_number(JkRS485BmsNumber *cell_overvoltage_protection_number)                     { this->cell_overvoltage_protection_number_ = cell_overvoltage_protection_number; }
void JkRS485Bms::set_cell_overvoltage_protection_recovery_number(JkRS485BmsNumber *cell_overvoltage_protection_recovery_number)   { this->cell_overvoltage_protection_recovery_number_ = cell_overvoltage_protection_recovery_number; }
void JkRS485Bms::set_cell_balancing_trigger_voltage_number(JkRS485BmsNumber *cell_balancing_trigger_voltage_number)   { this->cell_balancing_trigger_voltage_number_ = cell_balancing_trigger_voltage_number; }
void JkRS485Bms::set_cell_soc100_voltage_number(JkRS485BmsNumber *cell_soc100_voltage_number)   { this->cell_soc100_voltage_number_ = cell_soc100_voltage_number; }
void JkRS485Bms::set_cell_soc0_voltage_number(JkRS485BmsNumber *cell_soc0_voltage_number)   { this->cell_soc0_voltage_number_ = cell_soc0_voltage_number; }
void JkRS485Bms::set_cell_request_charge_voltage_number(JkRS485BmsNumber *cell_request_charge_voltage_number)   { this->cell_request_charge_voltage_number_ = cell_request_charge_voltage_number; }
void JkRS485Bms::set_cell_request_float_voltage_number(JkRS485BmsNumber *cell_request_float_voltage_number)   { this->cell_request_float_voltage_number_ = cell_request_float_voltage_number; }
void JkRS485Bms::set_cell_power_off_voltage_number(JkRS485BmsNumber *cell_power_off_voltage_number)   { this->cell_power_off_voltage_number_ = cell_power_off_voltage_number; }
void JkRS485Bms::set_cell_balancing_starting_voltage_number(JkRS485BmsNumber *cell_balancing_starting_voltage_number)   { this->cell_balancing_starting_voltage_number_ = cell_balancing_starting_voltage_number; }
void JkRS485Bms::set_max_charging_current_number(JkRS485BmsNumber *max_charging_current_number)   { this->max_charging_current_number_ = max_charging_current_number; }
void JkRS485Bms::set_charging_overcurrent_protection_delay_number(JkRS485BmsNumber *charging_overcurrent_protection_delay_number)   { this->charging_overcurrent_protection_delay_number_ = charging_overcurrent_protection_delay_number; }
void JkRS485Bms::set_charging_overcurrent_protection_recovery_delay_number(JkRS485BmsNumber *charging_overcurrent_protection_recovery_delay_number)   { this->charging_overcurrent_protection_recovery_delay_number_ = charging_overcurrent_protection_recovery_delay_number; }
void JkRS485Bms::set_max_discharging_current_number(JkRS485BmsNumber *max_discharging_current_number)   { this->max_discharging_current_number_ = max_discharging_current_number; }
void JkRS485Bms::set_discharging_overcurrent_protection_delay_number(JkRS485BmsNumber *discharging_overcurrent_protection_delay_number)   { this->discharging_overcurrent_protection_delay_number_ = discharging_overcurrent_protection_delay_number; }
void JkRS485Bms::set_discharging_overcurrent_protection_recovery_delay_number(JkRS485BmsNumber *discharging_overcurrent_protection_recovery_delay_number)   { this->discharging_overcurrent_protection_recovery_delay_number_ = discharging_overcurrent_protection_recovery_delay_number; }
void JkRS485Bms::set_short_circuit_protection_delay_number(JkRS485BmsNumber *short_circuit_protection_delay_number)   { this->short_circuit_protection_delay_number_ = short_circuit_protection_delay_number; }
void JkRS485Bms::set_short_circuit_protection_recovery_delay_number(JkRS485BmsNumber *short_circuit_protection_recovery_delay_number)   { this->short_circuit_protection_recovery_delay_number_ = short_circuit_protection_recovery_delay_number; }
void JkRS485Bms::set_max_balancing_current_number(JkRS485BmsNumber *max_balancing_current_number)   { this->max_balancing_current_number_ = max_balancing_current_number; }

void JkRS485Bms::set_charging_overtemperature_protection_number(JkRS485BmsNumber *charging_overtemperature_protection_number)   { this->charging_overtemperature_protection_number_ = charging_overtemperature_protection_number; }
void JkRS485Bms::set_charging_overtemperature_protection_recovery_number(JkRS485BmsNumber *charging_overtemperature_protection_recovery_number)   { this->charging_overtemperature_protection_recovery_number_ = charging_overtemperature_protection_recovery_number; }
void JkRS485Bms::set_discharging_overtemperature_protection_number(JkRS485BmsNumber *discharging_overtemperature_protection_number)   { this->discharging_overtemperature_protection_number_ = discharging_overtemperature_protection_number; }
void JkRS485Bms::set_discharging_overtemperature_protection_recovery_number(JkRS485BmsNumber *discharging_overtemperature_protection_recovery_number)   { this->discharging_overtemperature_protection_recovery_number_ = discharging_overtemperature_protection_recovery_number; }
void JkRS485Bms::set_charging_lowtemperature_protection_number(JkRS485BmsNumber *charging_lowtemperature_protection_number)   { this->charging_lowtemperature_protection_number_ = charging_lowtemperature_protection_number; }
void JkRS485Bms::set_charging_lowtemperature_protection_recovery_number(JkRS485BmsNumber *charging_lowtemperature_protection_recovery_number)   { this->charging_lowtemperature_protection_recovery_number_ = charging_lowtemperature_protection_recovery_number; }
void JkRS485Bms::set_mos_overtemperature_protection_number(JkRS485BmsNumber *mos_overtemperature_protection_number)   { this->mos_overtemperature_protection_number_ = mos_overtemperature_protection_number; }
void JkRS485Bms::set_mos_overtemperature_protection_recovery_number(JkRS485BmsNumber *mos_overtemperature_protection_recovery_number)   { this->mos_overtemperature_protection_recovery_number_ = mos_overtemperature_protection_recovery_number; }

void JkRS485Bms::set_cell_count_settings_number(JkRS485BmsNumber *cell_count_settings_number)   { this->cell_count_settings_number_ = cell_count_settings_number; }
void JkRS485Bms::set_battery_capacity_total_settings_number(JkRS485BmsNumber *battery_capacity_total_settings_number)   { this->battery_capacity_total_settings_number_ = battery_capacity_total_settings_number; }
void JkRS485Bms::set_precharging_time_from_discharge_number(JkRS485BmsNumber *precharging_time_from_discharge_number)   { this->precharging_time_from_discharge_number_ = precharging_time_from_discharge_number; }

void JkRS485Bms::set_cell_request_charge_voltage_time_number(JkRS485BmsNumber *cell_request_charge_voltage_time_number)   { this->cell_request_charge_voltage_time_number_ = cell_request_charge_voltage_time_number; }
void JkRS485Bms::set_cell_request_float_voltage_time_number(JkRS485BmsNumber *cell_request_float_voltage_time_number)   { this->cell_request_float_voltage_time_number_ = cell_request_float_voltage_time_number; }




static const char *const TAG = "jk_rs485_bms";

// Limits of a readable cell info frame, far beyond any real pack (32 cells)
// The flash wears out with the writes: four a day are nothing for it
static const uint32_t CELL_EXTRA_RESISTANCE_SAVE_MS = 6 * 3600 * 1000;

static const float MAX_PLAUSIBLE_BATTERY_VOLTAGE = 200.0f;
static const float MAX_PLAUSIBLE_CURRENT = 2000.0f;
static const float MAX_PLAUSIBLE_CELL_VOLTAGE = 6.0f;

static const uint8_t MAX_NO_RESPONSE_COUNT = 10;

static const uint8_t FUNCTION_READ_ALL = 0x06;
static const uint8_t FUNCTION_WRITE_REGISTER = 0x02;

static const uint8_t FRAME_VERSION_JK04 = 0x01;
static const uint8_t FRAME_VERSION_JK02_24S = 0x02;
static const uint8_t FRAME_VERSION_JK02_32S = 0x03;

static const uint8_t OPERATION_MODES_SIZE = 4;
static const char *const OPERATION_MODES[OPERATION_MODES_SIZE] = {
    "Charging enabled",     // 0x00
    "Discharging enabled",  // 0x01
    "Balancer enabled",     // 0x02
    "Battery dropped",      // 0x03
};

static const uint8_t BATTERY_TYPES_SIZE = 3;
static const char *const BATTERY_TYPES[BATTERY_TYPES_SIZE] = {
    "Lithium Iron Phosphate",  // 0x00
    "Ternary Lithium",         // 0x01
    "Lithium Titanate",        // 0x02
};




//void JkRS485Bms::set_parent(JkRS485Sniffer *parent) { 
void JkRS485Bms::set_sniffer_parent(jk_rs485_sniffer::JkRS485Sniffer* parent) {
    if (parent == nullptr) {
        ESP_LOGE(TAG, "Trying to set parent to null");
    } else {
        ESP_LOGD(TAG, "Setting parent");
    }
    this->parent_ = parent;
}

jk_rs485_sniffer::JkRS485Sniffer* JkRS485Bms::get_sniffer_parent(void){
    ESP_LOGD(TAG, "Get sniffer parent");
    return(this->parent_);
}

void JkRS485Bms::trigger_bms2sniffer_event(std::string event, std::uint8_t frame_type) {
  if (this->parent_ != nullptr) {
    this->parent_->handle_bms2sniffer_event(this->address_, event, frame_type);
  }
}

void JkRS485Bms::trigger_bms2sniffer_switch_or_number_uint32_event(std::uint16_t register_address,std::uint8_t third_element_of_frame, std::uint32_t value){
    ESP_LOGD(TAG, "Entering trigger_bms2sniffer_switch_or_number_uint32_event");
    //[0x0000, 0x10,   0x04,  3,  0],

    // Verificación de `this`
    if (this == nullptr) {
        ESP_LOGE(TAG, "switch THIS (this->) is null");
        return;
    }

//    // Log final
    //ESP_LOGD(TAG, "BMS address %02X switch_register_address [32bit] %02X", this->address_, register_address);
    this->parent_->handle_bms2sniffer_switch_or_number_uint32_event(this->address_, third_element_of_frame, register_address, value);
}

void JkRS485Bms::trigger_bms2sniffer_switch_or_number_int32_event(std::uint16_t register_address,std::uint8_t third_element_of_frame, std::int32_t value){
    ESP_LOGD(TAG, "Entering trigger_bms2sniffer_switch_or_number_int32_event");

    // Verificación de `this`
    if (this == nullptr) {
        ESP_LOGE(TAG, "switch THIS (this->) is null");
        return;
    }

//    // Log final
    ESP_LOGD(TAG, "BMS address %02X switch_register_address [32bit] %02X", this->address_, register_address);
    this->parent_->handle_bms2sniffer_switch_or_number_int32_event(this->address_,third_element_of_frame, register_address, value);
}

/*void uint64_to_binary_str(uint64_t value, char *buffer, size_t buffer_size) {
    if (buffer_size < 65) { // 64 bits + 1 for null terminator
        return; // Buffer too small
    }
    buffer[64] = '\0'; // Null terminator
    for (int i = 63; i >= 0; --i) {
        buffer[i] = (value & 1) ? '1' : '0';
        value >>= 1;
    }
}*/

bool JkRS485Bms::accepts_write(std::uint16_t register_address, std::uint8_t third_element_of_frame) {
  if (this->parent_ == nullptr)
    return false;
  if (this->settings_ok_ && this->parent_->is_node_available(this->address_))
    return true;
  this->parent_->write_failed(this->address_, third_element_of_frame, register_address, "BMS not connected");
  return false;
}

void JkRS485Bms::write_rejected(uint16_t register_address, uint8_t third_element_of_frame, const char *reason) {
  if (this->parent_ != nullptr)
    this->parent_->write_failed(this->address_, third_element_of_frame, register_address, reason);
}

// Settings that only make sense in one order. In the wrong one the BMS cuts off without a warning,
// or a protection never ends.
struct SettingOrder {
  uint8_t low;
  uint8_t high;
  bool can_be_equal;
  const char *rule;
};
static const SettingOrder SETTING_ORDER[] = {
    {0x28, 0x04, true, "power off voltage above the undervoltage protection"},
    {0x04, 0x08, false, "undervoltage protection not below its recovery"},
    {0x04, 0x1C, true, "SOC 0% voltage below the undervoltage protection"},
    {0x1C, 0x18, false, "SOC 0% voltage not below the SOC 100% voltage"},
    {0x18, 0x0C, false, "SOC 100% voltage not below the overvoltage protection"},
    {0x20, 0x0C, false, "request charge voltage not below the overvoltage protection"},
    {0x24, 0x20, true, "request float voltage above the request charge voltage"},
    {0x10, 0x0C, false, "overvoltage protection recovery not below the protection"},
    {0x50, 0x4C, false, "charging overtemperature recovery not below the protection"},
    {0x58, 0x54, false, "discharging overtemperature recovery not below the protection"},
    {0x5C, 0x60, false, "charging low temperature protection not below its recovery"},
    {0x68, 0x64, false, "MOS overtemperature recovery not below the protection"},
};

bool JkRS485Bms::accepts_setting(uint8_t third_element_of_frame, uint16_t register_address, int32_t value) {
  if (!this->check_settings_ || !this->settings_ok_ || this->parent_ == nullptr || third_element_of_frame != 0x10)
    return true;
  // A write still on its way counts: several settings are usually changed one after another
  const auto setting = [&](uint8_t address) {
    int32_t current = this->settings_raw_[address / 4];
    this->parent_->get_pending_int32(this->address_, 0x10, address, &current);
    return current;
  };
  for (const auto &order : SETTING_ORDER) {
    if (register_address != order.low && register_address != order.high)
      continue;
    const int32_t before = setting(register_address);
    const int32_t other = setting(register_address == order.low ? order.high : order.low);
    const bool voltage = order.low < 0x4C;
    if (voltage && other == 0)
      continue;  // not used by this BMS
    const auto excess = [&](int32_t changed) {
      const int32_t difference = register_address == order.low ? changed - other : other - changed;
      return difference + (order.can_be_equal ? 0 : 1);
    };
    // A BMS that is already wrong can be corrected step by step
    if (excess(value) > 0 && excess(value) >= excess(before)) {
      this->write_rejected(register_address, third_element_of_frame, order.rule);
      return false;
    }
  }
  return true;
}

// Registers 0x1114 (10 switches) and 0x1504 (2 times) are rewritten as a whole. Start from the
// value of this BMS and change only the bits in mask. A write still on its way counts as its
// value: the last settings frame may be older than it.
bool JkRS485Bms::merge_uint16_(uint8_t third_element_of_frame, uint16_t register_address, uint16_t value,
                               uint16_t mask, uint16_t *merged) {
  const bool times = third_element_of_frame == 0x15;
  if (!(times ? this->device_info_ok_ : this->settings_ok_)) {
    this->parent_->write_failed(this->address_, third_element_of_frame, register_address, "settings not received yet");
    return false;
  }
  uint16_t current = times ? this->times_register_raw_ : this->switches_register_raw_;
  this->parent_->get_pending_uint16(this->address_, third_element_of_frame, register_address, &current);
  *merged = (uint16_t) ((current & ~mask) | (value & mask));
  if (times) {
    this->times_register_expected_ = *merged;
    this->times_expected_ = true;
  }
  return true;
}

void JkRS485Bms::on_broadcast_uint16(uint8_t third_element_of_frame, uint16_t register_address, uint16_t value,
                                     uint16_t mask) {
  uint16_t merged;
  if (this->merge_uint16_(third_element_of_frame, register_address, value, mask, &merged)) {
    this->parent_->send_command_switch_or_number_to_slave_uint16(this->address_, third_element_of_frame,
                                                                 register_address, merged);
  }
}

void JkRS485Bms::trigger_bms2sniffer_switch16_event(std::uint16_t register_address, std::uint8_t third_element_of_frame,
                                                    const JkRS485BmsSwitch *changed, bool state) {
  // Bit order of register 0x1114
  const JkRS485BmsSwitch *const switches[10] = {
      this->heating_switch_,                      // bit 0
      this->disable_temperature_sensors_switch_,  // bit 1
      this->gps_heartbeat_switch_,                // bit 2
      this->port_selection_switch_,               // bit 3
      this->display_always_on_switch_,            // bit 4
      this->special_charger_switch_,              // bit 5
      this->smart_sleep_on_switch_,               // bit 6
      this->disable_pcl_module_switch_,           // bit 7
      this->timed_stored_data_switch_,            // bit 8
      this->charging_float_mode_switch_,          // bit 9
  };
  uint16_t mask = 0;
  for (uint8_t bit = 0; bit < 10; bit++) {
    if (switches[bit] == changed)
      mask = (uint16_t) (1U << bit);
  }
  uint16_t merged;
  if (mask == 0 ||
      !this->merge_uint16_(third_element_of_frame, register_address, state ? mask : 0, mask, &merged))
    return;
  this->parent_->handle_bms2sniffer_switch_or_number_uint16_event(this->address_, third_element_of_frame,
                                                                  register_address, merged, mask);
}

void JkRS485Bms::trigger_bms2sniffer_number16_event(std::uint16_t register_address, std::uint8_t third_element_of_frame,
                                                    const JkRS485BmsNumber *changed, float value) {
  // High byte = charge time, low byte = float time (0.1 h). Order checked on a real
  // JK-PB on 2026-08-18: 0x0A19 was read back as 1.0 h / 2.5 h.
  const bool charge = changed == this->cell_request_charge_voltage_time_number_;
  if (std::isnan(value) || (!charge && changed != this->cell_request_float_voltage_time_number_))
    return;
  const uint16_t tenths = (uint16_t) std::max(0L, std::min(255L, std::lround(value * 10)));
  uint16_t merged;
  const uint16_t mask = charge ? 0xFF00 : 0x00FF;
  if (!this->merge_uint16_(third_element_of_frame, register_address, charge ? tenths << 8 : tenths, mask, &merged))
    return;
  this->parent_->handle_bms2sniffer_switch_or_number_uint16_event(this->address_, third_element_of_frame,
                                                                  register_address, merged, mask);
}

void JkRS485Bms::on_jk_rs485_sniffer_data(const uint8_t &origin_address, const uint8_t &frame_type,
                                          const std::vector<uint8_t> &data,
                                          const std::string &nodes_available_received) {
  // this->reset_status_online_tracker_();

  if (this->nodes_available != nodes_available_received) {
    this->nodes_available = nodes_available_received;
    this->publish_state_(this->network_nodes_available_text_sensor_, this->nodes_available);
  }

  if (origin_address == this->address_) {
    this->last_response_ms_ = millis();
    this->offline_published_ = false;

    ESP_LOGD(TAG, "This BMS address is: %d  and address received %d ==> WORKING (frame type:%d)",
             this->address_, origin_address, frame_type);
    switch (frame_type) {
      case 0x01:
        if (this->protocol_version_ == PROTOCOL_VERSION_JK04) {
          // this->decode_jk04_settings_(data);
        } else {
          this->decode_jk02_settings_(data);
        }
        break;
      case 0x02:
        if (this->protocol_version_ == PROTOCOL_VERSION_JK04) {
          // this->decode_jk04_cell_info_(data);
        } else {
          if (this->settings_cell_count_ > 0) {
            this->decode_jk02_cell_info_(data);
          } else {
            ESP_LOGI(TAG, "Frame type 0x%02X received from address 0x%02X. But 0x01 frame type must be processed first", frame_type,origin_address);      
          }
          
        }
        break;
      case 0x03:
        ESP_LOGI(TAG, "Decoding DEVICE info frame");
        this->decode_device_info_(data);
        break;
      default:
        ESP_LOGW(TAG, "Unsupported FRAME TYPE (0x%02X)", frame_type);
        ESP_LOGD(TAG, "  %s", jk_hex_dump(&data.front(), 150).c_str());
    }

    if (frame_type == 0x02) {
      if (!this->settings_ok_) {
        ESP_LOGD(TAG, "===== [BMS 0x%02X] ONLINE GATE | settings=0 (waiting for 0x01) =====", this->address_);
        return;
      }
      const uint32_t now = millis();
      const bool settings_fresh = (now - this->last_settings_ms_) <= ONLINE_DATA_MAX_AGE_MS;
      const bool cellinfo_fresh = (now - this->last_cellinfo_ms_) <= ONLINE_DATA_MAX_AGE_MS;
  ESP_LOGD(TAG, "===== [BMS 0x%02X] ONLINE GATE | settings=%d cellinfo=%d voltage=%d soc=%d fresh_s=%d fresh_c=%d =====",
           this->address_,
           (int) this->settings_ok_,
           (int) this->cellinfo_ok_,
           (int) this->voltage_ok_,
           (int) this->soc_ok_,
           (int) settings_fresh,
           (int) cellinfo_fresh);
      if (this->settings_ok_ && this->cellinfo_ok_ && this->voltage_ok_ && this->soc_ok_ && settings_fresh &&
          cellinfo_fresh) {
        this->reset_status_online_tracker_();
      } else {
        ESP_LOGD(TAG, "===== [BMS 0x%02X] ONLINE GATE | NOT READY =====", this->address_);
      }
    }
      
  } else {
    ESP_LOGD(TAG, "This BMS address is: %d  and address received %d ==> IDLE", this->address_, origin_address);
  }
}

void JkRS485Bms::update_cell_extra_resistance_(const std::vector<uint8_t> &data, uint8_t offset, uint8_t cells) {
  float voltages[32];
  for (uint8_t i = 0; i < cells; i++) {
    voltages[i] = uint16_to_float(&data[i * 2 + 6]) / 1000.0f;
    if (voltages[i] <= 0)  // a cell missing in between: the others cannot be told apart
      cells = 0;
  }
  const uint32_t now = millis();
  if (data[140 + offset] != 0) {  // the balancer moves the voltages of two cells
    this->cell_extra_resistance_.pause();
  } else {
    this->cell_extra_resistance_.update(now, voltages, cells, int32_to_float(&data[126 + offset]) / 1000.0f);
  }
  if (now - this->cell_extra_resistance_saved_ >= CELL_EXTRA_RESISTANCE_SAVE_MS)
    this->save_cell_extra_resistance_();
  if (this->cell_extra_resistance_.ready() && now - this->cell_extra_resistance_published_ >= 60000) {
    this->cell_extra_resistance_published_ = now;
    this->publish_cell_extra_resistance_(true);
  }
}

bool JkRS485Bms::measures_connections_() const {
  return this->cell_extra_resistance_max_sensor_ != nullptr ||
         this->cell_extra_resistance_max_cell_number_sensor_ != nullptr ||
         std::any_of(std::begin(this->cell_extra_resistance_sensors_), std::end(this->cell_extra_resistance_sensors_),
                     [](const sensor::Sensor *sensor) { return sensor != nullptr; });
}

void JkRS485Bms::save_cell_extra_resistance_() {
  this->cell_extra_resistance_saved_ = millis();
  const float weight = this->cell_extra_resistance_.weight();
  if (!this->measures_connections_() || weight <= 0)
    return;
  // At its maximum the weight does not change any more, but the results do
  if (weight == this->cell_extra_resistance_saved_weight_ && weight < CellExtraResistance::MEMORY)
    return;
  this->cell_extra_resistance_saved_weight_ = weight;
  const CellExtraResistance::Saved saved = this->cell_extra_resistance_.save();
  this->cell_extra_resistance_pref_.save(&saved);
}

// Before an update or a restart asked for. After a power cut, the last periodic copy is used.
void JkRS485Bms::on_safe_shutdown() { this->save_cell_extra_resistance_(); }

void JkRS485Bms::reset_cell_extra_resistance() {
  this->cell_extra_resistance_ = CellExtraResistance();
  this->cell_extra_resistance_saved_weight_ = 0;
  if (this->measures_connections_()) {
    const CellExtraResistance::Saved empty{};
    this->cell_extra_resistance_pref_.save(&empty);
  }
  this->publish_cell_extra_resistance_(false);
  ESP_LOGI(TAG, "BMS address %02X: measurement of the connections started again", this->address_);
}

void JkRS485Bms::publish_cell_extra_resistance_(bool available) {
  float max = NAN;
  uint8_t max_cell = 0;
  for (uint8_t i = 0; i < 32; i++) {
    const float value = available ? this->cell_extra_resistance_.milliohm(i) : NAN;
    if (!std::isnan(value) && (std::isnan(max) || value > max)) {
      max = value;
      max_cell = i + 1;
    }
    this->publish_state_(this->cell_extra_resistance_sensors_[i], value);
  }
  this->publish_state_(this->cell_extra_resistance_max_sensor_, max);
  this->publish_state_(this->cell_extra_resistance_max_cell_number_sensor_, max_cell > 0 ? (float) max_cell : NAN);
}

// Used by the complete frame and by the short reads, so that both always publish the same way
void JkRS485Bms::publish_electrical_values_(float voltage, float current) {
  this->publish_state_(this->battery_voltage_sensor_, voltage);
  this->last_current_ = current;
  this->publish_state_(this->battery_current_sensor_, current);
  // The power reported by the BMS is unsigned
  const float power = voltage * current;
  this->publish_state_(this->battery_power_sensor_, power);
  this->watch_overcurrent_(current);
  this->publish_state_(this->battery_power_charging_sensor_, std::max(0.0f, power));               // 500W vs 0W -> 500W
  this->publish_state_(this->battery_power_discharging_sensor_, std::abs(std::min(0.0f, power)));  // -500W vs 0W -> 500W
}

void JkRS485Bms::publish_alarms_(uint32_t bitmask) {
  binary_sensor::BinarySensor *const alarms[24] = {
      this->alarm_wireres_binary_sensor_,  // bit 0
      this->alarm_mosotp_binary_sensor_,  // bit 1
      this->alarm_cellquantity_binary_sensor_,  // bit 2
      this->alarm_cursensorerr_binary_sensor_,  // bit 3
      this->alarm_cellovp_binary_sensor_,  // bit 4
      this->alarm_batovp_binary_sensor_,  // bit 5
      this->alarm_chocp_binary_sensor_,  // bit 6
      this->alarm_chscp_binary_sensor_,  // bit 7
      this->alarm_chotp_binary_sensor_,  // bit 8
      this->alarm_chutp_binary_sensor_,  // bit 9
      this->alarm_cpuauxcommuerr_binary_sensor_,  // bit 10
      this->alarm_celluvp_binary_sensor_,  // bit 11
      this->alarm_batuvp_binary_sensor_,  // bit 12
      this->alarm_dchocp_binary_sensor_,  // bit 13
      this->alarm_dchscp_binary_sensor_,  // bit 14
      this->alarm_dchotp_binary_sensor_,  // bit 15
      this->alarm_chargemos_binary_sensor_,  // bit 16
      this->alarm_dischargemos_binary_sensor_,  // bit 17
      this->alarm_gpsdisconneted_binary_sensor_,  // bit 18
      this->alarm_modifypwdintime_binary_sensor_,  // bit 19
      this->alarm_dischargeonfailed_binary_sensor_,  // bit 20
      this->alarm_batteryovertemp_binary_sensor_,  // bit 21
      this->alarm_temperaturesensoranomaly_binary_sensor_,  // bit 22
      this->alarm_plcmoduleanomaly_binary_sensor_,  // bit 23
  };
  this->battery_total_alarms_count_ = 0;
  this->battery_total_alarms_active_ = 0;
  for (uint8_t bit = 0; bit < 24; bit++) {
    this->publish_alarm_state_(alarms[bit], (bitmask >> bit) & 1);
  }
  // A float holds 24 bits exactly: with bits 24-31 set, use errors_bitmask() for the exact value
  this->errors_bitmask_ = bitmask;
  // Alarms 24 to 28 have no binary sensor of their own, but they are alarms too
  for (uint8_t bit = 24; bit < jk_alarms::ERRORS_SIZE; bit++) {
    this->battery_total_alarms_count_++;
    this->battery_total_alarms_active_ += (bitmask >> bit) & 1;
  }
  this->publish_state_(this->errors_bitmask_sensor_, (float) bitmask);
  // A float only holds 24 bits exactly: this one keeps the 32. Same key and format as jk_bms_ble
  char errors_bitmask_hex[11];  // "0x", 8 digits and the end
  snprintf(errors_bitmask_hex, sizeof(errors_bitmask_hex), "0x%08X", (unsigned) bitmask);
  this->publish_state_(this->errors_bitmask_hex_text_sensor_, errors_bitmask_hex);
  this->publish_state_(this->errors_text_sensor_, jk_alarms::alarms_to_string(bitmask));
  this->publish_state_(this->battery_total_alarms_count_sensor_, (float) this->battery_total_alarms_count_);
  this->publish_state_(this->battery_total_alarms_active_sensor_, (float) this->battery_total_alarms_active_);
}

// Time left until the BMS cuts off for overcurrent. Called with every reading of the current.
void JkRS485Bms::watch_overcurrent_(float current) {
  if (!this->settings_ok_)
    return;
  const uint32_t now = millis();
  // Limits and delays as set in the BMS: 0x102C, 0x1030 (charge), 0x1038 and 0x103C (discharge)
  const float charge_delay = this->settings_raw_[12], discharge_delay = this->settings_raw_[15];
  this->charge_overcurrent_.update(now, std::max(0.0f, current), this->settings_raw_[11] / 1000.0f);
  this->discharge_overcurrent_.update(now, std::min(0.0f, current), this->settings_raw_[14] / 1000.0f);
  const float charge_left = std::max(0.0f, charge_delay - this->charge_overcurrent_.elapsed());
  const float discharge_left = std::max(0.0f, discharge_delay - this->discharge_overcurrent_.elapsed());
  const bool charging = this->charge_overcurrent_.counting();
  const float left = std::floor(charging ? charge_left : discharge_left);
  const float delay = charging ? charge_delay : discharge_delay;
  const bool counting = charging || this->discharge_overcurrent_.counting();
  if (left != this->overcurrent_left_) {
    this->overcurrent_left_ = left;
    this->publish_state_(this->overcurrent_time_left_sensor_, left);
  }
  // A start-up peak of a few seconds is not worth a warning
  const bool warning = counting && left <= delay * 2 / 3;
  if (warning != this->overcurrent_warning_ || !this->overcurrent_published_) {
    if (warning) {
      ESP_LOGW(TAG, "BMS address %02X: %.1f A, over its limit. It will cut off in about %.0f s", this->address_, current,
               left);
    }
    this->overcurrent_published_ = true;
    this->overcurrent_warning_ = warning;
    if (this->overcurrent_warning_binary_sensor_ != nullptr)
      this->overcurrent_warning_binary_sensor_->publish_state(warning);
  }
}

void JkRS485Bms::on_write_verified(uint16_t reg) {
  if (reg >= 0x1000 && reg <= 0x1084) {
    this->settings_accepted_[(reg - 0x1000) / 4] = true;
  } else if (reg == 0x1114) {
    this->settings_accepted_[SETTING_SWITCHES] = true;
  } else if (reg == 0x1504) {
    this->settings_accepted_[SETTING_TIMES] = true;
  }
}

// Compares the settings just read with the saved copy and with the first BMS. A change made from
// here is not a surprise and updates the copy, so only those made elsewhere are reported.
void JkRS485Bms::watch_settings_() {
  if (this->settings_changed_text_sensor_ == nullptr && this->settings_different_text_sensor_ == nullptr)
    return;
  bool steady = true;
  for (uint8_t i = 0; i < WATCHED_SETTINGS; i++) {
    int32_t value;
    if (i == SETTING_SWITCHES) {
      value = this->switches_register_raw_ & SWITCHES_MASK;
    } else if (i == SETTING_TIMES) {
      value = this->device_info_ok_ ? this->times_register_raw_ : SETTING_UNKNOWN;
    } else {
      value = this->settings_raw_[i];
    }
    // A damaged frame can pass the 8-bit sum: a value counts once it is read twice in a row
    if (value == this->settings_last_[i]) {
      this->settings_steady_[i] = value;
    } else {
      steady = false;
    }
    this->settings_last_[i] = value;
  }
  if (!this->settings_steady_ok_) {
    if (!steady || !this->settings_read_once_) {
      this->settings_read_once_ = true;
      return;
    }
    this->settings_steady_ok_ = true;
  }

  if (this->settings_changed_text_sensor_ != nullptr) {
    const bool first_time = this->settings_saved_.version != SETTINGS_VERSION;
    bool save = first_time;
    std::string changed;
    for (uint8_t i = 0; i < WATCHED_SETTINGS; i++) {
      const bool confirmed = this->settings_last_[i] == this->settings_steady_[i];
      const bool new_times = i == SETTING_TIMES && this->settings_saved_.value[i] == SETTING_UNKNOWN;
      if (first_time || new_times || (this->settings_accepted_[i] && confirmed)) {
        save |= this->settings_saved_.value[i] != this->settings_steady_[i];
        this->settings_saved_.value[i] = this->settings_steady_[i];
        this->settings_accepted_[i] = false;
      }
      if (!this->settings_accepted_[i])
        append_difference(changed, i, this->settings_steady_[i], this->settings_saved_.value[i], "was");
    }
    if (save) {
      this->settings_saved_.version = SETTINGS_VERSION;
      this->settings_pref_.save(&this->settings_saved_);
      ESP_LOGI(TAG, "BMS address %02X: copy of its settings saved", this->address_);
    }
    this->publish_if_new_(this->settings_changed_text_sensor_, &this->settings_changed_, limited_state(changed));
  }

  if (this->settings_different_text_sensor_ != nullptr) {
    uint8_t other_address = 0;
    const int32_t *other = this->parent_->get_settings_of_first(this, &other_address);
    if (other == nullptr)
      return;  // the first BMS itself, or not read yet
    char label[16];
    snprintf(label, sizeof(label), "BMS %u:", (unsigned) other_address);
    std::string different;
    for (uint8_t i = 0; i < WATCHED_SETTINGS; i++) {
      if (i != SETTING_CAPACITY)  // each battery has its own
        append_difference(different, i, this->settings_steady_[i], other[i], label);
    }
    this->publish_if_new_(this->settings_different_text_sensor_, &this->settings_different_, limited_state(different));
  }
}

void JkRS485Bms::publish_if_new_(text_sensor::TextSensor *sensor, std::string *last, const std::string &state) {
  if (state == *last)
    return;
  if (state != "OK") {
    ESP_LOGW(TAG, "BMS address %02X, settings: %s", this->address_, state.c_str());
  }
  *last = state;
  this->publish_state_(sensor, state);
}

void JkRS485Bms::accept_settings() {
  for (bool &accepted : this->settings_accepted_)
    accepted = true;
}

// Answer to a short read (see LIVE_BLOCK_ADDRESS). It only refreshes a BMS that is online thanks to
// its complete frames: it never brings one online nor keeps it so.
void JkRS485Bms::on_live_data(const uint8_t *data) {
  if (this->protocol_version_ != PROTOCOL_VERSION_JK02_32S || !this->online_)
    return;
  const auto u32 = [data](size_t at) {
    return (uint32_t(data[at]) << 24) | (uint32_t(data[at + 1]) << 16) | (uint32_t(data[at + 2]) << 8) | data[at + 3];
  };
  const float voltage = u32(0) / 1000.0f;
  const float current = (int32_t) u32(8) / 1000.0f;
  const uint8_t soc = data[23];
  // Its CRC is right, but a JK with another register map would give other values. The voltage is
  // compared with the one of the complete frame, a few seconds old at most.
  if (std::fabs(voltage - this->frame_voltage_) > this->frame_voltage_ * 0.2f ||
      std::fabs(current) > MAX_PLAUSIBLE_CURRENT || soc > 100) {
    if (this->live_rejected_ < 5) {  // enough to see it in the log
      this->live_rejected_++;
      ESP_LOGW(TAG, "BMS address %02X: short read ignored (%.3f V, %.3f A, %u %%), the complete frame has %.3f V",
               this->address_, voltage, current, (unsigned) soc, this->frame_voltage_);
    }
    return;
  }
  this->publish_electrical_values_(voltage, current);
  this->publish_state_(this->battery_capacity_state_of_charge_sensor_, (float) soc);
  const uint32_t alarms = u32(16);
  if (alarms != this->errors_bitmask_)
    this->publish_alarms_(alarms);
}

void JkRS485Bms::decode_jk02_cell_info_(const std::vector<uint8_t> &data) {


  //const uint32_t now = millis();
  //if (now - this->last_cell_info_ < this->throttle_) {
  //  return;
  //}
  //this->last_cell_info_ = now;

  uint8_t frame_version = FRAME_VERSION_JK02_24S;
  uint8_t offset = 0;
  if (this->protocol_version_ == PROTOCOL_VERSION_JK02_32S) {
    frame_version = FRAME_VERSION_JK02_32S;
    offset = 16;
  }

  // Highest field read below is data[226 + 2 * offset] (2 bytes) - reject short/malformed
  // frames before indexing into them instead of relying solely on the sniffer's own
  // framing to guarantee length.
  const size_t min_len = 228 + 2 * offset;
  if (data.size() < min_len) {
    ESP_LOGW(TAG, "Cell info frame too short (%d bytes, need >= %d) - ignoring", data.size(), min_len);
    return;
  }

  // The frame checksum is an 8-bit sum: about 1 in 256 damaged frames gets through. Drop the
  // whole frame when it holds values no battery can have, before publishing any of them.
  // From byte 112 on, the 32S layout is shifted by twice the cell offset.
  const float frame_voltage = uint32_to_float(&data[118 + 2 * offset]) / 1000.0f;
  const float frame_current = int32_to_float(&data[126 + 2 * offset]) / 1000.0f;
  const uint8_t frame_soc = data[141 + 2 * offset];
  float frame_cell_max = 0.0f;
  for (uint8_t i = 0; i < 24 + offset / 2; i++) {
    frame_cell_max = std::max(frame_cell_max, uint16_to_float(&data[i * 2 + 6]) / 1000.0f);
  }
  if (frame_voltage <= 0.0f || frame_voltage > MAX_PLAUSIBLE_BATTERY_VOLTAGE ||
      std::fabs(frame_current) > MAX_PLAUSIBLE_CURRENT || frame_soc > 100 ||
      frame_cell_max > MAX_PLAUSIBLE_CELL_VOLTAGE) {
    ESP_LOGW(TAG, "BMS address %02X: impossible values (%.3f V, %.3f A, %u %%, cell %.3f V) - frame ignored",
             this->address_, frame_voltage, frame_current, (unsigned) frame_soc, frame_cell_max);
    return;
  }

  ESP_LOGD(TAG, "Decoding cell info frame.... [ADDRESS: %02X] %d bytes received", this->address_, data.size());
  //ESP_LOGVV(TAG, "  %s", jk_hex_dump(&data.front(), 150).c_str());
  //ESP_LOGVV(TAG, "  %s", jk_hex_dump(&data.front() + 150, data.size() - 150).c_str());

  // 6 example responses (128+128+44 = 300 bytes per frame)
  //
  //
  // 55.AA.EB.90.02.8C.FF.0C.01.0D.01.0D.FF.0C.01.0D.01.0D.FF.0C.01.0D.01.0D.01.0D.01.0D.FF.0C.01.0D.01.0D.01.0D.01.0D.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.FF.FF.00.00.00.0D.00.00.00.00.9D.01.96.01.8C.01.87.01.84.01.84.01.83.01.84.01.85.01.81.01.83.01.86.01.82.01.82.01.83.01.85.01.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.03.D0.00.00.00.00.00.00.00.00
  // 00.00.BE.00.BF.00.D2.00.00.00.00.00.00.54.8E.0B.01.00.68.3C.01.00.00.00.00.00.3D.04.00.00.64.00.79.04.CA.03.10.00.01.01.AA.06.00.00.00.00.00.00.00.00.00.00.00.00.07.00.01.00.00.00.D5.02.00.00.00.00.AE.D6.3B.40.00.00.00.00.58.AA.FD.FF.00.00.00.01.00.02.00.00.EC.E6.4F.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00
  // 00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.CD
  //
  // 55.AA.EB.90.02.8D.FF.0C.01.0D.01.0D.01.0D.01.0D.01.0D.FF.0C.01.0D.01.0D.01.0D.FF.0C.FF.0C.01.0D.01.0D.01.0D.01.0D.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.FF.FF.00.00.00.0D.00.00.00.00.9D.01.96.01.8C.01.87.01.84.01.84.01.83.01.84.01.85.01.81.01.83.01.86.01.82.01.82.01.83.01.85.01.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.04.D0.00.00.00.00.00.00.00.00
  // 00.00.BE.00.BF.00.D2.00.00.00.00.00.00.54.8E.0B.01.00.68.3C.01.00.00.00.00.00.3D.04.00.00.64.00.79.04.CA.03.10.00.01.01.AA.06.00.00.00.00.00.00.00.00.00.00.00.00.07.00.01.00.00.00.D5.02.00.00.00.00.AE.D6.3B.40.00.00.00.00.58.AA.FD.FF.00.00.00.01.00.02.00.00.F0.E6.4F.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00
  // 00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.D3
  //
  // 55.AA.EB.90.02.8E.FF.0C.01.0D.01.0D.FF.0C.01.0D.01.0D.FF.0C.01.0D.01.0D.01.0D.FF.0C.FF.0C.01.0D.01.0D.01.0D.01.0D.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.FF.FF.00.00.00.0D.00.00.00.00.9D.01.96.01.8C.01.87.01.84.01.84.01.83.01.84.01.85.01.81.01.83.01.86.01.82.01.82.01.83.01.85.01.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.04.D0.00.00.00.00.00.00.00.00
  // 00.00.BE.00.BF.00.D2.00.00.00.00.00.00.54.8E.0B.01.00.68.3C.01.00.00.00.00.00.3D.04.00.00.64.00.79.04.CA.03.10.00.01.01.AA.06.00.00.00.00.00.00.00.00.00.00.00.00.07.00.01.00.00.00.D5.02.00.00.00.00.AE.D6.3B.40.00.00.00.00.58.AA.FD.FF.00.00.00.01.00.02.00.00.F5.E6.4F.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00
  // 00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.D6
  //
  // 55.AA.EB.90.02.91.FF.0C.FF.0C.01.0D.FF.0C.01.0D.01.0D.FF.0C.01.0D.01.0D.01.0D.01.0D.FF.0C.01.0D.01.0D.01.0D.01.0D.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.FF.FF.00.00.00.0D.00.00.00.00.9D.01.96.01.8C.01.87.01.84.01.84.01.83.01.84.01.85.01.81.01.83.01.86.01.82.01.82.01.83.01.85.01.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.01.D0.00.00.00.00.00.00.00.00
  // 00.00.BF.00.C0.00.D2.00.00.00.00.00.00.54.8E.0B.01.00.68.3C.01.00.00.00.00.00.3D.04.00.00.64.00.79.04.CC.03.10.00.01.01.AA.06.00.00.00.00.00.00.00.00.00.00.00.00.07.00.01.00.00.00.D5.02.00.00.00.00.AE.D6.3B.40.00.00.00.00.58.AA.FD.FF.00.00.00.01.00.02.00.00.01.E7.4F.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00
  // 00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.E7
  //
  // 55.AA.EB.90.02.92.01.0D.01.0D.01.0D.01.0D.01.0D.01.0D.FF.0C.01.0D.01.0D.01.0D.01.0D.FF.0C.01.0D.01.0D.01.0D.01.0D.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.FF.FF.00.00.00.0D.00.00.00.00.9D.01.96.01.8C.01.87.01.84.01.84.01.83.01.84.01.85.01.81.01.83.01.86.01.82.01.82.01.83.01.85.01.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.03.D0.00.00.00.00.00.00.00.00
  // 00.00.BF.00.C0.00.D2.00.00.00.00.00.00.54.8E.0B.01.00.68.3C.01.00.00.00.00.00.3D.04.00.00.64.00.79.04.CC.03.10.00.01.01.AA.06.00.00.00.00.00.00.00.00.00.00.00.00.07.00.01.00.00.00.D5.02.00.00.00.00.AE.D6.3B.40.00.00.00.00.58.AA.FD.FF.00.00.00.01.00.02.00.00.06.E7.4F.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00
  // 00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.F8
  //
  // 55.AA.EB.90.02.93.FF.0C.01.0D.01.0D.01.0D.01.0D.01.0D.FF.0C.01.0D.01.0D.01.0D.FF.0C.FF.0C.01.0D.01.0D.01.0D.01.0D.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.FF.FF.00.00.00.0D.00.00.00.00.9D.01.96.01.8C.01.87.01.84.01.84.01.83.01.84.01.85.01.81.01.83.01.86.01.82.01.82.01.83.01.85.01.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.04.D0.00.00.00.00.00.00.00.00
  // 00.00.BE.00.C0.00.D2.00.00.00.00.00.00.54.8E.0B.01.00.68.3C.01.00.00.00.00.00.3D.04.00.00.64.00.79.04.CD.03.10.00.01.01.AA.06.00.00.00.00.00.00.00.00.00.00.00.00.07.00.01.00.00.00.D5.02.00.00.00.00.AE.D6.3B.40.00.00.00.00.58.AA.FD.FF.00.00.00.01.00.02.00.00.0A.E7.4F.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00
  // 00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.00.F8
  //
  // Byte Len  Payload                Content              Coeff.      Unit        Example value
  // 0     2   0x55 0xAA 0xEB 0x90    Header
  // 4     1   0x02                   Record type
  // 5     1   0x8C                   Frame counter
  // 6     2   0xFF 0x0C              Voltage cell 01       0.001        V
  // 8     2   0x01 0x0D              Voltage cell 02       0.001        V
  // 10    2   0x01 0x0D              Voltage cell 03       0.001        V
  // ...

  float temp_param_value;

  uint8_t cells = 24 + (offset / 2);
  float cell_voltage_min = 100.0f;
  float cell_voltage_max = -100.0f;
  float cell_resistance_min = 1000.0f;
  float cell_resistance_max = -1000.0f;
  uint8_t cell_count_real = 0;
  uint8_t cell_voltage_min_cell_number = 0;
  uint8_t cell_voltage_max_cell_number = 0;
  uint8_t cell_resistance_min_cell_number = 0;
  uint8_t cell_resistance_max_cell_number = 0;  
  float cell_voltage;
  float cell_resistance;

  // Taken from the settings frame, so it works without the optional cell_count_settings number
  if (this->settings_cell_count_ > 0) {
    cells = this->settings_cell_count_;
  }
  if (cells > 32) {
    cells = 32;  // size of cells_[]
  }


  for (uint8_t i = 0; i < cells; i++) {
    cell_voltage    = uint16_to_float(&data[i * 2 + 6]) / 1000.0f;              //(float) jk_get_16bit(i * 2 + 6) * 0.001f;
    cell_resistance = uint16_to_float(&data[(i * 2 + 64 + offset)]) / 1000.0f;  //(float) jk_get_16bit(i * 2 + 64 + offset) * 0.001f;
    if (cell_voltage > 0){
      cell_count_real++;
      if (cell_voltage < cell_voltage_min) {
        cell_voltage_min = cell_voltage;
        cell_voltage_min_cell_number = i;
      }
      if (cell_voltage > cell_voltage_max) {
        cell_voltage_max = cell_voltage;
        cell_voltage_max_cell_number = i;
      }

      if (cell_resistance < cell_resistance_min) {
        cell_resistance_min = cell_resistance;
        cell_resistance_min_cell_number=i;
      }
      if (cell_resistance > cell_resistance_max) {
        cell_resistance_max = cell_resistance;
        cell_resistance_max_cell_number=i;
      } 
    }


    ESP_LOGVV(TAG, "Debug point 000 %d (--> %f) (--> %f)",i, cell_voltage, cell_resistance);


    ESP_LOGVV(TAG, "[ADDRESS: %02X]  %02d --> V: %fV",this->address_,i, cell_voltage);
    this->publish_state_(this->cells_[i].cell_voltage_sensor_, cell_voltage);
    ESP_LOGVV(TAG, "                  --> R: %fohm",cell_resistance);
    this->publish_state_(this->cells_[i].cell_resistance_sensor_, cell_resistance);  

    //cell_count_real=i;
    //ESP_LOGV(TAG, "Cell %02d voltage:    %f", i, cell_voltage);
    //ESP_LOGV(TAG, "Cell %02d resistance: %f", i, cell_resistance);
  }


  
  ESP_LOGVV(TAG, "Debug point 001");
  this->publish_state_(this->cell_count_real_sensor_, (float) cell_count_real);
  // cell_voltage_min/max and cell_resistance_min/max still hold their sentinel
  // defaults (100.0f/-100.0f, 1000.0f/-1000.0f) if no cell in this frame reported
  // a voltage > 0 - publish NAN instead of leaking the sentinel as if it were real.
  if (cell_count_real > 0) {
    this->publish_state_(this->cell_voltage_min_sensor_, cell_voltage_min);
    this->publish_state_(this->cell_voltage_max_sensor_, cell_voltage_max);
    // Bytes 62 and 63 also hold these numbers, but the BMS picks them at another moment:
    // they often point to a cell that is not the highest or lowest one of this frame.
    this->publish_state_(this->cell_voltage_min_cell_number_sensor_, (float) cell_voltage_min_cell_number + 1);
    this->publish_state_(this->cell_voltage_max_cell_number_sensor_, (float) cell_voltage_max_cell_number + 1);
    this->publish_state_(this->cell_resistance_min_sensor_, cell_resistance_min);
    this->publish_state_(this->cell_resistance_max_sensor_, cell_resistance_max);
    this->publish_state_(this->cell_resistance_max_cell_number_sensor_, (float) cell_resistance_max_cell_number+1);
    this->publish_state_(this->cell_resistance_min_cell_number_sensor_, (float) cell_resistance_min_cell_number+1);
  } else {
    this->publish_state_(this->cell_voltage_min_sensor_, NAN);
    this->publish_state_(this->cell_voltage_max_sensor_, NAN);
    this->publish_state_(this->cell_voltage_min_cell_number_sensor_, NAN);
    this->publish_state_(this->cell_voltage_max_cell_number_sensor_, NAN);
    this->publish_state_(this->cell_resistance_min_sensor_, NAN);
    this->publish_state_(this->cell_resistance_max_sensor_, NAN);
    this->publish_state_(this->cell_resistance_max_cell_number_sensor_, NAN);
    this->publish_state_(this->cell_resistance_min_cell_number_sensor_, NAN);
  }
  ESP_LOGVV(TAG, "Debug point 002");

  //ESP_LOGV(TAG, "Cell MAX voltage:    %f", cell_voltage_max);
  //ESP_LOGV(TAG, "Cell MAX voltage:    %f", cell_voltage_min);

  // 54    4   0xFF 0xFF 0x00 0x00    Enabled cells bitmask
  //           0x0F 0x00 0x00 0x00    4 cells enabled
  //           0xFF 0x00 0x00 0x00    8 cells enabled
  //           0xFF 0x0F 0x00 0x00    12 cells enabled
  //           0xFF 0x1F 0x00 0x00    13 cells enabled
  //           0xFF 0xFF 0x00 0x00    16 cells enabled
  //           0xFF 0xFF 0xFF 0x00    24 cells enabled
  //           0xFF 0xFF 0xFF 0xFF    32 cells enabled
  //ESP_LOGV(TAG, "Enabled cells bitmask: 0x%02X 0x%02X 0x%02X 0x%02X", data[54 + offset], data[55 + offset],data[56 + offset], data[57 + offset]);

  // 58    2   0x00 0x0D              cell average voltage  0.001        V
  this->publish_state_(this->cell_average_voltage_sensor_, uint16_to_float(&data[58+offset]) / 1000.0f);    // (float) jk_get_16bit(58 + offset) * 0.001f);

  // 60    2   0x00 0x00              cell delta voltage    0.001        V
  this->publish_state_(this->cell_delta_voltage_sensor_, uint16_to_float(&data[60+offset]) / 1000.0f);    // (float) jk_get_16bit(60 + offset) * 0.001f);

  // 62    1   0x00                   Cell voltage max cell number      1
  // 63    1   0x00                   Cell voltage min cell number      1
  // 64    2   0x9D 0x01              Resistance Cell 01    0.001        Ohm
  // 66    2   0x96 0x01              Resistance Cell 02    0.001        Ohm
  // 68    2   0x8C 0x01              Resistance Cell 03    0.001        Ohm
  // ...
  // 110   2   0x00 0x00              Resistance Cell 24    0.001        Ohm

  offset = offset * 2;

  // 112   2   0x00 0x00              Unknown112
  if (frame_version == FRAME_VERSION_JK02_32S) {
    temp_param_value=int16_to_float(&data[112+offset]) / 10.0f;
    this->publish_state_(this->temperature_powertube_sensor_, temp_param_value);
  //} else {
    //ESP_LOGD(TAG, "Unknown112: 0x%02X 0x%02X", data[112 + offset], data[113 + offset]);
  }

  // 114   4   0x00 0x00 0x00 0x00    Wire resistance warning bitmask (each bit indicates a warning per cell / wire)
  //ESP_LOGD(TAG, "Wire resistance warning bitmask: 0x%02X 0x%02X 0x%02X 0x%02X", data[114 + offset], data[115 + offset],data[116 + offset], data[117 + offset]);

  // 118 [144=118+26]  4   0x03 0xD0 0x00 0x00    Battery voltage       0.001        V
  float battery_voltage =  uint32_to_float(&data[118+offset]) / 1000.0f; //(float) jk_get_32bit(118 + offset) * 0.001f;
  this->frame_voltage_ = battery_voltage;
  this->voltage_ok_ = !std::isnan(battery_voltage) && !std::isinf(battery_voltage);
  //ESP_LOGD(TAG, " BATTERY VOLTAGE 144: %f", battery_voltage);


  // 122   4   0x00 0x00 0x00 0x00    Battery power         0.001        W
  // 126   4   0x00 0x00 0x00 0x00    Charge current        0.001        A
  float current = int32_to_float(&data[126+offset]) / 1000.0f;
  this->publish_electrical_values_(battery_voltage, current);
  this->update_cell_extra_resistance_(data, offset, cell_count_real);

  // 130 [156 = 130+26]   2   0xBE 0x00              Temperature Sensor 1  0.1          °C
  temp_param_value=int16_to_float(&data[130+offset]) / 10.0f;
  this->publish_state_(this->temperatures_[0].temperature_sensor_,temp_param_value);

  // 132 [158 = 132+26]   2   0xBF 0x00              Temperature Sensor 2  0.1          °C
  temp_param_value=int16_to_float(&data[132+offset]) / 10.0f;
  this->publish_state_(this->temperatures_[1].temperature_sensor_,temp_param_value);

  // 134 [160=134+26]  2   0xD2        Alarms      bit
  // AlarmWireRes                1   (0:normal | 1:alarm)
  // AlarmMosOTP                 2   (0:normal | 1:alarm)
  // AlarmCellQuantity           4   (0:normal | 1:alarm)
  // AlarmCurSensorErr           8   (0:normal | 1:alarm)
  // AlarmCellOVP                16  (0:normal | 1:alarm)
  // AlarmBatOVP                 32  (0:normal | 1:alarm)
  // AlarmChOCP                  64  (0:normal | 1:alarm)
  // AlarmChSCP                  128 (0:normal | 1:alarm)
  if (frame_version == FRAME_VERSION_JK02_32S) {

    /*    ESP_LOGI(TAG, "alarm_WireRes_binary_sensor_:                  %d", this->check_bit_of_byte_(data[134 + offset], 0));
        ESP_LOGI(TAG, "alarm_MosOTP_binary_sensor_:                   %d", this->check_bit_of_byte_(data[134 + offset], 1));
        ESP_LOGI(TAG, "alarm_CellQuantity_binary_sensor_:             %d", this->check_bit_of_byte_(data[134 + offset], 2));
        ESP_LOGI(TAG, "alarm_CurSensorErr_binary_sensor_:             %d", this->check_bit_of_byte_(data[134 + offset], 3));
        ESP_LOGI(TAG, "alarm_CellOVP_binary_sensor_:                  %d", this->check_bit_of_byte_(data[134 + offset], 4));
        ESP_LOGI(TAG, "alarm_BatOVP_binary_sensor_:                   %d", this->check_bit_of_byte_(data[134 + offset], 5));
        ESP_LOGI(TAG, "alarm_ChOCP_binary_sensor_:                    %d", this->check_bit_of_byte_(data[134 + offset], 6));
        ESP_LOGI(TAG, "alarm_ChSCP_binary_sensor_:                    %d", this->check_bit_of_byte_(data[134 + offset], 7));*/
  }

//  # Bit 0     Wire resistance                              0000 0000 0000 0001         0x0001 
//  # Bit 1     MOS OTP                                      0000 0000 0000 0010         0x0002
//  # Bit 2     Cell quantity                                0000 0000 0000 0100         0x0004
//  # Bit 3     Current sensor error                         0000 0000 0000 1000         0x0008
//  # Bit 4     Cell OVP                                     0000 0000 0001 0000         0x0010
//  # Bit 5     Battery OVP                                  0000 0000 0010 0000         0x0020
//  # Bit 6     Charge OCP                                   0000 0000 0100 0000         0x0040
//  # Bit 7     Charge SCP                                   0000 0000 1000 0000         0x0080
//  # Bit 8     Charge OTP                                   0000 0001 0000 0000         0x0100
//  # Bit 9     Charge UTP                                   0000 0010 0000 0000         0x0200
//  # Bit 10    CPU Aux comm error                           0000 0100 0000 0000         0x0400
//  # Bit 11    Cell UVP                                     0000 1000 0000 0000         0x0800
//  # Bit 12    Batt UVP                                     0001 0000 0000 0000         0x1000
//  # Bit 13    Discharge OCP                                0010 0000 0000 0000         0x2000
//  # Bit 14    Discharge SCP                                0100 0000 0000 0000         0x4000
//  # Bit 15    Charge MOS                                   1000 0000 0000 0000         0x8000
//  # Bit 16    Discharge MOS                           0001 0000 0000 0000 0000        0x10000
//  # Bit 17    GPS Disconneted                         0010 0000 0000 0000 0000        0x20000
//  # Bit 18    Modify PWD. in time                     0100 0000 0000 0000 0000        0x40000
//  # Bit 19    Discharge On Failed                     1000 0000 0000 0000 0000        0x80000
//  # Bit 20    Battery Over Temp Alarm            0001 0000 0000 0000 0000 0000       0x100000
//  # Bit 21    Temperature sensor anomaly         0010 0000 0000 0000 0000 0000       0x200000
//  # Bit 22    PLCModule anomaly                  0100 0000 0000 0000 0000 0000       0x400000
//  # Bit 23    Reserved                           1000 0000 0000 0000 0000 0000       0x800000

  if (frame_version == FRAME_VERSION_JK02_32S) {

  } else {
  // 134   2   0xD2 0x00              MOS Temperature       0.1          °C
    this->publish_state_(this->temperature_powertube_sensor_, int16_to_float(&data[134+offset]) / 10.0f);    //  (float) ((int16_t) jk_get_16bit(134 + offset)) * 0.1f);
  }

  // 135 [161=135+26]   2   0xD2        Alarms      bit
  // AlarmChOTP                  1   (0:normal | 1:alarm)
  // AlarmChUTP                  2   (0:normal | 1:alarm)
  // AlarmCPUAuxCommuErr         4   (0:normal | 1:alarm)
  // AlarmCellUVP                8   (0:normal | 1:alarm)
  // AlarmBatUVP                 16  (0:normal | 1:alarm)
  // AlarmDchOCP                 32  (0:normal | 1:alarm)
  // AlarmDchSCP                 64  (0:normal | 1:alarm)
  // AlarmDchOTP                 128 (0:normal | 1:alarm)
  // 136 [162]   2   0xD2        Alarms      bit
  // AlarmChargeMOS              1   (0:normal | 1:alarm)
  // AlarmDischargeMOS           2   (0:normal | 1:alarm)
  // GPSDisconneted              4   (0:normal | 1:alarm)
  // ModifyPWDinTime             8   (0:normal | 1:alarm)
  // DischargeOnFailed           16  (0:normal | 1:alarm)
  // BatteryOverTemp             32  (0:normal | 1:alarm)
  // TemperatureSensorAnomaly    64  (0:normal | 1:alarm)
  // PLCModuleAnomaly            128 (0:normal | 1:alarm)

  if (frame_version == FRAME_VERSION_JK02_32S) {

  // 134   2   0xD2 0x00              error bitmastk
    //uint32_t raw_errors_bitmask = (uint16_t(data[134 + offset]) << 0) | (uint16_t(data[135 + offset]) << 8);
    //raw_errors_bitmask = (((uint16_t(data[136 + offset]) << 0) | (uint16_t(data[137 + offset]) << 8)) << 16) | raw_errors_bitmask;
    uint32_t raw_errors_bitmask = (uint32_t(data[134 + 3 + offset])<<24) | (uint32_t(data[134 + 2 + offset])<<16) | (uint32_t(data[134 + 1 + offset])<<8) | (uint32_t(data[134 + 0 + offset])<<0);
    //ESP_LOGD(TAG, "raw_errors_bitmask: %s",uint32_to_binary(raw_errors_bitmask).c_str());
    this->publish_alarms_(raw_errors_bitmask);
  }

  // 138 [164=138+26]  2   0x00 0x00              Balance current      0.001         A
  this->publish_state_(this->balancing_current_sensor_, int16_to_float(&data[138+offset]) / 1000.0f);

  // 140 [166=140+26]  1   0x00                   Balancing action                   0x00: Off
  //                                                                                 0x01: Charging balancer
  //                                                                                 0x02: Discharging balancer
  // this->publish_state_(this->balancing_binary_sensor_, (data[140 + offset] != 0x00));
  this->publish_state_(this->balancing_direction_sensor_, (data[140 + offset]));
  if (data[140 + offset] == 1 or data[140 + offset] == 2) {
    this->publish_state_(this->status_balancing_binary_sensor_, (bool) 1);
  } else {
    this->publish_state_(this->status_balancing_binary_sensor_, (bool) 0);
  }
  // ESP_LOGI(TAG, "BALANCER WORKING STATUS 140:  0x%02X", data[140 + offset]);

  // 141 [167=141+26]  1   0x54                   Battery capacity state of charge in   1.0           %
  float soc = (float) data[141 + offset];
  this->publish_state_(this->battery_capacity_state_of_charge_sensor_, soc);
  this->soc_ok_ = !std::isnan(soc) && !std::isinf(soc) && soc >= 0.0f && soc <= 100.0f;
  this->cellinfo_ok_ = true;
  this->last_cellinfo_ms_ = millis();

  // 142 [168=142+26]  4   0x8E 0x0B 0x01 0x00    Capacity_Remain      0.001         Ah
  this->publish_state_(this->battery_capacity_remaining_sensor_, int32_to_float(&data[142+offset]) / 1000.0f);

  // 146 [172=146+26]  4   0x68 0x3C 0x01 0x00    Nominal_Capacity     0.001         Ah
  this->publish_state_(this->battery_capacity_total_settings_number_, uint32_to_float(&data[146+offset]) / 1000.0f);

  // 150 [176=150+26]  4   0x00 0x00 0x00 0x00    Cycle_Count          1.0
  this->publish_state_(this->charging_cycles_sensor_, uint32_to_float(&data[150+offset])); // (float) jk_get_32bit(150 + offset));

  // 154 [180=154+26]  4   0x3D 0x04 0x00 0x00    Cycle_Capacity       0.001         Ah
  this->publish_state_(this->battery_capacity_total_charging_cycle_sensor_, uint32_to_float(&data[154+offset]) / 1000.0f); //  (float) jk_get_32bit(154 + offset) * 0.001f);

  // 158 [184=158+26]  1   0x64                   SOCSOH
  // One byte: the next ones are Precharge and UserAlarm (100 % was read as 356 % while precharging)
  temp_param_value=(float) data[158+offset];
  //ESP_LOGV(TAG, "SOCSOH: 0x%02X (always 0x64?) %f", data[158 + offset],temp_param_value);
  this->publish_state_(this->battery_soh_valuation_sensor_, temp_param_value); //  (float) jk_get_32bit(158 + offset));


  // 159  [185=159+26]  1   0x00                   Precharge
  // ESP_LOGV(TAG, "Precharge: 0x%02X (always 0x00?)", data[159 + offset]);
  this->publish_state_(this->status_precharging_binary_sensor_, this->check_bit_of_byte_(data[159 + offset], 0));
  //ESP_LOGV(TAG, "PRECHARGE WORKING STATUS: 0x%02X", data[159 + offset]);

  // 160  [186=160+26]  2   0x79 0x04              UserAlarm
  //ESP_LOGD(TAG, "UserAlarm: 0x%02X 0x%02X (always 0xC5 0x09?)", data[160 + offset], data[161 + offset]);

  // 162  [188=160+26]   4   0xCA 0x03 0x10 0x00    Battery total runtime in seconds           s
  temp_param_value=uint32_to_float(&data[162+offset]);
  //ESP_LOGV(TAG, "       1] temp_param_value: %f", temp_param_value);
  this->publish_state_(this->battery_total_runtime_sensor_, temp_param_value); //  (float) jk_get_32bit(162 + offset));
  //ESP_LOGV(TAG, "       2] temp_param_value: %f", temp_param_value);  
  this->publish_state_(this->total_runtime_formatted_text_sensor_, format_total_runtime_(temp_param_value));
  //ESP_LOGV(TAG, "       3] temp_param_value: %f", temp_param_value);  

  // 166  [192=166+26]   1   0x01                   Charging mosfet enabled                      0x00: off, 0x01: on
  this->publish_state_(this->status_charging_binary_sensor_, this->check_bit_of_byte_(data[166 + offset], 0));
  //ESP_LOGV(TAG, "CHARGE WORKING STATUS:    0x%02X", data[166 + offset]);
  // 167  [193=167+26]  1   0x01                   Discharging mosfet enabled                   0x00: off, 0x01: on
  this->publish_state_(this->status_discharging_binary_sensor_, this->check_bit_of_byte_(data[167 + offset], 0));
  //ESP_LOGV(TAG, "DISCHARGE WORKING STATUS: 0x%02X", data[167 + offset]);


  // .........  
  // 170  [196=170+26] 2                          TimeDcOCPR   Time for Discharge Overcurrent Protection Release
  this->publish_state_(this->discharging_overcurrent_protection_release_time_sensor_, uint16_to_float(&data[170+offset]));    //  (float) jk_get_16bit(170 + offset));
  // 172  [198=172+26] 2                          TimeDcSCPR   Time for Discharge Short Circuit Protection Release
  this->publish_state_(this->discharging_short_circuit_protection_release_time_sensor_, uint16_to_float(&data[172+offset]));    // (float) jk_get_16bit(172 + offset));
  // 174  [200=174+26] 2                          TimeCOCPR    Time for Charge Overcurrent Protection Release
  this->publish_state_(this->charging_overcurrent_protection_release_time_sensor_, uint16_to_float(&data[174+offset]));    // (float) jk_get_16bit(174 + offset));   
  // 176  [202=176+26] 2                          TimeCSCPR    Time for Charge Short Circuit Protection Release
  this->publish_state_(this->charging_short_circuit_protection_release_time_sensor_, uint16_to_float(&data[176+offset]));    // (float) jk_get_16bit(176 + offset)); 
  // 178  [204=178+26] 2                          TimeUVPR     Time for Single Cell Under Voltage Protection Release
  this->publish_state_(this->cell_undervoltage_protection_release_time_sensor_, uint16_to_float(&data[178+offset]));    //  (float) jk_get_16bit(178 + offset)); 
  // 180  [206=180+26] 2                          TimeOVPR     Time for Single Cell Over Voltage Protection Release
  this->publish_state_(this->cell_overvoltage_protection_release_time_sensor_, uint16_to_float(&data[180+offset]));    // (float) jk_get_16bit(180 + offset)); 
  // .........



  // 183 [209=183+26]   1   0x01                 209.Status heating          0x00: closed/off, 0x01: open/on
  this->publish_state_(this->status_heating_binary_sensor_, this->check_bit_of_byte_(data[183 + offset], 0));
  //ESP_LOGD(TAG, "HEATING BINARY SENSOR STATUS:  0x%02X", data[183 + offset]);

  // 184 [210=184+26]  2   0x00 0x00             210.Reserved

  // 186 [212=186+26]                            212.TimeEmergency  (s)         Emergency switch time
  temp_param_value = uint16_to_float(&data[186+offset]);    //jk_get_16bit(186 + offset);
  // ESP_LOGI(TAG, "  Emergency switch: %s", (raw_emergency_time_countdown > 0) ? "on" : "off");
  ESP_LOGV(TAG, " [0x%02X]* emergency_switch_                                is byte %02X address %p",this->address_,(temp_param_value > 0),(void *) this->emergency_switch_);
  this->publish_state_(this->emergency_switch_, temp_param_value > 0);
  this->publish_state_(this->emergency_time_countdown_sensor_, temp_param_value);


  // 187   2   0x00 0xD5              Unknown187
  // 189   2   0x02 0x00              Unknown189
  //ESP_LOGD(TAG, "Unknown189: 0x%02X 0x%02X", data[189], data[190]);
  // 190   1   0x00                   Unknown190
  // 191   1   0x00                   Balancer status (working: 0x01, idle: 0x00)
  
  // 193   2   0x00 0xAE              Unknown193
  //ESP_LOGD(TAG, "Unknown193: 0x%02X 0x%02X (0x00 0x8D)", data[193 + offset], data[194 + offset]);
  // 195   2   0xD6 0x3B              Unknown195
  //ESP_LOGD(TAG, "Unknown195: 0x%02X 0x%02X (0x21 0x40)", data[195 + offset], data[196 + offset]);
  // 197   10  0x40 0x00 0x00 0x00 0x00 0x58 0xAA 0xFD 0xFF 0x00

                      
  
  // 202 [228=202+26]                          228.Battery Voltage       0.01         V   (repeated. More precision at 118)
  //battery_voltage = (float) jk_get_32bit(202 + offset) * 0.01f;
  //ESP_LOGI(TAG, " BATTERY VOLTAGE 228: %f", battery_voltage);

  // 204 [230=204+26]    2   0x01 0xFD         230.Heating current         0.001         A
  this->publish_state_(this->heating_current_sensor_, int16_to_float(&data[204+offset]) / 1000.0f);
  //ESP_LOGV(TAG, "HEATING CURRENT:  %f", int16_to_float(&data[204+offset])  * 0.001f);

  // 207   7   0x00 0x00 0x01 0x00 0x02 0x00 0x00
  
  // 212 [186=160+26]  // 214   4   0xEC 0xE6 0x4F 0x00    Uptime 100ms

  //--------------------------------------------------------------------------------------
  // 214 [240=214+26] 240.SysRunTics
  
  // 222 [248=222+26] 248.Temp Bat 3
  // 224 [250=224+26] 250.Temp Bat 4
  // 226 [252=226+26] 252.Temp Bat 5
  this->publish_state_(this->temperatures_[2].temperature_sensor_, int16_to_float(&data[222+offset]) / 10.0f);
  this->publish_state_(this->temperatures_[3].temperature_sensor_, int16_to_float(&data[224+offset]) / 10.0f);
  this->publish_state_(this->temperatures_[4].temperature_sensor_, int16_to_float(&data[226+offset]) / 10.0f);
  
  
  if (frame_version == FRAME_VERSION_JK02_32S) {
    // 182 [208=182+26]                             208.Alarms...  
    // ** [JK-PB2A16S-20P v14]
    //    bit0: MOSTempSensorAbsent                    1    
    //    bit1: BATTempSensor1Absent                   2     1: normal, 0: alarm
    //    bit2: BATTempSensor2Absent                   4     1: normal, 0: alarm
    //    bit3: BATTempSensor3Absent                   8     1: normal, 0: alarm
    //    bit4: BATTempSensor4Absent                   16    1: normal, 0: alarm
    //    bit5: BATTempSensor5Absent                   32    1: normal, 0: alarm
    //    bit6:                                        64
    //    bit7:                                        128
    this->publish_alarm_state_(this->alarm_mostempsensorabsent_binary_sensor_,  !this->check_bit_of_byte_(data[(182 + offset)], 0));
    this->publish_alarm_state_(this->alarm_battempsensor1absent_binary_sensor_, !this->check_bit_of_byte_(data[(182 + offset)], 1));
    this->publish_alarm_state_(this->alarm_battempsensor2absent_binary_sensor_, !this->check_bit_of_byte_(data[(182 + offset)], 2));
    this->publish_alarm_state_(this->alarm_battempsensor3absent_binary_sensor_, !this->check_bit_of_byte_(data[(182 + offset)], 3));
    this->publish_alarm_state_(this->alarm_battempsensor4absent_binary_sensor_, !this->check_bit_of_byte_(data[(182 + offset)], 4));
    this->publish_alarm_state_(this->alarm_battempsensor5absent_binary_sensor_, !this->check_bit_of_byte_(data[(182 + offset)], 5));

    // 180 [212=180+32]
    
    //          206
    //ESP_LOGV(TAG, "  TimeUVPR??:  %f", uint16_to_float(&data[178+offset]));  // ((int16_t) jk_get_16bit(178 + offset)));
    //ESP_LOGV(TAG, "  TimeOVPR??:  %f", uint16_to_float(&data[180+offset]));  // ((int16_t) jk_get_16bit(180 + offset)));

    // 186 [212]
    // uint16_t raw_emergency_time_countdown = jk_get_16bit(186 + offset);
    // ESP_LOGV(TAG, "  Emergency switch: %s", (raw_emergency_time_countdown > 0) ? "on" : "off");
    // this->publish_state_(this->emergency_switch_, (bool) (raw_emergency_time_countdown > 0));

    // 202 Battery Voltage (better 118 measurement --> more decimals)
    //if (frame_version == FRAME_VERSION_JK02_32S) {
    //}

    // 207 [239] ChargerPlugged
    //ESP_LOGV(TAG, "  Charger plugged: %d", (data[207 + offset]));
    // 208 [240] SysRunTicks
    //ESP_LOGV(TAG, "  SysRunTicks:  %f", uint32_to_float(&data[208+offset]));   //(int32_t) jk_get_32bit(208 + offset)));
  }


  // 286   4                          RUNTIME??
  // this->publish_state_(this->battery_total_runtime_sensor_, (float) jk_get_32bit(286));
  // this->publish_state_(this->total_runtime_formatted_text_sensor_, format_total_runtime_(jk_get_32bit(286)));

  // ESP_LOGI(TAG, "RUNTIME SENSOR:          %f", (float) jk_get_32bit(286));
  // ESP_LOGI(TAG, "RUNTIME SENSOR FORMATED: %s", this->total_runtime_formatted_text_sensor_);
  //  299   1   0xCD                   CHECKSUM

  this->status_notification_received_ = true;
  this->trigger_bms2sniffer_event("WORKING ! #####",02);  
}

void JkRS485Bms::decode_jk02_settings_(const std::vector<uint8_t> &data) {

  // Highest field read below is data[286] (1 byte) - reject short/malformed frames
  // before indexing into them instead of relying solely on the sniffer's own framing
  // to guarantee length.
  const size_t min_len = 287;
  if (data.size() < min_len) {
    ESP_LOGW(TAG, "Settings frame too short (%d bytes, need >= %d) - ignoring", data.size(), min_len);
    return;
  }

  // See decode_jk02_cell_info_(): some damaged frames pass the 8-bit checksum. Here they would
  // also reach the BMS, because grouped registers are written back from the values read.
  const uint32_t frame_cells = (uint32_t) data[114] | ((uint32_t) data[115] << 8) | ((uint32_t) data[116] << 16) |
                               ((uint32_t) data[117] << 24);
  bool plausible = frame_cells >= 1 && frame_cells <= 32;
  for (size_t at = 6; at <= 46; at += 4) {  // cell voltage settings, mV
    plausible &= uint32_to_float(&data[at]) / 1000.0f <= MAX_PLAUSIBLE_CELL_VOLTAGE;
  }
  if (!plausible) {
    ESP_LOGW(TAG, "BMS address %02X: impossible settings (%u cells) - frame ignored", this->address_,
             (unsigned) frame_cells);
    return;
  }
  this->settings_cell_count_ = frame_cells;
  for (size_t i = 0; i < 34; i++) {
    const uint8_t *raw = &data[6 + i * 4];
    this->settings_raw_[i] = (int32_t) ((uint32_t) raw[0] | ((uint32_t) raw[1] << 8) | ((uint32_t) raw[2] << 16) |
                                        ((uint32_t) raw[3] << 24));
  }

  ESP_LOGI(TAG, "Decoding settings  frame.... [ADDRESS: %02X] %d bytes received", this->address_, data.size());
  //ESP_LOGVV(TAG, "  %s", jk_hex_dump(&data.front(), 160).c_str());
  //ESP_LOGVV(TAG, "  %s", jk_hex_dump(&data.front() + 160, data.size() - 160).c_str());

  float temp_param_value;

  // JK02_24S response example:
  //
  // 0x55 0xAA 0xEB 0x90 0x01 0x4F 0x58 0x02 0x00 0x00 0x54 0x0B 0x00 0x00 0x80 0x0C 0x00 0x00 0xCC 0x10 0x00 0x00 0x68
  // 0x10 0x00 0x00 0x0A 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0xF0 0x0A 0x00 0x00 0xA8 0x61 0x00 0x00 0x1E 0x00 0x00 0x00 0x3C 0x00 0x00 0x00 0xF0 0x49 0x02 0x00 0x2C 0x01 0x00
  // 0x00 0x3C 0x00 0x00 0x00 0x3C 0x00 0x00 0x00 0xD0 0x07 0x00 0x00 0xBC 0x02 0x00 0x00 0x58 0x02 0x00 0x00 0xBC 0x02
  // 0x00 0x00 0x58 0x02 0x00 0x00 0x38 0xFF 0xFF 0xFF 0x9C 0xFF 0xFF 0xFF 0x84 0x03 0x00 0x00 0xBC 0x02 0x00 0x00 0x0D
  // 0x00 0x00 0x00 0x01 0x00 0x00 0x00 0x01 0x00 0x00 0x00 0x01 0x00 0x00 0x00 0x88 0x13 0x00 0x00 0xDC 0x05 0x00 0x00
  // 0xE4 0x0C 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x40

  // Byte Len  Payload                Content              Coeff.      Unit        Example value
  // 0     4   0x55 0xAA 0xEB 0x90    Header
  // 4     1   0x01                   Frame type
  // 5     1   0x4F                   Frame counter
  // The values are divided, not multiplied by 0.001f: 90000 mA must be 90 A and not 90.00001
  // 6  [0]   4   0x58 0x02 0x00 0x00    ** [JK-PB2A16S-20P v14] VOLTAGE SMART SLEEP
  temp_param_value = uint32_to_float(&data[6]) / 1000.0f;
  //ESP_LOGV(TAG, "  Voltage Smart Sleep: %f", temp_param_value); ///(float) jk_get_32bit(6) * 0.001f);
  this->publish_state_(this->cell_smart_sleep_voltage_number_, temp_param_value);

  // 10 [4]   4   0x54 0x0B 0x00 0x00    Cell UVP
  temp_param_value = uint32_to_float(&data[10]) / 1000.0f;
  //ESP_LOGV(TAG, "  Cell UVP: %f V", temp_param_value); ///(float) jk_get_32bit(10) * 0.001f);
  this->publish_state_(this->cell_undervoltage_protection_number_, temp_param_value);

  // 14 [8]   4   0x80 0x0C 0x00 0x00    Cell UVP Recovery
  temp_param_value = uint32_to_float(&data[14]) / 1000.0f;
  //ESP_LOGV(TAG, "  Cell UVPR: %f V", temp_param_value); /// (float) jk_get_32bit(14) * 0.001f);
  this->publish_state_(this->cell_undervoltage_protection_recovery_number_, temp_param_value); /// (float) jk_get_32bit(14) * 0.001f);

  // 18 [12]   4   0xCC 0x10 0x00 0x00    Cell OVP
  temp_param_value = uint32_to_float(&data[18]) / 1000.0f;  
  ///ESP_LOGV(TAG, "%02X%02X%02X%02X Cell OVP: %f V", data[18], data[19], data[20], data[21], (float) jk_get_32bit(18));
  this->publish_state_(this->cell_overvoltage_protection_number_, temp_param_value); ///(float) jk_get_32bit(18) * 0.001f);

  // 22 [16]   4   0x68 0x10 0x00 0x00    Cell OVP Recovery
  temp_param_value = uint32_to_float(&data[22]) / 1000.0f; 
  //ESP_LOGI(TAG, "  Cell OVPR: %f V", temp_param_value); /// (float) jk_get_32bit(22) * 0.001f);
  this->publish_state_(this->cell_overvoltage_protection_recovery_number_, temp_param_value); ///(float) jk_get_32bit(22) * 0.001f);

  // 26 [20]   4   0x0A 0x00 0x00 0x00    Balance trigger voltage
  temp_param_value = uint32_to_float(&data[26]) / 1000.0f; 
  //ESP_LOGV(TAG, "  Balance trigger voltage: %f V", temp_param_value); ///(float) jk_get_32bit(26) * 0.001f);
  this->publish_state_(this->cell_balancing_trigger_voltage_number_, temp_param_value); ///(float) jk_get_32bit(26) * 0.001f);

  // 30 [24]   4   0x00 0x00 0x00 0x00    ** [JK-PB2A16S-20P v14] SOC-100% VOLTAGE
  temp_param_value = uint32_to_float(&data[30]) / 1000.0f; 
  //ESP_LOGV(TAG, "  SOC-100 VOLTAGE: %f V", temp_param_value); ///(float) jk_get_32bit(30) * 0.001f);
  this->publish_state_(this->cell_soc100_voltage_number_, temp_param_value); ///(float) jk_get_32bit(30) * 0.001f);
  
  // 34 [28]   4   0x00 0x00 0x00 0x00    ** [JK-PB2A16S-20P v14] SOC-0% VOLTAGE
  temp_param_value = uint32_to_float(&data[34]) / 1000.0f; 
  //ESP_LOGV(TAG, "  SOC-0 VOLTAGE: %f V", temp_param_value); ///(float) jk_get_32bit(34) * 0.001f);
  this->publish_state_(this->cell_soc0_voltage_number_, temp_param_value); ///(float) jk_get_32bit(34) * 0.001f);
  
  // 38 [32]   4   0x00 0x00 0x00 0x00    ** [JK-PB2A16S-20P v14] VOLTAGE CELL REQUEST CHARGE VOLTAGE [RCV]
  temp_param_value = uint32_to_float(&data[38]) / 1000.0f; 
  //ESP_LOGV(TAG, "  CELL REQUEST CHARGE VOLTAGE [RCV]: %f V", temp_param_value); ///(float) jk_get_32bit(38) * 0.001f);
  this->publish_state_(this->cell_request_charge_voltage_number_, temp_param_value); ///(float) jk_get_32bit(38) * 0.001f);
  
  // 42 [36]   4   0x00 0x00 0x00 0x00    ** [JK-PB2A16S-20P v14] VOLTAGE CELL REQUEST FLOAT VOLTAGE
  temp_param_value = uint32_to_float(&data[42]) / 1000.0f; 
  //ESP_LOGV(TAG, "  CELL REQUEST FLOAT VOLTAGE [RFV]: %f V", temp_param_value); ///(float) jk_get_32bit(42) * 0.001f);
  this->publish_state_(this->cell_request_float_voltage_number_, temp_param_value); ///(float) jk_get_32bit(42) * 0.001f);
  
  // 46 [40]   4   0xF0 0x0A 0x00 0x00    Power off voltage
  temp_param_value = uint32_to_float(&data[46]) / 1000.0f;   
  //ESP_LOGV(TAG, "  Sys Power off voltage: %f V", temp_param_value); ///(float) jk_get_32bit(46) * 0.001f);
  this->publish_state_(this->cell_power_off_voltage_number_, temp_param_value); ///(float) jk_get_32bit(46) * 0.001f);

  // 50 [44]   4   0xA8 0x61 0x00 0x00    Max. charge current                 CurBatCOC
  temp_param_value = uint32_to_float(&data[50]) / 1000.0f;     
  //ESP_LOGV(TAG, "  Max. charging current: %f A", temp_param_value); ///(float) jk_get_32bit(50) * 0.001f);
  this->publish_state_(this->max_charging_current_number_, temp_param_value); ///(float) jk_get_32bit(50) * 0.001f);

  // 54 [48]   4   0x1E 0x00 0x00 0x00    Charge OCP delay                    TIMBatCOCPDly   Charging Overcurrent
  // 0x0030 48  UINT32 4 RW充电过流保护延迟TIMBatCOCPDly    S
  // 02.10.10.     30.00.      02.04.            00.00.00.03.        72.3E      <=====
  // Protection Delay (s)
  temp_param_value = uint32_to_float(&data[54]);  
  //ESP_LOGV(TAG, "  Charge OCP delay: %f s", temp_param_value); ///(float) jk_get_32bit(54));
  this->publish_state_(this->charging_overcurrent_protection_delay_number_, temp_param_value); ///(float) jk_get_32bit(54));
  
  // 58 [52]   4   0x3C 0x00 0x00 0x00    Charge OCP recovery time            TIMBatCOCPRDly  Charging Overcurrent
  // Protection Release Delay (s)
  temp_param_value = uint32_to_float(&data[58]);    
  //ESP_LOGV(TAG, "  Charge OCP recovery delay: %f s", temp_param_value); ///(float) jk_get_32bit(58));
  this->publish_state_(this->charging_overcurrent_protection_recovery_delay_number_,  temp_param_value); ///(float) jk_get_32bit(58));
  
  // 62 [56]   4   0xF0 0x49 0x02 0x00    Max. discharge current CurBatDcOC
  // 0x0038 56 UINT32 4 RW持续放电电流CurBatDcOC    mA
  // 02.10.10.    38.00.      02.04.             00.00.04.4C.         30.AC.          (044C=1100)


  temp_param_value = uint32_to_float(&data[62]) / 1000.0f;   
  //ESP_LOGV(TAG, "  Max. discharging current: %f A", temp_param_value); ///(float) jk_get_32bit(62) * 0.001f);
  this->publish_state_(this->max_discharging_current_number_, temp_param_value); ///(float) jk_get_32bit(62) * 0.001f);

  // 66 [60]   4   0x2C 0x01 0x00 0x00    Discharge OCP delay                 TIMBatDcOCPDly   Discharge Overcurrent Protection Delay
  temp_param_value = uint32_to_float(&data[66]);  
  //ESP_LOGV(TAG, "  Discharge OCP delay: %f s", temp_param_value); ///(float) jk_get_32bit(66));
  this->publish_state_(this->discharging_overcurrent_protection_delay_number_, temp_param_value); ///(float) jk_get_32bit(66) * 0.001f);
  
  // 70 [64]   4   0x3C 0x00 0x00 0x00    Discharge OCP recovery time         TIMBatDcOCPRDly  Discharge Overcurrent
  // Protection Release Delay
  temp_param_value = uint32_to_float(&data[70]);    
  //ESP_LOGV(TAG, "  Discharge OCP recovery time: %f s", temp_param_value); ///(float) jk_get_32bit(70));
  this->publish_state_(this->discharging_overcurrent_protection_recovery_delay_number_, temp_param_value); ///(float) jk_get_32bit(70) * 0.001f);
  
  // 74 [68]   4   0x3C 0x00 0x00 0x00    SCPR delay                          TIMBatSCPRDly    Short Circuit Protection Recovery Delay
  temp_param_value = uint32_to_float(&data[74]);    
  //ESP_LOGV(TAG, "  SCP recovery time: %f s", temp_param_value); ///(float) jk_get_32bit(74));
  this->publish_state_(this->short_circuit_protection_recovery_delay_number_, temp_param_value); ///(float) jk_get_32bit(74) * 0.001f);

  // 78 [72]   4   0xD0 0x07 0x00 0x00    Max balance current
  temp_param_value = uint32_to_float(&data[78]) / 1000.0f;   
  //ESP_LOGV(TAG, "  Max. balance current: %f A", temp_param_value); ///(float) jk_get_32bit(78) * 0.001f);
  this->publish_state_(this->max_balancing_current_number_, temp_param_value); ///(float) jk_get_32bit(78) * 0.001f);

  // 82 [76]   4   0xBC 0x02 0x00 0x00    Charge OTP                          TMPBatCOT        Charging Over Temperature Protection
  temp_param_value=int32_to_float(&data[82]) / 10.0f;
  //ESP_LOGV(TAG, "  Charging OTP: %f °C", temp_param_value);
  this->publish_state_(this->charging_overtemperature_protection_number_, temp_param_value);
  
  // 86 [80]   4   0x58 0x02 0x00 0x00    Charge OTP Recovery                 TMPBatCOTPR      Charging Over Temperature Protection Recovery
  temp_param_value=int32_to_float(&data[86]) / 10.0f;
  //ESP_LOGV(TAG, "  Charge OTP recovery: %f °C", temp_param_value);
  this->publish_state_(this->charging_overtemperature_protection_recovery_number_, temp_param_value);

  // 90 [84]    4   0xBC 0x02 0x00 0x00    Discharge OTP                       TMPBatDcOT
  temp_param_value=int32_to_float(&data[90]) / 10.0f;
  //ESP_LOGV(TAG, "  Discharge OTP: %f °C", temp_param_value);
  this->publish_state_(this->discharging_overtemperature_protection_number_, temp_param_value);

  // 94 [88]    4   0x58 0x02 0x00 0x00    Discharge OTP Recovery              TMPBatDcOTPR
  temp_param_value=int32_to_float(&data[94]) / 10.0f;
  //ESP_LOGV(TAG, "  Discharge OTP recovery: %f °C", temp_param_value);
  this->publish_state_(this->discharging_overtemperature_protection_recovery_number_, temp_param_value);

  // 98 [92]   4   0x38 0xFF 0xFF 0xFF    Charge UTP                          TMPBatCUT        Charging Low Temperature Protection
  temp_param_value=int32_to_float(&data[98]) / 10.0f;
  //ESP_LOGI(TAG, "  Charge UTP: %f °C", temp_param_value);
  this->publish_state_(this->charging_lowtemperature_protection_number_, temp_param_value);

  // 102 [96]   4   0x9C 0xFF 0xFF 0xFF    Charge UTP Recovery                 TMPBatCUTPR      Charging Low Temperature Protection Recovery
  temp_param_value=int32_to_float(&data[102]) / 10.0f;
  //ESP_LOGI(TAG, "  Charge UTP recovery: %f °C", temp_param_value);
  this->publish_state_(this->charging_lowtemperature_protection_recovery_number_,temp_param_value);

  // 106 [100]  4   0x84 0x03 0x00 0x00    MOS OTP                             TMPMosOT         MOS Overtemperature Protection
  temp_param_value=int32_to_float(&data[106]) / 10.0f;
  //ESP_LOGI(TAG, "  MOS OTP: %f °C", temp_param_value);
  this->publish_state_(this->mos_overtemperature_protection_number_, temp_param_value);
  // powertube_temperature_protection_sensor_ is a read-only mirror of the same
  // value (kept as a plain sensor, e.g. for HA history graphing) - see issue #51.
  this->publish_state_(this->powertube_temperature_protection_sensor_, temp_param_value);

  // 110 [104]   4   0xBC 0x02 0x00 0x00    MOS OTP Recovery
  temp_param_value=int32_to_float(&data[110]) / 10.0f;
  //ESP_LOGI(TAG, "  MOS OTP recovery: %f °C", temp_param_value);
  this->publish_state_(this->mos_overtemperature_protection_recovery_number_, temp_param_value);
  this->publish_state_(this->powertube_temperature_protection_recovery_sensor_, temp_param_value);

  // 114 [108]  4   0x0D 0x00 0x00 0x00    cell count settings
  temp_param_value=uint32_to_float(&data[114]);  
  //ESP_LOGI(TAG, "  cell count settings: %f", temp_param_value); ///(float) jk_get_32bit(114));
  this->publish_state_(this->cell_count_settings_number_, temp_param_value); ///(float) data[114]);

  // 118 [112]  4   0x01 0x00 0x00 0x00    Charge switch BatChargeEN
  //  ESP_LOGI(TAG, "  Charge switch: %s", ((bool) data[118]) ? "on" : "off");
  ESP_LOGV(TAG, " [0x%02X]* charging_switch_                                     is byte %02X address %p",this->address_,(data[118]),(void *) this->charging_switch_);
  this->publish_state_(this->charging_switch_, (bool) data[118]);

  // 122 [116]  4   0x01 0x00 0x00 0x00    Discharge switch
  // ESP_LOGI(TAG, "  Discharge switch: %s", ((bool) data[122]) ? "on" : "off");
  ESP_LOGV(TAG, " [0x%02X]* discharging_switch_                                     is byte %02X address %p",this->address_,(data[122]),(void *) this->discharging_switch_);
  this->publish_state_(this->discharging_switch_, (bool) data[122]);

  // 126 [120 = 0x78]  4   0x01 0x00 0x00 0x00    Balancer switch
  ESP_LOGV(TAG, "  Balancer switch: %s", ((bool) data[126]) ? "on" : "off");
  // 02.10.10.78.00.02.04.00.00.00.00.37.A9
  // 02.10.10.78.00.02.04.00.00.00.01.F6.69.
  ESP_LOGV(TAG, " [0x%02X]* balancer_switch_                                     is byte %02X address %p",this->address_,(data[126]),(void *) this->balancer_switch_);
  this->publish_state_(this->balancer_switch_, (bool) (data[126]));

  // 130 [124]  4   0x88 0x13 0x00 0x00    Nominal battery capacity CapBatCell  [Nominal_Capacity] (CellInfo)
  // ESP_LOGI(TAG, "  Nominal battery capacity: %f Ah", (float) jk_get_32bit(130) * 0.001f);
  // this->publish_state_(this->battery_capacity_total_setting_sensor_, (float) jk_get_32bit(130) * 0.001f);

  // 134 [128] 4   0xDC 0x05 0x00 0x00    SCP DELAY (us)
  // ESP_LOGI(TAG, "  SCP DELAY: %f us", (float) jk_get_32bit(134) * 0.001f);
  temp_param_value=uint32_to_float(&data[134]);  // us, not scaled   
  this->publish_state_(this->short_circuit_protection_delay_number_, temp_param_value); ///(float) jk_get_32bit(134) * 0.001f);

  // 138 [132]  4   0xE4 0x0C 0x00 0x00    Start balance voltage
  // ESP_LOGI(TAG, "  Start balance voltage: %f V", (float) jk_get_32bit(138) * 0.001f);
  temp_param_value=uint32_to_float(&data[138]) / 1000.0f;     
  this->publish_state_(this->cell_balancing_starting_voltage_number_, temp_param_value); ///(float) jk_get_32bit(138) * 0.001f);

  // 142   4   0x00 0x00 0x00 0x00
  // ESP_LOGI(TAG, "         142: %02X%02X%02X%02X",data[142],data[143],data[144],data[145]);
  // 146   4   0x00 0x00 0x00 0x00
  // ESP_LOGI(TAG, "         146: %02X%02X%02X%02X",data[146],data[147],data[148],data[149]);
  // 150   4   0x00 0x00 0x00 0x00
  // ESP_LOGI(TAG, "         150: %02X%02X%02X%02X",data[150],data[151],data[152],data[153]);
  // 154   4   0x00 0x00 0x00 0x00
  // ESP_LOGI(TAG, "         154: %02X%02X%02X%02X",data[154],data[155],data[156],data[157]);
  // 158   4   0x00 0x00 0x00 0x00    Con. wire resistance 1
  // 162   4   0x00 0x00 0x00 0x00    Con. wire resistance 2
  // 166   4   0x00 0x00 0x00 0x00    Con. wire resistance 3
  // 170   4   0x00 0x00 0x00 0x00    Con. wire resistance 4
  // 174   4   0x00 0x00 0x00 0x00    Con. wire resistance 5
  // 178   4   0x00 0x00 0x00 0x00    Con. wire resistance 6
  // 182   4   0x00 0x00 0x00 0x00    Con. wire resistance 7
  // 186   4   0x00 0x00 0x00 0x00    Con. wire resistance 8
  // 190   4   0x00 0x00 0x00 0x00    Con. wire resistance 9
  // 194   4   0x00 0x00 0x00 0x00    Con. wire resistance 10
  // 198   4   0x00 0x00 0x00 0x00    Con. wire resistance 11
  // 202   4   0x00 0x00 0x00 0x00    Con. wire resistance 12
  // 206   4   0x00 0x00 0x00 0x00    Con. wire resistance 13
  // 210   4   0x00 0x00 0x00 0x00    Con. wire resistance 14
  // 214   4   0x00 0x00 0x00 0x00    Con. wire resistance 15
  // 218   4   0x00 0x00 0x00 0x00    Con. wire resistance 16
  // 222   4   0x00 0x00 0x00 0x00    Con. wire resistance 17
  // 226   4   0x00 0x00 0x00 0x00    Con. wire resistance 18
  // 230   4   0x00 0x00 0x00 0x00    Con. wire resistance 19
  // 234   4   0x00 0x00 0x00 0x00    Con. wire resistance 20
  // 238   4   0x00 0x00 0x00 0x00    Con. wire resistance 21
  // 242   4   0x00 0x00 0x00 0x00    Con. wire resistance 22
  // 246   4   0x00 0x00 0x00 0x00    Con. wire resistance 23
  // 250   4   0x00 0x00 0x00 0x00    Con. wire resistance 24
  // for (uint8_t i = 0; i < 24; i++) {
  //  ESP_LOGV(TAG, "  Con. wire resistance %d: %f Ohm", i + 1, (float) jk_get_32bit(i * 4 + 158) * 0.001f);
  //}

  // 254   4   0x00 0x00 0x00 0x00
  // ESP_LOGI(TAG, "         254: %02X%02X%02X%02X",data[254],data[255],data[256],data[257]);
  // 258   4   0x00 0x00 0x00 0x00
  // ESP_LOGI(TAG, "         258: %02X%02X%02X%02X",data[258],data[259],data[260],data[261]);
  // 262   4   0x00 0x00 0x00 0x00
  // ESP_LOGI(TAG, "         262: %02X%02X%02X%02X",data[262],data[263],data[264],data[265]);
  // 266   4   0x00 0x00 0x00 0x00
  // ESP_LOGI(TAG, "         266: %02X%02X%02X%02X",data[266],data[267],data[268],data[269]);
  // 270 [264]   4   0x00 0x00 0x00 0x00 (USED BY SNIFFER)
  // ESP_LOGI(TAG, "  Device address: 0x%02X", data[270]);
  // ESP_LOGI(TAG, "         270: %02X%02X%02X%02X",data[270],data[271],data[272],data[273]);
  
  // 274 [268]  4   0x00 0x00 0x00 0x00    TIMProdischarge: Discharge pre-charging time
  // ESP_LOGI(TAG, "         274: %02X%02X%02X%02X",data[274],data[275],data[276],data[277]);
  temp_param_value=uint32_to_float(&data[274]);   
  ESP_LOGV(TAG, "  Precharging time from discharged: %f s", temp_param_value); ///(float) ((int32_t) jk_get_32bit(274)));
  this->publish_state_(this->precharging_time_from_discharge_number_, temp_param_value); ///(float) ((int32_t) jk_get_32bit(274)));  

  // 278   4   0x00 0x00 0x00 0x00  //60 e3 16 00          10023c3218feffffffbfe90102000000000001
  ///ESP_LOGI(TAG, "      unkown 278: %02X%02X%02X%02X",data[278],data[279],data[280],data[281]);

  // 282 [276]   1   0x00                   New controls bitmask
  // ** [JK-PB2A16S-20P v14]
  //    bit0: HEATING_SWITCH_ENABLED                 1
  //    bit1: DISABLE_TEMP_SENSOR_SWITCH_ENABLED     2
  //    bit2: GPS Heartbeat                          4
  //    bit3: port switch (1:RS485|0:CAN)            8
  //    bit4: DISPLAY_ALWAYS_ON_SWITCH_ENABLED       16
  //    bit5: Special Charger                        32
  //    bit6: SMART_SLEEP_ON_SWITCH_ENABLED          64
  //    bit7: disable_pcl_module_switch_ENABLED      128
  //ESP_LOGI(TAG, "  Before binary 0 -------------------------------------------------------------------------------------------"); 
  bool value_tmp;

  this->switches_register_raw_ = (uint16_t) data[282] | ((uint16_t) data[283] << 8);
  this->watch_settings_();

  value_tmp=this->check_bit_of_byte_(data[282], 0); 
  ESP_LOGV(TAG, "[0x%02X]* heating_switch_                      is bit 0 of 0x%02X is %02X address %p",this->address_,data[282],value_tmp,(void *) this->heating_switch_);    
  this->publish_state_(this->heating_switch_, value_tmp);
  // ESP_LOGI(TAG, "  heating switch: %s", ( this->check_bit_(data[282], 1)) ? "on" : "off");
  value_tmp=this->check_bit_of_byte_(data[282], 1); 
  ESP_LOGV(TAG, "[0x%02X]* disable_temperature_sensors_switch_  is bit 1 of 0x%02X is %02X address %p",this->address_,data[282],value_tmp,(void *) this->disable_temperature_sensors_switch_); 
  this->publish_state_(this->disable_temperature_sensors_switch_, value_tmp);
  value_tmp=this->check_bit_of_byte_(data[282], 2); 
  ESP_LOGV(TAG, "[0x%02X]* gps_heartbeat_switch_                is bit 2 of 0x%02X is %02X address %p",this->address_,data[282],value_tmp,(void *) this->gps_heartbeat_switch_);    
  this->publish_state_(this->gps_heartbeat_switch_, value_tmp); 
  value_tmp=this->check_bit_of_byte_(data[282], 3); 
  ESP_LOGV(TAG, "[0x%02X]* port_selection_switch_               is bit 3 of 0x%02X is %02X address %p",this->address_,data[282],value_tmp,(void *) this->port_selection_switch_); 
  this->publish_state_(this->port_selection_switch_, value_tmp);
  // ESP_LOGI(TAG, "  Port switch: %s", this->check_bit_(data[282], 8) ? "RS485" : "CAN");
  value_tmp=this->check_bit_of_byte_(data[282], 4); 
  ESP_LOGV(TAG, "[0x%02X]* display_always_on_switch_            is bit 4 of 0x%02X is %02X address %p",this->address_,data[282],value_tmp,(void *) this->display_always_on_switch_); 
  this->publish_state_(this->display_always_on_switch_, value_tmp);
  value_tmp=this->check_bit_of_byte_(data[282], 5); 
  ESP_LOGV(TAG, "[0x%02X]* special_charger_switch_              is bit 5 of 0x%02X is %02X address %p",this->address_,data[282],value_tmp,(void *) this->special_charger_switch_); 
  this->publish_state_(this->special_charger_switch_, value_tmp);
  value_tmp=this->check_bit_of_byte_(data[282], 6); 
  ESP_LOGV(TAG, "[0x%02X]* smart_sleep_on_switch_               is bit 6 of 0x%02X is %02X address %p",this->address_,data[282],value_tmp,(void *) this->smart_sleep_on_switch_); 
  this->publish_state_(this->smart_sleep_on_switch_, value_tmp);
  value_tmp=this->check_bit_of_byte_(data[282], 7); 
  ESP_LOGV(TAG, "[0x%02X]* disable_pcl_module_switch_           is bit 7 of 0x%02X is %02X address %p",this->address_,data[282],value_tmp,(void *) this->disable_pcl_module_switch_);   
  this->publish_state_(this->disable_pcl_module_switch_, value_tmp);
  

//  // Loggear memoria libre
//  ESP_LOGD(TAG, "Free Heap: %u bytes", heap_caps_get_free_size(MALLOC_CAP_8BIT));
//  // Loggear tiempo de actividad
//  ESP_LOGD(TAG, "Uptime: %u seconds", millis() / 1000);

//  ESP_LOGI(TAG, "  After binary 7 -------------------------------------------------------------------------------------"); 

  // 283 [28?]   1   0x00                   New controls bitmask
  // ** [JK-PB2A16S-20P v14]
  //    bit0: TIMED_STORED_DATA_SWITCH_ENABLED       1
  //    bit1: CHARGING_FLOAT_MODE_SWITCH_ENABLED     2
  //    bit2: ?                                      4
  //    bit3: ?                                      8
  //    bit4: ?                                      16
  //    bit5: ?                                      32
  //    bit6: ?                                      64
  //    bit7: ?                                      128
  value_tmp=this->check_bit_of_byte_(data[283], 0); 
  ESP_LOGV(TAG, "[0x%02X]* timed_stored_data_switch_            is bit 8 of 0x%02X is %02X address %p",this->address_,data[283],value_tmp,(void *) this->timed_stored_data_switch_);     
  this->publish_state_(this->timed_stored_data_switch_, value_tmp);
  // ESP_LOGI(TAG, "  timed_stored_data_switch: %s", ( this->check_bit_(data[283], 1)) ? "on" : "off");
  value_tmp=this->check_bit_of_byte_(data[283], 1); 
  ESP_LOGV(TAG, "[0x%02X]* charging_float_mode_switch_          is bit 9 of 0x%02X is %02X address %p",this->address_,data[283],value_tmp,(void *) this->charging_float_mode_switch_);     
  this->publish_state_(this->charging_float_mode_switch_, value_tmp);
  // ESP_LOGI(TAG, "  charging_float_mode_switch: %s", ( this->check_bit_(data[283], 2)) ? "on" : "off");
  // ESP_LOGI(TAG, "  switch bit2: %s", ( this->check_bit_(data[283], 2)) ? "on" : "off");
  // ESP_LOGI(TAG, "  switch bit3: %s", ( this->check_bit_(data[283], 3)) ? "on" : "off");
  // ESP_LOGI(TAG, "  switch bit4: %s", ( this->check_bit_(data[283], 4)) ? "on" : "off");
  // ESP_LOGI(TAG, "  switch bit5: %s", ( this->check_bit_(data[283], 5)) ? "on" : "off");
  // ESP_LOGI(TAG, "  switch bit6: %s", ( this->check_bit_(data[283], 6)) ? "on" : "off");
  // ESP_LOGI(TAG, "  switch bit7: %s", ( this->check_bit_(data[283], 7)) ? "on" : "off");

  // 284   2   0X00 0X00
  // 286   4   0x00 0x00 0x00 0x00
  // ESP_LOGI(TAG, "  TIMSmartSleep: %d H", (uint8_t) (data[286]));
  this->publish_state_(this->smart_sleep_time_sensor_, (uint8_t) (data[286]));
//  ESP_LOGI(TAG, "  Data field enable control 0: %d", (uint8_t) (data[287]));
  

  // 290   4   0x00 0x00 0x00 0x00
  // 294   4   0x00 0x00 0x00 0x00
  // 298   1   0x00
  // 299   1   0x40                   CHECKSUM
  this->settings_ok_ = true;
  this->last_settings_ms_ = millis();
  this->cellinfo_ok_ = false;
  this->voltage_ok_ = false;
  this->soc_ok_ = false;
  this->trigger_bms2sniffer_event("WORKING ! #####",01);  
}

void JkRS485Bms::setup() {
  // Force explicit offline state at boot until valid frames arrive.
  this->offline_published_ = true;
  this->publish_state_(this->status_online_binary_sensor_, false);
  this->publish_state_(this->errors_text_sensor_, "Offline");
  this->publish_state_(this->errors_bitmask_hex_text_sensor_, "Offline");
  if (this->measures_connections_()) {
    this->cell_extra_resistance_pref_ =
        global_preferences->make_preference<CellExtraResistance::Saved>(0x4A4B5200UL + this->address_, true);
    CellExtraResistance::Saved saved{};
    if (this->cell_extra_resistance_pref_.load(&saved) && this->cell_extra_resistance_.restore(saved)) {
      this->cell_extra_resistance_saved_weight_ = saved.weight;
      ESP_LOGI(TAG, "BMS address %02X: measurement of the connections restored", this->address_);
    }
  }
  if (this->settings_changed_text_sensor_ != nullptr) {
    this->settings_pref_ = global_preferences->make_preference<SavedSettings>(0x4A4B5300UL + this->address_, true);
    if (!this->settings_pref_.load(&this->settings_saved_)) {
      // A copy without the times, of a previous version, is still good
      struct {
        uint32_t version;
        int32_t value[SETTING_TIMES];
      } previous{};
      auto pref = global_preferences->make_preference<decltype(previous)>(0x4A4B5300UL + this->address_, true);
      this->settings_saved_ = {};
      if (pref.load(&previous) && previous.version == SETTINGS_VERSION) {
        this->settings_saved_.version = SETTINGS_VERSION;
        std::copy(std::begin(previous.value), std::end(previous.value), this->settings_saved_.value);
      }
      this->settings_saved_.value[SETTING_TIMES] = SETTING_UNKNOWN;
    }
  }
}

void JkRS485Bms::update() { this->track_status_online_(); }

void JkRS485Bms::decode_device_info_(const std::vector<uint8_t> &data) {

  // Highest field read below is data[267] (1 byte) - reject short/malformed frames
  // before indexing into them. This also protects the jk_hex_dump() calls just
  // below, where `data.size() - 160` would underflow (data.size() is unsigned) on a
  // frame shorter than 160 bytes and pass a huge length into the formatter.
  const size_t min_len = 268;
  if (data.size() < min_len) {
    ESP_LOGW(TAG, "Device info frame too short (%d bytes, need >= %d) - ignoring", data.size(), min_len);
    return;
  }

  ESP_LOGI(TAG, "Device info frame (%d bytes) received", data.size());
  ESP_LOGVV(TAG, "  %s", jk_hex_dump(&data.front(), 160).c_str());
  ESP_LOGVV(TAG, "  %s", jk_hex_dump(&data.front() + 160, data.size() - 160).c_str());

  // JK04 (JK-B2A16S v3) response example:
  //
  // 0x55 0xAA 0xEB 0x90 0x03 0xE7 0x4A 0x4B 0x2D 0x42 0x32 0x41 0x31 0x36 0x53 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x33
  // 0x2E 0x30 0x00 0x00 0x00 0x00 0x00 0x33 0x2E 0x33 0x2E 0x30 0x00 0x00 0x00 0x10 0x8E 0x32 0x02 0x13 0x00 0x00 0x00
  // 0x42 0x4D 0x53 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x31 0x32 0x33 0x34 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0xA9
  //
  // Device info frame (300 bytes):
  //   Vendor ID: JK-B2A16S
  //   Hardware version: 3.0
  //   Software version: 3.3.0
  //   Uptime: 36867600 s
  //   Power on count: 19
  //   Device name: BMS
  //   Device passcode: 1234
  //   Manufacturing date:
  //   Serial number:
  //   Passcode:
  //   User data:
  //   Setup passcode:

  // JK02_24S response example:
  //
  // 0x55 0xAA 0xEB 0x90 0x03 0x9F 0x4A 0x4B 0x2D 0x42 0x32 0x41 0x32 0x34 0x53 0x31 0x35 0x50 0x00 0x00 0x00 0x00 0x31
  // 0x30 0x2E 0x58 0x57 0x00 0x00 0x00 0x31 0x30 0x2E 0x30 0x37 0x00 0x00 0x00 0x40 0xAF 0x01 0x00 0x06 0x00 0x00 0x00
  // 0x4A 0x4B 0x2D 0x42 0x32 0x41 0x32 0x34 0x53 0x31 0x35 0x50 0x00 0x00 0x00 0x00 0x31 0x32 0x33 0x34 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x32 0x32 0x30 0x34 0x30 0x37 0x00 0x00 0x32 0x30 0x32 0x31 0x36 0x30
  // 0x32 0x30 0x39 0x36 0x00 0x30 0x30 0x30 0x30 0x00 0x49 0x6E 0x70 0x75 0x74 0x20 0x55 0x73 0x65 0x72 0x64 0x61 0x74
  // 0x61 0x00 0x00 0x31 0x32 0x33 0x34 0x35 0x36 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x65

  //ESP_LOGV(TAG, "  Vendor ID: %s", std::string(data.begin() + 6, data.begin() + 6 + 16).c_str());
  //ESP_LOGV(TAG, "  Hardware version: %s", std::string(data.begin() + 22, data.begin() + 22 + 8).c_str());
  //ESP_LOGV(TAG, "  Software version: %s", std::string(data.begin() + 30, data.begin() + 30 + 8).c_str());
  //ESP_LOGV(TAG, "  Uptime: %f s", uint32_to_float(&data[38]));
  //ESP_LOGV(TAG, "  Power on count: %f", uint32_to_float(&data[42]));
  //ESP_LOGV(TAG, "  Device name: %s", std::string(data.begin() + 46, data.begin() + 46 + 16).c_str());
  //ESP_LOGV(TAG, "  Device passcode: %s", std::string(data.begin() + 62, data.begin() + 62 + 16).c_str());
  //ESP_LOGV(TAG, "  Manufacturing date: %s", std::string(data.begin() + 78, data.begin() + 78 + 8).c_str());
  //ESP_LOGV(TAG, "  Serial number: %s", std::string(data.begin() + 86, data.begin() + 86 + 11).c_str());
  //ESP_LOGV(TAG, "  Passcode: %s", std::string(data.begin() + 97, data.begin() + 97 + 5).c_str());
  //ESP_LOGV(TAG, "  User data: %s", std::string(data.begin() + 102, data.begin() + 102 + 16).c_str());
  //ESP_LOGV(TAG, "  Setup passcode: %s", std::string(data.begin() + 118, data.begin() + 118 + 16).c_str());

  //ESP_LOGV(TAG, "  UART1 Protocol Number:     0x%02X", ((uint8_t) data[178]));
  //ESP_LOGV(TAG, "  CAN   Protocol Number:     0x%02X", ((uint8_t) data[179]));  
  //ESP_LOGV(TAG, "  UART2 Protocol Number:     0x%02X", ((uint8_t) data[212]));
  //ESP_LOGV(TAG, "  UART2 Protocol Enabled[0]: 0x%02X", ((uint8_t) data[213]));

  //ESP_LOGV(TAG, "  RCV Time: %f h", (float) ((uint8_t) data[266]) * 0.1f);
  //ESP_LOGV(TAG, "  RFV Time: %f h", (float) ((uint8_t) data[267]) * 0.1f);
  //ESP_LOGV(TAG, "  CAN Protocol Library Version: %f", (float) ((uint8_t) data[268]));
  //ESP_LOGV(TAG, "  RVD: %f", (float) ((uint8_t) data[269]));
  //ESP_LOGV(TAG, "  ---------------------------------------");


  this->publish_state_(this->info_vendorid_text_sensor_, std::string(data.begin() + 6, data.begin() + 6 + 16).c_str());
  this->publish_state_(this->info_hardware_version_text_sensor_, std::string(data.begin() + 22, data.begin() + 22 + 8).c_str());
  this->publish_state_(this->info_software_version_text_sensor_, std::string(data.begin() + 30, data.begin() + 30 + 8).c_str());
  this->publish_state_(this->info_device_name_text_sensor_, std::string(data.begin() + 46, data.begin() + 46 + 16).c_str());
  this->publish_state_(this->info_device_password_text_sensor_, std::string(data.begin() + 62, data.begin() + 62 + 16).c_str());
  this->publish_state_(this->info_device_serial_number_text_sensor_, std::string(data.begin() + 86, data.begin() + 86 + 11).c_str());
  this->publish_state_(this->info_device_setup_passcode_text_sensor_, std::string(data.begin() + 118, data.begin() + 118 + 16).c_str());

  this->publish_state_(this->uart1_protocol_number_sensor_, (uint8_t) data[178]);
  this->publish_state_(this->uart2_protocol_number_sensor_, (uint8_t) data[212]);

  // Both times share a register, so changing one writes the other back as read here. A damaged
  // frame can pass the 8-bit sum: a new value must be read twice in a row, unless it is the one
  // just written.
  const uint16_t times = (uint16_t) ((uint16_t) data[266] << 8 | data[267]);
  const bool confirmed = (this->device_info_ok_ && times == this->times_register_raw_) ||
                         (this->times_expected_ && times == this->times_register_expected_);
  if (!confirmed) {
    ESP_LOGD(TAG, "New charge/float times 0x%04X from address %02X, reading them again", times, this->address_);
    this->times_register_expected_ = times;
    this->times_expected_ = true;
    if (this->parent_ != nullptr)
      this->parent_->request_device_info(this->address_);
    return;
  }

  this->publish_state_(this->cell_request_charge_voltage_time_number_, (float) data[266] / 10.0f);
  this->publish_state_(this->cell_request_float_voltage_time_number_, (float) data[267] / 10.0f);

  this->times_register_raw_ = times;
  this->device_info_ok_ = true;
  this->trigger_bms2sniffer_event("WORKING ! #####",03);  
}

void JkRS485Bms::track_status_online_() {
  if (this->last_response_ms_ == 0) {
    return;
  }

  const uint32_t now = millis();
  // Without the offline_timeout option it follows update_interval, but never below
  // OFFLINE_TIMEOUT_MIN_MS: with many BMSs each one is only polled every few seconds.
  const uint32_t offline_timeout =
      this->offline_timeout_ > 0 ? this->offline_timeout_
                                 : std::max(MAX_NO_RESPONSE_COUNT * this->get_update_interval(), OFFLINE_TIMEOUT_MIN_MS);
  // An online BMS must keep sending valid cell info: settings frames alone, or cell info
  // that is always rejected, would leave old voltages and currents in use.
  const bool stale = this->online_ ? (now - this->last_cellinfo_ms_) > offline_timeout
                                   : (now - this->last_response_ms_) > offline_timeout && !this->offline_published_;
  if (stale) {
    ESP_LOGW(TAG, "===== [BMS 0x%02X] OFFLINE: no valid data for %u s =====", this->address_,
             (unsigned) (offline_timeout / 1000));
    this->online_ = false;
    this->publish_device_unavailable_();
    this->offline_published_ = true;
  }
}

void JkRS485Bms::reset_status_online_tracker_() {
  this->no_response_count_ = 0;
  this->offline_published_ = false;
  // Called on every complete frame: only report the actual change
  if (!this->online_) {
    this->online_ = true;
    ESP_LOGI(TAG, "===== [BMS 0x%02X] OFFLINE -> ONLINE | V=%f SOC=%f cells_real=%f cells_cfg=%f =====",
             this->address_,
             this->battery_voltage_sensor_ ? this->battery_voltage_sensor_->state : NAN,
             this->battery_capacity_state_of_charge_sensor_ ? this->battery_capacity_state_of_charge_sensor_->state : NAN,
             this->cell_count_real_sensor_ ? this->cell_count_real_sensor_->state : NAN,
             this->cell_count_settings_number_ ? this->cell_count_settings_number_->state : NAN);
  }
  this->publish_state_(this->status_online_binary_sensor_, true);
}

void JkRS485Bms::publish_device_unavailable_() {


    this->invalidate_state_(status_balancing_binary_sensor_);
    this->invalidate_state_(status_precharging_binary_sensor_);  
    this->invalidate_state_(status_charging_binary_sensor_);
    this->invalidate_state_(status_discharging_binary_sensor_);
    this->invalidate_state_(status_heating_binary_sensor_);

    this->invalidate_state_(alarm_wireres_binary_sensor_);
    this->invalidate_state_(alarm_mosotp_binary_sensor_);
    this->invalidate_state_(alarm_cellquantity_binary_sensor_);
    this->invalidate_state_(alarm_cursensorerr_binary_sensor_);
    this->invalidate_state_(alarm_cellovp_binary_sensor_);
    this->invalidate_state_(alarm_batovp_binary_sensor_);
    this->invalidate_state_(alarm_chocp_binary_sensor_);
    this->invalidate_state_(alarm_chscp_binary_sensor_);
    this->invalidate_state_(alarm_chotp_binary_sensor_);
    this->invalidate_state_(alarm_chutp_binary_sensor_);
    this->invalidate_state_(alarm_cpuauxcommuerr_binary_sensor_);
    this->invalidate_state_(alarm_celluvp_binary_sensor_);
    this->invalidate_state_(alarm_batuvp_binary_sensor_);
    this->invalidate_state_(alarm_dchocp_binary_sensor_);
    this->invalidate_state_(alarm_dchscp_binary_sensor_);
    this->invalidate_state_(alarm_dchotp_binary_sensor_);
    this->invalidate_state_(alarm_chargemos_binary_sensor_);
    this->invalidate_state_(alarm_dischargemos_binary_sensor_);
    this->invalidate_state_(alarm_gpsdisconneted_binary_sensor_);
    this->invalidate_state_(alarm_modifypwdintime_binary_sensor_);
    this->invalidate_state_(alarm_dischargeonfailed_binary_sensor_);
    this->invalidate_state_(alarm_batteryovertemp_binary_sensor_);
    this->invalidate_state_(alarm_temperaturesensoranomaly_binary_sensor_);
    this->invalidate_state_(alarm_plcmoduleanomaly_binary_sensor_);
    this->invalidate_state_(alarm_mostempsensorabsent_binary_sensor_);
    this->invalidate_state_(alarm_battempsensor1absent_binary_sensor_);
    this->invalidate_state_(alarm_battempsensor2absent_binary_sensor_);
    this->invalidate_state_(alarm_battempsensor3absent_binary_sensor_);
    this->invalidate_state_(alarm_battempsensor4absent_binary_sensor_);
    this->invalidate_state_(alarm_battempsensor5absent_binary_sensor_); 

  this->charge_overcurrent_.reset();
  this->discharge_overcurrent_.reset();
  this->overcurrent_left_ = NAN;
  this->overcurrent_published_ = this->overcurrent_warning_ = false;
  this->publish_state_(this->overcurrent_time_left_sensor_, NAN);
  this->invalidate_state_(this->overcurrent_warning_binary_sensor_);
  this->settings_changed_ = this->settings_different_ = "";
  this->publish_state_(this->settings_changed_text_sensor_, "Offline");
  this->publish_state_(this->settings_different_text_sensor_, "Offline");
  // Read twice again before comparing them
  this->settings_steady_ok_ = this->settings_read_once_ = false;
  this->settings_ok_ = false;
  this->device_info_ok_ = false;
  this->times_expected_ = false;
  this->cellinfo_ok_ = false;
  this->voltage_ok_ = false;
  this->soc_ok_ = false;
  this->last_settings_ms_ = 0;
  this->last_cellinfo_ms_ = 0;
  this->settings_cell_count_ = 0;

  // These used to keep their last value while the BMS was offline
  for (auto &temperature : this->temperatures_) {
    this->publish_state_(temperature.temperature_sensor_, NAN);
  }
  this->publish_state_(heating_current_sensor_, NAN);
  this->publish_state_(emergency_time_countdown_sensor_, NAN);
  this->publish_state_(battery_total_alarms_count_sensor_, NAN);
  this->publish_state_(battery_total_alarms_active_sensor_, NAN);
  this->publish_state_(cell_undervoltage_protection_release_time_sensor_, NAN);
  this->publish_state_(cell_overvoltage_protection_release_time_sensor_, NAN);
  this->publish_state_(charging_overcurrent_protection_release_time_sensor_, NAN);
  this->publish_state_(charging_short_circuit_protection_release_time_sensor_, NAN);
  this->publish_state_(discharging_overcurrent_protection_release_time_sensor_, NAN);
  this->publish_state_(discharging_short_circuit_protection_release_time_sensor_, NAN);
  this->publish_state_(smart_sleep_time_sensor_, NAN);
  this->publish_state_(cell_soc100_voltage_number_, NAN);
  this->publish_state_(cell_soc0_voltage_number_, NAN);

  this->publish_state_(cell_smart_sleep_voltage_number_, NAN);
  this->publish_state_(cell_undervoltage_protection_number_, NAN);
  this->publish_state_(cell_undervoltage_protection_recovery_number_, NAN);
  this->publish_state_(cell_overvoltage_protection_number_, NAN);
  this->publish_state_(cell_overvoltage_protection_recovery_number_, NAN);
  this->publish_state_(cell_balancing_trigger_voltage_number_, NAN);
  this->publish_state_(cell_request_charge_voltage_number_, NAN);
  this->publish_state_(cell_request_float_voltage_number_, NAN);
  this->publish_state_(cell_power_off_voltage_number_, NAN);
  this->publish_state_(cell_balancing_starting_voltage_number_, NAN);  
  this->publish_state_(max_charging_current_number_, NAN);
  this->publish_state_(charging_overcurrent_protection_delay_number_, NAN);
  this->publish_state_(charging_overcurrent_protection_recovery_delay_number_, NAN);
  this->publish_state_(max_discharging_current_number_, NAN);
  this->publish_state_(discharging_overcurrent_protection_delay_number_, NAN);
  this->publish_state_(discharging_overcurrent_protection_recovery_delay_number_, NAN);
  this->publish_state_(short_circuit_protection_delay_number_, NAN);
  this->publish_state_(short_circuit_protection_recovery_delay_number_, NAN);
  this->publish_state_(max_balancing_current_number_, NAN);
  this->publish_state_(charging_overtemperature_protection_number_, NAN);
  this->publish_state_(charging_overtemperature_protection_recovery_number_, NAN);
  this->publish_state_(discharging_overtemperature_protection_number_, NAN);
  this->publish_state_(discharging_overtemperature_protection_recovery_number_, NAN);
  this->publish_state_(charging_lowtemperature_protection_number_, NAN);
  this->publish_state_(charging_lowtemperature_protection_recovery_number_, NAN);
  this->publish_state_(mos_overtemperature_protection_number_, NAN);
  this->publish_state_(mos_overtemperature_protection_recovery_number_, NAN);
  this->publish_state_(cell_count_settings_number_, NAN);
  this->publish_state_(battery_capacity_total_settings_number_, NAN);
  this->publish_state_(precharging_time_from_discharge_number_, NAN);
  this->publish_state_(cell_request_charge_voltage_time_number_, NAN);
  this->publish_state_(cell_request_float_voltage_time_number_, NAN);
  
  this->publish_state_(status_online_binary_sensor_, false);
  this->publish_state_(errors_text_sensor_, "Offline");
  this->publish_state_(errors_bitmask_hex_text_sensor_, "Offline");
  this->publish_state_(cell_count_real_sensor_, NAN);
  this->publish_state_(cell_voltage_min_sensor_, NAN);
  this->publish_state_(cell_voltage_max_sensor_, NAN);
  this->publish_state_(cell_voltage_min_cell_number_sensor_, NAN);
  this->publish_state_(cell_voltage_max_cell_number_sensor_, NAN);
  this->publish_state_(cell_resistance_min_sensor_, NAN);
  this->publish_state_(cell_resistance_max_sensor_, NAN);
  this->publish_state_(cell_resistance_min_cell_number_sensor_, NAN);
  this->publish_state_(cell_resistance_max_cell_number_sensor_, NAN);
  this->cell_extra_resistance_.pause();
  this->cell_extra_resistance_published_ = millis() - 60000;  // published again as soon as it is back
  this->publish_cell_extra_resistance_(false);
  this->publish_state_(battery_capacity_state_of_charge_sensor_, NAN);
  this->publish_state_(battery_soh_valuation_sensor_, NAN);
  this->publish_state_(balancing_current_sensor_, NAN);
  this->publish_state_(balancing_direction_sensor_, NAN);
  this->publish_state_(cell_delta_voltage_sensor_, NAN);
  this->publish_state_(cell_average_voltage_sensor_, NAN);
  this->publish_state_(temperature_powertube_sensor_, NAN);
  this->publish_state_(temperature_sensor_1_sensor_, NAN);
  this->publish_state_(temperature_sensor_2_sensor_, NAN);
  this->publish_state_(battery_voltage_sensor_, NAN);
  this->publish_state_(battery_current_sensor_, NAN);
  this->publish_state_(battery_power_sensor_, NAN);
  this->publish_state_(battery_power_charging_sensor_, NAN);
  this->publish_state_(battery_power_discharging_sensor_, NAN);
  this->publish_state_(battery_capacity_remaining_sensor_, NAN);
  this->publish_state_(battery_capacity_remaining_derived_sensor_, NAN);
  this->publish_state_(temperature_sensors_sensor_, NAN);
  this->publish_state_(charging_cycles_sensor_, NAN);
  this->publish_state_(battery_capacity_total_charging_cycle_sensor_, NAN);
  this->publish_state_(battery_strings_sensor_, NAN);
  this->publish_state_(errors_bitmask_sensor_, NAN);
  this->publish_state_(operation_mode_bitmask_sensor_, NAN);
  this->publish_state_(cell_voltage_overvoltage_delay_sensor_, NAN);

  this->publish_state_(cell_voltage_undervoltage_delay_sensor_, NAN);
  this->publish_state_(cell_pressure_difference_protection_sensor_, NAN);
  this->publish_state_(discharging_overcurrent_protection_sensor_, NAN);
  this->publish_state_(discharging_overcurrent_delay_sensor_, NAN);
  this->publish_state_(charging_overcurrent_protection_sensor_, NAN);
  this->publish_state_(charging_overcurrent_delay_sensor_, NAN);
  this->publish_state_(balancing_opening_pressure_difference_sensor_, NAN);
  this->publish_state_(powertube_temperature_protection_sensor_, NAN);
  this->publish_state_(powertube_temperature_protection_recovery_sensor_, NAN);
  this->publish_state_(temperature_sensor_temperature_protection_sensor_, NAN);
  this->publish_state_(temperature_sensor_temperature_recovery_sensor_, NAN);
  this->publish_state_(temperature_sensor_temperature_difference_protection_sensor_, NAN);
  this->publish_state_(charging_high_temperature_protection_sensor_, NAN);
  this->publish_state_(discharging_high_temperature_protection_sensor_, NAN);
  this->publish_state_(charging_low_temperature_protection_sensor_, NAN);
  this->publish_state_(charging_low_temperature_recovery_sensor_, NAN);
  this->publish_state_(discharging_low_temperature_protection_sensor_, NAN);
  this->publish_state_(discharging_low_temperature_recovery_sensor_, NAN);
  this->publish_state_(battery_capacity_total_setting_sensor_, NAN);
  this->publish_state_(charging_sensor_, NAN);
  this->publish_state_(discharging_sensor_, NAN);
  this->publish_state_(current_calibration_sensor_, NAN);
  this->publish_state_(device_address_sensor_, NAN);
  this->publish_state_(sleep_wait_time_sensor_, NAN);
  this->publish_state_(alarm_low_volume_sensor_, NAN);
  this->publish_state_(password_sensor_, NAN);
  this->publish_state_(manufacturing_date_sensor_, NAN);
  this->publish_state_(battery_total_runtime_sensor_, NAN);
  this->publish_state_(total_runtime_formatted_text_sensor_, "NAN");

  this->publish_state_(start_current_calibration_sensor_, NAN);
  this->publish_state_(actual_battery_capacity_sensor_, NAN);
  this->publish_state_(protocol_version_sensor_, NAN);

  

  for (auto &cell : this->cells_) {
    this->publish_state_(cell.cell_voltage_sensor_, NAN);
    this->publish_state_(cell.cell_resistance_sensor_, NAN);
  }


}




void JkRS485Bms::publish_state_(binary_sensor::BinarySensor *binary_sensor, const bool &state) {
  if (binary_sensor == nullptr)
    return;

  binary_sensor->publish_state(state);
}

// Clears the state: has_state() becomes false and Home Assistant shows "unknown".
// Publishing false would report "no alarm" for a BMS nobody is hearing from.
void JkRS485Bms::invalidate_state_(binary_sensor::BinarySensor *binary_sensor) {
  if (binary_sensor == nullptr)
    return;

  binary_sensor->invalidate_state();
}

//void JkRS485Bms::publish_state_(sensor::Sensor *sensor, float value) {
//  if (sensor == nullptr)
//    return;
//
//  sensor->publish_state(value);
//}



void JkRS485Bms::publish_state_(sensor::Sensor *sensor, float value) {
  ESP_LOGVV(TAG, "Debug point 100 (--> %f)", value);
  if (sensor == nullptr) {
    ESP_LOGVV("JkRS485Bms", "sensor is Null.");
    return;
  }

  ESP_LOGVV(TAG, "Debug point 101 (--> %f)", value);

  // NaN is the deliberate "unavailable" sentinel used throughout this component
  // (see publish_device_unavailable_()) and must reach sensor->publish_state()
  // like it already does for JkRS485BmsNumber - blocking it here silently turned
  // every publish_state_(..._sensor_, NAN) call into a no-op, so disconnected
  // sensors froze at their last real value instead of going "unavailable".
  // Infinity is never an intentional value in this component, so still reject it.
  if (std::isinf(value)) {
    ESP_LOGW("JkRS485Bms", "Sensor value is infinite, not publishing.");
    return;
  }
  ESP_LOGVV(TAG, "Debug point 102 (--> %f)", value);
  sensor->publish_state(value);



  //ESP_LOGD(TAG, "  --------------------------------------- TRYING     0x%02X ", reinterpret_cast<uintptr_t>(sensor));
  //sensor->publish_state(value);
  ////ESP_LOGD("JkRS485Bms", "Publicación exitosa para el sensor: %s", sensor->get_name().c_str());
  //ESP_LOGD("JkRS485Bms", "Publicación exitosa para el sensor");
}


void JkRS485Bms::publish_state_(JkRS485BmsSwitch *obj, const bool &state) {
  if (obj != nullptr)
    obj->publish_state(state);
}

void JkRS485Bms::publish_state_(JkRS485BmsNumber *number, float value) {
  if (number != nullptr)
    number->publish_state(value);
}

//bool JkRS485Bms::write_register(uint8_t address, uint32_t value, uint8_t length) {
//  trigger_bms2sniffer_event("KK", 0x00);
//  return(true);
//}

void JkRS485Bms::publish_state_(text_sensor::TextSensor *text_sensor, const std::string &state) {
  if (text_sensor == nullptr){
    ESP_LOGVV(TAG, "Object is nullptr");  
    return;
  }

  text_sensor->publish_state(state);
}

void JkRS485Bms::publish_alarm_state_(binary_sensor::BinarySensor *binary_sensor, const bool &state) {
  if (binary_sensor == nullptr) {
    ESP_LOGVV(TAG, "Object is nullptr");  
    return;
  }
  battery_total_alarms_count_++;
  if (state) {
    battery_total_alarms_active_++;
  }
  binary_sensor->publish_state(state);
}
std::string JkRS485Bms::mode_bits_to_string_(const uint16_t mask) {
  bool first = true;
  std::string modes_list = "";

  if (mask) {
    for (int i = 0; i < OPERATION_MODES_SIZE; i++) {
      if (mask & (1 << i)) {
        if (first) {
          first = false;
        } else {
          modes_list.append(";");
        }
        modes_list.append(OPERATION_MODES[i]);
      }
    }
  }

  return modes_list;
}

void JkRS485Bms::dump_config() {  // NOLINT(google-readability-function-size,readability-function-size)
  /*
  ESP_LOGCONFIG(TAG, "JkRS485Bms (DUMP CONFIG):");
  ESP_LOGCONFIG(TAG, "  Address: 0x%02X", this->address_);

  LOG_SENSOR("", "Minimum Cell Voltage", this->cell_voltage_min_sensor_);
  LOG_SENSOR("", "Maximum Cell Voltage", this->cell_voltage_max_sensor_);
  LOG_SENSOR("", "Minimum Voltage Cell", this->cell_voltage_min_cell_number_sensor_);
  LOG_SENSOR("", "Maximum Voltage Cell", this->cell_voltage_max_cell_number_sensor_);
  LOG_SENSOR("", "cell delta voltage", this->cell_delta_voltage_sensor_);
  LOG_SENSOR("", "cell average voltage", this->cell_average_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 1", this->cells_[0].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 2", this->cells_[1].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 3", this->cells_[2].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 4", this->cells_[3].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 5", this->cells_[4].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 6", this->cells_[5].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 7", this->cells_[6].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 8", this->cells_[7].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 9", this->cells_[8].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 10", this->cells_[9].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 11", this->cells_[10].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 12", this->cells_[11].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 13", this->cells_[12].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 14", this->cells_[13].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 15", this->cells_[14].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 16", this->cells_[15].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 17", this->cells_[16].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 18", this->cells_[17].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 19", this->cells_[18].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 20", this->cells_[19].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 21", this->cells_[20].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 22", this->cells_[21].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 23", this->cells_[22].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 24", this->cells_[23].cell_voltage_sensor_);
  LOG_SENSOR("", "Temperature powertube", this->temperature_powertube_sensor_);
  LOG_SENSOR("", "Temperature Sensor 1", this->temperatures_[0].temperature_sensor_);
  LOG_SENSOR("", "Temperature Sensor 2", this->temperatures_[1].temperature_sensor_);
  LOG_SENSOR("", "Battery voltage", this->battery_voltage_sensor_);
  LOG_SENSOR("", "Current", this->battery_current_sensor_);
  LOG_SENSOR("", "Power", this->battery_power_sensor_);
  LOG_SENSOR("", "Battery power charging", this->battery_power_charging_sensor_);
  LOG_SENSOR("", "Battery power discharging", this->battery_power_discharging_sensor_);
  LOG_SENSOR("", "Battery capacity remaining", this->battery_capacity_remaining_sensor_);
  LOG_SENSOR("", "Battery capacity remaining Derived", this->battery_capacity_remaining_derived_sensor_);
  LOG_SENSOR("", "Temperature Sensors", this->temperature_sensors_sensor_);
  LOG_SENSOR("", "Charging Cycles", this->charging_cycles_sensor_);
  LOG_SENSOR("", "Battery capacity total charging cycle", this->battery_capacity_total_charging_cycle_sensor_);
  LOG_SENSOR("", "Battery Strings", this->battery_strings_sensor_);
  LOG_SENSOR("", "Errors Bitmask", this->errors_bitmask_sensor_);
  LOG_SENSOR("", "Operation Mode Bitmask", this->operation_mode_bitmask_sensor_);
  LOG_SENSOR("", "Battery voltage Overvoltage Protection", this->total_voltage_overvoltage_protection_sensor_);
  LOG_SENSOR("", "Battery voltage Undervoltage Protection", this->total_voltage_undervoltage_protection_sensor_);
  LOG_SENSOR("", "Cell Overvoltage Protection", this->cell_overvoltage_protection_sensor_);
  LOG_SENSOR("", "Cell Overvoltage Protection Recovery", this->cell_overvoltage_protection_recovery_sensor_);
  LOG_SENSOR("", "Cell Voltage Overvoltage Delay", this->cell_voltage_overvoltage_delay_sensor_);
  LOG_SENSOR("", "Cell Undervoltage Protection", this->cell_undervoltage_protection_number_);
  LOG_SENSOR("", "Cell Undervoltage Protection Recovery", this->cell_undervoltage_protection_recovery_number_);
  LOG_SENSOR("", "Cell Voltage Undervoltage Delay", this->cell_voltage_undervoltage_delay_sensor_);
  LOG_SENSOR("", "Cell Pressure Difference Protection", this->cell_pressure_difference_protection_sensor_);
  LOG_SENSOR("", "Discharging Overcurrent Protection", this->discharging_overcurrent_protection_sensor_);
  LOG_SENSOR("", "Discharging Overcurrent Delay", this->discharging_overcurrent_delay_sensor_);
  LOG_SENSOR("", "Charging Overcurrent Protection", this->charging_overcurrent_protection_sensor_);
  LOG_SENSOR("", "Charging Overcurrent Delay", this->charging_overcurrent_delay_sensor_);
  LOG_SENSOR("", "Balance Starting Voltage", this->cell_balancing_starting_voltage_sensor_);
  LOG_SENSOR("", "BALANCING OPENING PRESSURE DIFFERENCE", this->balancing_opening_pressure_difference_sensor_);
  LOG_SENSOR("", "Temperature powertube Protection", this->powertube_temperature_protection_sensor_);
  LOG_SENSOR("", "Powertube temperature protection recovery", this->powertube_temperature_protection_recovery_sensor_);
  LOG_SENSOR("", "Temperature Sensor Temperature Protection", this->temperature_sensor_temperature_protection_sensor_);
  LOG_SENSOR("", "Temperature Sensor Temperature Recovery", this->temperature_sensor_temperature_recovery_sensor_);
  LOG_SENSOR("", "Temperature Sensor Temperature Difference Protection",
             this->temperature_sensor_temperature_difference_protection_sensor_);
  LOG_SENSOR("", "Charging High Temperature Protection", this->charging_high_temperature_protection_sensor_);
  LOG_SENSOR("", "Discharging High Temperature Protection", this->discharging_high_temperature_protection_sensor_);
  LOG_SENSOR("", "Charging Low Temperature Protection", this->charging_low_temperature_protection_sensor_);
  LOG_SENSOR("", "Charging Low Temperature Recovery", this->charging_low_temperature_recovery_sensor_);
  LOG_SENSOR("", "Discharging Low Temperature Protection", this->discharging_low_temperature_protection_sensor_);
  LOG_SENSOR("", "Discharging Low Temperature Recovery", this->discharging_low_temperature_recovery_sensor_);
  LOG_SENSOR("", "Battery capacity total setting", this->battery_capacity_total_setting_sensor_);
  LOG_SENSOR("", "Current Calibration", this->current_calibration_sensor_);
  LOG_SENSOR("", "Device Address", this->device_address_sensor_);
  LOG_TEXT_SENSOR("", "Battery Type", this->battery_type_text_sensor_);
  LOG_SENSOR("", "Sleep Wait Time", this->sleep_wait_time_sensor_);
  LOG_SENSOR("", "Alarm Low Volume", this->alarm_low_volume_sensor_);
  LOG_TEXT_SENSOR("", "Password", this->password_text_sensor_);
  LOG_TEXT_SENSOR("", "Device Type", this->device_type_text_sensor_);
  LOG_SENSOR("", "Manufacturing Date", this->manufacturing_date_sensor_);
  LOG_SENSOR("", "Battery total runtime", this->battery_total_runtime_sensor_);
  LOG_TEXT_SENSOR("", "Software Version", this->software_version_text_sensor_);
  LOG_SENSOR("", "Start Current Calibration", this->start_current_calibration_sensor_);
  LOG_TEXT_SENSOR("", "Manufacturer", this->manufacturer_text_sensor_);
  LOG_SENSOR("", "Protocol Version", this->protocol_version_sensor_);
  LOG_SENSOR("", "Protocol Version", this->cell_request_charge_voltage_time_sensor_);
  LOG_SENSOR("", "Protocol Version", this->cell_request_float_voltage_time_sensor_);
  LOG_BINARY_SENSOR("", "Status Balancing", this->status_balancing_binary_sensor_);
  LOG_BINARY_SENSOR("", "Balancing Switch", this->balancing_switch_binary_sensor_);
  LOG_BINARY_SENSOR("", "Status Charging", this->status_charging_binary_sensor_);
  LOG_BINARY_SENSOR("", "Charging Switch", this->charging_switch_binary_sensor_);
  LOG_BINARY_SENSOR("", "Status Discharging", this->status_discharging_binary_sensor_);
  LOG_BINARY_SENSOR("", "Discharging Switch", this->discharging_switch_binary_sensor_);
  LOG_BINARY_SENSOR("", "Dedicated Charger Switch", this->dedicated_charger_switch_binary_sensor_);
  LOG_TEXT_SENSOR("", "Battery total runtime Formatted", this->total_runtime_formatted_text_sensor_);
  */
}

}  // namespace jk_rs485_bms
}  // namespace esphome
