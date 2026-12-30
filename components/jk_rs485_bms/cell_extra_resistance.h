#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace esphome {
namespace jk_rs485_bms {

// Estimates how much more resistance each cell shows than the median cell of its bank
// (its terminals and busbars, or the cell itself), in mOhm. The absolute value cannot be known.
//
// A cell with a worse connection moves away from the median when the current changes. So the
// changes of the current are compared with the changes of the deviation of each cell, both
// against their own slow average: a cell that is just more or less charged is not mistaken
// for a bad connection.
class CellExtraResistance {
 public:
  static constexpr uint8_t MAX_CELLS = 32;
  static constexpr float TIME_CONSTANT_S = 300.0f;
  static constexpr float MAX_GAP_S = 60.0f;
  static constexpr float MIN_CURRENT_STEP_A = 3.0f;
  // Outside of this range the voltage depends too much on the state of charge
  static constexpr float MIN_VOLTAGE = 3.15f, MAX_VOLTAGE = 3.40f;
  static constexpr float ENOUGH = 200000.0f;   // A^2 s needed for a result within about 0.05 mOhm: 1 h at 7.5 A
  static constexpr float MEMORY = 1000000.0f;  // A^2 s remembered, so that a repair is noticed

  // Voltages in V and current in A, all of the same frame. Returns true if results may have changed.
  bool update(uint32_t now_ms, const float *voltages, uint8_t cells, float current) {
    if (cells < 3 || cells > MAX_CELLS || !std::isfinite(current)) {
      this->tracking_ = false;
      return false;
    }
    if (cells != this->cells_) {
      *this = CellExtraResistance();
      this->cells_ = cells;
    }
    float sorted[MAX_CELLS];
    for (uint8_t i = 0; i < cells; i++) {
      if (!std::isfinite(voltages[i])) {
        this->tracking_ = false;
        return false;
      }
      sorted[i] = voltages[i];
    }
    std::sort(sorted, sorted + cells);
    const float median = (sorted[(cells - 1) / 2] + sorted[cells / 2]) / 2.0f;
    const float dt = (now_ms - this->last_ms_) * 0.001f;
    this->last_ms_ = now_ms;
    if (median < MIN_VOLTAGE || median > MAX_VOLTAGE) {
      this->tracking_ = false;
      return false;
    }
    if (!this->tracking_ || dt > MAX_GAP_S) {
      this->tracking_ = true;
      this->mean_current_ = current;
      for (uint8_t i = 0; i < cells; i++)
        this->mean_deviation_[i] = voltages[i] - median;
      return false;
    }
    const float k = dt / (TIME_CONSTANT_S + dt);
    this->mean_current_ += k * (current - this->mean_current_);
    const float step = current - this->mean_current_;
    const bool use = std::fabs(step) >= MIN_CURRENT_STEP_A;
    float keep = 1.0f;
    if (use) {
      this->weight_ += step * step * dt;
      if (this->weight_ > MEMORY) {
        keep = MEMORY / this->weight_;
        this->weight_ = MEMORY;
      }
    }
    for (uint8_t i = 0; i < cells; i++) {
      const float deviation = voltages[i] - median;
      this->mean_deviation_[i] += k * (deviation - this->mean_deviation_[i]);
      if (use)
        this->sum_[i] = (this->sum_[i] + step * (deviation - this->mean_deviation_[i]) * dt) * keep;
    }
    return use;
  }

  bool ready() const { return this->weight_ >= ENOUGH; }
  // NAN until there is enough data. Negative: less than the median cell.
  float milliohm(uint8_t cell) const {
    return this->ready() && cell < this->cells_ ? 1000.0f * this->sum_[cell] / this->weight_ : NAN;
  }
  // The voltages cannot be compared with the previous ones (BMS offline, balancer working...)
  void pause() { this->tracking_ = false; }

  // Data that survives a restart: hours of measurements would be lost otherwise
  struct Saved {
    uint32_t version;
    uint32_t cells;
    float weight;
    float sum[MAX_CELLS];
  };
  static constexpr uint32_t SAVED_VERSION = 1;
  Saved save() const {
    Saved saved{SAVED_VERSION, this->cells_, this->weight_, {}};
    std::copy(this->sum_, this->sum_ + MAX_CELLS, saved.sum);
    return saved;
  }
  bool restore(const Saved &saved) {
    bool valid = saved.version == SAVED_VERSION && saved.cells >= 3 && saved.cells <= MAX_CELLS &&
                 saved.weight > 0 && saved.weight <= MEMORY;
    for (const float sum : saved.sum)
      valid &= std::isfinite(sum);
    if (!valid)
      return false;
    *this = CellExtraResistance();
    this->cells_ = saved.cells;
    this->weight_ = saved.weight;
    std::copy(saved.sum, saved.sum + MAX_CELLS, this->sum_);
    return true;
  }
  float weight() const { return this->weight_; }

 protected:
  uint8_t cells_{0};
  bool tracking_{false};
  uint32_t last_ms_{0};
  float mean_current_{0}, weight_{0};
  float mean_deviation_[MAX_CELLS]{}, sum_[MAX_CELLS]{};
};

}  // namespace jk_rs485_bms
}  // namespace esphome
