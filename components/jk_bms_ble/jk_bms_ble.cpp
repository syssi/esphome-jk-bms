#include "jk_bms_ble.h"
#include "esphome/core/log.h"
#include "esphome/core/helpers.h"
#include "esphome/core/time.h"
#include <algorithm>
#include <cinttypes>
#include <cmath>

// Fallback for ESPHome < 2026.10.0
#ifndef ESPHOME_LOG_TAG
#define ESPHOME_LOG_TAG(name, tag) static const char *const name = tag
#endif

namespace esphome::jk_bms_ble {

ESPHOME_LOG_TAG(TAG, "jk_bms_ble");

static constexpr size_t MAX_HEX_DUMP_BYTES = 100;

static void log_hex_chunked(const char *tag, const uint8_t *data, size_t size) {
  char buf[format_hex_pretty_size(100)];
  for (size_t i = 0; i < size; i += 100) {
    size_t len = std::min<size_t>(100, size - i);
    ESP_LOGVV(tag, "  %s", format_hex_pretty_to(buf, sizeof(buf), data + i, len, '.'));
  }
}

static const uint8_t MAX_NO_RESPONSE_COUNT = 10;

static const uint8_t FRAME_VERSION_JK04 = 0x01;
static const uint8_t FRAME_VERSION_JK02_24S = 0x02;
static const uint8_t FRAME_VERSION_JK02_32S = 0x03;

static const int16_t TEMPERATURE_SENSOR_NOT_CONNECTED = -2000;

// Range of the JK04 ADC reference voltage, which calibrates the battery voltage
static const float JK04_ADC_VREF_MIN = 2.8f;
static const float JK04_ADC_VREF_MAX = 3.2f;

static const uint16_t JK_BMS_SERVICE_UUID = 0xFFE0;
static const uint16_t JK_BMS_CHARACTERISTIC_UUID = 0xFFE1;

static const uint8_t COMMAND_CELL_INFO = 0x96;
static const uint8_t COMMAND_DEVICE_INFO = 0x97;
static const uint8_t COMMAND_LOGBOOK = 0xA1;
static const uint8_t REGISTER_TIME = 0x6C;

// The BMS clock counts seconds since 2020-01-01 00:00:00 UTC+8 (2019-12-31 16:00:00 UTC). It is set and read
// independently of the local time zone.
static const int64_t JK_TIME_EPOCH = 1577808000LL;

// Start sequence of the 20 byte command frames. The BMS answers each processed command with a frame of the same
// structure: register 0xC8, length 1 and the status as payload, see find_acknowledgement().
static const uint8_t COMMAND_PREAMBLE[4] = {0xAA, 0x55, 0x90, 0xEB};
static const uint8_t COMMAND_FRAME_SIZE = 20;
static const uint8_t ACKNOWLEDGEMENT_REGISTER = 0xC8;

static const uint16_t MIN_RESPONSE_SIZE = 300;

// Buffer size of a bitmask formatted by format_bitmask_hex(): "0x", two digits per byte and the terminator
static constexpr size_t bitmask_hex_size(size_t bytes) { return 2 + bytes * 2 + 1; }

// Formats a little-endian bitmask as "0x" followed by uppercase digits, most significant byte first. Writes into the
// caller's buffer instead of allocating a string.
template<size_t SIZE>
static const char *format_bitmask_hex(char (&buffer)[bitmask_hex_size(SIZE)], const uint8_t *data) {
  buffer[0] = '0';
  buffer[1] = 'x';
  for (size_t i = 0; i < SIZE; i++) {
    const uint8_t value = data[SIZE - 1 - i];
    buffer[2 + i * 2] = format_hex_pretty_char(value >> 4);
    buffer[3 + i * 2] = format_hex_pretty_char(value & 0x0F);
  }
  buffer[2 + SIZE * 2] = '\0';
  return buffer;
}

static const char *format_bitmask_hex(char (&buffer)[bitmask_hex_size(4)], const uint32_t mask) {
  const uint8_t data[4] = {(uint8_t) mask, (uint8_t) (mask >> 8), (uint8_t) (mask >> 16), (uint8_t) (mask >> 24)};
  return format_bitmask_hex<4>(buffer, data);
}

static constexpr const char *const LOGBOOK_CODES[] = {
    "",                                                    // 0x00
    "Boot",                                                // 0x01
    "Shutdown",                                            // 0x02
    "APP close charge",                                    // 0x03
    "APP open charge",                                     // 0x04
    "APP close discharge",                                 // 0x05
    "APP open discharge",                                  // 0x06
    "Remote close charge",                                 // 0x07
    "Remote open charge",                                  // 0x08
    "Remote close discharge",                              // 0x09
    "Remote open discharge",                               // 0x0A
    "MOS over temperature protection",                     // 0x0B
    "MOS over-temperature protection is released",         // 0x0C
    "Abnormal current sensor",                             // 0x0D
    "Abnormal release of current sensor",                  // 0x0E
    "Abnormal coprocessor communication",                  // 0x0F
    "Abnormal cancellation of coprocessor communication",  // 0x10
    "Cell overcharge protection",                          // 0x11
    "Cell overcharge protection is released",              // 0x12
    "Battery overcharge protection",                       // 0x13
    "Battery overcharge protection is released",           // 0x14
    "Charge overcurrent protection",                       // 0x15
    "Charge overcurrent protection is released",           // 0x16
    "Charge short circuit protection",                     // 0x17
    "Charge short circuit protection is released",         // 0x18
    "Charge over temperature protection",                  // 0x19
    "Charge over temperature protection is released",      // 0x1A
    "Charge low temperature protection",                   // 0x1B
    "Charge low temperature protection is released",       // 0x1C
    "Cell undervoltage protection",                        // 0x1D
    "Cell undervoltage protection is released",            // 0x1E
    "Battery undervoltage protection",                     // 0x1F
    "Battery undervoltage protection is released",         // 0x20
    "Discharge overcurrent protection",                    // 0x21
    "Discharge overcurrent protection is released",        // 0x22
    "Discharge short circuit protection",                  // 0x23
    "Discharge short circuit protection released",         // 0x24
    "Discharge over temperature protection",               // 0x25
    "Discharge over-temperature protection is released",   // 0x26
    "Reset Watch-Dog",                                     // 0x27
    "Discharge level 2 short circuit protection",          // 0x28
    "Manually enable the emergency mode",                  // 0x29
    "Manually turn off the emergency mode",                // 0x2A
    "Turn off the emergency mode automatically",           // 0x2B
    "APP to turn it off",                                  // 0x2C
    "Button to turn it off",                               // 0x2D
    "Discharge On Failed",                                 // 0x2E
    "RS485 power off",                                     // 0x2F
    "CAN charge off",                                      // 0x30
    "CAN charge on",                                       // 0x31
    "CAN discharge off",                                   // 0x32
    "CAN discharge on",                                    // 0x33
    "RS485 charge off",                                    // 0x34
    "RS485 charge on",                                     // 0x35
    "RS485 discharge off",                                 // 0x36
    "RS485 discharge on",                                  // 0x37
    "Enter sleep",                                         // 0x38
    "Charge MOS abnormal",                                 // 0x39
    "Discharge MOS abnormal",                              // 0x3A
    "Time calibration",                                    // 0x3B
    "Cells Count Incorrect",                               // 0x3C
    "Button Emergency On",                                 // 0x3D
    "Button Emergency Off",                                // 0x3E
    "Button Forced Heating",                               // 0x3F
    "Discharge OCP II",                                    // 0x40
    "Discharge OCP III",                                   // 0x41
    "SCP Release Failed",                                  // 0x42
    "Factory setting LION",                                // 0x43
    "Factory setting LFP",                                 // 0x44
    "Factory setting LTO",                                 // 0x45
    "Remote Emergency On",                                 // 0x46
    "Remote Emergency Off",                                // 0x47
    "Discharge under temperature protection",              // 0x48
    "Discharge under temperature protection Release",      // 0x49
    "",                                                    // 0x4A
    "",                                                    // 0x4B
    "",                                                    // 0x4C
    "",                                                    // 0x4D
    "",                                                    // 0x4E
    "",                                                    // 0x4F
    "",                                                    // 0x50
    "",                                                    // 0x51
    "",                                                    // 0x52
    "",                                                    // 0x53
    "",                                                    // 0x54
    "",                                                    // 0x55
    "",                                                    // 0x56
    "",                                                    // 0x57
    "",                                                    // 0x58
    "",                                                    // 0x59
    "",                                                    // 0x5A
    "",                                                    // 0x5B
    "",                                                    // 0x5C
    "",                                                    // 0x5D
    "",                                                    // 0x5E
    "",                                                    // 0x5F
    "",                                                    // 0x60
    "",                                                    // 0x61
    "",                                                    // 0x62
    "",                                                    // 0x63
    "Cell 01 over charge protection",                      // 0x64
    "Cell 02 over charge protection",                      // 0x65
    "Cell 03 over charge protection",                      // 0x66
    "Cell 04 over charge protection",                      // 0x67
    "Cell 05 over charge protection",                      // 0x68
    "Cell 06 over charge protection",                      // 0x69
    "Cell 07 over charge protection",                      // 0x6A
    "Cell 08 over charge protection",                      // 0x6B
    "Cell 09 over charge protection",                      // 0x6C
    "Cell 10 over charge protection",                      // 0x6D
    "Cell 11 over charge protection",                      // 0x6E
    "Cell 12 over charge protection",                      // 0x6F
    "Cell 13 over charge protection",                      // 0x70
    "Cell 14 over charge protection",                      // 0x71
    "Cell 15 over charge protection",                      // 0x72
    "Cell 16 over charge protection",                      // 0x73
    "Cell 17 over charge protection",                      // 0x74
    "Cell 18 over charge protection",                      // 0x75
    "Cell 19 over charge protection",                      // 0x76
    "Cell 20 over charge protection",                      // 0x77
    "Cell 21 over charge protection",                      // 0x78
    "Cell 22 over charge protection",                      // 0x79
    "Cell 23 over charge protection",                      // 0x7A
    "Cell 24 over charge protection",                      // 0x7B
    "Cell 25 over charge protection",                      // 0x7C
    "Cell 26 over charge protection",                      // 0x7D
    "Cell 27 over charge protection",                      // 0x7E
    "Cell 28 over charge protection",                      // 0x7F
    "Cell 29 over charge protection",                      // 0x80
    "Cell 30 over charge protection",                      // 0x81
    "Cell 31 over charge protection",                      // 0x82
    "Cell 32 over charge protection",                      // 0x83
    "",                                                    // 0x84
    "",                                                    // 0x85
    "",                                                    // 0x86
    "",                                                    // 0x87
    "",                                                    // 0x88
    "",                                                    // 0x89
    "",                                                    // 0x8A
    "",                                                    // 0x8B
    "",                                                    // 0x8C
    "",                                                    // 0x8D
    "",                                                    // 0x8E
    "",                                                    // 0x8F
    "",                                                    // 0x90
    "",                                                    // 0x91
    "",                                                    // 0x92
    "",                                                    // 0x93
    "",                                                    // 0x94
    "",                                                    // 0x95
    "",                                                    // 0x96
    "",                                                    // 0x97
    "",                                                    // 0x98
    "",                                                    // 0x99
    "",                                                    // 0x9A
    "",                                                    // 0x9B
    "",                                                    // 0x9C
    "",                                                    // 0x9D
    "",                                                    // 0x9E
    "",                                                    // 0x9F
    "",                                                    // 0xA0
    "",                                                    // 0xA1
    "",                                                    // 0xA2
    "",                                                    // 0xA3
    "",                                                    // 0xA4
    "",                                                    // 0xA5
    "",                                                    // 0xA6
    "",                                                    // 0xA7
    "",                                                    // 0xA8
    "",                                                    // 0xA9
    "",                                                    // 0xAA
    "",                                                    // 0xAB
    "",                                                    // 0xAC
    "",                                                    // 0xAD
    "",                                                    // 0xAE
    "",                                                    // 0xAF
    "",                                                    // 0xB0
    "",                                                    // 0xB1
    "",                                                    // 0xB2
    "",                                                    // 0xB3
    "",                                                    // 0xB4
    "",                                                    // 0xB5
    "",                                                    // 0xB6
    "",                                                    // 0xB7
    "",                                                    // 0xB8
    "",                                                    // 0xB9
    "",                                                    // 0xBA
    "",                                                    // 0xBB
    "",                                                    // 0xBC
    "",                                                    // 0xBD
    "",                                                    // 0xBE
    "",                                                    // 0xBF
    "",                                                    // 0xC0
    "",                                                    // 0xC1
    "",                                                    // 0xC2
    "",                                                    // 0xC3
    "",                                                    // 0xC4
    "",                                                    // 0xC5
    "",                                                    // 0xC6
    "",                                                    // 0xC7
    "Cell 01 over discharge protection",                   // 0xC8
    "Cell 02 over discharge protection",                   // 0xC9
    "Cell 03 over discharge protection",                   // 0xCA
    "Cell 04 over discharge protection",                   // 0xCB
    "Cell 05 over discharge protection",                   // 0xCC
    "Cell 06 over discharge protection",                   // 0xCD
    "Cell 07 over discharge protection",                   // 0xCE
    "Cell 08 over discharge protection",                   // 0xCF
    "Cell 09 over discharge protection",                   // 0xD0
    "Cell 10 over discharge protection",                   // 0xD1
    "Cell 11 over discharge protection",                   // 0xD2
    "Cell 12 over discharge protection",                   // 0xD3
    "Cell 13 over discharge protection",                   // 0xD4
    "Cell 14 over discharge protection",                   // 0xD5
    "Cell 15 over discharge protection",                   // 0xD6
    "Cell 16 over discharge protection",                   // 0xD7
    "Cell 17 over discharge protection",                   // 0xD8
    "Cell 18 over discharge protection",                   // 0xD9
    "Cell 19 over discharge protection",                   // 0xDA
    "Cell 20 over discharge protection",                   // 0xDB
    "Cell 21 over discharge protection",                   // 0xDC
    "Cell 22 over discharge protection",                   // 0xDD
    "Cell 23 over discharge protection",                   // 0xDE
    "Cell 24 over discharge protection",                   // 0xDF
    "Cell 25 over discharge protection",                   // 0xE0
    "Cell 26 over discharge protection",                   // 0xE1
    "Cell 27 over discharge protection",                   // 0xE2
    "Cell 28 over discharge protection",                   // 0xE3
    "Cell 29 over discharge protection",                   // 0xE4
    "Cell 30 over discharge protection",                   // 0xE5
    "Cell 31 over discharge protection",                   // 0xE6
    "Cell 32 over discharge protection",                   // 0xE7
    "",                                                    // 0xE8
    "",                                                    // 0xE9
    "",                                                    // 0xEA
    "",                                                    // 0xEB
    "",                                                    // 0xEC
    "",                                                    // 0xED
    "",                                                    // 0xEE
    "",                                                    // 0xEF
    "",                                                    // 0xF0
    "",                                                    // 0xF1
    "",                                                    // 0xF2
    "",                                                    // 0xF3
    "",                                                    // 0xF4
    "",                                                    // 0xF5
    "",                                                    // 0xF6
    "",                                                    // 0xF7
    "",                                                    // 0xF8
    "",                                                    // 0xF9
    "",                                                    // 0xFA
    "",                                                    // 0xFB
    "",                                                    // 0xFC
    "",                                                    // 0xFD
    "",                                                    // 0xFE
    "",                                                    // 0xFF
};

struct CommandName {
  uint8_t command;
  const char *name;
};

// Names of the commands in the supported commands bitmask of the device info frame (JK02_32S)
static constexpr CommandName COMMAND_NAMES[] = {
    {0x01, "Smart sleep voltage"},
    {0x02, "Cell UVP"},
    {0x03, "Cell UVP recovery"},
    {0x04, "Cell OVP"},
    {0x05, "Cell OVP recovery"},
    {0x06, "Balance trigger voltage"},
    {0x07, "SOC 100% voltage"},
    {0x08, "SOC 0% voltage"},
    {0x09, "Cell request charge voltage"},
    {0x0A, "Cell request float voltage"},
    {0x0B, "Power off voltage"},
    {0x0C, "Max. charge current"},
    {0x0D, "Charge OCP delay"},
    {0x0E, "Charge OCP recovery time"},
    {0x0F, "Max. discharge current"},
    {0x10, "Discharge OCP delay"},
    {0x11, "Discharge OCP recovery time"},
    {0x12, "SCP recovery time"},
    {0x13, "Max. balance current"},
    {0x14, "Charge OTP"},
    {0x15, "Charge OTP recovery"},
    {0x16, "Discharge OTP"},
    {0x17, "Discharge OTP recovery"},
    {0x18, "Charge UTP"},
    {0x19, "Charge UTP recovery"},
    {0x1A, "MOSFET OTP"},
    {0x1B, "MOSFET OTP recovery"},
    {0x1C, "Cell count"},
    {0x1D, "Charging switch"},
    {0x1E, "Discharging switch"},
    {0x1F, "Balancer switch"},
    {0x20, "Total battery capacity"},
    {0x21, "SCP delay"},
    {0x22, "Balancing start voltage"},
    {0x25, "Discharge precharge time"},
    {0x27, "Heating"},
    {0x28, "Disable temperature sensors"},
    {0x29, "GPS heartbeat"},
    {0x2A, "Multiplexed port mode"},
    {0x2B, "Display always on"},
    {0x2C, "Special charger"},
    {0x2D, "Smart sleep"},
    {0x2E, "Disable PCL module"},
    {0x2F, "Timed stored data"},
    {0x30, "Charging float mode"},
    {0x31, "Emergency button trigger"},
    {0x32, "DRY contact alarm intermittent"},
    {0x33, "Discharge OCP II"},
    {0x34, "Discharge OCP III"},
    {0x35, "GPS locked charging"},
    {0x36, "GPS locked discharging"},
    {0x37, "Heating start temperature"},
    {0x38, "Heating stop temperature"},
    {0x39, "Smart sleep delay"},
    {0x3A, "Discharge UTP"},
    {0x3B, "Discharge UTP recovery"},
    {0x64, "Voltage calibration"},
    {0x67, "Current calibration"},
    {0x68, "Load Li-Ion preset"},
    {0x69, "Load LiFePO4 preset"},
    {0x6A, "Load LTO preset"},
    {0x6B, "Emergency"},
    {0x6C, "Time sync"},
    {0x6E, "SOC calibration"},
    {0x6F, "SOH calibration"},
    {0x96, "Retrieve settings"},
    {0x97, "Retrieve device info"},
    {0x9B, "Bluetooth name"},
    {0x9C, "Device password"},
    {0x9D, "Factory reset"},
    {0x9E, "Manufacturing date"},
    {0x9F, "User data"},
    {0xA0, "Settings password"},
    {0xA1, "Retrieve logbook"},
    {0xA2, "User data 2"},
    {0xA3, "Erase all data"},
    {0xA4, "Dealer ID"},
    {0xA5, "UART1 protocol"},
    {0xA6, "CAN protocol"},
    {0xA7, "Retrieve fault records"},
    {0xA8, "UART2 protocol"},
    {0xA9, "LCD buzzer trigger"},
    {0xAA, "DRY1 trigger"},
    {0xAB, "DRY2 trigger"},
    {0xB3, "Cell request charge voltage time"},
    {0xB4, "Cell request float voltage time"},
    {0xB5, "Emergency duration"},
    {0xB6, "UART3 protocol"},
    {0xB7, "Re-Bulk SOC"},
};

static const char *command_name(const uint8_t command) {
  for (const auto &entry : COMMAND_NAMES) {
    if (entry.command == command)
      return entry.name;
  }
  return "Unknown";
}

uint8_t crc(const uint8_t data[], const uint16_t len) {
  uint8_t crc = 0;
  for (uint16_t i = 0; i < len; i++) {
    crc = crc + data[i];
  }
  return crc;
}

static bool has_valid_checksum(const uint8_t *frame, uint16_t size) { return crc(frame, size - 1) == frame[size - 1]; }

void JkBmsBle::dump_config() {  // NOLINT(google-readability-function-size,readability-function-size)
  ESP_LOGCONFIG(TAG, "JkBmsBle");

  LOG_BINARY_SENSOR("", "Balancing", this->balancing_binary_sensor_);
  LOG_BINARY_SENSOR("", "Precharging", this->precharging_binary_sensor_);
  LOG_BINARY_SENSOR("", "Charging", this->charging_binary_sensor_);
  LOG_BINARY_SENSOR("", "Discharging", this->discharging_binary_sensor_);
  LOG_BINARY_SENSOR("", "Heating", this->heating_binary_sensor_);
  LOG_BINARY_SENSOR("", "Online Status", this->online_status_binary_sensor_);
  LOG_BINARY_SENSOR("", "Dry Contact 1", this->dry_contact_1_binary_sensor_);
  LOG_BINARY_SENSOR("", "Dry Contact 2", this->dry_contact_2_binary_sensor_);
  LOG_BINARY_SENSOR("", "Charger Plugged", this->charger_plugged_binary_sensor_);
  LOG_BINARY_SENSOR("", "PCL Module", this->pcl_module_binary_sensor_);
  LOG_BINARY_SENSOR("", "LCD Buzzer Alarm", this->lcd_buzzer_alarm_binary_sensor_);

  LOG_SENSOR("", "Minimum Cell Voltage", this->min_cell_voltage_sensor_);
  LOG_SENSOR("", "Maximum Cell Voltage", this->max_cell_voltage_sensor_);
  LOG_SENSOR("", "Minimum Voltage Cell", this->min_voltage_cell_sensor_);
  LOG_SENSOR("", "Maximum Voltage Cell", this->max_voltage_cell_sensor_);
  LOG_SENSOR("", "Delta Cell Voltage", this->delta_cell_voltage_sensor_);
  LOG_SENSOR("", "Average Cell Voltage", this->average_cell_voltage_sensor_);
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
  LOG_SENSOR("", "Cell Voltage 25", this->cells_[24].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 26", this->cells_[25].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 27", this->cells_[26].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 28", this->cells_[27].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 29", this->cells_[28].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 30", this->cells_[29].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 31", this->cells_[30].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 32", this->cells_[31].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Resistance 1", this->cells_[0].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 2", this->cells_[1].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 3", this->cells_[2].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 4", this->cells_[3].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 5", this->cells_[4].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 6", this->cells_[5].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 7", this->cells_[6].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 8", this->cells_[7].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 9", this->cells_[8].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 10", this->cells_[9].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 11", this->cells_[10].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 12", this->cells_[11].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 13", this->cells_[12].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 14", this->cells_[13].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 15", this->cells_[14].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 16", this->cells_[15].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 17", this->cells_[16].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 18", this->cells_[17].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 19", this->cells_[18].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 20", this->cells_[19].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 21", this->cells_[20].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 22", this->cells_[21].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 23", this->cells_[22].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 24", this->cells_[23].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 25", this->cells_[24].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 26", this->cells_[25].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 27", this->cells_[26].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 28", this->cells_[27].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 29", this->cells_[28].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 30", this->cells_[29].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 31", this->cells_[30].cell_resistance_sensor_);
  LOG_SENSOR("", "Cell Resistance 32", this->cells_[31].cell_resistance_sensor_);
  LOG_SENSOR("", "Total Voltage", this->total_voltage_sensor_);
  LOG_SENSOR("", "Current", this->current_sensor_);
  LOG_SENSOR("", "Power", this->power_sensor_);
  LOG_SENSOR("", "Charging Power", this->charging_power_sensor_);
  LOG_SENSOR("", "Discharging Power", this->discharging_power_sensor_);
  LOG_SENSOR("", "Mosfet Temperature", this->mosfet_temperature_sensor_);
  LOG_SENSOR("", "Temperature Sensor 1", this->temperatures_[0].temperature_sensor_);
  LOG_SENSOR("", "Temperature Sensor 2", this->temperatures_[1].temperature_sensor_);
  LOG_SENSOR("", "Temperature Sensor 3", this->temperatures_[2].temperature_sensor_);
  LOG_SENSOR("", "Temperature Sensor 4", this->temperatures_[3].temperature_sensor_);
  LOG_SENSOR("", "Temperature Sensor 5", this->temperatures_[4].temperature_sensor_);
  LOG_SENSOR("", "Balancer Status Bitmask", this->balancer_status_bitmask_sensor_);
  LOG_SENSOR("", "State Of Charge", this->state_of_charge_sensor_);
  LOG_SENSOR("", "State Of Health", this->state_of_health_sensor_);
  LOG_SENSOR("", "Capacity Remaining", this->capacity_remaining_sensor_);
  LOG_SENSOR("", "Full Charge Capacity", this->full_charge_capacity_sensor_);
  LOG_SENSOR("", "Charging Cycles", this->charging_cycles_sensor_);
  LOG_SENSOR("", "Total Charging Cycle Capacity", this->total_charging_cycle_capacity_sensor_);
  LOG_SENSOR("", "Total Runtime", this->total_runtime_sensor_);
  LOG_SENSOR("", "Power On Count", this->power_on_count_sensor_);
  LOG_SENSOR("", "Heating Current", this->heating_current_sensor_);
  LOG_SENSOR("", "Balancing Current", this->balancing_current_sensor_);
  LOG_SENSOR("", "Emergency Time Countdown", this->emergency_time_countdown_sensor_);
  LOG_SENSOR("", "Discharge OCP Recovery Countdown", this->discharge_overcurrent_protection_recovery_countdown_sensor_);
  LOG_SENSOR("", "Discharge SCP Recovery Countdown",
             this->discharge_short_circuit_protection_recovery_countdown_sensor_);
  LOG_SENSOR("", "Charge OCP Recovery Countdown", this->charge_overcurrent_protection_recovery_countdown_sensor_);
  LOG_SENSOR("", "Charge SCP Recovery Countdown", this->charge_short_circuit_protection_recovery_countdown_sensor_);
  LOG_SENSOR("", "Cell UVP Recovery Countdown", this->cell_undervoltage_protection_recovery_countdown_sensor_);
  LOG_SENSOR("", "Cell OVP Recovery Countdown", this->cell_overvoltage_protection_recovery_countdown_sensor_);
  LOG_SENSOR("", "Charge Status ID", this->charge_status_id_sensor_);
  LOG_SENSOR("", "Charge Status Time Elapsed", this->charge_status_time_elapsed_sensor_);
  LOG_SENSOR("", "Battery Type ID", this->battery_type_id_sensor_);
  LOG_SENSOR("", "Device Address", this->device_address_sensor_);

  LOG_TEXT_SENSOR("", "Balancer Status", this->balancer_status_text_sensor_);
  LOG_TEXT_SENSOR("", "Total Runtime Formatted", this->total_runtime_formatted_text_sensor_);
  LOG_TEXT_SENSOR("", "Errors", this->errors_text_sensor_);
  LOG_TEXT_SENSOR("", "Errors Bitmask Hex", this->errors_bitmask_hex_text_sensor_);
  LOG_TEXT_SENSOR("", "Charge Status", this->charge_status_text_sensor_);
  LOG_TEXT_SENSOR("", "Software Version", this->software_version_text_sensor_);
  LOG_TEXT_SENSOR("", "Hardware Version", this->hardware_version_text_sensor_);
  LOG_TEXT_SENSOR("", "Battery Type", this->battery_type_text_sensor_);
  LOG_TEXT_SENSOR("", "Device Model", this->device_model_text_sensor_);
  LOG_TEXT_SENSOR("", "Device Name", this->device_name_text_sensor_);
  LOG_TEXT_SENSOR("", "Manufacturing Date", this->manufacturing_date_text_sensor_);
  LOG_TEXT_SENSOR("", "Device Time", this->device_time_text_sensor_);
  LOG_TEXT_SENSOR("", "Serial Number", this->serial_number_text_sensor_);
  LOG_TEXT_SENSOR("", "Supported Commands Bitmask Hex", this->supported_commands_bitmask_hex_text_sensor_);
  LOG_TEXT_SENSOR("", "Wire Resistance Warning Bitmask Hex", this->wire_resistance_warning_bitmask_hex_text_sensor_);

  LOG_SWITCH("", "Charging", this->charging_switch_);
  LOG_SWITCH("", "Discharging", this->discharging_switch_);
  LOG_SWITCH("", "Balancer", this->balancer_switch_);
  LOG_SWITCH("", "Emergency", this->emergency_switch_);
  LOG_SWITCH("", "Heating", this->heating_switch_);
  LOG_SWITCH("", "Disable temperature sensors", this->disable_temperature_sensors_switch_);
  LOG_SWITCH("", "Display always on", this->display_always_on_switch_);
  LOG_SWITCH("", "Smart sleep", this->smart_sleep_switch_);
  LOG_SWITCH("", "Timed stored data", this->timed_stored_data_switch_);
  LOG_SWITCH("", "Disable PCL module", this->disable_pcl_module_switch_);
  LOG_SWITCH("", "Charging float mode", this->charging_float_mode_switch_);
  LOG_SWITCH("", "Emergency button trigger", this->emergency_button_trigger_switch_);
  LOG_SWITCH("", "Dry contact alarm intermittent", this->dry_contact_alarm_intermittent_switch_);
  LOG_SWITCH("", "Discharge overcurrent protection 2", this->discharge_overcurrent_protection_2_switch_);
  LOG_SWITCH("", "Discharge overcurrent protection 3", this->discharge_overcurrent_protection_3_switch_);
  LOG_SWITCH("", "GPS locked charging", this->gps_locked_charging_switch_);
  LOG_SWITCH("", "GPS locked discharging", this->gps_locked_discharging_switch_);
}

#ifdef USE_ESP32
void JkBmsBle::gattc_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                                   esp_ble_gattc_cb_param_t *param) {
  switch (event) {
    case ESP_GATTC_OPEN_EVT: {
      break;
    }
    case ESP_GATTC_DISCONNECT_EVT: {
      this->node_state = espbt::ClientState::IDLE;
      this->status_notification_received_ = false;
#ifdef USE_TIME
      this->time_synced_ = false;
#endif

      if (this->notify_handle_ != 0) {
        auto status = esp_ble_gattc_unregister_for_notify(this->parent()->get_gattc_if(),
                                                          this->parent()->get_remote_bda(), this->notify_handle_);
        if (status) {
          ESP_LOGW(TAG, "esp_ble_gattc_unregister_for_notify failed, status=%d", status);
        }
      }
      this->notify_handle_ = 0;
      this->char_handle_ = 0;

      this->frame_buffer_.clear();
      // Pending writes belong to the lost connection and must not be sent after a reconnect
      this->command_queue_.reset();
      this->cancel_timeout("command_queue");

      break;
    }
    case ESP_GATTC_SEARCH_CMPL_EVT: {
      auto *chr = this->parent_->get_characteristic(JK_BMS_SERVICE_UUID, JK_BMS_CHARACTERISTIC_UUID);
      if (chr == nullptr) {
        ESP_LOGE(TAG, "[%s] No control service found at device, not an JK BMS..?", this->parent_->address_str());
        break;
      }

      // Services and characteristic of the old BLE module (C8:47:8C:XX:XX:XX)
      //
      // Found device at MAC address [C8:47:8C:F2:7E:03]
      // Attempting BLE connection to c8:47:8c:f2:7e:03
      // Service UUID: 0x1800
      //   start_handle: 0x1  end_handle: 0x9
      //  characteristic 0x2A00, handle 0x3, properties 0xa
      //  characteristic 0x2A01, handle 0x5, properties 0xa
      //  characteristic 0x2A02, handle 0x7, properties 0x2
      //  characteristic 0x2A04, handle 0x9, properties 0x2
      // Service UUID: 0x1801
      //   start_handle: 0xa  end_handle: 0xd
      //  characteristic 0x2A05, handle 0xc, properties 0x22
      // Service UUID: 0xFFE0
      //   start_handle: 0xe  end_handle: 0x13
      //  characteristic 0xFFE2, handle 0x10, properties 0x4
      //  characteristic 0xFFE1, handle 0x12, properties 0x1c
      // Service UUID: 0x180A
      //   start_handle: 0x14  end_handle: 0x26
      //  characteristic 0x2A29, handle 0x16, properties 0x2
      //  characteristic 0x2A24, handle 0x18, properties 0x2
      //  characteristic 0x2A25, handle 0x1a, properties 0x2
      //  characteristic 0x2A27, handle 0x1c, properties 0x2
      //  characteristic 0x2A26, handle 0x1e, properties 0x2
      //  characteristic 0x2A28, handle 0x20, properties 0x2
      //  characteristic 0x2A23, handle 0x22, properties 0x2
      //  characteristic 0x2A2A, handle 0x24, properties 0x2
      //  characteristic 0x2A50, handle 0x26, properties 0x2
      // Service UUID: 0x180F
      //   start_handle: 0x27  end_handle: 0x2a
      //  characteristic 0x2A19, handle 0x29, properties 0x12
      // Service UUID: F000FFC0-0451-4000-B000-000000000000
      //   start_handle: 0x2b  end_handle: 0x33
      //  characteristic F000FFC1-0451-4000-B000-000000000000, handle 0x2d, properties 0x1c
      //  characteristic F000FFC2-0451-4000-B000-000000000000, handle 0x31, properties 0x1c

      // Services and characteristic of the new BLE module (20:21:11:XX:XX:XX)
      //
      // Found device at MAC address [20:21:11:28:18:DD]
      // Attempting BLE connection to 20:21:11:28:18:dd
      // Service UUID: 0xFFE0
      //   start_handle: 0x1  end_handle: 0xffff
      //  characteristic 0xFFE1, handle 0x3, properties 0xc
      //  characteristic 0xFFE1, handle 0x5, properties 0x12
      //    descriptor 0x2902, handle 0x6
      this->char_handle_ = chr->handle;
      this->notify_handle_ = (chr->handle == 0x03) ? 0x05 : chr->handle;

      auto status = esp_ble_gattc_register_for_notify(this->parent()->get_gattc_if(), this->parent()->get_remote_bda(),
                                                      this->notify_handle_);
      if (status) {
        ESP_LOGW(TAG, "esp_ble_gattc_register_for_notify failed, status=%d", status);
      }
      break;
    }
    case ESP_GATTC_REG_FOR_NOTIFY_EVT: {
      this->node_state = espbt::ClientState::ESTABLISHED;
      this->status_notification_received_ = false;
      this->commands_logged_ = false;
#ifdef USE_TIME
      this->time_synced_ = false;
#endif

      ESP_LOGI(TAG, "Request device info");
      this->request_frame_(COMMAND_DEVICE_INFO);

      break;
    }
    case ESP_GATTC_NOTIFY_EVT: {
      if (param->notify.handle != this->notify_handle_)
        break;

      char hex_buf[format_hex_pretty_size(MAX_HEX_DUMP_BYTES)];
      ESP_LOGVV(TAG, "Notification received: %s",
                format_hex_pretty_to(hex_buf, param->notify.value, param->notify.value_len, '.'));

      // Every status ends the wait, a rejection too. The readback armed by the write stays, so the entity publishes the
      // value the BMS kept instead of the rejected one.
      if (auto status = find_acknowledgement(param->notify.value, param->notify.value_len)) {
        if (auto latency = this->command_queue_.on_acknowledgement(millis())) {
          const uint8_t command = this->command_queue_.awaited_command();
          if (*status == ACKNOWLEDGEMENT_STATUS_OK) {
            ESP_LOGD(TAG, "Command 0x%02X acknowledged after %" PRIu32 " ms", command, *latency);
          } else if (*status == ACKNOWLEDGEMENT_STATUS_REJECTED) {
            ESP_LOGW(TAG, "Command 0x%02X rejected by the BMS after %" PRIu32 " ms", command, *latency);
          } else {
            ESP_LOGW(TAG, "Command 0x%02X answered with unknown status 0x%02X after %" PRIu32 " ms", command, *status,
                     *latency);
          }
          this->service_command_queue_();
        }
      }

      this->assemble(param->notify.value, param->notify.value_len);

      break;
    }
    default:
      break;
  }
}

