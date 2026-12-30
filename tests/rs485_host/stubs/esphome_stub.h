// Minimal stand-ins for the ESPHome API used by the JK RS485 components, so that
// their real sources can be compiled and driven on a PC with a virtual clock.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <vector>

#define ESP_LOGE(...) stub_log(__VA_ARGS__)
#define ESP_LOGW(...) stub_log(__VA_ARGS__)
#define ESP_LOGI(...) stub_log(__VA_ARGS__)
#define ESP_LOGD(...) stub_log(__VA_ARGS__)
#define ESP_LOGV(...) stub_log(__VA_ARGS__)
#define ESP_LOGVV(...) stub_log(__VA_ARGS__)
#define ESP_LOGCONFIG(...) stub_log(__VA_ARGS__)
#define LOG_SENSOR(...)
#define LOG_TEXT_SENSOR(...)
#define LOG_BINARY_SENSOR(...)
#define LOG_NUMBER(...)
#define LOG_SWITCH(...)
#define MALLOC_CAP_8BIT 0
template<typename... A> void stub_log(A &&...) {}
inline size_t heap_caps_get_largest_free_block(int) { return 100000; }

extern uint32_t g_now;
extern uint32_t g_blocked_us;
void bus_tx(const std::vector<uint8_t> &frame);
extern std::deque<uint8_t> g_rx;

namespace esphome {
using std::to_string;
inline uint32_t millis() { return g_now; }
inline void delayMicroseconds(uint32_t us) { g_blocked_us += us; }
namespace setup_priority { static const float DATA = 600, BUS = 1000; }
struct GPIOPin { void setup() {} void digital_write(bool) {} };
struct Component {
  virtual ~Component() = default;
  virtual void setup() {} virtual void loop() {} virtual void dump_config() {}
  virtual void on_safe_shutdown() {}
  virtual float get_setup_priority() const { return 0; }
  bool is_ready() const { return true; }
  void check_uart_settings(int) {}
};
struct PollingComponent : Component {
  virtual void update() = 0;
  uint32_t get_update_interval() const { return 3000; }
};
// Flash of the ESP: survives in g_flash as long as the test wants
inline std::map<uint32_t, std::vector<uint8_t>> g_flash;
inline int g_flash_writes = 0;
struct ESPPreferenceObject {
  uint32_t key{0};
  template<typename T> bool save(const T *v) { auto *b = (const uint8_t *) v; g_flash[key] = {b, b + sizeof(T)}; g_flash_writes++; return true; }
  template<typename T> bool load(T *v) { if (!g_flash.count(key) || g_flash[key].size() != sizeof(T)) return false; memcpy(v, g_flash[key].data(), sizeof(T)); return true; }
};
struct Preferences { template<typename T> ESPPreferenceObject make_preference(uint32_t key, bool) { return {key}; } };
inline Preferences g_preferences, *global_preferences = &g_preferences;
struct Entity { std::string get_name() const { return "x"; } };
namespace uart {
struct UARTDevice {
  int available() { return g_rx.size(); }
  bool read_byte(uint8_t *b) { *b = g_rx.front(); g_rx.pop_front(); return true; }
  bool read_array(uint8_t *b, size_t n) { while (n--) read_byte(b++); return true; }
  void write_array(const std::vector<uint8_t> &d) { bus_tx(d); }
  void write_array(const uint8_t *d, size_t n) { bus_tx({d, d + n}); }
  void flush() {}
  void check_uart_settings(int) {}
};
}  // namespace uart
namespace sensor { struct Sensor : Entity { float state{NAN}; void publish_state(float v) { state = v; } }; }
namespace text_sensor { struct TextSensor : Entity { std::string state; void publish_state(const std::string &v) { state = v; } }; }
namespace binary_sensor {
struct BinarySensor : Entity {
  bool state{false}, has{false};
  void publish_state(bool v) { state = v; has = true; }
  void invalidate_state() { has = false; }
  bool has_state() const { return has; }
};
}  // namespace binary_sensor
namespace number {
struct Number : Entity {
  float state{0}; virtual void control(float) = 0; virtual ~Number() = default;
  void publish_state(float v) { state = v; }
  void call(float v) { control(v); }
};
}  // namespace number
namespace switch_ {
struct Switch : Entity {
  bool state{false}; virtual void write_state(bool) = 0; virtual ~Switch() = default;
  void publish_state(bool v) { state = v; }
};
}  // namespace switch_
}  // namespace esphome
