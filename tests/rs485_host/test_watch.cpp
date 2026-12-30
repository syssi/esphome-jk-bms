// Countdown to the overcurrent cut-off and watch of the settings.
#include "bench.h"

// A JK that cuts the discharge when it stays at 90 A or more for 30 s
static float cut_after(Bench &b, int k, int32_t ma) {
  const uint32_t from = g_now; bms[k].ma = ma; b.run(30000); return (g_now - from) / 1000.0f;
}

int main() {
  { Bench b(2, 500); b.run(20000); auto &x = b.u[0]; auto &f = bms[1];
    check("normal current: the whole delay is left, no warning", x.left.state == 30 && x.warning.has && !x.warning.state);
    f.ma = -89900; b.run(60000); check("just below the limit: nothing", x.left.state == 30 && !x.warning.state);
    f.ma = -98000; b.run(5000); check("peak of 5 s: counted, no warning", x.left.state >= 23 && x.left.state <= 25 && !x.warning.state);
    f.ma = -50000; b.run(3500); check("it goes back to normal", x.left.state == 30 && x.dev.get_discharge_overcurrent_time() == 0);
    f.ma = -95000; b.run(12000); check("12 s: warning, the other BMS without it", x.warning.state && !b.u[1].warning.state && b.u[1].left.state == 30);
    f.ma = -80000; b.run(1000); f.ma = -95000; b.run(8000);
    check("a dip of 1 s does not restart it", x.left.state <= 10 && x.warning.state);
    cut_after(b, 1, -95000); check("never negative", x.left.state == 0);
    f.ma = 0; b.run(4000); check("after the cut-off: warning removed", !x.warning.state && x.left.state == 30);
    f.ma = 95000; b.run(12000); check("the same when charging, not counted as discharge", x.warning.state && x.left.state <= 20 && x.dev.get_discharge_overcurrent_time() == 0);
    f.ma = -10000; b.run(4000); f.settings[14] = 60000; f.settings[15] = 10; b.run(40000); f.ma = -61000; b.run(5000);
    check("limit and delay as set in the BMS", x.warning.state && x.left.state <= 6 && x.dev.get_discharge_limit() == 60);
    f.alive = false; b.run(70000); check("BMS disconnected: no countdown", std::isnan(x.left.state) && !x.warning.has); }

  g_flash.clear(); g_flash_writes = 0;
  { Bench b(2, 0); b.run(60000); auto &x = b.u[0]; auto &f = bms[1];
    check("first time: the settings are saved, both BMS the same", x.changed.state == "OK" && b.u[1].different.state == "OK" && g_flash_writes == 2);
    f.settings[14] = 75000; b.run(40000);
    check("changed elsewhere", x.changed.state == "max discharging current 75 A (was 90 A)");
    check("and different from the other", b.u[1].different.state == "max discharging current 90 A (BMS 1: 75 A)");
    f.settings[69] = 0x0040; b.run(40000);
    check("a switch too", x.changed.state == "max discharging current 75 A (was 90 A); charging float mode off (was on)");
    check("nothing saved meanwhile", g_flash_writes == 2); }
  { Bench b(2, 0, [](int k, Fake &f) { if (k == 1) f.settings[14] = 75000; }); b.run(60000); auto &x = b.u[0]; auto &f = bms[1];
    check("still known after a restart", x.changed.state == "max discharging current 75 A (was 90 A)");
    x.dev.accept_settings(); b.run(40000); check("accepted", x.changed.state == "OK" && g_flash_writes == 3);
    b.hub.handle_bms2sniffer_switch_or_number_uint32_event(1, 0x10, 0x38, 80000); b.run(60000);
    check("changed from here: not reported, copy updated", f.settings[14] == 80000 && x.changed.state == "OK" && g_flash_writes == 4);
    f.settings[14] = 75000; b.run(40000); check("changed back elsewhere: reported", x.changed.state == "max discharging current 75 A (was 80 A)");
    f.alive = false; b.run(70000); check("BMS disconnected", x.changed.state == "Offline");
    f.alive = true; b.run(60000); check("and reported again when it is back", x.changed.state == "max discharging current 75 A (was 80 A)");
    for (int i = 0; i < 27; i++) f.settings[i] += 7; f.settings[4] += 9; b.run(40000);
    check("a long list fits in Home Assistant", x.changed.state.size() <= 255 && x.changed.state.size() > 200); }
  { g_flash.clear(); Bench b(1, 0); b.run(60000); auto &f = bms[1]; bool reported = false; int reads = 0;
    for (int k = 0; k < 6; k++) {  // a damaged frame that passes the 8-bit sum: another value, once
      f.settings[8] = 3450 + k;
      while (b.u[0].dev.last_read(8) != 3450 + k) { b.run(4); reported |= b.u[0].changed.state != "OK"; }
      f.settings[8] = 0; reads++;
      for (int i = 0; i < 5000; i++) { b.run(4); reported |= b.u[0].changed.state != "OK"; }
    }
    check("a value read only once is not reported", !reported && reads == 6 && g_flash_writes >= 1); }
  { OvercurrentWatch w; w.update(1000, 50, 90); w.update(31000, 95, 90);
    check("after 30 s without readings, 2 s at most are counted", w.elapsed() == 2);
    w.update(0xFFFFFF00u, 95, 0); OvercurrentWatch z; z.update(0xFFFFFF00u, 95, 90); z.update(0xFFFFFF00u + 5000, 95, 90);
    check("right when the clock of the ESP overflows, and without a limit", !w.counting() && z.elapsed() == 5); }
  g_flash.clear(); g_flash_writes = 0; measure_connections = true;
  const auto load = [](Bench &b, int minutes) { for (int i = 0; i < minutes; i++) { for (auto &[a, x] : bms) x.ma = i % 4 < 2 ? 50000 : -30000; b.run(60000); } };
  float before = NAN;
  { Bench b(1, 0); load(b, 40); before = b.u[0].extra3.state; check("connection of cell 3 measured", std::fabs(before - 0.4f) < 0.06f);
    check("only the settings saved so far", g_flash_writes == 1);
    b.u[0].dev.on_safe_shutdown(); check("saved before a restart", g_flash_writes == 2); }
  { Bench b(1, 0); b.run(70000); check("known again after one minute", std::fabs(b.u[0].extra3.state - before) < 0.02f && b.u[0].extra_max.state == b.u[0].extra3.state);
    b.u[0].dev.reset_cell_extra_resistance(); check("started again after a repair", std::isnan(b.u[0].extra3.state)); }
  { Bench b(1, 0); b.run(70000); check("and it stays so after another restart", std::isnan(b.u[0].extra3.state)); }
  { CellExtraResistance r; CellExtraResistance::Saved bad{1, 16, NAN, {}}; const bool nan = r.restore(bad); bad.weight = 1000; bad.cells = 200; const bool cells = r.restore(bad); bad.cells = 16; bad.sum[3] = INFINITY;
    check("damaged copies are not used", !nan && !cells && !r.restore(bad)); }
  measure_connections = false;
  g_flash.clear(); g_flash_writes = 0;
  { Bench b(2, 0, [](int, Fake &f) { f.times = 0x020F; }); b.run(120000); auto &x = b.u[0]; auto &f = bms[1];
    check("times: saved once, both the same", x.changed.state == "OK" && b.u[1].different.state == "OK" && g_flash_writes <= 4);
    f.times = 0x0A0F; b.run(700000);
    check("charge time changed elsewhere", x.changed.state == "request charge voltage time 1 h (was 0.2 h)" && b.u[1].different.state == "request charge voltage time 0.2 h (BMS 1: 1 h)");
    b.hub.handle_bms2sniffer_switch_or_number_uint16_event(1, 0x15, 0x04, 0x020A, 0xFFFF); b.run(120000);
    check("times changed from here: not reported", f.times == 0x020A && x.changed.state == "OK"); }
  { auto &copy = g_flash[0x4A4B5301]; copy.resize(4 + 35 * 4); int32_t old = 88000; memcpy(&copy[4 + 14 * 4], &old, 4);
    Bench b(1, 0, [](int, Fake &f) { f.times = 0x020A; }); b.run(120000);
    check("a copy of the version without times is kept", b.u[0].changed.state == "max discharging current 90 A (was 88 A)" && g_flash[0x4A4B5301].size() == 4 + 36 * 4); }
  { Bench b(2, 500); b.run(20000); const auto seconds = [&](int n) { float v = 0; for (int i = 0; i < n; i++) { b.run(1000); v = b.hub.limit_discharge(165, 150); } return v; };
    check("limit of the whole bank: the usual one", seconds(3) == 150);
    bms[2].ma = -96000; const float early = seconds(3), then = seconds(6);
    check("lower when one of them is over its limit", early == 150 && std::fabs(then - 165 * 0.85f * 90 / 96) < 0.5f);
    bms[2].alive = false; b.run(70000); check("given back with the BMS disconnected", seconds(80) == 150 && std::isnan(b.hub.limit_discharge(100, NAN))); }
  { jk_rs485_sniffer::DischargeRelief r; uint32_t t = 1000; const auto step = [&](float over, float a, float total) { t += 1000; r.add(t, over, a, 90, total); return r.get(t, 160); };
    check("discharge limit: normal until 5 s over the limit", step(0, 50, 90) == 160 && step(4, 98, 170) == 160);
    const float cut = step(5, 100, 170); check("then the BMS is brought to 85 % of its limit", std::fabs(cut - 170 * 0.765f) < 0.01f);
    bool held = true; for (int i = 0; i < 59; i++) held &= step(0, 76, 130) == cut;
    float last = cut; bool slow = true; int n = 0; for (; last < 160 && n < 200; n++) { const float v = step(0, 70, 120); slow &= v >= last && v - last <= 1.01f; last = v; }
    check("held for one minute and given back little by little", held && slow && n > 25 && n < 40);
    check("missing readings change nothing", step(NAN, 100, 170) == 160 && step(9, NAN, 170) == 160 && step(9, 100, NAN) == 160); }
  return failures;
}