void JkBmsBle::update() {
  this->track_online_status_();
  if (this->node_state != espbt::ClientState::ESTABLISHED) {
    ESP_LOGW(TAG, "[%s] Not connected", this->parent_->address_str());
    return;
  }

  if (!this->status_notification_received_) {
    ESP_LOGI(TAG, "Request status notification");
    this->request_frame_(COMMAND_CELL_INFO);
    return;
  }

  // Retry if the time source wasn't valid yet when the settings frame arrived (e.g. SNTP right after boot)
  this->sync_time_on_connect_();
}

bool JkBmsBle::write_register(uint8_t address, uint32_t value, uint8_t length, uint8_t verify) {
  return this->send_command(CommandQueue::Command::with_value(address, value, length, verify));
}

bool JkBmsBle::write_register_bytes(uint8_t address, const uint8_t *data, size_t size, uint8_t verify) {
  auto command = CommandQueue::Command::with_payload(address, data, size, verify);
  if (!command) {
    ESP_LOGW(TAG, "Payload of command 0x%02X too long: %zu > %zu bytes", address, size, CommandQueue::MAX_PAYLOAD_SIZE);
    return false;
  }
  return this->send_command(*command);
}

bool JkBmsBle::send_command(const CommandQueue::Command &command) {
  if (this->node_state != espbt::ClientState::ESTABLISHED) {
    ESP_LOGW(TAG, "[%s] Not connected, dropping command 0x%02X", this->parent_->address_str(), command.address);
    return false;
  }

  this->command_queue_.enqueue(command);
  return this->service_command_queue_();
}

