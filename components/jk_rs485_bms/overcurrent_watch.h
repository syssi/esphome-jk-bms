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

}  // namespace jk_rs485_bms
}  // namespace esphome
