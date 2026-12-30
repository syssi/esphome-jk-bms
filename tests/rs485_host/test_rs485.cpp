// Drives the real jk_rs485_sniffer / jk_rs485_bms sources against two simulated JK-PB
// (0x01 and 0x02) on a virtual RS485 bus, with the ESP acting as master.
#include <map>
#include "jk_rs485_bms/jk_rs485_bms.h"
using namespace esphome;
using namespace esphome::jk_rs485_bms;

uint32_t g_now = 1000, g_blocked_us = 0;
std::deque<uint8_t> g_rx;

static uint16_t crc(const uint8_t *d, size_t n) {
  uint16_t c = 0xFFFF;
  while (n--) { c ^= *d++; for (int i = 0; i < 8; i++) c = (c & 1) ? (c >> 1) ^ 0xA001 : c >> 1; }
  return c;
}
struct FakeBms { std::vector<uint8_t> settings, cells, info; bool alive{true}; int polls{0}; int lose{0}; bool mute{false}; };
static std::map<int, FakeBms> bms;
static std::deque<std::pair<uint32_t, std::vector<uint8_t>>> in_flight;
static std::vector<std::vector<uint8_t>> writes;
static int collisions = 0, failures = 0;

static void put32(std::vector<uint8_t> &f, int at, uint32_t v) { for (int i = 0; i < 4; i++) f[at + i] = v >> (8 * i); }
static std::vector<uint8_t> new_frame(int type) {
  std::vector<uint8_t> f(308, 0);
  f[0] = 0x55; f[1] = 0xAA; f[2] = 0xEB; f[3] = 0x90; f[4] = type;
  return f;
}
static std::vector<uint8_t> sealed(std::vector<uint8_t> f, int addr) {
  if (f[4] == 1) f[270] = addr;
  uint8_t s = 0; for (int i = 0; i < 299; i++) s += f[i];
  f[299] = s; f[300] = addr;
  return f;
}
static bool echo = false;  // the RS485 adapter returns what the ESP sends
void bus_tx(const std::vector<uint8_t> &f) {
  if (echo) for (auto b : f) g_rx.push_back(b);
  if (!in_flight.empty()) collisions++;
  const int addr = f[0], reg = f[2] << 8 | f[3];
  const bool poll = f[2] == 0x16;
  if (!poll) writes.push_back(f);
  if (!bms.count(addr) || !bms[addr].alive) return;
  auto &b = bms[addr];
  if (poll) {
    b.polls++;
    in_flight.push_back({g_now + 120, sealed(f[3] == 0x1E ? b.settings : f[3] == 0x20 ? b.cells : b.info, addr)});
    return;
  }
  if (b.lose > 0) { b.lose--; if (b.mute) return; }  // write lost, or answered but not applied
  else if (reg == 0x1504) { b.info[266] = f[7]; b.info[267] = f[8]; }
  else if (f[6] == 2) { b.settings[6 + reg - 0x1000] = f[8]; b.settings[7 + reg - 0x1000] = f[7]; }
  else put32(b.settings, 6 + reg - 0x1000, uint32_t(f[7]) << 24 | f[8] << 16 | f[9] << 8 | f[10]);
  std::vector<uint8_t> ack(f.begin(), f.begin() + 6);
  uint16_t c = crc(ack.data(), 6); ack.push_back(c); ack.push_back(c >> 8);
  in_flight.push_back({g_now + 120, ack});
}

