#pragma once
#include <cstdint>
#include <vector>
#include "esphome/components/jk_bms_ble/jk_bms_ble.h"

namespace esphome::jk_bms_ble::testing {

// The commands set in a bitmask of SUPPORTED_COMMANDS_BITMASK_SIZE bytes
inline std::vector<uint8_t> commands_of(const uint8_t *bitmask) {
  std::vector<uint8_t> commands;
  for (size_t command = 0; command < SUPPORTED_COMMANDS_BITMASK_SIZE * 8; command++) {
    if (bitmask[command / 8] & (1 << (command % 8)))
      commands.push_back(command);
  }
  return commands;
}

struct TestNumber : number::Number {
  void control(float) override {}
};

struct TestSwitch : switch_::Switch {
  void write_state(bool) override {}
};

struct TestSelect : select::Select {
  explicit TestSelect(std::initializer_list<const char *> options) { this->traits.set_options(options); }
  void control(size_t) override {}
};

struct TestText : text::Text {
  void control(const std::string &) override {}
};

// Exposes protected decoder methods for direct testing.
class TestableJkBmsBle : public JkBmsBle {
 public:
  void update() override {}
  using JkBmsBle::decode_;
  using JkBmsBle::decode_device_info_;
  using JkBmsBle::decode_jk02_cell_info_;
  using JkBmsBle::decode_jk04_cell_info_;
  using JkBmsBle::decode_jk02_settings_;
  using JkBmsBle::decode_jk04_settings_;
  using JkBmsBle::decode_logbook_;
  using JkBmsBle::publish_device_unavailable_;
  using JkBmsBle::frame_buffer_;
  using JkBmsBle::ieee_double_;
  using JkBmsBle::status_notification_received_;
  using JkBmsBle::write_commands_;
};

}  // namespace esphome::jk_bms_ble::testing

// Traffic from esp32-ble-example-faker.yaml
#include "frames_jk02_24s_v10.h"