bool JkBmsBle::request_frame_(uint8_t command) { return this->write_register(command, 0x00000000, 0x00, VERIFY_NONE); }

// Does whatever the command queue has due and arms a single timer for its next deadline. Returns false if a send
// failed.
bool JkBmsBle::service_command_queue_() {
  const uint32_t now = millis();

  if (auto command = this->command_queue_.expire(now)) {
    ESP_LOGD(TAG, "Command 0x%02X not acknowledged within %" PRIu32 " ms", *command,
             CommandQueue::ACKNOWLEDGEMENT_TIMEOUT_MS);
  }

  const uint8_t due = this->command_queue_.take_due_verifications(now);
  if (due & VERIFY_SETTINGS) {
    ESP_LOGD(TAG, "Request settings to verify the last write");
    this->command_queue_.enqueue(CommandQueue::Command::with_value(COMMAND_CELL_INFO, 0x00000000, 0x00, VERIFY_NONE));
  }
  if (due & VERIFY_DEVICE_INFO) {
    ESP_LOGD(TAG, "Request device info to verify the last write");
    this->command_queue_.enqueue(CommandQueue::Command::with_value(COMMAND_DEVICE_INFO, 0x00000000, 0x00, VERIFY_NONE));
  }

  bool sent = true;
  if (auto command = this->command_queue_.next(now))
    sent = this->send_frame_(*command);

  if (auto deadline = this->command_queue_.next_deadline(now)) {
    this->set_timeout("command_queue", *deadline, [this]() { this->service_command_queue_(); });
  } else {
    this->cancel_timeout("command_queue");
  }

  return sent;
}

bool JkBmsBle::send_frame_(const CommandQueue::Command &command) {
  auto frame = build_frame(command);

  char hex_buf[format_hex_pretty_size(MAX_HEX_DUMP_BYTES)];
  ESP_LOGD(TAG, "Write register: %s", format_hex_pretty_to(hex_buf, frame, '.'));
  auto status =
      esp_ble_gattc_write_char(this->parent_->get_gattc_if(), this->parent_->get_conn_id(), this->char_handle_,
                               frame.size(), frame.data(), ESP_GATT_WRITE_TYPE_NO_RSP, ESP_GATT_AUTH_REQ_NONE);

  if (status) {
    ESP_LOGW(TAG, "[%s] esp_ble_gattc_write_char failed, status=%d", this->parent_->address_str(), status);
  }

  return (status == 0);
}

bool JkBmsBle::sync_time() {
#ifdef USE_TIME
  if (this->protocol_version_ == PROTOCOL_VERSION_JK04) {
    ESP_LOGW(TAG, "Can't sync time: not supported by JK04 devices");
    return false;
  }

  if (this->time_id_ == nullptr) {
    ESP_LOGW(TAG, "Can't sync time: no time_id configured");
    return false;
  }

  if (!this->has_clock_) {
    ESP_LOGW(TAG, "Can't sync time: the BMS doesn't report a real-time clock");
    return false;
  }

  ESPTime now = this->time_id_->now();
  if (!now.is_valid()) {
    ESP_LOGW(TAG, "Can't sync time: the time source has no valid time yet");
    return false;
  }

  ESP_LOGI(TAG, "Syncing BMS time to %04d-%02d-%02d %02d:%02d:%02d", now.year, now.month, now.day_of_month, now.hour,
           now.minute, now.second);
  // The clock is not part of the settings frame
  return this->write_register(REGISTER_TIME, encode_time(now.timestamp), 0x04, VERIFY_NONE);
#else
  ESP_LOGW(TAG, "Can't sync time: no time component configured");
  return false;
#endif
}

#else

void JkBmsBle::update() {}

#endif  // USE_ESP32

// Set the BMS clock once per connection, right after the first settings frame (0x01) was received, if the device info
// frame reports a real-time clock
void JkBmsBle::sync_time_on_connect_() {
#if defined(USE_ESP32) && defined(USE_TIME)
  if (this->time_id_ == nullptr || this->time_synced_ || !this->has_clock_ ||
      this->protocol_version_ == PROTOCOL_VERSION_JK04)
    return;

  if (!this->time_id_->now().is_valid()) {
    ESP_LOGD(TAG, "Time sync postponed: the time source has no valid time yet");
    return;
  }

  this->time_synced_ = this->sync_time();
#endif
}

// Like a frame's preamble the acknowledgement may share a notification with other bytes, see assemble(). Other command
// frames (e.g. an echo of a request) are skipped.
optional<uint8_t> JkBmsBle::find_acknowledgement(const uint8_t *data, uint16_t length) {
  const uint8_t *end = data + length;
  for (const uint8_t *frame = std::search(data, end, std::begin(COMMAND_PREAMBLE), std::end(COMMAND_PREAMBLE));
       end - frame >= COMMAND_FRAME_SIZE;
       frame = std::search(frame + 1, end, std::begin(COMMAND_PREAMBLE), std::end(COMMAND_PREAMBLE))) {
    if (frame[4] == ACKNOWLEDGEMENT_REGISTER && frame[5] == 1 && has_valid_checksum(frame, COMMAND_FRAME_SIZE))
      return frame[6];
  }
  return {};
}

std::array<uint8_t, 20> JkBmsBle::build_frame(uint8_t address, uint32_t value, uint8_t length) {
  return build_frame(CommandQueue::Command::with_value(address, value, length, VERIFY_NONE));
}

std::array<uint8_t, 20> JkBmsBle::build_frame(const CommandQueue::Command &command) {
  std::array<uint8_t, COMMAND_FRAME_SIZE> frame{};
  std::copy(std::begin(COMMAND_PREAMBLE), std::end(COMMAND_PREAMBLE), frame.begin());
  frame[4] = command.address;  // holding register
  frame[5] = command.length;   // size of the value in byte
  std::copy(command.payload.begin(), command.payload.end(), frame.begin() + 6);
  frame[19] = crc(frame.data(), frame.size() - 1);
  return frame;
}

uint32_t JkBmsBle::encode_time(time_t utc) {
  int64_t seconds = (int64_t) utc - JK_TIME_EPOCH;
  if (seconds < 0)
    return 0;
  if (seconds > UINT32_MAX)
    return UINT32_MAX;
  return (uint32_t) seconds;
}

time_t JkBmsBle::decode_time(uint32_t value) { return (time_t) ((int64_t) value + JK_TIME_EPOCH); }

optional<float> JkBmsBle::calculate_jk04_vref(float voltage, float vref, float measured_voltage) {
  if (!std::isfinite(vref) || !std::isfinite(measured_voltage) || measured_voltage <= 0.0f)
    return {};
  const float new_vref = voltage * vref / measured_voltage;
  if (new_vref < JK04_ADC_VREF_MIN || new_vref > JK04_ADC_VREF_MAX)
    return {};
  return new_vref;
}

optional<float> JkBmsBle::jk04_vref_for_battery_voltage(float voltage) {
  auto vref = calculate_jk04_vref(voltage, this->jk04_adc_vref_, this->jk04_battery_voltage_);
  if (vref.has_value())
    return vref;
  if (!std::isfinite(this->jk04_adc_vref_) || !std::isfinite(this->jk04_battery_voltage_)) {
    ESP_LOGW(TAG, "Voltage calibration needs a settings and a cell info frame first");
  } else {
    ESP_LOGW(TAG, "Voltage calibration to %.2f V out of range (%.2f...%.2f V)", voltage,
             JK04_ADC_VREF_MIN * this->jk04_battery_voltage_ / this->jk04_adc_vref_,
             JK04_ADC_VREF_MAX * this->jk04_battery_voltage_ / this->jk04_adc_vref_);
  }
  return {};
}

uint32_t JkBmsBle::encode_jk04_payload(float value, uint8_t len, float factor) {
  if (len == 4) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
  }
  return (uint32_t) (int32_t) (value * factor);
}

// Notifications carry more than frames: the BMS sends "AT\r\n" several times per second and acknowledges every command
// with a 20 byte frame starting with 0xAA 0x55 0x90 0xEB. The BLE module packs whatever it has buffered into one
// notification, so these bytes may also sit right in front of a frame's preamble or behind its end, and the end of one
// frame may share a notification with the start of the next. Only bytes from a preamble on are collected; everything
// outside of a frame is dropped.
void JkBmsBle::assemble(const uint8_t *data, uint16_t length) {
  static const uint8_t PREAMBLE[4] = {0x55, 0xAA, 0xEB, 0x90};
  const uint8_t *preamble = std::search(data, data + length, std::begin(PREAMBLE), std::end(PREAMBLE));

  // The bytes in front of a preamble (all bytes if there is none) belong to the frame in progress
  if (preamble != data) {
    if (this->frame_buffer_.empty()) {
      ESP_LOGV(TAG, "Dropping %u bytes outside of a frame", (unsigned) (preamble - data));
    } else {
      this->frame_buffer_.insert(this->frame_buffer_.end(), data, preamble);
      this->decode_frame_buffer_();
    }
  }

  if (preamble == data + length)
    return;

  // A preamble starts a new frame, wherever it is within the notification. A frame still in progress is incomplete.
  if (!this->frame_buffer_.empty()) {
    ESP_LOGV(TAG, "Dropping an incomplete frame of %zu bytes", this->frame_buffer_.size());
  }
  this->frame_buffer_.assign(preamble, data + length);
  this->decode_frame_buffer_();
}

// Decodes the frame buffer once it holds a whole frame. The buffer is cleared afterwards, so it never grows beyond
// 300 bytes plus one notification and keeps its capacity: no allocation per frame.
void JkBmsBle::decode_frame_buffer_() {
  if (this->frame_buffer_.size() < MIN_RESPONSE_SIZE)
    return;

  const uint8_t *raw = &this->frame_buffer_[0];
  // Even if the frame is 320 bytes long the CRC is at position 300 in front of 0xAA 0x55 0x90 0xEB
  const uint16_t frame_size = 300;  // this->frame_buffer_.size();

  if (!has_valid_checksum(raw, frame_size)) {
    ESP_LOGW(TAG, "CRC check failed! 0x%02X != 0x%02X", crc(raw, frame_size - 1), raw[frame_size - 1]);
    this->frame_buffer_.clear();
    return;
  }

  this->decode_(this->frame_buffer_);
  this->frame_buffer_.clear();
}

void JkBmsBle::decode_(const std::vector<uint8_t> &data) {
  this->reset_online_status_tracker_();

  uint8_t frame_type = data[4];
  switch (frame_type) {
    case 0x01:
      if (this->protocol_version_ == PROTOCOL_VERSION_JK04) {
        this->decode_jk04_settings_(data);
      } else {
        this->decode_jk02_settings_(data);
      }
      this->sync_time_on_connect_();
      break;
    case 0x02:
      // Set before the decoders, which return early if the frame is throttled
      this->status_notification_received_ = true;
      if (this->protocol_version_ == PROTOCOL_VERSION_JK04) {
        this->decode_jk04_cell_info_(data);
      } else {
        this->decode_jk02_cell_info_(data);
      }
      break;
    case 0x03:
      this->decode_device_info_(data);
      break;
    case 0x05:
      this->decode_logbook_(data);
      break;
    default:
      ESP_LOGW(TAG, "Unsupported message type (0x%02X)", data[4]);
  }
}

