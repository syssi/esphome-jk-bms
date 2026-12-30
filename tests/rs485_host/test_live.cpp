// Short reads (live_interval) between the complete frames, with the real sniffer and BMS
// components against simulated JK-PB on a virtual RS485 bus.
#include <map>
#include "jk_rs485_bms/jk_rs485_bms.h"
using namespace esphome;
using namespace esphome::jk_rs485_bms;
using Bytes = std::vector<uint8_t>;

uint32_t g_now = 1000, g_blocked_us = 0;
std::deque<uint8_t> g_rx;

enum Live { ANSWERS, SILENT, REFUSES, CUT, DAMAGED, OTHER_MAP };
struct Fake {
  Live live{ANSWERS}; bool alive{true}; bool full{true};
  uint32_t mv{53000}, alarms{0}; int32_t ma{-10000}; uint8_t soc{50};
  uint32_t settings[80]{}; int live_asked{0};
};
static std::map<int, Fake> bms;
static std::deque<std::pair<uint32_t, uint8_t>> in_flight;
static int collisions, live_polls, bad_requests, failures;
static uint32_t last_end, shortest_pause;
static bool echo;

static Bytes with_crc(Bytes b) {
  uint16_t c = 0xFFFF;
  for (auto x : b) { c ^= x; for (int i = 0; i < 8; i++) c = (c & 1) ? (c >> 1) ^ 0xA001 : c >> 1; }
  b.push_back(c); b.push_back(c >> 8); return b;
}
static void le32(Bytes &f, int at, uint32_t v) { for (int i = 0; i < 4; i++) f[at + i] = v >> (8 * i); }
static void be32(Bytes &f, int at, uint32_t v) { for (int i = 0; i < 4; i++) f[at + i] = v >> (24 - 8 * i); }
// 115200 baud: 11 bytes per ms, after the time the BMS takes to answer
static void answer(const Bytes &b, uint32_t delay) {
  for (size_t i = 0; i < b.size(); i++) in_flight.push_back({g_now + delay + i / 11, b[i]});
  last_end = in_flight.back().first;
}
void bus_tx(const Bytes &f) {
  if (!in_flight.empty()) collisions++;
  if (last_end) shortest_pause = std::min(shortest_pause, g_now - last_end);
  if (echo) for (auto b : f) g_rx.push_back(b);
  const int a = f[0];
  if (f[1] == 0x03) {
    live_polls++;
    // 12 registers from 0x1290, nothing else
    bad_requests += f != with_crc({uint8_t(a), 0x03, 0x12, 0x90, 0x00, 0x0C});
    if (!bms.count(a) || !bms[a].alive) return;
    auto &b = bms[a]; b.live_asked++;
    if (b.live == SILENT) return;
    if (b.live == REFUSES) return answer(with_crc({uint8_t(a), 0x83, 0x02}), 16);
    Bytes r(27, 0); r[0] = a; r[1] = 3; r[2] = 24;
    be32(r, 3, b.live == OTHER_MAP ? 3312 : b.mv); be32(r, 3 + 8, b.ma); be32(r, 3 + 16, b.alarms); r[3 + 22] = 1; r[3 + 23] = b.soc;
    r = with_crc(r);
    if (b.live == CUT) r.resize(12);
    if (b.live == DAMAGED) r[5] ^= 0x40;
    return answer(r, 16);
  }
  if (!bms.count(a) || !bms[a].alive || !bms[a].full) return;
  auto &b = bms[a];
  if (f[2] != 0x16) {
    b.settings[f[3] / 4] = uint32_t(f[7]) << 24 | f[8] << 16 | f[9] << 8 | f[10];
    return answer(with_crc(Bytes(f.begin(), f.begin() + 6)), 30);
  }
  const int type = f[3] == 0x1E ? 1 : f[3] == 0x20 ? 2 : 3;
  Bytes r(300, 0); r[0] = 0x55; r[1] = 0xAA; r[2] = 0xEB; r[3] = 0x90; r[4] = type; r[300 - 1] = 0;
  if (type == 1) { b.settings[27] = 16; for (int i = 0; i < 60; i++) le32(r, 6 + 4 * i, b.settings[i]); r[270] = a; }
  if (type == 2) {
    for (int c = 0; c < 16; c++) { r[6 + 2 * c] = 0x1C; r[7 + 2 * c] = 0x0D; }
    le32(r, 150, b.mv); le32(r, 158, b.ma); le32(r, 166, b.alarms); r[173] = b.soc;
  }
  uint8_t s = 0; for (int i = 0; i < 299; i++) s += r[i];
  r[299] = s;
  const Bytes ack = with_crc({uint8_t(a), 0x10, 0x16, f[3], 0, 1}); r.insert(r.end(), ack.begin(), ack.end());
  answer(r, 60);
}
static void check(const char *what, bool ok) { printf("%s  %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; }

struct Unit { JkRS485Bms dev{}; binary_sensor::BinarySensor online, ovp, high; sensor::Sensor v, i, p, charge, discharge, soc, active; text_sensor::TextSensor hex; };
struct Bench {
  jk_rs485_sniffer::JkRS485Sniffer hub{}; std::deque<Unit> u; uint32_t tick{0};
  Bench(int n, uint32_t live) {
    g_now = 1000; g_rx.clear(); in_flight.clear(); bms.clear(); collisions = live_polls = bad_requests = 0; last_end = 0; shortest_pause = 9999;
    hub.set_talk_pin_needed(false); if (live) hub.set_live_interval(live);
    hub.setup();
    for (int k = 1; k <= n; k++) {
      bms[k]; auto &x = u.emplace_back(); auto &d = x.dev;
      d.set_sniffer_parent(&hub); d.set_address(k); hub.register_device(&d);
      d.set_status_online_binary_sensor(&x.online); d.set_battery_voltage_sensor(&x.v); d.set_battery_current_sensor(&x.i);
      d.set_battery_power_sensor(&x.p); d.set_battery_power_charging_sensor(&x.charge); d.set_battery_power_discharging_sensor(&x.discharge);
      d.set_battery_capacity_state_of_charge_sensor(&x.soc); d.set_alarm_cellovp_binary_sensor(&x.ovp);
      d.set_alarm_plcmoduleanomaly_binary_sensor(&x.high); d.set_battery_total_alarms_active_sensor(&x.active);
      d.set_errors_bitmask_hex_text_sensor(&x.hex); d.setup();
    }
  }
  void run(uint32_t ms) {
    for (const uint32_t end = g_now + ms; g_now < end; g_now += 4, tick += 4) {
      while (!in_flight.empty() && in_flight.front().first <= g_now) { g_rx.push_back(in_flight.front().second); in_flight.pop_front(); }
      if (tick % 8 == 0) hub.loop();
      if (tick % 3000 == 0) for (auto &x : u) x.dev.update();
    }
  }
  // Average and worst time (ms) until a new current reaches every sensor
  std::pair<uint32_t, uint32_t> delay(int changes) {
    uint64_t total = 0; uint32_t worst = 0, n = 0;
    for (int c = 1; c <= changes; c++) {
      for (auto &[a, b] : bms) b.ma = 1000 * c + a;
      const uint32_t from = g_now; std::vector<bool> seen(u.size());
      while (std::count(seen.begin(), seen.end(), false) && g_now - from < 60000) {
        run(4);
        for (size_t k = 0; k < u.size(); k++)
          if (!seen[k] && std::fabs(u[k].i.state - (c + (k + 1) / 1000.0f)) < 1e-4f) { seen[k] = true; total += g_now - from; worst = std::max(worst, g_now - from); n++; }
      }
      run(137 * c % 1000);
    }
    return {n ? total / n : 99999, worst};
  }
};

int main() {
  { Bench b(2, 0); b.run(120000);
    check("not configured: no short read is ever sent", live_polls == 0 && b.u[0].online.state); }
  { Bench b(2, 400); b.run(60000);
    auto &x = b.u[0]; auto &f = bms[1];
    check("both BMS online, short reads received, exact request", x.online.state && b.u[1].online.state && b.hub.get_live_received() > 50 && bad_requests == 0);
    const auto d = b.delay(60); printf("      (2 BMS: a change is seen in %u ms on average, %u at most)\n", d.first, d.second);
    check("2 BMS: a change is seen in less than 0.5 s on average", d.first < 500 && d.second < 1500);
    f.mv = 52500; f.ma = -98765; f.soc = 47; f.alarms = 1u << 4 | 1u << 23 | 1u << 24; bms[2].ma = 12345; b.run(1500);
    check("negative current, power and SOC", x.v.state == 52.5f && x.i.state == -98.765f && x.soc.state == 47 && std::fabs(x.p.state + 5185.16f) < 0.1f && x.charge.state == 0 && x.discharge.state > 5185);
    check("alarms, each in its place", x.ovp.state && x.high.state && x.active.state == 3 && x.hex.state == "0x01800010");
    check("the other BMS keeps its own values", b.u[1].i.state == 12.345f && !b.u[1].ovp.state);
    f.alarms = 0; b.run(1500); check("alarms cleared", !x.ovp.state && x.active.state == 0 && x.hex.state == "0x00000000");
    check("no collisions, never less than 50 ms of silence, nothing damaged", collisions == 0 && shortest_pause >= 50 && b.hub.get_frames_damaged() == 0);
    bool ok = true;
    for (int k = 0; k < 40; k++) {
      b.run(3000 + 371 * k % 2000); const uint32_t before = b.hub.get_writes_verified(), asked = g_now;
      b.hub.handle_bms2sniffer_switch_or_number_uint32_event(1 + k % 2, 0x10, 0x20, 3400 + k);
      while (b.hub.get_writes_verified() == before && g_now - asked < 40000) b.run(8);
      ok &= g_now - asked < 14000;
    }
    check("40 writes verified, none sent again nor failed", ok && b.hub.get_writes_retried() == 0 && b.hub.get_writes_failed() == 0 && collisions == 0);
    f.full = false; b.run(70000);
    check("a BMS that only answers the short reads goes offline", !x.online.state && b.u[1].online.state);
    f.full = true; b.run(30000); check("and comes back with its complete frames", x.online.state && x.i.state == f.ma / 1000.0f);
    f.alive = false; b.run(70000); const float gone = x.i.state; b.run(5000);
    check("a BMS disconnected goes offline and shows no value", !x.online.state && std::isnan(gone)); }
  for (const Live bad : {SILENT, REFUSES, CUT, DAMAGED}) {
    Bench b(2, 400); bms[1].live = bad; b.run(60000); const int asked = bms[1].live_asked, other = bms[2].live_asked; b.run(240000);
    const char *names[] = {"", "does not answer", "refuses", "cuts", "damages"};
    char text[120]; snprintf(text, sizeof(text), "BMS 1 %s the short reads: it is left with the complete frames, BMS 2 not affected", names[bad]);
    check(text, asked <= 3 && bms[1].live_asked == asked && bms[2].live_asked - other > 300 && b.u[0].online.state && b.u[1].online.state && b.u[0].i.state == -10);
    bms[1].live = ANSWERS; b.run(300000); check("   and asked again later", bms[1].live_asked > asked + 10); }
  { Bench b(1, 400); bms[1].live = OTHER_MAP; bool wrong = false;
    for (int k = 0; k < 15000; k++) { b.run(4); wrong |= b.u[0].v.state < 40 && !std::isnan(b.u[0].v.state) && b.u[0].online.state; }
    check("a JK with another register map: its short reads are ignored", !wrong && b.u[0].v.state == 53 && live_polls > 20); }
  { echo = true; Bench b(2, 400); b.run(60000); const auto d = b.delay(20); echo = false;
    check("RS485 adapter that returns what is sent: the same", d.first < 500 && b.hub.get_live_unanswered() == 0 && b.u[0].online.state && collisions == 0); }
  for (const uint32_t live : {0, 1000}) { Bench b(15, live); b.run(180000);
    const auto d = b.delay(40); bool online = true; for (auto &x : b.u) online &= x.online.state;
    printf("      (15 BMS, %s: a change is seen in %.1f s on average, %.1f at most)\n", live ? "short reads" : "complete frames only", d.first / 1000.0, d.second / 1000.0);
    check("15 BMS: all online, no collisions", online && collisions == 0);
    if (live) check("15 BMS: a change is seen in less than 3 s on average", d.first < 3000); }
  return failures;
}
