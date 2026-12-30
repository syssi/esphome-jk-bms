#pragma once
#include <algorithm>
#include <cstdint>

namespace esphome {
namespace jk_rs485_sniffer {

// Limit for the discharge of the whole bank (a DCL sent to the inverter, for example) that takes a
// BMS out of its overcurrent before it cuts off. It needs another source for the rest of the load.
class DischargeRelief {
 public:
  static constexpr float START_S = 5.0f;          // start-up peaks are shorter
  static constexpr float TARGET = 0.85f;          // of the limit of the BMS
  static constexpr uint32_t HOLD_MS = 60000;      // kept this long after the last overcurrent
  static constexpr float RELEASE_A_PER_S = 1.0f;  // then it goes up little by little

  // Once per BMS and step. Discharge currents in A, positive.
  void add(uint32_t now, float seconds_over, float current, float limit, float total) {
    if (!(seconds_over >= START_S) || !(limit > 0) || !(current >= limit) || !(total >= current))
      return;
    const float wanted = total * TARGET * limit / current;
    if (!this->active_ || wanted < this->limit_)
      this->limit_ = wanted;
    this->active_ = true;
    this->last_over_ = this->last_release_ = now;
  }
  // Limit in A, or `normal` when nothing has to be reduced
  float get(uint32_t now, float normal) {
    if (this->active_ && now - this->last_over_ > HOLD_MS) {
      this->limit_ += RELEASE_A_PER_S * (now - this->last_release_) / 1000.0f;
      if (this->limit_ >= normal)
        this->active_ = false;
    }
    this->last_release_ = now;
    return this->active_ ? std::min(this->limit_, normal) : normal;
  }

 protected:
  bool active_{false};
  float limit_{0};
  uint32_t last_over_{0}, last_release_{0};
};

}  // namespace jk_rs485_sniffer
}  // namespace esphome