void JkBmsBle::decode_jk02_cell_info_(const std::vector<uint8_t> &data) {
  auto jk_get_16bit = [&](size_t i) -> uint16_t { return (uint16_t(data[i + 1]) << 8) | (uint16_t(data[i + 0]) << 0); };
  auto jk_get_32bit = [&](size_t i) -> uint32_t {
    return (uint32_t(jk_get_16bit(i + 2)) << 16) | (uint32_t(jk_get_16bit(i + 0)) << 0);
  };

  const uint32_t now = millis();
  if (this->last_cell_info_ != 0 && now - this->last_cell_info_ < this->throttle_) {
    return;
  }
  this->last_cell_info_ = now;

  uint8_t frame_version = FRAME_VERSION_JK02_24S;
  uint8_t offset = 0;
  if (this->protocol_version_ == PROTOCOL_VERSION_JK02_32S) {
    frame_version = FRAME_VERSION_JK02_32S;
    offset = 16;
  }

  ESP_LOGI(TAG, "Cell info frame (version %d, %zu bytes) received", frame_version, data.size());
  log_hex_chunked(TAG, data.data(), data.size());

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
  uint8_t cells = 24 + (offset / 2);
  uint8_t cells_enabled = 0;
  float min_cell_voltage = 100.0f;
  float max_cell_voltage = -100.0f;
  float average_cell_voltage = 0.0f;
  uint8_t min_voltage_cell = 0;
  uint8_t max_voltage_cell = 0;
  for (uint8_t i = 0; i < cells; i++) {
    float cell_voltage = (float) jk_get_16bit(i * 2 + 6) * 0.001f;
    float cell_resistance = (float) jk_get_16bit(i * 2 + 64 + offset) * 0.001f;
    if (cell_voltage > 0) {
      average_cell_voltage = average_cell_voltage + cell_voltage;
      cells_enabled++;
    }
    if (cell_voltage > 0 && cell_voltage < min_cell_voltage) {
      min_cell_voltage = cell_voltage;
      min_voltage_cell = i + 1;
    }
    if (cell_voltage > max_cell_voltage) {
      max_cell_voltage = cell_voltage;
      max_voltage_cell = i + 1;
    }
    this->publish_state_(this->cells_[i].cell_voltage_sensor_, cell_voltage);
    this->publish_state_(this->cells_[i].cell_resistance_sensor_, cell_resistance);
  }
  average_cell_voltage = average_cell_voltage / cells_enabled;

  this->publish_state_(this->min_cell_voltage_sensor_, min_cell_voltage);
  this->publish_state_(this->max_cell_voltage_sensor_, max_cell_voltage);
  this->publish_state_(this->max_voltage_cell_sensor_, (float) max_voltage_cell);
  this->publish_state_(this->min_voltage_cell_sensor_, (float) min_voltage_cell);
  this->publish_state_(this->delta_cell_voltage_sensor_, max_cell_voltage - min_cell_voltage);
  this->publish_state_(this->average_cell_voltage_sensor_, average_cell_voltage);

  // 54    4   0xFF 0xFF 0x00 0x00    Enabled cells bitmask
  //           0x0F 0x00 0x00 0x00    4 cells enabled
  //           0xFF 0x00 0x00 0x00    8 cells enabled
  //           0xFF 0x0F 0x00 0x00    12 cells enabled
  //           0xFF 0x1F 0x00 0x00    13 cells enabled
  //           0xFF 0xFF 0x00 0x00    16 cells enabled
  //           0xFF 0xFF 0xFF 0x00    24 cells enabled
  //           0xFF 0xFF 0xFF 0xFF    32 cells enabled
  ESP_LOGV(TAG, "Enabled cells bitmask: 0x%02X 0x%02X 0x%02X 0x%02X", data[54 + offset], data[55 + offset],
           data[56 + offset], data[57 + offset]);

  // 58    2   0x00 0x0D              Average Cell Voltage  0.001        V
  // this->publish_state_(this->average_cell_voltage_sensor_, (float) jk_get_16bit(58 + offset) * 0.001f);

  // 60    2   0x00 0x00              Delta Cell Voltage    0.001        V
  // this->publish_state_(this->delta_cell_voltage_sensor_, (float) jk_get_16bit(60 + offset) * 0.001f);

  // 62    1   0x00                   Max voltage cell      1
  // this->publish_state_(this->max_voltage_cell_sensor_, (float) data[62 + offset] + 1);

  // 63    1   0x00                   Min voltage cell      1
  // this->publish_state_(this->min_voltage_cell_sensor_, (float) data[63 + offset] + 1);

  // 64    2   0x9D 0x01              Resistance Cell 01    0.001        Ohm
  // 66    2   0x96 0x01              Resistance Cell 02    0.001        Ohm
  // 68    2   0x8C 0x01              Resistance Cell 03    0.001        Ohm
  // ...
  // 110   2   0x00 0x00              Resistance Cell 24    0.001        Ohm

  offset = offset * 2;

  // 112   2   0x00 0x00              Unknown112
  if (frame_version == FRAME_VERSION_JK02_32S) {
    this->publish_temperature_(this->mosfet_temperature_sensor_, (int16_t) jk_get_16bit(112 + offset));
  } else {
    ESP_LOGD(TAG, "Unknown112: 0x%02X 0x%02X", data[112 + offset], data[113 + offset]);
  }

  // 114   4   0x00 0x00 0x00 0x00    Wire resistance warning bitmask (each bit indicates a warning per cell / wire)
  if (frame_version == FRAME_VERSION_JK02_32S) {
    char wire_hex[bitmask_hex_size(4)];
    this->publish_state_(this->wire_resistance_warning_bitmask_hex_text_sensor_,
                         format_bitmask_hex<4>(wire_hex, data.data() + 114 + offset));
  }

  // 118   4   0x03 0xD0 0x00 0x00    Battery voltage       0.001        V
  float total_voltage = (float) jk_get_32bit(118 + offset) * 0.001f;
  this->publish_state_(this->total_voltage_sensor_, total_voltage);

  // 122   4   0x00 0x00 0x00 0x00    Battery power         0.001        W
  // 126   4   0x00 0x00 0x00 0x00    Charge current        0.001        A
  float current = (float) ((int32_t) jk_get_32bit(126 + offset)) * 0.001f;
  this->publish_state_(this->current_sensor_, current);

  // Don't use byte 122 because it's unsigned
  // float power = (float) ((int32_t) jk_get_32bit(122 + offset)) * 0.001f;
  float power = total_voltage * current;
  this->publish_state_(this->power_sensor_, power);
  this->publish_state_(this->charging_power_sensor_, std::max(0.0f, power));               // 500W vs 0W -> 500W
  this->publish_state_(this->discharging_power_sensor_, std::abs(std::min(0.0f, power)));  // -500W vs 0W -> 500W

  // 130   2   0xBE 0x00              Temperature Sensor 1  0.1          °C
  this->publish_temperature_(this->temperatures_[0].temperature_sensor_, (int16_t) jk_get_16bit(130 + offset));

  // 132   2   0xBF 0x00              Temperature Sensor 2  0.1          °C
  this->publish_temperature_(this->temperatures_[1].temperature_sensor_, (int16_t) jk_get_16bit(132 + offset));

  // 134   2   0xD2 0x00              MOS Temperature       0.1          °C
  if (frame_version == FRAME_VERSION_JK02_32S) {
    // 166-169: errors bitmask, little-endian 32-bit
    uint32_t raw_errors_bitmask = jk_get_32bit(134 + offset);
    char errors_hex[bitmask_hex_size(4)];
    this->publish_state_(this->errors_bitmask_hex_text_sensor_, format_bitmask_hex(errors_hex, raw_errors_bitmask));
    this->publish_state_(this->errors_text_sensor_,
                         this->error_bits_to_string_(raw_errors_bitmask, this->errors_jk02_table_, 32));
  } else {
    this->publish_temperature_(this->mosfet_temperature_sensor_, (int16_t) jk_get_16bit(134 + offset));
  }

  // 136-137: errors bitmask (JK02_24S only), little-endian 16-bit
  // JK02_32S extends this to 32 bits at offset 134; the upper 16 bits are not available here.
  if (frame_version != FRAME_VERSION_JK02_32S) {
    uint32_t raw_errors_bitmask = jk_get_16bit(136 + offset);
    char errors_hex[bitmask_hex_size(4)];
    this->publish_state_(this->errors_bitmask_hex_text_sensor_, format_bitmask_hex(errors_hex, raw_errors_bitmask));
    this->publish_state_(this->errors_text_sensor_,
                         this->error_bits_to_string_(raw_errors_bitmask, this->errors_jk02_table_, 16));
  }

  // 138   2   0x00 0x00              Balance current      0.001         A
  this->publish_state_(this->balancing_current_sensor_, (float) ((int16_t) jk_get_16bit(138 + offset)) * 0.001f);

  // 140   1   0x00                   Balancing action                   0x00: Off
  //                                                                     0x01: Charging balancer
  //                                                                     0x02: Discharging balancer
  this->publish_state_(this->balancer_status_bitmask_sensor_, (data[140 + offset]));
  this->publish_state_(this->balancing_binary_sensor_, (data[140 + offset] != 0x00));
  this->publish_state_(this->balancer_status_text_sensor_, balancer_status_to_string(data[140 + offset]));
  ESP_LOGD(TAG, "Balancing indicator (legacy): %s", YESNO(data[140 + offset] != 0x00));

  // 141   1   0x54                   State of charge in   1.0           %
  this->publish_state_(this->state_of_charge_sensor_, (float) data[141 + offset]);

  // 142   4   0x8E 0x0B 0x01 0x00    Capacity_Remain      0.001         Ah
  this->publish_state_(this->capacity_remaining_sensor_, (float) jk_get_32bit(142 + offset) * 0.001f);

  // 146   4   0x68 0x3C 0x01 0x00    Nominal_Capacity     0.001         Ah
  this->publish_state_(this->full_charge_capacity_sensor_, (float) jk_get_32bit(146 + offset) * 0.001f);

  // 150   4   0x00 0x00 0x00 0x00    Cycle_Count          1.0
  this->publish_state_(this->charging_cycles_sensor_, (float) jk_get_32bit(150 + offset));

  // 154   4   0x3D 0x04 0x00 0x00    Cycle_Capacity       0.001         Ah
  this->publish_state_(this->total_charging_cycle_capacity_sensor_, (float) jk_get_32bit(154 + offset) * 0.001f);

  // 158   1   0x64                   SOH                  1.0           %
  this->publish_state_(this->state_of_health_sensor_, (float) data[158 + offset]);

  // 159   1   0x00                   Precharging                                  0x00: off, 0x01: on
  this->publish_state_(this->precharging_binary_sensor_, (bool) data[159 + offset]);

  // 160   2   0x79 0x04              User alarm
  ESP_LOGD(TAG, "User alarm: 0x%02X 0x%02X (always 0xC5 0x09?)", data[160 + offset], data[161 + offset]);

  // 162   4   0xCA 0x03 0x10 0x00    Total runtime in seconds           s
  this->publish_state_(this->total_runtime_sensor_, (float) jk_get_32bit(162 + offset));
  this->publish_state_(this->total_runtime_formatted_text_sensor_, format_total_runtime_(jk_get_32bit(162 + offset)));

  // 166   1   0x01                   Charging mosfet enabled                      0x00: off, 0x01: on
  this->publish_state_(this->charging_binary_sensor_, (bool) data[166 + offset]);

  // 167   1   0x01                   Discharging mosfet enabled                   0x00: off, 0x01: on
  this->publish_state_(this->discharging_binary_sensor_, (bool) data[167 + offset]);

  // 168   2   0x00 0x00              User alarm 2
  ESP_LOGD(TAG, "User alarm 2: 0x%04X", jk_get_16bit(168 + offset));

  ESP_LOGD(TAG, "Discharge overcurrent protection release timer: %d", jk_get_16bit(170 + offset));
  ESP_LOGD(TAG, "Discharge short circuit protection release timer: %d", jk_get_16bit(172 + offset));
  ESP_LOGD(TAG, "Charge overcurrent protection release timer: %d", jk_get_16bit(174 + offset));
  ESP_LOGD(TAG, "Charge short circuit protection release timer: %d", jk_get_16bit(176 + offset));
  ESP_LOGD(TAG, "Undervoltage protection release timer: %d", jk_get_16bit(178 + offset));
  ESP_LOGD(TAG, "Overvoltage protection release timer: %d", jk_get_16bit(180 + offset));
  ESP_LOGD(TAG, "Temperature sensor presence bitmask: 0x%02X", data[182 + offset]);
  // Bit set = sensor present (the official docs call it "absent", but real hardware shows the opposite)
  // Unused inputs report 1 as well, so bit3-5 don't indicate an installed sensor
  // bit0: Mosfet temperature sensor
  // bit1: Temperature sensor 1
  // bit2: Temperature sensor 2
  // bit3: Temperature sensor 3
  // bit4: Temperature sensor 4
  // bit5: Temperature sensor 5

  ESP_LOGD(TAG, "Heating: %s", ONOFF((bool) data[183 + offset]));
  this->publish_state_(this->heating_binary_sensor_, (bool) data[183 + offset]);

  ESP_LOGD(TAG, "Time emergency: %d s", jk_get_16bit(186 + offset));
  ESP_LOGD(TAG, "Discharge current correction factor: %d", jk_get_16bit(188 + offset));
  ESP_LOGD(TAG, "Charging current sensor voltage: %.3f", jk_get_16bit(190 + offset) * 0.001f);
  ESP_LOGD(TAG, "Discharging current sensor voltage: %.3f", jk_get_16bit(192 + offset) * 0.001f);
  // 194+32  4   0x51 0x97 0x3F 0x40    Battery voltage correction factor (IEEE 754 float)
  ESP_LOGD(TAG, "Battery voltage correction factor: %f", ieee_float_(jk_get_32bit(194 + offset)));

  // 202+32   2   0x30 0x14              Battery voltage       0.01         V
  ESP_LOGD(TAG, "Battery voltage: %.2f V", (float) jk_get_16bit(202 + offset) * 0.01f);
  ESP_LOGD(TAG, "Heating current: %.3f A", (float) ((int16_t) jk_get_16bit(204 + offset)) * 0.001f);
  this->publish_state_(this->heating_current_sensor_, (float) ((int16_t) jk_get_16bit(204 + offset)) * 0.001f);

  ESP_LOGD(TAG, "Charger Plugged: %s", ONOFF((bool) data[213 + offset]));
  this->publish_state_(this->smart_sleep_countdown_sensor_, (float) jk_get_32bit(238 + offset));
  ESP_LOGD(TAG, "PCL Module State: %s", ONOFF((bool) data[242 + offset]));

  if (frame_version == FRAME_VERSION_JK02_32S) {
    // 249+32   1   0x02                   Switch status bitmask                        0x00: all off
    //                                                                                  0x01: LCD buzzer alarm on
    //                                                                                  0x02: DRY1 on
    //                                                                                  0x04: DRY2 on
    this->publish_state_(this->lcd_buzzer_alarm_binary_sensor_, check_bit_(data[249 + offset], 1));
    this->publish_state_(this->dry_contact_1_binary_sensor_, check_bit_(data[249 + offset], 2));
    this->publish_state_(this->dry_contact_2_binary_sensor_, check_bit_(data[249 + offset], 4));

    // 213+32   1   0x00                   Charger plugged                              0x00: off, 0x01: on
    this->publish_state_(this->charger_plugged_binary_sensor_, (bool) data[213 + offset]);

    // 242+32   1   0x00                   PCL module (current limiter) active          0x00: off, 0x01: on
    this->publish_state_(this->pcl_module_binary_sensor_, (bool) data[242 + offset]);

    uint16_t raw_emergency_time_countdown = jk_get_16bit(186 + offset);
    ESP_LOGI(TAG, "Emergency switch: %s", ONOFF(raw_emergency_time_countdown > 0));
    this->publish_state_(this->emergency_switch_, raw_emergency_time_countdown > 0);
    this->publish_state_(this->emergency_time_countdown_sensor_, (float) raw_emergency_time_countdown * 1.0f);

    // 170+32  2   0x00 0x00              Discharge OCP recovery countdown     s
    // 172+32  2   0x00 0x00              Discharge SCP recovery countdown     s
    // 174+32  2   0x00 0x00              Charge OCP recovery countdown        s
    // 176+32  2   0x00 0x00              Charge SCP recovery countdown        s
    // 178+32  2   0x00 0x00              Cell UVP recovery countdown          s
    // 180+32  2   0x00 0x00              Cell OVP recovery countdown          s
    this->publish_state_(this->discharge_overcurrent_protection_recovery_countdown_sensor_,
                         (float) jk_get_16bit(170 + offset));
    this->publish_state_(this->discharge_short_circuit_protection_recovery_countdown_sensor_,
                         (float) jk_get_16bit(172 + offset));
    this->publish_state_(this->charge_overcurrent_protection_recovery_countdown_sensor_,
                         (float) jk_get_16bit(174 + offset));
    this->publish_state_(this->charge_short_circuit_protection_recovery_countdown_sensor_,
                         (float) jk_get_16bit(176 + offset));
    this->publish_state_(this->cell_undervoltage_protection_recovery_countdown_sensor_,
                         (float) jk_get_16bit(178 + offset));
    this->publish_state_(this->cell_overvoltage_protection_recovery_countdown_sensor_,
                         (float) jk_get_16bit(180 + offset));

    this->publish_temperature_(this->temperatures_[4].temperature_sensor_, (int16_t) jk_get_16bit(222 + offset));
    this->publish_temperature_(this->temperatures_[3].temperature_sensor_, (int16_t) jk_get_16bit(224 + offset));
    this->publish_temperature_(this->temperatures_[2].temperature_sensor_, (int16_t) jk_get_16bit(226 + offset));

    // 230+32  4   0x3A 0xC9 0xFB 0x0C    BMS clock            s since 2020-01-01 00:00:00 UTC+8
    uint32_t raw_device_time = jk_get_32bit(230 + offset);
    if (raw_device_time != 0) {
      this->publish_state_(this->device_time_text_sensor_,
                           ESPTime::from_epoch_local(decode_time(raw_device_time)).strftime("%Y-%m-%d %H:%M:%S"));
    }

    // 234+32  4   0x3E 0x00 0x00 0x00    Detail log count     1
    this->publish_state_(this->detail_log_entry_count_sensor_, (float) jk_get_32bit(234 + offset));

    // 243+32  1   0x00                   Battery type code    0=LFP, 1=Li-ion, 2=LTO
    this->publish_state_(this->battery_type_id_sensor_, (float) data[243 + offset]);
    this->publish_state_(this->battery_type_text_sensor_, this->battery_type_id_to_string_(data[243 + offset]));

    // 246+32  2   0x00 0x00              Charge status time
    this->publish_state_(this->charge_status_time_elapsed_sensor_, (float) jk_get_16bit(246 + offset));

    // 248+32  1   0x00                   Charge status                                0x00: Bulk
    //                                                                                 0x01: Absorption
    //                                                                                 0x02: Float
    this->publish_state_(this->charge_status_id_sensor_, (float) data[248 + offset]);
    this->publish_state_(this->charge_status_text_sensor_, this->charge_status_id_to_string_(data[248 + offset]));
  }

  // 299   1   0xCD                   CRC
}