static void check(const char *what, bool ok) { printf("%s  %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; }

struct Unit {
  JkRS485Bms dev{};
  binary_sensor::BinarySensor online, alarm, cellovp, dchocp, dchmos;
  sensor::Sensor cell, res, mask, soh, soc, active, temp, min_nr, max_nr;
  JkRS485BmsNumber cells, bulk, scp, precharge, rcv, rfv, uvp, soc0, chg_ot, capacity;
  JkRS485BmsSwitch charging, heating, display;
};
template<typename T> void wire(T &e, JkRS485Bms &d, uint16_t reg, uint8_t hi, uint8_t len) {
  e.set_parent(&d); e.set_register_address(reg); e.set_third_element_of_frame(hi); e.set_data_length(len);
}

// Counters that older versions of the components do not have
template<typename H> uint32_t failed(const H &h) { if constexpr (requires { h.get_writes_failed(); }) return h.get_writes_failed(); else return 9999; }
template<typename H> uint32_t verified(const H &h) { if constexpr (requires { h.get_writes_verified(); }) return h.get_writes_verified(); else return 9999; }
template<typename D> void offline_timeout(D &d, uint32_t ms) { if constexpr (requires { d.set_offline_timeout(ms); }) d.set_offline_timeout(ms); }
template<typename H> std::string last_failed(const H &h) { if constexpr (requires { h.get_last_failed_write(); }) return h.get_last_failed_write(); else return ""; }

int main(int argc, char **argv) {
  // Scaling factors as declared in number/__init__.py, passed by run.sh
  const float f_scp = atof(argv[1]), f_pre = atof(argv[2]);
  static jk_rs485_sniffer::JkRS485Sniffer hub{};
  static Unit u[2];
  hub.set_talk_pin_needed(false);
  hub.setup();
  hub.set_broadcast_changes_to_all_bms(true);
  for (int i = 0; i < 2; i++) {
    auto &b = bms[i + 1];
    b.settings = new_frame(1); b.cells = new_frame(2); b.info = new_frame(3);
    put32(b.settings, 114, 16); put32(b.settings, 118, 1); put32(b.settings, 122, 1);
    put32(b.settings, 134, 1500); put32(b.settings, 274, 5);
    b.settings[282] = 0x50; b.settings[283] = 0x02;  // display on + smart sleep + float mode
    for (int c = 0; c < 16; c++) { b.cells[6 + 2 * c] = 0x1C; b.cells[7 + 2 * c] = 0x0D; b.cells[80 + 2 * c] = 75; }
    put32(b.cells, 150, 53696); b.cells[173] = 50; b.cells[190] = 100; b.cells[162] = 210;  // 53.696 V, SOC 50 %, SOH 100 %
    b.info[266] = 10; b.info[267] = 25;
    auto &x = u[i]; auto &d = x.dev;
    d.set_sniffer_parent(&hub); d.set_address(i + 1); hub.register_device(&d);
    d.set_status_online_binary_sensor(&x.online); d.set_alarm_wireres_binary_sensor(&x.alarm);
    d.set_cell_voltage_sensor(0, &x.cell); d.set_cell_resistance_sensor(0, &x.res);
    d.set_alarm_cellovp_binary_sensor(&x.cellovp); d.set_alarm_dchocp_binary_sensor(&x.dchocp);
    d.set_alarm_dischargemos_binary_sensor(&x.dchmos); d.set_errors_bitmask_sensor(&x.mask);
    d.set_battery_soh_valuation_sensor(&x.soh); d.set_battery_total_alarms_active_sensor(&x.active);
    d.set_battery_capacity_state_of_charge_sensor(&x.soc); d.set_temperature_sensor(0, &x.temp);
    d.set_cell_voltage_min_cell_number_sensor(&x.min_nr); d.set_cell_voltage_max_cell_number_sensor(&x.max_nr);
    wire(x.cells, d, 0x006C, 0x10, 4); x.cells.set_factor(0); d.set_cell_count_settings_number(&x.cells);
    wire(x.bulk, d, 0x0020, 0x10, 4); x.bulk.set_factor(3); d.set_cell_request_charge_voltage_number(&x.bulk);
    wire(x.scp, d, 0x0080, 0x10, 4); x.scp.set_factor(f_scp); d.set_short_circuit_protection_delay_number(&x.scp);
    wire(x.precharge, d, 0x010C, 0x11, 4); x.precharge.set_factor(f_pre); d.set_precharging_time_from_discharge_number(&x.precharge);
    wire(x.rcv, d, 0x0104, 0x15, 2); d.set_cell_request_charge_voltage_time_number(&x.rcv);
    wire(x.rfv, d, 0x0104, 0x15, 2); d.set_cell_request_float_voltage_time_number(&x.rfv);
    wire(x.uvp, d, 0x0004, 0x10, 4); x.uvp.set_factor(3); d.set_cell_undervoltage_protection_number(&x.uvp);
    wire(x.soc0, d, 0x001C, 0x10, 4); x.soc0.set_factor(3); d.set_cell_soc0_voltage_number(&x.soc0);
    wire(x.chg_ot, d, 0x004C, 0x10, 4); x.chg_ot.set_factor(1); d.set_charging_overtemperature_protection_number(&x.chg_ot);
    wire(x.capacity, d, 0x007C, 0x10, 4); x.capacity.set_factor(3); x.capacity.set_allow_write(false); d.set_battery_capacity_total_settings_number(&x.capacity);
    wire(x.charging, d, 0x0070, 0x10, 4); d.set_charging_switch(&x.charging);
    wire(x.heating, d, 0x0014, 0x11, 2); d.set_heating_switch(&x.heating);
    wire(x.display, d, 0x0014, 0x11, 2); d.set_display_always_on_switch(&x.display);
    d.setup();
  }
  auto run = [&](uint32_t ms) {
    for (uint32_t end = g_now + ms, tick = 0; g_now < end; g_now += 5, tick += 5) {
      while (!in_flight.empty() && in_flight.front().first <= g_now) {
        for (auto b : in_flight.front().second) g_rx.push_back(b);
        in_flight.pop_front();
      }
      hub.loop();
      if (tick % 3000 == 0) for (auto &x : u) x.dev.update();
    }
  };
  auto last32 = [](size_t i) { auto &f = writes[i]; return uint32_t(f[7]) << 24 | f[8] << 16 | f[9] << 8 | f[10]; };

  u[0].heating.write_state(true); u[0].rcv.call(2);
  run(3);
  check("no grouped register write before its values were read", writes.empty());

  writes.clear(); run(60000);
  check("both BMS online, cell voltage read", u[0].online.state && u[1].online.state && std::fabs(u[0].cell.state - 3.356f) < 0.001f);
  check("short circuit delay read in us", u[0].scp.state == 1500);

  // Alarms: bytes 166-168 of the 32S frame. 134-136 are resistances of cells 28 and 29.
  auto &x0 = u[0]; const auto good = bms[1].cells;
  check("no alarm: all off, SOH 100", !x0.alarm.state && !x0.dchocp.state && x0.active.state == 0 && x0.soh.state == 100);
  bms[1].cells[166] = 0x11; bms[1].cells[167] = 0x20; bms[1].cells[168] = 0x02; run(12000);
  check("alarm sensors agree with the bitmask", x0.mask.state == 0x022011 && x0.alarm.state && x0.cellovp.state &&
        x0.dchocp.state && x0.dchmos.state && x0.active.state == 4 && !u[1].dchocp.state);
  {
    // Each alarm on its own: only its sensor turns on, and the text names the same alarm
    static JkRS485Bms d{}; static binary_sensor::BinarySensor s[24]; static text_sensor::TextSensor text, hex; static sensor::Sensor active;  // without the optional cell count number
    static const char *const names[24] = {"Wire resistance", "MOS OTP", "Cell quantity", "Current sensor error", "Cell OVP", "Battery OVP", "Charge OCP", "Charge SCP", "Charge OTP", "Charge UTP", "CPU aux comm error", "Cell UVP", "Battery UVP", "Discharge OCP", "Discharge SCP", "Discharge OTP", "Charge MOS", "Discharge MOS", "GPS disconneted", "Modify PWD. in time", "Discharge On Failed", "Battery Over Temp Alarm", "Temperature sensor anomaly", "PLCModule anomaly"};
    d.set_sniffer_parent(&hub); d.set_address(9); d.set_errors_text_sensor(&text); d.set_errors_bitmask_hex_text_sensor(&hex); d.set_battery_total_alarms_active_sensor(&active);
    d.set_alarm_wireres_binary_sensor(&s[0]);
    d.set_alarm_mosotp_binary_sensor(&s[1]);
    d.set_alarm_cellquantity_binary_sensor(&s[2]);
    d.set_alarm_cursensorerr_binary_sensor(&s[3]);
    d.set_alarm_cellovp_binary_sensor(&s[4]);
    d.set_alarm_batovp_binary_sensor(&s[5]);
    d.set_alarm_chocp_binary_sensor(&s[6]);
    d.set_alarm_chscp_binary_sensor(&s[7]);
    d.set_alarm_chotp_binary_sensor(&s[8]);
    d.set_alarm_chutp_binary_sensor(&s[9]);
    d.set_alarm_cpuauxcommuerr_binary_sensor(&s[10]);
    d.set_alarm_celluvp_binary_sensor(&s[11]);
    d.set_alarm_batuvp_binary_sensor(&s[12]);
    d.set_alarm_dchocp_binary_sensor(&s[13]);
    d.set_alarm_dchscp_binary_sensor(&s[14]);
    d.set_alarm_dchotp_binary_sensor(&s[15]);
    d.set_alarm_chargemos_binary_sensor(&s[16]);
    d.set_alarm_dischargemos_binary_sensor(&s[17]);
    d.set_alarm_gpsdisconneted_binary_sensor(&s[18]);
    d.set_alarm_modifypwdintime_binary_sensor(&s[19]);
    d.set_alarm_dischargeonfailed_binary_sensor(&s[20]);
    d.set_alarm_batteryovertemp_binary_sensor(&s[21]);
    d.set_alarm_temperaturesensoranomaly_binary_sensor(&s[22]);
    d.set_alarm_plcmoduleanomaly_binary_sensor(&s[23]);
    d.on_jk_rs485_sniffer_data(9, 1, sealed(bms[1].settings, 9), "");
    bool all = true;
    for (int bit = 0; bit < 24; bit++) {
      auto f = good; f[166 + bit / 8] = 1 << (bit % 8);
      d.on_jk_rs485_sniffer_data(9, 2, sealed(f, 9), "");
      for (int i = 0; i < 24; i++) all &= s[i].state == (i == bit);
      all &= text.state == names[bit];
    }
    check("the 24 alarms, one by one, match their text", all);
    const char *more[] = {"SCP release failed", "Discharge OCP II", "Discharge OCP III", "Discharge UTP", "GPS remote lock"};
    all = true;
    for (int bit = 24; bit < 29; bit++) {
      auto f = good; f[169] = 1 << (bit - 24);
      d.on_jk_rs485_sniffer_data(9, 2, sealed(f, 9), "");
      all &= text.state == more[bit - 24] && d.errors_bitmask() == 1u << bit && active.state == 1;
    }
    check("alarms 24 to 28 are named and counted too", all);
    auto f = good; f[166] = 0x11; f[169] = 0x1A;  // a float would lose the low bits
    d.on_jk_rs485_sniffer_data(9, 2, sealed(f, 9), "");
    check("high and low alarms together: exact bitmask", d.errors_bitmask() == 0x1A000011 && hex.state == "0x1A000011");
    {
      // The nearest float of each value, as if it was written by hand: 90000 mA is 90 A, not 90.00001
      static JkRS485BmsNumber amps, low; static sensor::Sensor current, battery;
      d.set_max_discharging_current_number(&amps); d.set_charging_lowtemperature_protection_number(&low); d.set_battery_current_sensor(&current);
      bool exact = true;
      for (int ma = 100; ma <= 200000; ma += 100) {
        auto st = bms[1].settings; put32(st, 62, ma); put32(st, 98, uint32_t(-(ma % 400)));
        d.on_jk_rs485_sniffer_data(9, 1, sealed(st, 9), "");
        exact &= amps.state == (float) (ma / 1000.0) && low.state == (float) (-(ma % 400) / 10.0);
      }
      check("currents and temperatures without rounding noise", exact && amps.state == 200.0f);
      auto c = good; put32(c, 158, uint32_t(-7400)); d.on_jk_rs485_sniffer_data(9, 2, sealed(c, 9), "");
      check("measured current without rounding noise", current.state == -7.4f);
    }
    d.on_jk_rs485_sniffer_data(9, 2, sealed(good, 9), "");
    check("and cleared afterwards", d.errors_bitmask() == 0 && text.state.empty() && hex.state == "0x00000000");
  }
  bms[1].cells = good; bms[1].cells[134] = bms[1].cells[135] = bms[1].cells[136] = 0xFF; run(12000);
  check("cell resistances raise no alarm", !x0.alarm.state && !x0.dchocp.state && !x0.dchmos.state && x0.active.state == 0);
  bms[1].cells = good; bms[1].cells[191] = 1; bms[1].cells[192] = 7; run(12000);
  check("SOH stays 100 while precharging", x0.soh.state == 100);
  auto rejected = [&](int at, uint32_t v) {
    bms[1].cells = good; bms[1].cells[173] = 60; put32(bms[1].cells, at, v); run(12000);
    const bool kept = x0.soc.state == 50; bms[1].cells = good; run(12000); return kept && x0.soc.state == 50;
  };
  check("impossible frames ignored: 0 V, 4000 V, 5000 A, 9 V cell",
        rejected(150, 0) && rejected(150, 4000000) && rejected(158, 5000000) && rejected(6, 9000));
  bms[1].cells[173] = 101; run(12000); check("impossible SOC ignored", x0.soc.state == 50);
  bms[1].cells = good; put32(bms[1].cells, 158, (uint32_t) -100000); bms[1].cells[173] = 0; run(12000);
  check("valid extremes accepted (0 %, -100 A)", x0.soc.state == 0);
  bms[1].cells = good; run(12000);

  writes.clear(); collisions = 0; g_blocked_us = 0;
  u[0].charging.write_state(false); run(4000);
  check("charging OFF on BMS 1 leaves BMS 2 charging (broadcast on)", bms[1].settings[118] == 0 && bms[2].settings[118] == 1);

  writes.clear(); hub.handle_bms2sniffer_switch_or_number_uint32_event(1, 0x10, 0x007C, 271000); run(4000);
  check("battery capacity: only in its BMS (broadcast on)", writes.size() == 1 && last32(0) == 271000);

  writes.clear(); u[0].bulk.call(3.35f); run(4000);
  check("3.35 V written as 3350 mV to both BMS", writes.size() == 2 && last32(0) == 3350 && last32(1) == 3350);

  hub.set_broadcast_changes_to_all_bms(false);
  writes.clear(); u[0].scp.call(1500); run(2000);
  check("short circuit delay 1500 us written as 1500", writes.size() == 1 && last32(0) == 1500);
  writes.clear(); u[0].precharge.call(5); run(2000);
  check("precharge 5 s written as 5", writes.size() == 1 && last32(0) == 5);

  writes.clear(); u[0].heating.write_state(true); run(2000);
  check("heating toggled, undeclared bits kept (0x0251)", writes.size() == 1 && writes[0][7] == 0x02 && writes[0][8] == 0x51);

  run(20000); writes.clear(); u[0].rcv.call(0.9f); run(2000);
  check("charge time 0.9 h written as 9, float time kept", writes.size() == 1 && writes[0][7] == 9 && writes[0][8] == 25);

  // Damaged settings frames that pass the checksum: neither shown nor written back
  auto damaged = [&](int at, uint32_t v) {
    const auto saved = bms[1].settings; put32(bms[1].settings, at, v); bms[1].settings[282] ^= 0x80; run(15000);
    writes.clear(); u[0].heating.write_state(true); run(1500);
    const bool clean = !writes.empty() && !(writes[0][8] & 0x80);
    bms[1].settings = saved; run(40000); return clean && u[0].cells.state == 16 && u[0].online.state;
  };
  check("impossible settings ignored: 0 and 200 cells, 9 V", damaged(114, 0) && damaged(114, 200) && damaged(38, 9000));

  // Write verification: the BMS must report the value, its short answer is not enough
  auto value = [&](int b, int at) { return bms[b].settings[at] | bms[b].settings[at + 1] << 8; };
  run(30000); writes.clear(); bms[1].lose = 1; bms[1].mute = true; u[0].bulk.call(3.38f); run(15000);
  check("lost write sent again and applied", writes.size() == 2 && value(1, 38) == 3380 && std::fabs(u[0].bulk.state - 3.38f) < 0.001f);
  writes.clear(); bms[1].lose = 1; bms[1].mute = false; u[0].bulk.call(3.39f); run(15000);
  check("answered but not applied: sent again", writes.size() == 2 && value(1, 38) == 3390);
  writes.clear(); bms[1].lose = 99; u[0].bulk.call(3.41f); run(60000);
  check("rejected write: 3 attempts, then the entity shows the real value", writes.size() == 3 && std::fabs(u[0].bulk.state - 3.39f) < 0.001f);
  check("rejected write reported", last_failed(hub) == "BMS 1, register 0x1020: not applied, the BMS keeps its value");
  bms[1].lose = 0; writes.clear(); u[0].bulk.call(3.42f); run(15000); put32(bms[1].settings, 38, 3370); run(60000);
  check("change made later from the JK app is respected", writes.size() == 1 && value(1, 38) == 3370);
  writes.clear(); bms[1].lose = 1; u[0].bulk.call(3.43f); run(600); u[0].bulk.call(3.44f); run(30000);
  check("a newer value is not overwritten by a retry", value(1, 38) == 3440 && writes.size() == 2);
  writes.clear(); bms[1].lose = 1; u[0].rcv.call(1.2f); run(15000);
  check("lost charge time sent again", writes.size() == 2 && bms[1].info[266] == 12 && bms[1].info[267] == 25);
  writes.clear(); bms[1].lose = 1; u[0].heating.write_state(false); run(15000);
  check("lost 16-bit switch sent again, other bits kept", writes.size() == 2 && value(1, 282) == 0x0250);
  writes.clear(); bms[1].lose = 1; u[0].charging.write_state(true); run(15000);
  check("lost charging switch sent again to that BMS only", writes.size() == 2 && writes[1][0] == 1 && value(1, 118) == 1);
  writes.clear(); bms[1].lose = 99; bms[1].mute = true; u[0].bulk.call(3.36f); run(600); bms[1].alive = false; run(60000);
  bms[1].lose = 0; bms[1].alive = true; run(60000);
  check("no old write reaches a BMS that comes back", writes.size() <= 1 && value(1, 38) == 3440);

  // Registers shared by several settings, with different settings in each BMS
  hub.set_broadcast_changes_to_all_bms(true);
  bms[1].settings[282] = 0x50; bms[1].settings[283] = 0x02; bms[2].settings[282] = 0x04; bms[2].settings[283] = 0x05;
  bms[1].info[266] = 10; bms[1].info[267] = 25; bms[2].info[266] = 7; bms[2].info[267] = 30; run(320000);
  uint32_t ok_before = verified(hub), bad_before = failed(hub);
  u[0].heating.write_state(true); run(15000);
  check("broadcast switch: BMS 2 changes that switch only", value(1, 282) == 0x0251 && value(2, 282) == 0x0505);
  u[1].display.write_state(true); run(15000);
  check("the same from BMS 2", value(1, 282) == 0x0251 && value(2, 282) == 0x0515);
  u[0].heating.write_state(false); run(15000);
  check("broadcast switch off", value(1, 282) == 0x0250 && value(2, 282) == 0x0514);
  u[0].rcv.call(0.9f); run(60000);
  check("broadcast charge time: BMS 2 keeps its float time", bms[1].info[266] == 9 && bms[1].info[267] == 25 && bms[2].info[266] == 9 && bms[2].info[267] == 30);
  u[1].rfv.call(2.0f); run(60000);
  check("broadcast float time: both keep their charge time", bms[1].info[266] == 9 && bms[1].info[267] == 20 && bms[2].info[267] == 20);
  check("those writes counted as verified, none failed", verified(hub) == ok_before + 10 && failed(hub) == bad_before);
  bool both = true;
  for (int gap = 0; gap < 3000; gap += 100) {  // an old settings frame may arrive between the two changes
    const bool on = (gap / 100) % 2 == 0;
    u[0].heating.write_state(on); run(gap); u[0].display.write_state(!on); run(12000);
    both &= value(1, 282) == (on ? 0x0241 : 0x0250) && value(2, 282) == (on ? 0x0505 : 0x0514);
  }
  check("two switches in a row, any gap: both changes kept", both);

  const uint32_t frames_before = g_blocked_us;
  for (int i = 0; i < 40; i++) { u[i % 2].bulk.call(3.40f + i * 0.001f); run(35); }
  run(30000);
  check("no transmission over an answer in flight", collisions == 0);
  check("writes do not block the loop", g_blocked_us - frames_before < 20000);
  check("fast slider changes: the last value reaches both BMS", bms[1].settings[38] == (3439 & 0xFF) && bms[2].settings[38] == (3439 & 0xFF));

  check("temperature read", std::fabs(u[1].temp.state - 21.0f) < 0.01f);
  bms[2].alive = false; bms[2].polls = 0; run(45000);
  check("silent BMS goes offline, the other stays online", !u[1].online.state && u[0].online.state);
  check("silent BMS: alarm unknown, voltage and resistance N/A", !u[1].alarm.has_state() && std::isnan(u[1].cell.state) && std::isnan(u[1].res.state));
  const bool display_before = u[1].display.state; bad_before = failed(hub);
  writes.clear(); u[1].bulk.call(3.45f); u[1].rcv.call(1); u[1].display.write_state(!display_before); run(3000);
  bool to2 = false; for (auto &w : writes) to2 |= w[0] == 2;
  check("nothing written to a silent BMS", !to2);
  check("change rejected: the entities keep their state, 3 failures", writes.empty() && std::isnan(u[1].bulk.state) &&
        u[1].display.state == display_before && failed(hub) == bad_before + 3);
  u[0].bulk.call(3.41f); u[0].heating.write_state(!u[0].heating.state); run(15000);
  check("broadcast with BMS 2 silent: BMS 1 written, BMS 2 reported", value(1, 38) == 3410 && failed(hub) == bad_before + 5 &&
        last_failed(hub) == "BMS 2, register 0x1114: BMS not connected");
  check("silent BMS: temperature and active alarms N/A", std::isnan(u[1].temp.state) && std::isnan(u[1].active.state));
  bms[2].alive = true; run(60000);
  check("BMS comes back online", u[1].online.state && !std::isnan(u[1].cell.state));
  bad_before = failed(hub); writes.clear(); u[1].bulk.call(3.42f); run(15000);
  check("and accepts changes again", value(2, 38) == 3420 && value(1, 38) == 3420 && failed(hub) == bad_before);

  // Cell numbers: bytes 78 and 79 (picked by the BMS at another moment) say 1, the frame says 14 and 12
  { const auto before = bms[1].cells;
    bms[1].cells[6 + 2 * 13] += 5; bms[1].cells[6 + 2 * 11] -= 5; run(8000);
    check("highest and lowest cell numbers belong to the voltages of the frame", u[0].max_nr.state == 14 && u[0].min_nr.state == 12);
    bms[1].cells = before; run(8000); }

  // A BMS that still sends its settings, but whose cell info is always rejected
  // 12 s need the cells read every 2 s: with the default 5 s, a silence of 7 s may already reach them
  hub.set_cell_info_interval(2000); hub.set_settings_interval(30000); hub.set_poll_interval(450); hub.set_bms_poll_gap(900);
  offline_timeout(u[0].dev, 12000); offline_timeout(u[1].dev, 12000); run(20000);
  { const auto before = bms[2].cells; const uint32_t from = g_now;
    put32(bms[2].cells, 150, 900000); uint32_t gone = 0, flips = 0; bool last = true;  // 900 V
    while (g_now - from < 90000) {
      run(500);
      if (u[1].online.state != last) { last = u[1].online.state; flips++; if (!last && !gone) gone = g_now - from; }
    }
    printf("      offline after %.1f s\n", gone / 1000.0);
    check("cell info always rejected: BMS offline in 9-21 s, its old values are not kept",
          gone >= 9000 && gone <= 21000 && flips == 1 && std::isnan(u[1].soc.state) && u[0].online.state);
    bms[2].cells = before; run(40000);
    check("good cell info again: BMS back online", u[1].online.state && !std::isnan(u[1].soc.state)); }
  { const uint32_t from = g_now; bms[2].alive = false; uint32_t gone = 0;
    while (g_now - from < 40000 && !gone) { run(500); if (!u[1].online.state) gone = g_now - from; }
    printf("      offline after %.1f s\n", gone / 1000.0);
    check("offline_timeout 12 s: silent BMS offline in 21 s at most", gone > 0 && gone <= 21000);
    bms[2].alive = true; run(60000);
    check("and back online", u[1].online.state && u[0].online.state); }
  { bms[1].lose = 0; bool always = true;
    for (int i = 0; i < 20; i++) {  // at different moments of the polling
      run(20000 + i * 97); bms[2].alive = false; run(7000); bms[2].alive = true;
      for (int j = 0; j < 40; j++) { run(500); always &= u[1].online.state; }
    }
    check("a 7 s silence does not take the BMS offline", always); }
  // Charge and float times: a damaged frame that passes the checksum is neither shown nor written back
  hub.set_broadcast_changes_to_all_bms(false); run(320000);
  { const auto good_info = bms[1].info; const float shown = u[0].rcv.state; bool kept = true; int polls = 0;
    for (int at = 0; at < 3; at++) {  // the damaged one is asked for by the 5 minute poll
      bms[1].info[266] = 0xFF - at; bms[1].info[267] = 0xEE; const uint32_t from = g_now;
      while (g_now - from < 320000 && bms[1].info != good_info) {
        run(5); for (auto &f : in_flight) if (f.second.size() == 308 && f.second[4] == 3 && f.second[300] == 1) { bms[1].info = good_info; polls++; }
      }
      run(10000); kept &= u[0].rcv.state == shown;
    }
    writes.clear(); u[0].rfv.call(3.0f); run(15000);
    check("damaged charge time read once: not shown, not written back", polls == 3 && kept && writes.size() == 1 &&
          writes[0][7] == good_info[266] && writes[0][8] == 30);
    writes.clear(); u[0].rcv.call(1.1f); run(700); u[0].rfv.call(1.3f); run(700); u[0].rcv.call(1.7f); run(15000);
    check("both times changed in a row: both kept", bms[1].info[266] == 17 && bms[1].info[267] == 13 && std::fabs(u[0].rcv.state - 1.7f) < 0.01f);
    bms[1].info[266] = 22; run(320000);
    check("charge time changed in the JK app is shown", std::fabs(u[0].rcv.state - 2.2f) < 0.01f); }

  hub.set_cell_info_interval(5000); hub.set_settings_interval(10000); hub.set_poll_interval(750); hub.set_bms_poll_gap(2500);
  // An adapter that returns the requests is not taken for a real master
  { auto polled = [&] { const int before = bms[1].polls; run(120000); return bms[1].polls - before; };
    const int without = polled(); echo = true; const int with = polled();
    printf("      requests in 120 s: %d without echo, %d with echo\n", without, with);
    writes.clear(); u[0].heating.write_state(!u[0].heating.state); u[0].bulk.call(3.37f); run(20000);
    check("adapter with echo: same polling, writes applied once, both online", with >= without - 2 && writes.size() == 2 &&
          value(1, 38) == 3370 && u[0].online.state && u[1].online.state);
    echo = false; }
  // Settings that have an order
  const auto set = [&](int b, int reg, int32_t v) { put32(bms[b].settings, 6 + reg, (uint32_t) v); };
  for (int b : {1, 2}) {
    set(b, 0x28, 2500); set(b, 0x04, 2600); set(b, 0x08, 2650); set(b, 0x1C, 2640); set(b, 0x24, 3349); set(b, 0x18, 3445);
    set(b, 0x20, 3450); set(b, 0x10, 3444); set(b, 0x0C, 3610); set(b, 0x4C, 500); set(b, 0x50, 450); set(b, 0x7C, 304000);
  }
  run(25000);
  const auto refused = [&](JkRS485BmsNumber &n, float v) {
    writes.clear(); const float shown = n.state; const uint32_t f = hub.get_writes_failed(); n.call(v); run(4000);
    return writes.empty() && n.state == shown && hub.get_writes_failed() == f + 1; };
  const auto written = [&](JkRS485BmsNumber &n, float v, size_t count) { writes.clear(); n.call(v); run(4000); return writes.size() == count; };
  check("SOC 0% voltage below the undervoltage protection: refused, with the reason", refused(u[0].soc0, 2.55f) &&
        hub.get_last_failed_write().find("SOC 0% voltage below the undervoltage protection") != std::string::npos);
  printf("      %s\n", hub.get_last_failed_write().c_str());
  check("undervoltage protection above the SOC 0% voltage: refused", refused(u[0].uvp, 2.645f));
  check("charge voltage at the overvoltage protection: refused", refused(u[0].bulk, 3.61f));
  check("overtemperature protection at its recovery: refused", refused(u[0].chg_ot, 45));
  check("the right ones are written", written(u[0].soc0, 2.60f, 1) && written(u[0].soc0, 2.62f, 1) && written(u[0].chg_ot, 48, 1));
  writes.clear(); u[0].soc0.call(2.58f); u[0].uvp.call(2.55f); u[0].soc0.call(2.58f); run(6000);
  check("two in a row: the one still on its way counts", writes.size() == 2 && value(1, 6 + 0x04) == 2550 && value(1, 6 + 0x1C) == 2580);
  set(1, 0x04, 2800); run(25000);
  check("a BMS already wrong: better values are written, worse ones are not", refused(u[0].soc0, 2.50f) && written(u[0].soc0, 2.70f, 1) && written(u[0].uvp, 2.60f, 1));
  hub.set_broadcast_changes_to_all_bms(true); set(2, 0x04, 2700); set(2, 0x1C, 2710); run(25000);
  writes.clear(); u[0].soc0.call(2.65f); run(6000);
  check("broadcast: not to the BMS where it is wrong", writes.size() == 1 && value(1, 6 + 0x1C) == 2650 && value(2, 6 + 0x1C) == 2710 &&
        hub.get_last_failed_write().find("BMS 2") == 0);
  hub.set_broadcast_changes_to_all_bms(false);
  u[0].dev.set_check_settings(false);
  check("check_settings: false, everything is written", written(u[0].soc0, 2.50f, 1));
  u[0].dev.set_check_settings(true);
  check("battery capacity: read only", refused(u[0].capacity, 283));
  u[0].capacity.set_allow_write(true);
  check("battery capacity with allow_write: written", written(u[0].capacity, 283, 1));

  // Extra resistance per cell: synthetic bank, cell 3 with +0.30 mOhm, cell 5 less charged (-12 mV)
  {
    CellExtraResistance e;
    float v[16], drift = 0;
    uint32_t t = 0, first = 0;
    const auto feed = [&](int seconds, float bad, float base = 3.30f) {
      for (int s = 0; s < seconds; s++, t += 1000) {
        const float amps = (t / 600000) % 2 ? -40.0f : 15.0f;
        drift += 1e-7f;  // cell 8 drifts slowly, 0.36 mV/h
        for (int c = 0; c < 16; c++)
          v[c] = base + amps * 0.0002f + (c == 2 ? amps * bad : 0) - (c == 4 ? 0.012f : 0) + (c == 7 ? drift : 0);
        for (auto &x : v) x = roundf(x * 1000) / 1000;
        e.update(t, v, 16, amps);
        if (!first && e.ready()) first = t;
      }
    };
    feed(60, 0.0003f);
    check("extra resistance: nothing is shown without enough data", std::isnan(e.milliohm(2)));
    feed(4 * 3600, 0.0003f);
    printf("      after %u min: cell 3 %.2f, cell 5 %.2f, cell 8 %.2f\n", first / 60000, e.milliohm(2), e.milliohm(4), e.milliohm(7));
    check("extra resistance: the bad connection is measured", std::fabs(e.milliohm(2) - 0.30f) < 0.05f);
    check("extra resistance: a cell less charged is not a bad connection", std::fabs(e.milliohm(4)) < 0.05f && std::fabs(e.milliohm(7)) < 0.05f);
    const float before = e.milliohm(2);
    feed(3600, 0.0030f, 3.45f);
    check("extra resistance: nearly full, it is not measured", e.milliohm(2) == before);
    feed(12 * 3600, 0.0f);
    check("extra resistance: a repair is noticed", e.milliohm(2) < 0.05f);
    v[3] = NAN;
    check("extra resistance: a cell without voltage is not used", !e.update(t, v, 16, 50) && !e.update(t + 1000, v, 2, 50));
  }
  // The same through the frames of the BMS
  {
    auto &b = bms[2];
    b.alive = true;
    static sensor::Sensor extra3, extra_max, extra_nr;
    u[1].dev.set_cell_extra_resistance_sensor(2, &extra3);
    u[1].dev.set_cell_extra_resistance_max_sensor(&extra_max);
    u[1].dev.set_cell_extra_resistance_max_cell_number_sensor(&extra_nr);
    const auto amps = [&](int a) {
      put32(b.cells, 126 + 32, uint32_t(a * 1000));
      for (int c = 0; c < 16; c++) { const int mv = 3300 + (c == 2 ? a / 2 : 0); b.cells[6 + 2 * c] = mv; b.cells[7 + 2 * c] = mv >> 8; }
    };
    for (int i = 0; i < 12; i++) { amps(i % 2 ? -60 : 40); run(120000); }
    printf("      cell %.0f: %.2f mOhm\n", extra_nr.state, extra_max.state);
    check("extra resistance: published with the number of the cell", extra_nr.state == 3 && std::fabs(extra3.state - 0.5f) < 0.05f && extra_max.state == extra3.state);
    b.alive = false; run(120000);
    check("extra resistance: unknown while the BMS is offline", std::isnan(extra3.state) && std::isnan(extra_max.state) && std::isnan(extra_nr.state));
    b.alive = true; run(120000);
    check("extra resistance: back with the BMS, without measuring again", std::fabs(extra3.state - 0.5f) < 0.1f);
  }
  return failures;
}
