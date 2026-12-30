// Short reads (live_interval) between the complete frames.
#include "bench.h"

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
