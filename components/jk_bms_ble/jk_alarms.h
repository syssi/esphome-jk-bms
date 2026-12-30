#pragma once
// Alarms of the JK02_32S protocol. The same file is in jk_rs485_bms and jk_bms_ble, because each
// component has to work alone: change both (tests/rs485_host/run.sh checks that they are equal).
#include <cstdint>
#include <string>

namespace esphome {
namespace jk_alarms {

static const uint8_t ERRORS_SIZE = 29;
static const char *const ERRORS[ERRORS_SIZE] = {
    "Wire resistance",                   // Bit 0
    "MOS OTP",                           // Bit 1
    "Cell quantity",                     // Bit 2
    "Current sensor error",              // Bit 3
    "Cell OVP",                          // Bit 4
    "Battery OVP",                       // Bit 5
    "Charge OCP",                        // Bit 6
    "Charge SCP",                        // Bit 7
    "Charge OTP",                        // Bit 8
    "Charge UTP",                        // Bit 9
    "CPU aux comm error",                // Bit 10
    "Cell UVP",                          // Bit 11
    "Battery UVP",                       // Bit 12
    "Discharge OCP",                     // Bit 13
    "Discharge SCP",                     // Bit 14
    "Discharge OTP",                     // Bit 15
    "Charge MOS",                        // Bit 16
    "Discharge MOS",                     // Bit 17
    "GPS disconneted",                   // Bit 18
    "Modify PWD. in time",               // Bit 19
    "Discharge On Failed",               // Bit 20
    "Battery Over Temp Alarm",           // Bit 21
    "Temperature sensor anomaly",        // Bit 22
    "PLCModule anomaly",                 // Bit 23
    // Bits 24-28: names from the 32-bit table of jk_bms_ble (syssi), same frame
    "SCP release failed",                // Bit 24
    "Discharge OCP II",                  // Bit 25
    "Discharge OCP III",                 // Bit 26
    "Discharge UTP",                     // Bit 27
    "GPS remote lock",                   // Bit 28
};

inline std::string alarms_to_string(uint32_t bitmask) {
  std::string list;
  for (uint8_t bit = 0; bit < ERRORS_SIZE; bit++) {
    if ((bitmask >> bit) & 1) {
      if (!list.empty())
        list += ";";
      list += ERRORS[bit];
    }
  }
  return list;
}

}  // namespace jk_alarms
}  // namespace esphome