void JkBmsBle::decode_jk04_cell_info_(const std::vector<uint8_t> &data) {
  auto jk_get_16bit = [&](size_t i) -> uint16_t { return (uint16_t(data[i + 1]) << 8) | (uint16_t(data[i + 0]) << 0); };
  auto jk_get_32bit = [&](size_t i) -> uint32_t {
    return (uint32_t(jk_get_16bit(i + 2)) << 16) | (uint32_t(jk_get_16bit(i + 0)) << 0);
  };

  const uint32_t now = millis();
  if (this->last_cell_info_ != 0 && now - this->last_cell_info_ < this->throttle_) {
    return;
  }
  this->last_cell_info_ = now;

  ESP_LOGI(TAG, "Cell info frame (JK04, %zu bytes) received", data.size());
  log_hex_chunked(TAG, data.data(), data.size());

  // 0x55 0xAA 0xEB 0x90 0x02 0x4B 0xC0 0x61 0x56 0x40 0x1F 0xAA 0x56 0x40 0xFF 0x91 0x56 0x40 0xFF 0x91 0x56 0x40 0x1F
  // 0xAA 0x56 0x40 0xFF 0x91 0x56 0x40 0xFF 0x91 0x56 0x40 0xFF 0x91 0x56 0x40 0x1F 0xAA 0x56 0x40 0xFF 0x91 0x56 0x40
  // 0xFF 0x91 0x56 0x40 0xFF 0x91 0x56 0x40 0xFF 0x91 0x56 0x40 0x1F 0xAA 0x56 0x40 0xE0 0x79 0x56 0x40 0xE0 0x79 0x56
  // 0x40 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x7C 0x1D 0x23 0x3E 0x1B 0xEB 0x08 0x3E 0x56 0xCE 0x14 0x3E 0x4D
  // 0x9B 0x15 0x3E 0xE0 0xDB 0xCD 0x3D 0x72 0x33 0xCD 0x3D 0x94 0x88 0x01 0x3E 0x5E 0x1E 0xEA 0x3D 0xE5 0x17 0xCD 0x3D
  // 0xE3 0xBB 0xD7 0x3D 0xF5 0x44 0xD2 0x3D 0xBE 0x7C 0x01 0x3E 0x27 0xB6 0x00 0x3E 0xDA 0xB5 0xFC 0x3D 0x6B 0x51 0xF8
  // 0x3D 0xA2 0x93 0xF3 0x3D 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x03 0x95 0x56 0x40 0x00
  // 0xBE 0x90 0x3B 0x00 0x00 0x00 0x00 0xFF 0xFF 0x00 0x00 0x01 0x00 0x00 0x01 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x66 0xA0 0xD2 0x4A 0x40 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x01 0x01 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x53 0x96 0x1C 0x00 0x00 0x00 0x00 0x00 0x00 0x48 0x22 0x40 0x00
  // 0x13
  //
  // Byte Len  Payload                Content              Coeff.      Unit        Example value
  // 0     4   0x55 0xAA 0xEB 0x90    Header
  // 4     1   0x02                   Frame type
  // 5     1   0x4B                   Frame counter
  // 6     4   0xC0 0x61 0x56 0x40    Cell voltage 1                     V
  // 10    4   0x1F 0xAA 0x56 0x40    Cell voltage 2                     V
  // 14    4   0xFF 0x91 0x56 0x40    Cell voltage 3                     V
  // 18    4   0xFF 0x91 0x56 0x40    Cell voltage 4                     V
  // 22    4   0x1F 0xAA 0x56 0x40    Cell voltage 5                     V
  // 26    4   0xFF 0x91 0x56 0x40    Cell voltage 6                     V
  // 30    4   0xFF 0x91 0x56 0x40    Cell voltage 7                     V
  // 34    4   0xFF 0x91 0x56 0x40    Cell voltage 8                     V
  // 38    4   0x1F 0xAA 0x56 0x40    Cell voltage 9                     V
  // 42    4   0xFF 0x91 0x56 0x40    Cell voltage 10                    V
  // 46    4   0xFF 0x91 0x56 0x40    Cell voltage 11                    V
  // 50    4   0xFF 0x91 0x56 0x40    Cell voltage 12                    V
  // 54    4   0xFF 0x91 0x56 0x40    Cell voltage 13                    V
  // 58    4   0x1F 0xAA 0x56 0x40    Cell voltage 14                    V
  // 62    4   0xE0 0x79 0x56 0x40    Cell voltage 15                    V
  // 66    4   0xE0 0x79 0x56 0x40    Cell voltage 16                    V
  // 70    4   0x00 0x00 0x00 0x00    Cell voltage 17                    V
  // 74    4   0x00 0x00 0x00 0x00    Cell voltage 18                    V
  // 78    4   0x00 0x00 0x00 0x00    Cell voltage 19                    V
  // 82    4   0x00 0x00 0x00 0x00    Cell voltage 20                    V
  // 86    4   0x00 0x00 0x00 0x00    Cell voltage 21                    V
  // 90    4   0x00 0x00 0x00 0x00    Cell voltage 22                    V
  // 94    4   0x00 0x00 0x00 0x00    Cell voltage 23                    V
  // 98    4   0x00 0x00 0x00 0x00    Cell voltage 24                    V
  // 102   4   0x7C 0x1D 0x23 0x3E    Cell resistance 1                  Ohm
  // 106   4   0x1B 0xEB 0x08 0x3E    Cell resistance 2                  Ohm
  // 110   4   0x56 0xCE 0x14 0x3E    Cell resistance 3                  Ohm
  // 114   4   0x4D 0x9B 0x15 0x3E    Cell resistance 4                  Ohm
  // 118   4   0xE0 0xDB 0xCD 0x3D    Cell resistance 5                  Ohm
  // 122   4   0x72 0x33 0xCD 0x3D    Cell resistance 6                  Ohm
  // 126   4   0x94 0x88 0x01 0x3E    Cell resistance 7                  Ohm
  // 130   4   0x5E 0x1E 0xEA 0x3D    Cell resistance 8                  Ohm
  // 134   4   0xE5 0x17 0xCD 0x3D    Cell resistance 9                  Ohm
  // 138   4   0xE3 0xBB 0xD7 0x3D    Cell resistance 10                 Ohm
  // 142   4   0xF5 0x44 0xD2 0x3D    Cell resistance 11                 Ohm
  // 146   4   0xBE 0x7C 0x01 0x3E    Cell resistance 12                 Ohm
  // 150   4   0x27 0xB6 0x00 0x3E    Cell resistance 13                 Ohm
  // 154   4   0xDA 0xB5 0xFC 0x3D    Cell resistance 14                 Ohm
  // 158   4   0x6B 0x51 0xF8 0x3D    Cell resistance 15                 Ohm
  // 162   4   0xA2 0x93 0xF3 0x3D    Cell resistance 16                 Ohm
  // 166   4   0x00 0x00 0x00 0x00    Cell resistance 17                 Ohm
  // 170   4   0x00 0x00 0x00 0x00    Cell resistance 18                 Ohm
  // 174   4   0x00 0x00 0x00 0x00    Cell resistance 19                 Ohm
  // 178   4   0x00 0x00 0x00 0x00    Cell resistance 20                 Ohm
  // 182   4   0x00 0x00 0x00 0x00    Cell resistance 21                 Ohm
  // 186   4   0x00 0x00 0x00 0x00    Cell resistance 22                 Ohm
  // 190   4   0x00 0x00 0x00 0x00    Cell resistance 23                 Ohm
  // 194   4   0x00 0x00 0x00 0x00    Cell resistance 24                 Ohm
  // 198   4   0x00 0x00 0x00 0x00    Cell resistance 25                 Ohm
  //                                  https://github.com/jblance/mpp-solar/issues/98#issuecomment-823701486
  uint8_t cells = 24;
  uint8_t cells_enabled = 0;
  float min_cell_voltage = 100.0f;
  float max_cell_voltage = -100.0f;
  float average_cell_voltage = 0.0f;
  float total_voltage = 0.0f;
  uint8_t min_voltage_cell = 0;
  uint8_t max_voltage_cell = 0;
  for (uint8_t i = 0; i < cells; i++) {
    float cell_voltage = (float) ieee_float_(jk_get_32bit(i * 4 + 6));
    float cell_resistance = (float) ieee_float_(jk_get_32bit(i * 4 + 102));
    total_voltage = total_voltage + cell_voltage;
    if (cell_voltage > 0) {
      average_cell_voltage = average_cell_voltage + cell_voltage;
      cells_enabled++;
    }
    if (cell_voltage > 0 && cell_voltage < min_cell_voltage) {
      min_cell_voltage = cell_voltage;
      min_voltage_cell = i + 1;
    }
    if (cell_voltage > max_cell_voltage) {
      max_cell_voltage = cell_voltage;
      max_voltage_cell = i + 1;
    }
    this->publish_state_(this->cells_[i].cell_voltage_sensor_, cell_voltage);
    this->publish_state_(this->cells_[i].cell_resistance_sensor_, cell_resistance);
  }
  average_cell_voltage = average_cell_voltage / cells_enabled;

  this->publish_state_(this->min_cell_voltage_sensor_, min_cell_voltage);
  this->publish_state_(this->max_cell_voltage_sensor_, max_cell_voltage);
  this->publish_state_(this->min_voltage_cell_sensor_, (float) min_voltage_cell);
  this->publish_state_(this->max_voltage_cell_sensor_, (float) max_voltage_cell);
  this->publish_state_(this->delta_cell_voltage_sensor_, max_cell_voltage - min_cell_voltage);
  this->publish_state_(this->average_cell_voltage_sensor_, average_cell_voltage);
  this->publish_state_(this->total_voltage_sensor_, total_voltage);

  // 202   4   0x03 0x95 0x56 0x40    Average Cell Voltage               V
  // this->publish_state_(this->average_cell_voltage_sensor_, (float) ieee_float_(jk_get_32bit(202)));

  // 206   4   0x00 0xBE 0x90 0x3B    Delta Cell Voltage                 V
  // this->publish_state_(this->delta_cell_voltage_sensor_, (float) ieee_float_(jk_get_32bit(206)));

  // 210   4   0x00 0x00 0x00 0x00    Wire resistance warning bitmask (each bit indicates a warning per cell / wire)
  char wire_hex[bitmask_hex_size(4)];
  this->publish_state_(this->wire_resistance_warning_bitmask_hex_text_sensor_,
                       format_bitmask_hex<4>(wire_hex, data.data() + 210));

  // 214   4   0xFF 0xFF 0x00 0x00    Enabled cells bitmask
  ESP_LOGD(TAG, "Enabled cells bitmask: 0x%02X 0x%02X 0x%02X 0x%02X", data[214], data[215], data[216], data[217]);

  // 218   1   0x01                   Cell discharged while discharge balancing (0-based, highest cell)
  // 219   1   0x00                   Cell charged while charge balancing (0-based, lowest cell)
  // Only the index of the active balancing direction is current
  ESP_LOGD(TAG, "Balancer cells: discharging %d, charging %d", data[218] + 1, data[219] + 1);

  // 220   1   0x00                  Blink cells (0x00: Off, 0x01: Charging balancer, 0x02: Discharging balancer)
  bool balancing = (data[220] != 0x00);
  this->publish_state_(this->balancing_binary_sensor_, balancing);
  this->publish_state_(this->balancer_status_bitmask_sensor_, (float) data[220]);
  this->publish_state_(this->balancer_status_text_sensor_, balancer_status_to_string(data[220]));

  // 221   1   0x01                  MOSFET status (bit 0: charging, bit 1: discharging)
  ESP_LOGD(TAG, "Charging MOSFET: %s, discharging MOSFET: %s", ONOFF(check_bit_(data[221], 0x01)),
           ONOFF(check_bit_(data[221], 0x02)));

  // 222   4   0x00 0x00 0x00 0x00    Balancing current
  this->publish_state_(this->balancing_current_sensor_, (float) ieee_float_(jk_get_32bit(222)));

  // 226   4   0x00 0x00 0x00 0x00    Unknown226
  ESP_LOGD(TAG, "Unknown226: 0x%02X 0x%02X 0x%02X 0x%02X (always 0x00 0x00 0x00 0x00?)", data[226], data[227],
           data[228], data[229]);

  // 230   8   0x00 0x00 0x00 0x66 0xA0 0xD2 0x4A 0x40    Battery voltage (IEEE 754 double)  V
  const double battery_voltage = ieee_double_((uint64_t(jk_get_32bit(234)) << 32) | jk_get_32bit(230));
  ESP_LOGD(TAG, "Battery voltage: %.3f V", battery_voltage);
  // The sum of the cell voltages is more accurate, see total_voltage above
  // this->publish_state_(this->total_voltage_sensor_, (float) battery_voltage);
  // The BMS calibrates this measurement, so the voltage_calibration number shows it
  this->jk04_battery_voltage_ = (float) battery_voltage;
  this->publish_state_(this->voltage_calibration_number_, this->jk04_battery_voltage_);

  // 238   3   0x00 0x00 0x00
  // 241   45  0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  //           0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  //           0x00 0x00 0x00 0x01 0x01 0x00 0x00 0x00
  //           0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  //           0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  //           0x00 0x00 0x00 0x00 0x00

  // 286   3   0x53 0x96 0x1C 0x00    Runtime
  this->publish_state_(this->total_runtime_sensor_, (float) jk_get_32bit(286));
  this->publish_state_(this->total_runtime_formatted_text_sensor_, format_total_runtime_(jk_get_32bit(286)));

  // 290   4   0x00 0x00 0x00 0x00    Unknown290
  ESP_LOGD(TAG, "Unknown290: 0x%02X 0x%02X 0x%02X 0x%02X (always 0x00 0x00 0x00 0x00?)", data[290], data[291],
           data[292], data[293]);

  // 294   4   0x00 0x48 0x22 0x40    Unknown294
  ESP_LOGD(TAG, "Unknown294: 0x%02X 0x%02X 0x%02X 0x%02X", data[294], data[295], data[296], data[297]);

  // 298   1   0x00                   Unknown298
  ESP_LOGD(TAG, "Unknown298: 0x%02X", data[298]);

  // 299   1   0x13                   Checksm
}

