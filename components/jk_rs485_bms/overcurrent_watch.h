#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace esphome {
namespace jk_rs485_bms {

// How long the current has been at or above the limit set in the BMS, which cuts off once its
// delay has passed. How the JK counts is not documented, so this is on the safe side: it starts
// at the last reading below the limit, and short dips do not restart it.
class OvercurrentWatch {
 public:
  static constexpr uint32_t DIP_MS = 2000;       // below the limit for less than this: still counting
  static constexpr uint32_t MAX_UNSEEN_MS = 2000;  // counted at most before the first reading above

  void reset() { this->counting_ = this->seen_ = false; }

  void update(uint32_t now, float current, float limit) {
    const bool above = limit > 0 && std::fabs(current) >= limit;
    if (above) {
      if (!this->counting_) {
        this->counting_ = true;
        this->start_ = now - (this->seen_ ? std::min(now - this->last_, MAX_UNSEEN_MS) : 0);
      }
      this->last_above_ = now;
    } else if (this->counting_ && now - this->last_above_ >= DIP_MS) {
      this->counting_ = false;
    }
    this->seen_ = true;
    this->last_ = now;
  }

  // Seconds counted up to the last reading, 0 when the current is right
  float elapsed() const { return this->counting_ ? (this->last_ - this->start_) / 1000.0f : 0.0f; }
  bool counting() const { return this->counting_; }

 protected:
  uint32_t start_{0}, last_{0}, last_above_{0};
  bool counting_{false}, seen_{false};
};

}  // namespace jk_rs485_bms
}  // namespace esphome
