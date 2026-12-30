#pragma once
#include <cstdint>
#include <cstdio>
#include <string>

namespace esphome {
namespace jk_rs485_bms {

// Settings of a BMS compared with a saved copy and with those of another BMS.
struct SettingName {
  const char *name;
  const char *unit;
  uint16_t divisor;
};
// Registers 0x1000 to 0x1084, four bytes each, the switches of 0x1114 and the times of 0x1504
static const uint8_t WATCHED_SETTINGS = 36;
static const uint8_t SETTING_CAPACITY = 31, SETTING_SWITCHES = 34, SETTING_TIMES = 35;
// The times come in another frame, asked for every few minutes
static const int32_t SETTING_UNKNOWN = -1;
static const uint16_t SWITCHES_MASK = 0x03FF;
static const SettingName SETTING_NAMES[WATCHED_SETTINGS] = {
    {"smart sleep voltage", "V", 1000},
    {"cell undervoltage protection", "V", 1000},
    {"cell undervoltage recovery", "V", 1000},
    {"cell overvoltage protection", "V", 1000},
    {"cell overvoltage recovery", "V", 1000},
    {"balance trigger voltage", "V", 1000},
    {"SOC 100% voltage", "V", 1000},
    {"SOC 0% voltage", "V", 1000},
    {"request charge voltage", "V", 1000},
    {"request float voltage", "V", 1000},
    {"power off voltage", "V", 1000},
    {"max charging current", "A", 1000},
    {"charging overcurrent delay", "s", 1},
    {"charging overcurrent recovery", "s", 1},
    {"max discharging current", "A", 1000},
    {"discharging overcurrent delay", "s", 1},
    {"discharging overcurrent recovery", "s", 1},
    {"short circuit recovery", "s", 1},
    {"max balance current", "A", 1000},
    {"charging overtemperature protection", "C", 10},
    {"charging overtemperature recovery", "C", 10},
    {"discharging overtemperature protection", "C", 10},
    {"discharging overtemperature recovery", "C", 10},
    {"charging low temperature protection", "C", 10},
    {"charging low temperature recovery", "C", 10},
    {"MOS overtemperature protection", "C", 10},
    {"MOS overtemperature recovery", "C", 10},
    {"cell count", "", 1},
    {"charging switch", "", 1},
    {"discharging switch", "", 1},
    {"balancer switch", "", 1},
    {"battery capacity", "Ah", 1000},
    {"short circuit delay", "us", 1},
    {"balance starting voltage", "V", 1000},
    {"switches", "", 1},
    {"charge and float times", "", 1},
};
static const char *const SWITCH_NAMES[10] = {
    "heating",       "disable temperature sensors", "GPS heartbeat",      "port selection",     "display always on",
    "special charger", "smart sleep",               "disable PCL module", "timed stored data",  "charging float mode",
};

inline std::string setting_to_string(uint8_t index, int32_t value) {
  const SettingName &setting = SETTING_NAMES[index];
  char text[32];
  snprintf(text, sizeof(text), "%g%s%s", (double) value / setting.divisor, setting.unit[0] ? " " : "", setting.unit);
  return text;
}

// Appends "name value (label other)" to the list when they differ
inline void append_difference(std::string &list, uint8_t index, int32_t value, int32_t other, const char *label) {
  const auto add = [&](const std::string &text) {
    if (!list.empty())
      list += "; ";
    list += text;
  };
  if (index == SETTING_TIMES) {
    if (value == SETTING_UNKNOWN || other == SETTING_UNKNOWN)
      return;
    // Charge time in the high byte and float time in the low one, 0.1 h each
    for (const uint8_t shift : {8, 0}) {
      const int now = (value >> shift) & 0xFF, before = (other >> shift) & 0xFF;
      char text[64];
      snprintf(text, sizeof(text), "request %s voltage time %g h (%s %g h)", shift == 8 ? "charge" : "float", now / 10.0,
               label, before / 10.0);
      if (now != before)
        add(text);
    }
    return;
  }
  if (index != SETTING_SWITCHES) {
    if (value != other)
      add(std::string(SETTING_NAMES[index].name) + " " + setting_to_string(index, value) + " (" + label + " " +
          setting_to_string(index, other) + ")");
    return;
  }
  for (uint8_t bit = 0; bit < 10; bit++) {
    if (((value ^ other) >> bit) & 1)
      add(std::string(SWITCH_NAMES[bit]) + ((value >> bit) & 1 ? " on (" : " off (") + label +
          ((other >> bit) & 1 ? " on)" : " off)"));
  }
}

// Home Assistant refuses states longer than 255 characters
inline std::string limited_state(const std::string &list) {
  if (list.empty())
    return "OK";
  return list.size() > 250 ? list.substr(0, 247) + "..." : list;
}

}  // namespace jk_rs485_bms
}  // namespace esphome