void JkBmsBle::decode_jk02_settings_(const std::vector<uint8_t> &data) {
  auto jk_get_16bit = [&](size_t i) -> uint16_t { return (uint16_t(data[i + 1]) << 8) | (uint16_t(data[i + 0]) << 0); };
  auto jk_get_32bit = [&](size_t i) -> uint32_t {
    return (uint32_t(jk_get_16bit(i + 2)) << 16) | (uint32_t(jk_get_16bit(i + 0)) << 0);
  };

  ESP_LOGI(TAG, "Settings frame (%zu bytes) received", data.size());
  log_hex_chunked(TAG, data.data(), data.size());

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

  // 6     4   0x58 0x02 0x00 0x00    ** [JK-PB2A16S-20P v14] Smart sleep voltage
  ESP_LOGV(TAG, "  Smart sleep voltage: %f", (float) jk_get_32bit(6) * 0.001f);
  this->publish_state_(this->smart_sleep_voltage_number_, (float) jk_get_32bit(6) * 0.001f);

  // 10    4   0x54 0x0B 0x00 0x00    Cell UVP
  ESP_LOGV(TAG, "  Cell UVP: %f V", (float) jk_get_32bit(10) * 0.001f);
  this->publish_state_(this->cell_voltage_undervoltage_protection_number_, (float) jk_get_32bit(10) * 0.001f);

  // 14    4   0x80 0x0C 0x00 0x00    Cell UVP recovery
  ESP_LOGV(TAG, "  Cell UVPR: %f V", (float) jk_get_32bit(14) * 0.001f);
  this->publish_state_(this->cell_voltage_undervoltage_recovery_number_, (float) jk_get_32bit(14) * 0.001f);

  // 18    4   0xCC 0x10 0x00 0x00    Cell OVP
  ESP_LOGV(TAG, "  Cell OVP: %f V", (float) jk_get_32bit(18) * 0.001f);
  this->publish_state_(this->cell_voltage_overvoltage_protection_number_, (float) jk_get_32bit(18) * 0.001f);

  // 22    4   0x68 0x10 0x00 0x00    Cell OVP recovery
  ESP_LOGV(TAG, "  Cell OVPR: %f V", (float) jk_get_32bit(22) * 0.001f);
  this->publish_state_(this->cell_voltage_overvoltage_recovery_number_, (float) jk_get_32bit(22) * 0.001f);

  // 26    4   0x0A 0x00 0x00 0x00    Balance trigger voltage
  ESP_LOGV(TAG, "  Balance trigger voltage: %f V", (float) jk_get_32bit(26) * 0.001f);
  this->publish_state_(this->balance_trigger_voltage_number_, (float) jk_get_32bit(26) * 0.001f);

  // 30    4   0x00 0x00 0x00 0x00    ** [JK-PB2A16S-20P v14] SOC 100% voltage
  ESP_LOGV(TAG, "  SOC 100%% voltage: %f V", (float) jk_get_32bit(30) * 0.001f);
  this->publish_state_(this->cell_soc100_voltage_number_, (float) jk_get_32bit(30) * 0.001f);

  // 34    4   0x00 0x00 0x00 0x00    ** [JK-PB2A16S-20P v14] SOC 0% voltage
  ESP_LOGV(TAG, "  SOC 0%% voltage: %f V", (float) jk_get_32bit(34) * 0.001f);
  this->publish_state_(this->cell_soc0_voltage_number_, (float) jk_get_32bit(34) * 0.001f);

  // 38    4   0x00 0x00 0x00 0x00    ** [JK-PB2A16S-20P v14] Voltage cell request charge voltage
  ESP_LOGV(TAG, "  Voltage cell request charge voltage [RCV]: %f V", (float) jk_get_32bit(38) * 0.001f);
  this->publish_state_(this->cell_request_charge_voltage_number_, (float) jk_get_32bit(38) * 0.001f);

  // 42    4   0x00 0x00 0x00 0x00    ** [JK-PB2A16S-20P v14] Voltage cell request float voltage
  ESP_LOGV(TAG, "  Voltage cell request float voltage [RFV]: %f V", (float) jk_get_32bit(42) * 0.001f);
  this->publish_state_(this->cell_request_float_voltage_number_, (float) jk_get_32bit(42) * 0.001f);

  // 46    4   0xF0 0x0A 0x00 0x00    Power off voltage
  ESP_LOGV(TAG, "  Power off voltage: %f V", (float) jk_get_32bit(46) * 0.001f);
  this->publish_state_(this->power_off_voltage_number_, (float) jk_get_32bit(46) * 0.001f);

  // 50    4   0xA8 0x61 0x00 0x00    Max. charge current
  ESP_LOGV(TAG, "  Max. charge current: %f A", (float) jk_get_32bit(50) * 0.001f);
  this->publish_state_(this->max_charge_current_number_, (float) jk_get_32bit(50) * 0.001f);

  // 54    4   0x1E 0x00 0x00 0x00    Charge OCP delay
  ESP_LOGV(TAG, "  Charge OCP delay: %f s", (float) jk_get_32bit(54));
  this->publish_state_(this->charge_overcurrent_protection_delay_number_, (float) jk_get_32bit(54));

  // 58    4   0x3C 0x00 0x00 0x00    Charge OCP recovery time
  ESP_LOGV(TAG, "  Charge OCP recovery time: %f s", (float) jk_get_32bit(58));
  this->publish_state_(this->charge_overcurrent_protection_recovery_time_number_, (float) jk_get_32bit(58));

  // 62    4   0xF0 0x49 0x02 0x00    Max. discharge current
  ESP_LOGV(TAG, "  Max. discharge current: %f A", (float) jk_get_32bit(62) * 0.001f);
  this->publish_state_(this->max_discharge_current_number_, (float) jk_get_32bit(62) * 0.001f);

  // 66    4   0x2C 0x01 0x00 0x00    Discharge OCP delay
  ESP_LOGV(TAG, "  Discharge OCP delay: %f s", (float) jk_get_32bit(66));
  this->publish_state_(this->discharge_overcurrent_protection_delay_number_, (float) jk_get_32bit(66));

  // 70    4   0x3C 0x00 0x00 0x00    Discharge OCP recovery time
  ESP_LOGV(TAG, "  Discharge OCP recovery time: %f s", (float) jk_get_32bit(70));
  this->publish_state_(this->discharge_overcurrent_protection_recovery_time_number_, (float) jk_get_32bit(70));

  // 74    4   0x3C 0x00 0x00 0x00    SCPR time
  ESP_LOGV(TAG, "  Short circuit protection recovery time: %f s", (float) jk_get_32bit(74));
  this->publish_state_(this->short_circuit_protection_recovery_time_number_, (float) jk_get_32bit(74));

  // 78    4   0xD0 0x07 0x00 0x00    Max balance current
  ESP_LOGV(TAG, "  Max. balance current: %f A", (float) jk_get_32bit(78) * 0.001f);
  this->publish_state_(this->max_balance_current_number_, (float) jk_get_32bit(78) * 0.001f);

  // 82    4   0xBC 0x02 0x00 0x00    Charge OTP
  ESP_LOGV(TAG, "  Charge OTP: %f °C", (float) jk_get_32bit(82) * 0.1f);
  this->publish_state_(this->charge_overtemperature_protection_number_, (float) jk_get_32bit(82) * 0.1f);

  // 86    4   0x58 0x02 0x00 0x00    Charge OTP Recovery
  ESP_LOGV(TAG, "  Charge OTP recovery: %f °C", (float) jk_get_32bit(86) * 0.1f);
  this->publish_state_(this->charge_overtemperature_protection_recovery_number_, (float) jk_get_32bit(86) * 0.1f);

  // 90    4   0xBC 0x02 0x00 0x00    Discharge OTP
  ESP_LOGV(TAG, "  Discharge OTP: %f °C", (float) jk_get_32bit(90) * 0.1f);
  this->publish_state_(this->discharge_overtemperature_protection_number_, (float) jk_get_32bit(90) * 0.1f);

  // 94    4   0x58 0x02 0x00 0x00    Discharge OTP Recovery
  ESP_LOGV(TAG, "  Discharge OTP recovery: %f °C", (float) jk_get_32bit(94) * 0.1f);
  this->publish_state_(this->discharge_overtemperature_protection_recovery_number_, (float) jk_get_32bit(94) * 0.1f);

  // 98    4   0x38 0xFF 0xFF 0xFF    Charge UTP
  ESP_LOGV(TAG, "  Charge UTP: %f °C", (float) ((int32_t) jk_get_32bit(98)) * 0.1f);
  this->publish_state_(this->charge_undertemperature_protection_number_, (float) ((int32_t) jk_get_32bit(98)) * 0.1f);

  // 102   4   0x9C 0xFF 0xFF 0xFF    Charge UTP Recovery
  ESP_LOGV(TAG, "  Charge UTP recovery: %f °C", (float) ((int32_t) jk_get_32bit(102)) * 0.1f);
  this->publish_state_(this->charge_undertemperature_protection_recovery_number_,
                       (float) ((int32_t) jk_get_32bit(102)) * 0.1f);

  // 106   4   0x84 0x03 0x00 0x00    MOS OTP
  ESP_LOGV(TAG, "  Mosfet OTP: %f °C", (float) ((int32_t) jk_get_32bit(106)) * 0.1f);
  this->publish_state_(this->mosfet_overtemperature_protection_number_, (float) ((int32_t) jk_get_32bit(106)) * 0.1f);

  // 110   4   0xBC 0x02 0x00 0x00    MOS OTP Recovery
  ESP_LOGV(TAG, "  Mosfet OTP recovery: %f °C", (float) ((int32_t) jk_get_32bit(110)) * 0.1f);
  this->publish_state_(this->mosfet_overtemperature_protection_recovery_number_,
                       (float) ((int32_t) jk_get_32bit(110)) * 0.1f);

  // 114   4   0x0D 0x00 0x00 0x00    Cell count
  ESP_LOGV(TAG, "  Cell count: %f", (float) jk_get_32bit(114));
  this->publish_state_(this->cell_count_number_, (float) data[114]);

  // 118   4   0x01 0x00 0x00 0x00    Charge switch
  ESP_LOGV(TAG, "  Charge switch: %s", ONOFF((bool) data[118]));
  this->publish_state_(this->charging_switch_, (bool) data[118]);

  // 122   4   0x01 0x00 0x00 0x00    Discharge switch
  ESP_LOGV(TAG, "  Discharge switch: %s", ONOFF((bool) data[122]));
  this->publish_state_(this->discharging_switch_, (bool) data[122]);

  // 126   4   0x01 0x00 0x00 0x00    Balancer switch
  ESP_LOGV(TAG, "  Balancer switch: %s", ONOFF((bool) data[126]));
  this->publish_state_(this->balancer_switch_, (bool) data[126]);

  // 130   4   0x88 0x13 0x00 0x00    Nominal battery capacity
  ESP_LOGV(TAG, "  Nominal battery capacity: %f Ah", (float) jk_get_32bit(130) * 0.001f);
  this->publish_state_(this->total_battery_capacity_number_, (float) jk_get_32bit(130) * 0.001f);

  // 134   4   0xDC 0x05 0x00 0x00    SCP delay
  ESP_LOGV(TAG, "  Short circuit protection delay: %f us", (float) jk_get_32bit(134) * 1.0f);
  this->publish_state_(this->short_circuit_protection_delay_number_, (float) jk_get_32bit(134) * 1.0f);

  // 138   4   0xE4 0x0C 0x00 0x00    Start balance voltage
  ESP_LOGV(TAG, "  Start balance voltage: %f V", (float) jk_get_32bit(138) * 0.001f);
  this->publish_state_(this->balancing_start_voltage_number_, (float) jk_get_32bit(138) * 0.001f);

  if (this->protocol_version_ == PROTOCOL_VERSION_JK02_24S) {
    ESP_LOGD(TAG, "  Unknown142: %f", (float) jk_get_32bit(142) * 0.001f);
    ESP_LOGD(TAG, "  Unknown146: %f", (float) jk_get_32bit(146) * 0.001f);
    ESP_LOGD(TAG, "  Unknown150: %f", (float) jk_get_32bit(150) * 0.001f);
    ESP_LOGD(TAG, "  Unknown154: %f", (float) jk_get_32bit(154) * 0.001f);
    // 142   4   0x00 0x00 0x00 0x00
    // 146   4   0x00 0x00 0x00 0x00
    // 150   4   0x00 0x00 0x00 0x00
    // 154   4   0x00 0x00 0x00 0x00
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
    for (uint8_t i = 0; i < 24; i++) {
      ESP_LOGI(TAG, "  Con. wire resistance %d: %.3f mOhm", i + 1, (float) jk_get_32bit(i * 4 + 158) * 0.001f);
    }

  } else {
    // 142   4   0x00 0x00 0x00 0x00    Con. wire resistance 1
    // 146   4   0x00 0x00 0x00 0x00    Con. wire resistance 2
    // 150   4   0x00 0x00 0x00 0x00    Con. wire resistance 3
    // 154   4   0x00 0x00 0x00 0x00    Con. wire resistance 4
    // ...   4   0x00 0x00 0x00 0x00    ...
    // 254   4   0x00 0x00 0x00 0x00    Con. wire resistance 29
    // 258   4   0x00 0x00 0x00 0x00    Con. wire resistance 30
    // 262   4   0x00 0x00 0x00 0x00    Con. wire resistance 31
    // 266   4   0x00 0x00 0x00 0x00    Con. wire resistance 32
    for (uint8_t i = 0; i < 32; i++) {
      ESP_LOGI(TAG, "  Con. wire resistance %d: %.3f mOhm", i + 1, (float) jk_get_32bit(i * 4 + 142) * 0.001f);
    }

    // 254   4   0x00 0x00 0x00 0x00
    // 258   4   0x00 0x00 0x00 0x00
    // 262   4   0x00 0x00 0x00 0x00
    // 266   4   0x00 0x00 0x00 0x00
    // 270   4   0x00 0x00 0x00 0x00    Device address (uint32)
    this->publish_state_(this->device_address_sensor_, (float) jk_get_32bit(270));

    // 274   4   0x00 0x00 0x00 0x00    Discharge precharge time (uint32)  s
    this->publish_state_(this->discharge_precharge_time_number_, (float) jk_get_32bit(274));

    // 278   4   0x00 0x00 0x00 0x00
    // 282   2   0x00 0x00                 New controls bitmask
    // ** [JK-PB2A16S-20P v14]
    //    bit0: Heating enabled                       1
    //    bit1: Disable temperature sensors           2
    //    bit2: GPS Heartbeat                         4
    //    bit3: Port switch (1: RS485, 0: CAN)        8
    //    bit4: Display always on                    16
    //    bit5: Special charger                      32
    //    bit6: Smart sleep                          64
    //    bit7: Disable PCL module                  128
    //    bit8: Timed stored data                   256
    //    bit9: Charging float mode                 512
    //    bit10: Button trigger emergency           1024
    //    bit11: DRY ARM intermittent              2048
    //    bit12: Discharge OCP II                  4096
    //    bit13: Discharge OCP III                 8192
    //    bit14: GPS locked charging              16384
    //    bit15: GPS locked discharging           32768
    ESP_LOGI(TAG, "  Heating switch: %s", ONOFF(check_bit_(data[282], 1)));
    this->publish_state_(this->heating_switch_, check_bit_(data[282], 1));
    this->publish_state_(this->disable_temperature_sensors_switch_, check_bit_(data[282], 2));
    ESP_LOGI(TAG, "  GPS Heartbeat: %s", ONOFF(check_bit_(data[282], 4)));
    ESP_LOGV(TAG, "  Port switch: %s", check_bit_(data[282], 8) ? LOG_STR_LITERAL("RS485") : LOG_STR_LITERAL("CAN"));
    // The bit value doubles as the option index of the multiplexed_port_mode select (0: CAN, 1: RS485)
    if (const char *name = multiplexed_port_mode_table_.get(check_bit_(data[282], 8) ? 1 : 0))
      this->publish_state_(this->multiplexed_port_mode_select_, name);
    this->publish_state_(this->display_always_on_switch_, check_bit_(data[282], 16));
    ESP_LOGI(TAG, "  Special charger: %s", ONOFF(check_bit_(data[282], 32)));
    this->publish_state_(this->smart_sleep_switch_, check_bit_(data[282], 64));
    this->publish_state_(this->disable_pcl_module_switch_, check_bit_(data[282], 128));
    this->publish_state_(this->timed_stored_data_switch_, check_bit_(data[283], 1));
    this->publish_state_(this->charging_float_mode_switch_, check_bit_(data[283], 2));
    this->publish_state_(this->emergency_button_trigger_switch_, check_bit_(data[283], 4));
    this->publish_state_(this->dry_contact_alarm_intermittent_switch_, check_bit_(data[283], 8));
    this->publish_state_(this->discharge_overcurrent_protection_2_switch_, check_bit_(data[283], 16));
    this->publish_state_(this->discharge_overcurrent_protection_3_switch_, check_bit_(data[283], 32));
    this->publish_state_(this->gps_locked_charging_switch_, check_bit_(data[283], 64));
    this->publish_state_(this->gps_locked_discharging_switch_, check_bit_(data[283], 128));

    // 284   1   0x00                   Heating start temperature
    this->publish_state_(this->heating_start_temperature_number_, (float) ((int8_t) data[284]));

    // 285   1   0x00                   Heating stop temperature
    this->publish_state_(this->heating_stop_temperature_number_, (float) ((int8_t) data[285]));

    // 286   1   0x00                   Smart sleep delay
    this->publish_state_(this->smart_sleep_delay_number_, (float) data[286]);
    // 287   1   0x00
    ESP_LOGI(TAG, "  Data field enable control 0: %d", data[287]);
    // 288   2   0x00 0x00
    ESP_LOGVV(TAG, "  Unknown288: 0x%02X 0x%02X", data[288], data[289]);
    // 290   4   0x00 0x00 0x00 0x00
    ESP_LOGVV(TAG, "  Unknown290: 0x%02X 0x%02X 0x%02X 0x%02X", data[290], data[291], data[292], data[293]);
    // 294   2   0x00 0x00
    ESP_LOGVV(TAG, "  Unknown294: 0x%02X 0x%02X", data[294], data[295]);

    // 296   1   0x00                   Discharge UTP
    ESP_LOGV(TAG, "  Discharge UTP: %d °C", (int8_t) data[296]);
    this->publish_state_(this->discharge_undertemperature_protection_number_, (float) ((int8_t) data[296]));

    // 297   1   0x00                   Discharge UTP Recovery
    ESP_LOGV(TAG, "  Discharge UTP recovery: %d °C", (int8_t) data[297]);
    this->publish_state_(this->discharge_undertemperature_protection_recovery_number_, (float) ((int8_t) data[297]));

    // 298   1   0x00
    // 299   1   0x40                   CRC
  }
}

