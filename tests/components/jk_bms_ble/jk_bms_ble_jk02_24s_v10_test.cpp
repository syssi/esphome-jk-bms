#include <gtest/gtest.h>
#include "common.h"
#include "frames_jk02_24s_v10.h"

namespace esphome::jk_bms_ble::testing {

TEST(JkBmsV10DeviceInfoTest, HardwareVersion) {
  TestableJkBmsBle bms;
  text_sensor::TextSensor hw;
  bms.set_hardware_version_text_sensor(&hw);
  bms.decode_device_info_(DEVICE_INFO_JK02_24S_V10);
  EXPECT_EQ(hw.state, "10.XG");
}

TEST(JkBmsV10DeviceInfoTest, SoftwareVersion) {
  TestableJkBmsBle bms;
  text_sensor::TextSensor sw;
  bms.set_software_version_text_sensor(&sw);
  bms.decode_device_info_(DEVICE_INFO_JK02_24S_V10);
  EXPECT_EQ(sw.state, "10.07");
}

TEST(JkBmsV10DeviceInfoTest, PowerOnCount) {
  TestableJkBmsBle bms;
  sensor::Sensor power_on_count;
  bms.set_power_on_count_sensor(&power_on_count);
  bms.decode_device_info_(DEVICE_INFO_JK02_24S_V10);
  EXPECT_EQ(power_on_count.state, 1.0f);
}

TEST(JkBmsV10DeviceInfoTest, DeviceName) {
  TestableJkBmsBle bms;
  text_sensor::TextSensor device_name;
  bms.set_device_name_text_sensor(&device_name);
  bms.decode_device_info_(DEVICE_INFO_JK02_24S_V10);
  EXPECT_EQ(device_name.state, "JK-B2A24S20P");
}

TEST(JkBmsV10DeviceInfoTest, UserData) {
  TestableJkBmsBle bms;
  TestText user_data;
  bms.set_user_data_text(&user_data);
  bms.decode_device_info_(DEVICE_INFO_JK02_24S_V10);
  EXPECT_EQ(user_data.state, "Input Userdata");
}

// JK02_24S devices have no second user data field
TEST(JkBmsV10DeviceInfoTest, NoUserData2) {
  TestableJkBmsBle bms;
  TestText user_data_2;
  bms.set_user_data_2_text(&user_data_2);
  bms.decode_device_info_(DEVICE_INFO_JK02_24S_V10);
  EXPECT_FALSE(user_data_2.has_state());
}

// JK02_24S devices don't report the supported commands
TEST(JkBmsV10DeviceInfoTest, NoSupportedCommandsBitmask) {
  TestableJkBmsBle bms;
  text_sensor::TextSensor supported_commands;
  bms.set_supported_commands_bitmask_hex_text_sensor(&supported_commands);
  bms.decode_device_info_(DEVICE_INFO_JK02_24S_V10);
  EXPECT_FALSE(supported_commands.has_state());
}

TEST(JkBmsV10CellInfoTest, CellVoltages) {
  TestableJkBmsBle bms;
  sensor::Sensor cells[24];
  for (int i = 0; i < 24; i++)
    bms.set_cell_voltage_sensor(i, &cells[i]);
  bms.decode_jk02_cell_info_(CELL_INFO_JK02_24S_V10);
  EXPECT_NEAR(cells[0].state, 3.284f, 0.001f);   // cell 1
  EXPECT_NEAR(cells[1].state, 3.280f, 0.001f);   // cell 2
  EXPECT_NEAR(cells[2].state, 3.279f, 0.001f);   // cell 3
  EXPECT_NEAR(cells[22].state, 3.285f, 0.001f);  // cell 23 (max)
}

TEST(JkBmsV10CellInfoTest, TotalVoltage) {
  TestableJkBmsBle bms;
  sensor::Sensor total;
  bms.set_total_voltage_sensor(&total);
  bms.decode_jk02_cell_info_(CELL_INFO_JK02_24S_V10);
  EXPECT_NEAR(total.state, 78.735f, 0.001f);
}

TEST(JkBmsV10CellInfoTest, ZeroCurrent) {
  TestableJkBmsBle bms;
  sensor::Sensor current;
  bms.set_current_sensor(&current);
  bms.decode_jk02_cell_info_(CELL_INFO_JK02_24S_V10);
  EXPECT_FLOAT_EQ(current.state, 0.0f);
}

TEST(JkBmsV10CellInfoTest, Temperatures) {
  TestableJkBmsBle bms;
  sensor::Sensor t1, t2, tube;
  bms.set_temperature_sensor(0, &t1);
  bms.set_temperature_sensor(1, &t2);
  bms.set_mosfet_temperature_sensor(&tube);
  bms.decode_jk02_cell_info_(CELL_INFO_JK02_24S_V10);
  EXPECT_NEAR(t1.state, 20.7f, 0.1f);
  EXPECT_NEAR(t2.state, 20.7f, 0.1f);
  EXPECT_NEAR(tube.state, 23.4f, 0.1f);
}

TEST(JkBmsV10CellInfoTest, StateOfCharge) {
  TestableJkBmsBle bms;
  sensor::Sensor soc;
  bms.set_state_of_charge_sensor(&soc);
  bms.decode_jk02_cell_info_(CELL_INFO_JK02_24S_V10);
  EXPECT_FLOAT_EQ(soc.state, 85.0f);
}

TEST(JkBmsV10CellInfoTest, Capacity) {
  TestableJkBmsBle bms;
  sensor::Sensor remaining, nominal;
  bms.set_capacity_remaining_sensor(&remaining);
  bms.set_full_charge_capacity_sensor(&nominal);
  bms.decode_jk02_cell_info_(CELL_INFO_JK02_24S_V10);
  EXPECT_NEAR(remaining.state, 42.804f, 0.001f);
  EXPECT_NEAR(nominal.state, 50.0f, 0.001f);
}

TEST(JkBmsV10CellInfoTest, TotalRuntime) {
  TestableJkBmsBle bms;
  sensor::Sensor runtime;
  bms.set_total_runtime_sensor(&runtime);
  bms.decode_jk02_cell_info_(CELL_INFO_JK02_24S_V10);
  EXPECT_FLOAT_EQ(runtime.state, 269340.0f);
}

TEST(JkBmsV10CellInfoTest, MosfetState) {
  TestableJkBmsBle bms;
  binary_sensor::BinarySensor charging, discharging;
  bms.set_charging_binary_sensor(&charging);
  bms.set_discharging_binary_sensor(&discharging);
  bms.decode_jk02_cell_info_(CELL_INFO_JK02_24S_V10);
  EXPECT_TRUE(charging.state);
  EXPECT_FALSE(discharging.state);
}

TEST(JkBmsV10CellInfoTest, NegativeTemperatures) {
  TestableJkBmsBle bms;
  sensor::Sensor t1, t2;
  bms.set_temperature_sensor(0, &t1);
  bms.set_temperature_sensor(1, &t2);
  bms.decode_jk02_cell_info_(CELL_INFO_JK02_24S_V10_NEG_TEMPS);
  EXPECT_NEAR(t1.state, -3.1f, 0.1f);
  EXPECT_NEAR(t2.state, -2.9f, 0.1f);
}

TEST(JkBmsV10CellInfoTest, NegTempsStateOfCharge) {
  TestableJkBmsBle bms;
  sensor::Sensor soc;
  bms.set_state_of_charge_sensor(&soc);
  bms.decode_jk02_cell_info_(CELL_INFO_JK02_24S_V10_NEG_TEMPS);
  EXPECT_FLOAT_EQ(soc.state, 47.0f);
}

// The layout of the protection recovery countdowns is only known for JK02_32S,
// so they aren't published for JK02_24S frames.
TEST(JkBmsV10CellInfoTest, ProtectionRecoveryCountdownsNotPublished) {
  TestableJkBmsBle bms;
  sensor::Sensor dch_ocp, cell_ovp;
  bms.set_discharge_overcurrent_protection_recovery_countdown_sensor(&dch_ocp);
  bms.set_cell_overvoltage_protection_recovery_countdown_sensor(&cell_ovp);
  bms.decode_jk02_cell_info_(CELL_INFO_JK02_24S_V10);
  EXPECT_FALSE(dch_ocp.has_state());
  EXPECT_FALSE(cell_ovp.has_state());
}

TEST(JkBmsV10CellInfoTest, NoWireResistanceWarnings) {
  TestableJkBmsBle bms;
  text_sensor::TextSensor wire_warnings;
  bms.set_wire_resistance_warning_bitmask_hex_text_sensor(&wire_warnings);
  bms.decode_jk02_cell_info_(CELL_INFO_JK02_24S_V10);
  EXPECT_EQ(wire_warnings.state, "0x00000000");
}

TEST(JkBmsV10CellInfoTest, WireResistanceWarnings) {
  // Cells 1 and 24 at bytes 114-117, between the wire resistances (64-111) and the battery voltage (118)
  std::vector<uint8_t> data = CELL_INFO_JK02_24S_V10;
  data[114] = 0x01;
  data[116] = 0x80;

  TestableJkBmsBle bms;
  text_sensor::TextSensor wire_warnings;
  bms.set_wire_resistance_warning_bitmask_hex_text_sensor(&wire_warnings);
  bms.decode_jk02_cell_info_(data);
  EXPECT_EQ(wire_warnings.state, "0x00800001");
}

// Charger plugged, PCL module and LCD buzzer alarm are only decoded from JK02_32S frames.
TEST(JkBmsV10CellInfoTest, NoChargerPclModuleOrLcdBuzzerAlarm) {
  TestableJkBmsBle bms;
  binary_sensor::BinarySensor charger_plugged, pcl_module, lcd_buzzer_alarm;
  bms.set_charger_plugged_binary_sensor(&charger_plugged);
  bms.set_pcl_module_binary_sensor(&pcl_module);
  bms.set_lcd_buzzer_alarm_binary_sensor(&lcd_buzzer_alarm);
  bms.decode_jk02_cell_info_(CELL_INFO_JK02_24S_V10);
  EXPECT_FALSE(charger_plugged.has_state());
  EXPECT_FALSE(pcl_module.has_state());
  EXPECT_FALSE(lcd_buzzer_alarm.has_state());
}

}  // namespace esphome::jk_bms_ble::testing