void JkBmsBle::decode_jk04_settings_(const std::vector<uint8_t> &data) {
  auto jk_get_16bit = [&](size_t i) -> uint16_t { return (uint16_t(data[i + 1]) << 8) | (uint16_t(data[i + 0]) << 0); };
  auto jk_get_32bit = [&](size_t i) -> uint32_t {
    return (uint32_t(jk_get_16bit(i + 2)) << 16) | (uint32_t(jk_get_16bit(i + 0)) << 0);
  };

  ESP_LOGI(TAG, "Settings frame (JK04, %zu bytes) received", data.size());
  log_hex_chunked(TAG, data.data(), data.size());

  // JK04 (JK-B2A16S v3) response example:
  //
  // 0x55 0xAA 0xEB 0x90 0x01 0x50 0x00 0x00 0x80 0x3F 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x10 0x00 0x00 0x00 0x00 0x00 0x40 0x40 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0xA3 0xFD 0x40 0x40 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x88 0x40 0x9A 0x99 0x59 0x40 0x0A 0xD7 0xA3 0x3B 0x00 0x00 0x00 0x40 0x01
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0xCE

  // Byte Len  Payload                Content              Coeff.      Unit        Example value
  // 0     4   0x55 0xAA 0xEB 0x90    Header
  // 4     1   0x01                   Frame type
  // 5     1   0x50                   Frame counter
  // 6     4   0x00 0x00 0x80 0x3F    Cell recognition voltage [0.5...2.0] V
  ESP_LOGD(TAG, "  Cell recognition voltage: %.3f V", ieee_float_(jk_get_32bit(6)));

  // 10    4   0x00 0x00 0x00 0x00
  // 14    4   0x00 0x00 0x00 0x00
  // 18    4   0x00 0x00 0x00 0x00
  // 22    4   0x00 0x00 0x00 0x00
  // 26    4   0x00 0x00 0x00 0x00
  // 30    4   0x00 0x00 0x00 0x00
  // 34    4   0x10 0x00 0x00 0x00    Cell count
  ESP_LOGV(TAG, "  Cell count: %d", data[34]);
  this->publish_state_(this->cell_count_number_, (float) data[34]);

  // 38    4   0x00 0x00 0x40 0x40    Power off voltage
  ESP_LOGV(TAG, "  Power off voltage: %f V", (float) ieee_float_(jk_get_32bit(38)));
  this->publish_state_(this->power_off_voltage_number_, (float) ieee_float_(jk_get_32bit(38)));

  // 42    4   0x00 0x00 0x00 0x00
  // 46    4   0x00 0x00 0x00 0x00
  // 50    4   0x00 0x00 0x00 0x00
  // 54    4   0x00 0x00 0x00 0x00
  // 58    4   0x00 0x00 0x00 0x00
  // 62    4   0x00 0x00 0x00 0x00
  // 66    4   0x00 0x00 0x00 0x00
  // 70    4   0x00 0x00 0x00 0x00
  // 74    4   0xA3 0xFD 0x40 0x40    Voltage calibration (ADC Vref, reg 0x44)
  // The voltage_calibration number shows the battery voltage of the cell info frame, see
  // jk04_vref_for_battery_voltage()
  this->jk04_adc_vref_ = ieee_float_(jk_get_32bit(74));
  ESP_LOGV(TAG, "  Voltage calibration (ADC Vref): %f", this->jk04_adc_vref_);

  // 78    4   0x00 0x00 0x00 0x00
  // 82    4   0x00 0x00 0x00 0x00
  // 86    4   0x00 0x00 0x00 0x00
  // 90    4   0x00 0x00 0x00 0x00
  // 94    4   0x00 0x00 0x00 0x00    Start balance voltage (written via register 0x58 = byte 94 - 6)
  ESP_LOGV(TAG, "  Start balance voltage: %f V", (float) ieee_float_(jk_get_32bit(94)));
  this->publish_state_(this->balancing_start_voltage_number_, (float) ieee_float_(jk_get_32bit(94)));

  // 98    4   0x00 0x00 0x88 0x40
  ESP_LOGD(TAG, "  Unknown98: %f", (float) ieee_float_(jk_get_32bit(98)));

  // 102   4   0x9A 0x99 0x59 0x40
  ESP_LOGD(TAG, "  Unknown102: %f", (float) ieee_float_(jk_get_32bit(102)));

  // 106   4   0x0A 0xD7 0xA3 0x3B    Trigger delta voltage
  ESP_LOGV(TAG, "  Trigger Delta Voltage: %f V", (float) ieee_float_(jk_get_32bit(106)));
  this->publish_state_(this->balance_trigger_voltage_number_, (float) ieee_float_(jk_get_32bit(106)));

  // 110   4   0x00 0x00 0x00 0x40    Max. balance current
  ESP_LOGV(TAG, "  Max. balance current: %f A", (float) ieee_float_(jk_get_32bit(110)));
  this->publish_state_(this->max_balance_current_number_, (float) ieee_float_(jk_get_32bit(110)));
  // 114   4   0x01 0x00 0x00 0x00    Balancer switch
  this->publish_state_(this->balancer_switch_, (bool) (data[114]));

  // 118  20   0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 138  20   0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 158  20   0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 178  20   0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 198  20   0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 218  20   0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 238  20   0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 258  20   0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 278  20   0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 298   2   0x00 0xCE
}

void JkBmsBle::decode_logbook_(const std::vector<uint8_t> &data) {
  auto jk_get_32bit = [&](size_t i) -> uint32_t {
    return (uint32_t(data[i + 3]) << 24) | (uint32_t(data[i + 2]) << 16) | (uint32_t(data[i + 1]) << 8) |
           uint32_t(data[i]);
  };

  uint32_t log_count = jk_get_32bit(6);
  ESP_LOGI(TAG, "Logbook frame (%zu bytes) received", data.size());
  log_hex_chunked(TAG, data.data(), data.size());
  ESP_LOGI(TAG, "  Log count: %lu", (unsigned long) log_count);

  for (uint32_t i = 0; i < log_count && i < 50; i++) {
    uint32_t ts = jk_get_32bit(11 + i * 5);
    uint8_t code = data[11 + i * 5 + 4];

    uint32_t d = ts / 86400;
    uint32_t rem = ts % 86400;
    uint8_t h = rem / 3600;
    uint8_t m = (rem % 3600) / 60;
    uint8_t s = rem % 60;

    const char *name = LOGBOOK_CODES[code];
    if (name[0] != '\0') {
      ESP_LOGI(TAG, "  [%lu] [%luD%02uH%02uM%02uS]: %s (0x%02X)", (unsigned long) (i + 1), (unsigned long) d, h, m, s,
               name, code);
    } else {
      ESP_LOGI(TAG, "  [%lu] [%luD%02uH%02uM%02uS]: Unknown (0x%02X)", (unsigned long) (i + 1), (unsigned long) d, h, m,
               s, code);
    }
  }
}

// Software 11.x and newer uses the JK02_32S frame layout, older JK02 firmware uses JK02_24S.
// The hardware version isn't reliable (e.g. hw 10.XW with sw 11.21h uses JK02_32S).
optional<ProtocolVersion> JkBmsBle::jk02_protocol_version_for_software(const std::string &software_version) {
  const uint32_t software_major = strtoul(software_version.c_str(), nullptr, 10);
  if (software_major == 0)
    return {};
  return software_major >= 11 ? PROTOCOL_VERSION_JK02_32S : PROTOCOL_VERSION_JK02_24S;
}

bool JkBmsBle::unsupported_write_commands(const uint8_t *write_commands, const uint8_t *supported,
                                          uint8_t *unsupported) {
  const bool reported =
      std::any_of(supported, supported + SUPPORTED_COMMANDS_BITMASK_SIZE, [](uint8_t b) { return b; });
  bool any = false;
  for (size_t i = 0; i < SUPPORTED_COMMANDS_BITMASK_SIZE; i++) {
    unsupported[i] = reported ? write_commands[i] & ~supported[i] : 0;
    any |= unsupported[i] != 0;
  }
  return any;
}

void JkBmsBle::decode_device_info_(const std::vector<uint8_t> &data) {
  auto jk_get_16bit = [&](size_t i) -> uint16_t { return (uint16_t(data[i + 1]) << 8) | (uint16_t(data[i + 0]) << 0); };
  auto jk_get_32bit = [&](size_t i) -> uint32_t {
    return (uint32_t(jk_get_16bit(i + 2)) << 16) | (uint32_t(jk_get_16bit(i + 0)) << 0);
  };

  ESP_LOGI(TAG, "Device info frame (%zu bytes) received", data.size());
  log_hex_chunked(TAG, data.data(), data.size());

  // 163 bit 4: the BMS has a real-time clock that can be set via register 0x6C
  if (data.size() > 163) {
    this->has_clock_ = check_bit_(data[163], 0x10);
    ESP_LOGD(TAG, "  Real-time clock: %s", YESNO(this->has_clock_));
  }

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
  //   Device password: 1234
  //   Manufacturing date:
  //   Serial number:
  //   Passcode:
  //   User data:
  //   Settings password:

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

  // JK02_32S response example:
  //
  // 0x55 0xAA 0xEB 0x90 0x03 0xC9 0x4A 0x4B 0x5F 0x50 0x42 0x32 0x41 0x31 0x36 0x53 0x31 0x35 0x50 0x00 0x00 0x00 0x31
  // 0x34 0x2E 0x58 0x41 0x00 0x00 0x00 0x31 0x34 0x2E 0x32 0x30 0x00 0x00 0x00 0x54 0xE6 0x01 0x00 0x9C 0x00 0x00 0x00
  // 0x4A 0x4B 0x5F 0x50 0x42 0x32 0x41 0x31 0x36 0x53 0x31 0x35 0x50 0x00 0x00 0x00 0x31 0x32 0x33 0x34 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x32 0x33 0x31 0x31 0x31 0x38 0x00 0x00 0x33 0x30 0x39 0x32 0x35 0x37
  // 0x32 0x31 0x33 0x34 0x00 0x30 0x30 0x30 0x30 0x00 0x49 0x6E 0x70 0x75 0x74 0x20 0x55 0x73 0x65 0x72 0x64 0x61 0x74
  // 0x61 0x00 0x00 0x31 0x32 0x33 0x34 0x35 0x37 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x49 0x6E 0x70 0x75
  // 0x74 0x20 0x55 0x73 0x65 0x72 0x64 0x61 0x74 0x61 0x00 0x00 0xFE 0xFF 0xFF 0xFF 0xAF 0xE9 0x01 0x02 0x00 0x00 0x00
  // 0x00 0x90 0x1F 0x00 0x00 0x00 0x00 0xC0 0xD8 0xE7 0xFE 0x1F 0x00 0x00 0x01 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x01 0x04 0xCF 0x03 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0xDF 0x07 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x01 0xCF 0x03 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x0B 0x00 0x01 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x09 0x00 0x00 0x00 0x0B 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x80 0x51 0x00 0x00 0x0A 0x50 0x01 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0xFE 0x9F 0xE9 0xFE 0x03 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // 0x1B

  // Byte Len  Payload                Content              Coeff.      Unit        Example value
  // 0     4   0x55 0xAA 0xEB 0x90    Header
  // 4     1   0x03                   Frame type
  // 5     1   0xC9                   Frame counter
  // 6    16   0x4A 0x4B 0x5F 0x50 0x42 0x32 0x41 0x31 0x36 0x53 0x31 0x35 0x50 0x00 0x00 0x00    Vendor ID / model
  auto device_model_begin = data.begin() + 6;
  this->publish_state_(this->device_model_text_sensor_,
                       std::string(device_model_begin, std::find(device_model_begin, device_model_begin + 16, '\0')));

  // 22    8   0x31 0x34 0x2E 0x58 0x41 0x00 0x00 0x00    Hardware version
  auto hardware_version_begin = data.begin() + 22;
  this->publish_state_(
      this->hardware_version_text_sensor_,
      std::string(hardware_version_begin, std::find(hardware_version_begin, hardware_version_begin + 8, '\0')));

  // 30    8   0x31 0x34 0x2E 0x32 0x30 0x00 0x00 0x00    Software version
  auto software_version_begin = data.begin() + 30;
  const std::string software_version(software_version_begin,
                                     std::find(software_version_begin, software_version_begin + 8, '\0'));
  this->publish_state_(this->software_version_text_sensor_, software_version);

  auto expected_protocol_version = jk02_protocol_version_for_software(software_version);
  if (this->protocol_version_ != PROTOCOL_VERSION_JK04 && expected_protocol_version.has_value() &&
      this->protocol_version_ != *expected_protocol_version) {
    ESP_LOGW(TAG, "Software %s requires protocol_version %s", software_version.c_str(),
             *expected_protocol_version == PROTOCOL_VERSION_JK02_32S ? LOG_STR_LITERAL("JK02_32S")
                                                                     : LOG_STR_LITERAL("JK02_24S"));
  }

  // 38    4   0x54 0xE6 0x01 0x00
  ESP_LOGI(TAG, "  Uptime: %lu s", (unsigned long) jk_get_32bit(38));

  // 42    4   0x9C 0x00 0x00 0x00    Power on count
  this->publish_state_(this->power_on_count_sensor_, (float) jk_get_32bit(42));

  // 46   16   0x4A 0x4B 0x5F 0x50 0x42 0x32 0x41 0x31 0x36 0x53 0x31 0x35 0x50 0x00 0x00 0x00
  // Device name, also advertised via Bluetooth. Written via 0x9B (bluetooth_name text).
  const std::string device_name(data.begin() + 46, std::find(data.begin() + 46, data.begin() + 46 + 16, 0));
  this->publish_state_(this->device_name_text_sensor_, device_name);
  this->publish_state_(this->bluetooth_name_text_, device_name);

  // 62   16   0x31 0x32 0x33 0x34 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // Device password, written via 0x9C. The BMS only stores it (no Bluetooth pairing PIN).
  const std::string device_password(data.begin() + 62, std::find(data.begin() + 62, data.begin() + 62 + 16, 0));
  this->publish_state_(this->device_password_text_, device_password);

  // 78    6   0x32 0x33 0x31 0x31 0x31 0x38    Manufacturing date (YYMMDD), empty on JK04
  auto manufacturing_date_begin = data.begin() + 78;
  this->publish_state_(
      this->manufacturing_date_text_sensor_,
      data[78] == '\0' ? "" : "20" + std::string(manufacturing_date_begin, manufacturing_date_begin + 6));

  // 86    8   0x33 0x30 0x39 0x32 0x35 0x37 0x32 0x31 0x33 0x34 0x00    Serial number
  auto serial_number_begin = data.begin() + 86;
  this->publish_state_(
      this->serial_number_text_sensor_,
      std::string(serial_number_begin, std::find(serial_number_begin, serial_number_begin + 11, '\0')));

  // 97    5   0x30 0x30 0x30 0x30 0x00
  ESP_LOGI(TAG, "  Passcode: %s", std::string(data.begin() + 97, data.begin() + 97 + 5).c_str());

  // 102  16   0x49 0x6E 0x70 0x75 0x74 0x20 0x55 0x73 0x65 0x72 0x64 0x61 0x74 0x61 0x00 0x00
  // User data, a free text written via 0x9F (user_data text)
  const std::string user_data(data.begin() + 102, std::find(data.begin() + 102, data.begin() + 102 + 16, 0));
  ESP_LOGI(TAG, "  User data: %s", user_data.c_str());
  this->publish_state_(this->user_data_text_, user_data);

  // 118  16   0x31 0x32 0x33 0x34 0x35 0x37 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  // Settings password: the app asks for it before changing settings, the BMS itself doesn't check it. The firmware
  // raises the "Modify password in time" alarm (bit 19) while it is the factory default 123456. Written via 0xA0.
  const std::string settings_password(data.begin() + 118, std::find(data.begin() + 118, data.begin() + 118 + 16, 0));
  ESP_LOGI(TAG, "  Settings password: %s", settings_password.c_str());
  this->publish_state_(this->settings_password_text_, settings_password);

  if (this->protocol_version_ != PROTOCOL_VERSION_JK02_32S)
    return;

  // 134  16   0x49 0x6E 0x70 0x75 0x74 0x20 0x55 0x73 0x65 0x72 0x64 0x61 0x74 0x61 0x00 0x00
  // User data 2, a free text written via 0xA2 (user_data_2 text)
  const std::string user_data_2(data.begin() + 134, std::find(data.begin() + 134, data.begin() + 134 + 16, 0));
  ESP_LOGI(TAG, "  User data 2: %s", user_data_2.c_str());
  this->publish_state_(this->user_data_2_text_, user_data_2);

  // 150  32   0xFE 0xFF 0xFF 0xFF 0xAF 0xE9 0x01 0x02 0x00 0x00 0x00 0x00 0x90 0x1F 0x00 0x00
  //           0x00 0x00 0xC0 0xD8 0xE7 0xFE 0x1F 0x00 0x00 0x01 0x00 0x00 0x00 0x00 0x00 0x00
  // Supported commands: bit N (byte N / 8, bit N % 8) is set if the BMS supports command N
  char supported_commands[bitmask_hex_size(SUPPORTED_COMMANDS_BITMASK_SIZE)];
  format_bitmask_hex<SUPPORTED_COMMANDS_BITMASK_SIZE>(supported_commands, data.data() + 150);
  ESP_LOGI(TAG, "  Supported commands bitmask: %s", supported_commands);
  this->publish_state_(this->supported_commands_bitmask_hex_text_sensor_, supported_commands);
  // Once per connection: the supported commands, marking those of configured entities, then the configured ones the
  // BMS doesn't list. Writes are sent either way.
  if (!this->commands_logged_) {
    this->commands_logged_ = true;
    const uint8_t *supported = data.data() + 150;
    if (std::any_of(supported, supported + SUPPORTED_COMMANDS_BITMASK_SIZE, [](uint8_t b) { return b; }))
      ESP_LOGI(TAG, "  Supported commands ([x] = configured):");
    for (size_t command = 0; command < SUPPORTED_COMMANDS_BITMASK_SIZE * 8; command++) {
      if (check_bit_(supported[command / 8], 1 << (command % 8))) {
        ESP_LOGI(TAG, "   - [%c] 0x%02X: %s",
                 check_bit_(this->write_commands_[command / 8], 1 << (command % 8)) ? 'x' : ' ', (unsigned) command,
                 command_name(command));
      }
    }
    uint8_t unsupported[SUPPORTED_COMMANDS_BITMASK_SIZE];
    if (unsupported_write_commands(this->write_commands_, supported, unsupported)) {
      ESP_LOGW(TAG, "  Unsupported commands of configured entities (writing them may fail):");
      for (size_t command = 0; command < SUPPORTED_COMMANDS_BITMASK_SIZE * 8; command++) {
        if (check_bit_(unsupported[command / 8], 1 << (command % 8))) {
          ESP_LOGW(TAG, "   - 0x%02X: %s", (unsigned) command, command_name(command));
        }
      }
    }
  }

  // 182  2    0x00 0x00         Dealer ID
  // ESP_LOGD(TAG, "  Dealer ID: %u", jk_get_16bit(182));
  // 184  0x01                  UART1M Protocol number
  if (const char *name = uart_protocol_table_.get(data[184]))
    this->publish_state_(this->uart1_protocol_select_, name);
  // 185  0x04                  CAN Protocol number
  if (const char *name = can_protocol_table_.get(data[185]))
    this->publish_state_(this->can_protocol_select_, name);
  // 186  4    0xCF 0x03 0x00 0x00   UART1M Protocol enable
  this->publish_state_(this->uart1_protocols_enabled_bitmask_sensor_, (float) jk_get_32bit(186));
  // 190  12   0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00 0x00
  ESP_LOGI(TAG, "  Hardware option: %s", std::string(data.begin() + 190, data.begin() + 190 + 12).c_str());
  // 202  4    0xDF 0x07 0x00 0x00   CANM Protocol enable
  this->publish_state_(this->can_protocols_enabled_bitmask_sensor_, (float) jk_get_32bit(202));
  // 206  0x00
  // 207  0x00
  // 208  0x00
  // 209  0x00
  // 210  0x00
  // 211  0x00
  // 212  0x00
  // 213  0x00
  // 214  0x00
  // 215  0x00
  // 216  0x00
  // 217  0x00
  // 218  0x01                  UART2M Protocol number
  if (const char *name = uart_protocol_table_.get(data[218]))
    this->publish_state_(this->uart2_protocol_select_, name);
  // 219  4    0xCF 0x03 0x00 0x00   UART2M Protocol enable
  this->publish_state_(this->uart2_protocols_enabled_bitmask_sensor_, (float) jk_get_32bit(219));
  // 223  0x00
  // 224  0x00
  // 225  0x00
  // 226  0x00
  // 227  0x00
  // 228  0x00
  // 229  0x00
  // 230  0x00
  // 231  0x00
  // 232  0x00
  // 233  0x00
  // 234  0x00                  LCD buzzer trigger
  if (const char *name = lcd_buzzer_trigger_table_.get(data[234]))
    this->publish_state_(this->lcd_buzzer_trigger_select_, name);
  // 235  0x0B                  DRY1 Trigger
  if (const char *name = lcd_buzzer_trigger_table_.get(data[235]))
    this->publish_state_(this->dry1_trigger_select_, name);
  // 236  0x00                  DRY2 Trigger
  if (const char *name = lcd_buzzer_trigger_table_.get(data[236]))
    this->publish_state_(this->dry2_trigger_select_, name);
  // 237  0x01                  UART protocol library version
  // 238  0x00 0x00 0x00 0x00   LCD Buzzer Trigger Value
  // 242  0x00 0x00 0x00 0x00   LCD Buzzer Release Value
  // 246  0x09 0x00 0x00 0x00   DRY1 Trigger Value
  // 250  0x0B 0x00 0x00 0x00   DRY1 Release Value
  // 254  0x00 0x00 0x00 0x00   DRY2 Trigger Value
  // 258  0x00 0x00 0x00 0x00   DRY2 Release Value
  // 262  0x80 0x51 0x00 0x00   Data Stored Period

  // 266  0x0A                  RCV Time    0.1h
  ESP_LOGI(TAG, "  RCV Time: %.1f h", (float) data[266] * 0.1f);
  this->publish_state_(this->cell_request_charge_voltage_time_number_, (float) data[266] * 0.1f);

  // 267  0x50                  RFV Time    0.1h
  ESP_LOGI(TAG, "  RFV Time: %.1f h", (float) data[267] * 0.1f);
  this->publish_state_(this->cell_request_float_voltage_time_number_, (float) data[267] * 0.1f);

  // 268  0x01  CAN protocol library version
  // 269  0x00  Reserved
  // 270  0x00                  UART3 Protocol number
  if (const char *name = uart_protocol_table_.get(data[270]))
    this->publish_state_(this->uart3_protocol_select_, name);
  // 271  4    0x00 0x00 0x00 0x00   UART3 Protocol enable (lower 32 of 56 bits)
  this->publish_state_(this->uart3_protocols_enabled_bitmask_sensor_, (float) jk_get_32bit(271));
  // 275  3    0x00 0x00 0x00       UART3 Protocol enable (upper 24 bits, reserved)
  // 269  0x00                  Emergency duration  min
  this->publish_state_(this->emergency_duration_number_, (float) data[269]);

  // 278  0x00  Re-Bulk SOC  %
  ESP_LOGI(TAG, "  Re-Bulk SOC: %d %%", data[278]);
  this->publish_state_(this->re_bulk_soc_number_, (float) data[278]);
  // 279  0x00
  // 280  0x00
  // 281  0x00
  // 282  0x00
  // 283  0x00
  // 284  0x00
  // 285  0x00
  // 286  0x00
  // 287  0xFE
  // 288  0x9F
  // 289  0xE9
  // 290  0xFE
  // 291  0x03
  // 292  0x00
  // 293  0x00
  // 294  0x00
  // 295  0x00
  // 296  0x00
  // 297  0x00
  // 298  0x00  Protocol version (protocolVer)
  ESP_LOGD(TAG, "  Protocol version: %u", data[298]);
  // 299  0x1B  CRC
}

void JkBmsBle::track_online_status_() {
  if (this->no_response_count_ < MAX_NO_RESPONSE_COUNT) {
    this->no_response_count_++;
  }
  if (this->no_response_count_ == MAX_NO_RESPONSE_COUNT) {
    this->publish_device_unavailable_();
    this->no_response_count_++;
  }
}

void JkBmsBle::reset_online_status_tracker_() {
  this->no_response_count_ = 0;
  this->publish_state_(this->online_status_binary_sensor_, true);
}

void JkBmsBle::publish_device_unavailable_() {
  this->jk04_battery_voltage_ = NAN;  // don't calibrate against a stale measurement
  this->publish_state_(this->online_status_binary_sensor_, false);
  this->publish_state_(this->errors_text_sensor_, "Offline");
  this->publish_state_(this->errors_bitmask_hex_text_sensor_, "Offline");
  this->publish_state_(this->wire_resistance_warning_bitmask_hex_text_sensor_, "Offline");
  this->publish_state_(this->charge_status_text_sensor_, "Offline");
  this->publish_state_(this->balancer_status_text_sensor_, "Offline");
  this->publish_state_(this->total_runtime_formatted_text_sensor_, "Offline");
  this->publish_state_(this->device_time_text_sensor_, "Offline");
  this->publish_state_(this->emergency_time_countdown_sensor_, NAN);
  this->publish_state_(this->smart_sleep_countdown_sensor_, NAN);
  this->publish_state_(this->discharge_overcurrent_protection_recovery_countdown_sensor_, NAN);
  this->publish_state_(this->discharge_short_circuit_protection_recovery_countdown_sensor_, NAN);
  this->publish_state_(this->charge_overcurrent_protection_recovery_countdown_sensor_, NAN);
  this->publish_state_(this->charge_short_circuit_protection_recovery_countdown_sensor_, NAN);
  this->publish_state_(this->cell_undervoltage_protection_recovery_countdown_sensor_, NAN);
  this->publish_state_(this->cell_overvoltage_protection_recovery_countdown_sensor_, NAN);
  this->publish_state_(this->charge_status_id_sensor_, NAN);
  this->publish_state_(this->charge_status_time_elapsed_sensor_, NAN);
  this->publish_state_(this->detail_log_entry_count_sensor_, NAN);

  this->invalidate_binary_sensor_(this->balancing_binary_sensor_);
  this->invalidate_binary_sensor_(this->precharging_binary_sensor_);
  this->invalidate_binary_sensor_(this->charging_binary_sensor_);
  this->invalidate_binary_sensor_(this->discharging_binary_sensor_);
  this->invalidate_binary_sensor_(this->heating_binary_sensor_);
  this->invalidate_binary_sensor_(this->dry_contact_1_binary_sensor_);
  this->invalidate_binary_sensor_(this->dry_contact_2_binary_sensor_);
  this->invalidate_binary_sensor_(this->charger_plugged_binary_sensor_);
  this->invalidate_binary_sensor_(this->pcl_module_binary_sensor_);
  this->invalidate_binary_sensor_(this->lcd_buzzer_alarm_binary_sensor_);

  this->publish_state_(min_cell_voltage_sensor_, NAN);
  this->publish_state_(max_cell_voltage_sensor_, NAN);
  this->publish_state_(min_voltage_cell_sensor_, NAN);
  this->publish_state_(max_voltage_cell_sensor_, NAN);
  this->publish_state_(delta_cell_voltage_sensor_, NAN);
  this->publish_state_(average_cell_voltage_sensor_, NAN);
  this->publish_state_(total_voltage_sensor_, NAN);
  this->publish_state_(current_sensor_, NAN);
  this->publish_state_(power_sensor_, NAN);
  this->publish_state_(charging_power_sensor_, NAN);
  this->publish_state_(discharging_power_sensor_, NAN);
  this->publish_state_(mosfet_temperature_sensor_, NAN);
  this->publish_state_(balancer_status_bitmask_sensor_, NAN);
  this->publish_state_(state_of_charge_sensor_, NAN);
  this->publish_state_(state_of_health_sensor_, NAN);
  this->publish_state_(capacity_remaining_sensor_, NAN);
  this->publish_state_(full_charge_capacity_sensor_, NAN);
  this->publish_state_(charging_cycles_sensor_, NAN);
  this->publish_state_(total_charging_cycle_capacity_sensor_, NAN);
  this->publish_state_(total_runtime_sensor_, NAN);
  this->publish_state_(balancing_current_sensor_, NAN);
  this->publish_state_(heating_current_sensor_, NAN);

  for (auto &cell : this->cells_) {
    this->publish_state_(cell.cell_voltage_sensor_, NAN);
    this->publish_state_(cell.cell_resistance_sensor_, NAN);
  }
  for (auto &temperature : this->temperatures_) {
    this->publish_state_(temperature.temperature_sensor_, NAN);
  }
}

void JkBmsBle::publish_state_(binary_sensor::BinarySensor *binary_sensor, const bool &state) {
  if (binary_sensor == nullptr)
    return;

  binary_sensor->publish_state(state);
}

void JkBmsBle::invalidate_binary_sensor_(binary_sensor::BinarySensor *binary_sensor) {
  if (binary_sensor == nullptr)
    return;

  binary_sensor->invalidate_state();
}

void JkBmsBle::publish_state_(number::Number *number, float value) {
  if (number == nullptr)
    return;

  number->publish_state(value);
}

void JkBmsBle::publish_state_(sensor::Sensor *sensor, float value) {
  if (sensor == nullptr)
    return;

  sensor->publish_state(value);
}

void JkBmsBle::publish_temperature_(sensor::Sensor *sensor, int16_t raw_value) {
  if (sensor == nullptr)
    return;

  // Unconnected temperature probes report -2000 (-200.0 °C). Clear a previous reading once
  // instead of publishing the placeholder.
  if (raw_value == TEMPERATURE_SENSOR_NOT_CONNECTED) {
    if (!std::isnan(sensor->state))
      sensor->publish_state(NAN);
    return;
  }

  sensor->publish_state((float) raw_value * 0.1f);
}

void JkBmsBle::publish_state_(switch_::Switch *obj, const bool &state) {
  if (obj == nullptr)
    return;

  obj->publish_state(state);
}

void JkBmsBle::publish_state_(text::Text *obj, const std::string &state) {
  if (obj == nullptr)
    return;

  obj->publish_state(state);
}

void JkBmsBle::publish_state_(select::Select *obj, const std::string &state) {
  if (obj == nullptr)
    return;

  obj->publish_state(state);
}

void JkBmsBle::publish_state_(text_sensor::TextSensor *text_sensor, const std::string &state) {
  if (text_sensor == nullptr)
    return;

  text_sensor->publish_state(state);
}

void JkBmsBle::publish_state_(text_sensor::TextSensor *text_sensor, const char *state) {
  if (text_sensor == nullptr)
    return;

  text_sensor->publish_state(state);
}

std::string JkBmsBle::error_bits_to_string_(const uint32_t mask, const LookupTable &errors, const uint8_t bits) {
  std::string errors_list;

  for (uint8_t i = 0; i < bits; i++) {
    if ((mask & (1UL << i)) == 0)
      continue;

    // Bits without a label (unused or suppressed via `error_overrides`) and bits beyond
    // the configured table are reported by the raw bitmask sensor only.
    const char *label = errors.get(i);
    if (label == nullptr || label[0] == '\0')
      continue;

    if (!errors_list.empty())
      errors_list.append(";");
    errors_list.append(label);
  }

  return errors_list;
}

static std::string unknown_to_string(const uint8_t value) {
  char buf[15];
  snprintf(buf, sizeof(buf), "Unknown (0x%02X)", value);
  return buf;
}

std::string JkBmsBle::battery_type_id_to_string_(const uint8_t code) {
  switch (code) {
    case 0x00:
      return "LFP";
    case 0x01:
      return "Li-ion";
    case 0x02:
      return "LTO";
    default:
      return unknown_to_string(code);
  }
}

const char *JkBmsBle::balancer_status_to_string(const uint8_t status) {
  switch (status) {
    case 0x00:
      return "Idle";
    case 0x01:
      return "Charge balancing";
    case 0x02:
      return "Discharge balancing";
    default:
      return "Balancing";
  }
}

std::string JkBmsBle::charge_status_id_to_string_(const uint8_t status) {
  switch (status) {
    case 0x00:
      return "Bulk";
    case 0x01:
      return "Absorption";
    case 0x02:
      return "Float";
    default:
      return unknown_to_string(status);
  }
}

}  // namespace esphome::jk_bms_ble
