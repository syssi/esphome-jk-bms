#pragma once

#include "discharge_relief.h"
#include <deque>

#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/core/helpers.h"
#include "esphome/components/uart/uart.h"
#include "talk_pin.h"



namespace esphome {


namespace jk_rs485_sniffer {

enum ProtocolVersion {
  PROTOCOL_VERSION_JK04,
  PROTOCOL_VERSION_JK02_24S,
  PROTOCOL_VERSION_JK02_32S,
};

class JkRS485SnifferDevice;

// Part of the live data of a JK-PB read with the standard Modbus function 03. The JK numbers its
// registers by byte: 0x1290 voltage, 0x1294 power, 0x1298 current, 0x129C and 0x129E temperatures,
// 0x12A0 alarms, 0x12A4 balance current, 0x12A6 balance state, 0x12A7 SOC.
static constexpr uint16_t LIVE_BLOCK_ADDRESS = 0x1290;
static constexpr uint8_t LIVE_BLOCK_SIZE = 24;

enum class RxResult : uint8_t {
  RX_WAIT,      // nothing complete in the buffer
  RX_CONTINUE,  // bytes consumed, there may be more frames
  RX_RESPONSE,  // a response was decoded
};

class JkRS485Sniffer : public uart::UARTDevice, public output::TalkPin, public Component {
 public:
  JkRS485Sniffer() = default;


  void set_broadcast_changes_to_all_bms(bool state);
  bool get_broadcast_changes_to_all_bms() const;

  void set_talk_pin(GPIOPin *pin) { talk_pin_ = pin; }
  void set_talk_pin_needed(bool talk_pin_needed) { talk_pin_needed_= talk_pin_needed;}

  void setup() override {

    if (talk_pin_needed_){
      this->turn_off();
      this->talk_pin_->setup();
      this->talk_pin_->digital_write(0);
    }

    for (uint8_t cont=0;cont<16;cont++){
        rs485_network_node[cont].available=0;
        rs485_network_node[cont].last_message_received=0;
        rs485_network_node[cont].last_request_sent=0;
        rs485_network_node[cont].last_device_settings_request_received_OK=0;
        rs485_network_node[cont].last_cell_info_request_received_OK=0;
        rs485_network_node[cont].last_device_info_request_received_OK=0;
        rs485_network_node[cont].last_poll_sent=0;
        rs485_network_node[cont].last_polled_type=0;
        rs485_network_node[cont].missed_requests=0;
        rs485_network_node[cont].scan_attempts=0;
        rs485_network_node[cont].last_live_sent=0;
        rs485_network_node[cont].live_misses=0;
        rs485_network_node[cont].live_works=false;
    }    
    last_master_activity=0;
    last_message_received_acting_as_master=0;
    last_network_scan=0;

    act_as_master=false;

    nodes_available_number=0;
    nodes_available.reserve(17);
    for (uint8_t cont = 0; cont < 16; cont++) {
        nodes_available.push_back('0');
    }

    // Reserve upfront so filling rx_buffer_ at runtime doesn't repeatedly
    // reallocate/copy as it grows towards its cap.
    this->rx_buffer_.reserve(RX_BUFFER_MAX_SIZE);
  }

  void loop() override;

  void dump_config() override;

  void register_device(JkRS485SnifferDevice *device) { this->devices_.push_back(device); }

  float get_setup_priority() const override;

  // Used while the ESP polls the BMSs. With a real master on the bus, it sets the pace.
  void set_cell_info_interval(uint32_t ms) { this->cell_info_interval_ = ms; }
  void set_settings_interval(uint32_t ms) { this->settings_interval_ = ms; }
  void set_poll_interval(uint32_t ms) { this->poll_interval_ = ms; }
  void set_bms_poll_gap(uint32_t ms) { this->bms_poll_gap_ = ms; }
  void set_silence_after_answer(uint32_t ms) { this->silence_after_answer_ = ms; }
  // Short reads of the values that change fast, between the polls above. 0: disabled
  void set_live_interval(uint32_t ms) { this->live_interval_ = ms; }

  void handle_bms2sniffer_event(std::uint8_t slave_address, std::string event, std::uint8_t frame_type);

  void handle_bms2sniffer_switch_or_number_uint32_event(std::uint8_t slave_address, std::uint8_t third_element_of_frame, std::uint16_t register_address, std::uint32_t value);
  void handle_bms2sniffer_switch_or_number_int32_event(std::uint8_t slave_address, std::uint8_t third_element_of_frame, std::uint16_t register_address, std::int32_t value);
  void handle_bms2sniffer_switch_or_number_uint16_event(std::uint8_t slave_address, std::uint8_t third_element_of_frame,std::uint16_t register_address, std::uint16_t value, std::uint16_t mask);
  void send_command_switch_or_number_to_slave_uint32(std::uint8_t slave_address, std::uint8_t third_element_of_frame, std::uint16_t register_address, std::uint32_t value);
  void send_command_switch_or_number_to_slave_int32(std::uint8_t slave_address, std::uint8_t third_element_of_frame, std::uint16_t register_address, std::int32_t value);
  void send_command_switch_or_number_to_slave_uint16(std::uint8_t slave_address, std::uint8_t third_element_of_frame, std::uint16_t register_address, std::uint16_t value);

  bool is_node_available(uint8_t address) const { return address < 16 && this->rs485_network_node[address].available; }
  // Value of a 16-bit write to this register still waiting or not verified yet
  bool get_pending_uint16(uint8_t address, uint8_t third_element_of_frame, uint16_t register_address,
                          uint16_t *value) const;
  // The same for a 32-bit write
  bool get_pending_int32(uint8_t address, uint8_t third_element_of_frame, uint16_t register_address,
                         int32_t *value) const;
  // Asks this BMS for its device info frame again, as soon as the bus allows it
  void request_device_info(uint8_t address) {
    if (address < 16)
      this->rs485_network_node[address].last_device_info_request_received_OK = 0;
  }
  // Counts and logs a write that did not reach the BMS
  void write_failed(uint8_t address, uint8_t third_element_of_frame, uint16_t register_address, const char *reason);

  // Settings of the first BMS configured, nullptr if it is the one that asks
  const int32_t *get_settings_of_first(const JkRS485SnifferDevice *asking, uint8_t *address) const;

  // Discharge limit for the whole bank: `normal`, or less when a BMS is about to cut off for
  // overcurrent (see DischargeRelief). To be called every second. Currents in A, positive.
  float limit_discharge(float total, float normal);

  uint32_t get_writes_verified() const { return this->writes_verified_; }
  uint32_t get_writes_retried() const { return this->writes_retried_; }
  uint32_t get_writes_failed() const { return this->writes_failed_; }
  // Since the last restart: answers received, cut or damaged ones, and requests to a connected BMS
  // that got nothing back
  uint32_t get_frames_received() const { return this->rx_frames_ok_; }
  uint32_t get_frames_damaged() const { return this->rx_truncated_ + this->rx_response_checksum_fail_; }
  uint32_t get_polls_unanswered() const { return this->polls_unanswered_; }
  // The same for the short reads
  uint32_t get_live_received() const { return this->live_received_; }
  uint32_t get_live_unanswered() const { return this->live_unanswered_; }
  const std::string &get_last_failed_write() const { return this->last_failed_write_; }

 protected:
  ProtocolVersion protocol_version_{PROTOCOL_VERSION_JK02_32S};
  
  bool act_as_master;
  uint32_t last_master_activity;
  uint32_t last_message_received_acting_as_master;
  uint32_t last_network_scan;
  uint8_t device_info_index_{0};  // real master present: last slave asked for its device info


  RxResult manage_rx_buffer_();
  bool read_bus_();
  void consume_rx_(size_t count);
  void discard_rx_(size_t count);
  void set_node_availability(uint8_t address,bool value);
  std::string nodes_available_to_string() const;

  void detected_master_activity_now(void);
  void send_request_to_slave(uint8_t node_address, uint8_t frame_type);
  
  // One request at most each. They return whether it was sent.
  bool scan_next_(uint32_t now);
  bool poll_next_(uint32_t now);
  void follow_real_master_(uint32_t now);
  bool live_next_(uint32_t now);
  void live_missed_(uint8_t address, bool refused);
  bool manage_live_answer_(size_t end, RxResult *result);
  uint8_t next_frame_type_(uint8_t node, uint32_t now) const;
  bool is_configured_(uint8_t address) const;
  bool needs_read_back_(uint8_t address, uint8_t frame_type, uint32_t now) const;
  uint32_t cell_info_interval_{5000};
  uint32_t settings_interval_{10000};
  uint32_t poll_interval_{750};
  uint32_t bms_poll_gap_{2500};
  uint32_t silence_after_answer_{100};
  DischargeRelief discharge_relief_;
  uint32_t live_interval_{0};
  uint8_t live_address_{0};      // last BMS asked with a short read
  bool live_waiting_{false};     // its answer has not arrived yet
  uint32_t live_received_{0};
  uint32_t live_unanswered_{0};
  bool answered_{false};  // the last request got its whole answer, so nothing else is on its way
  uint8_t last_asked_{0xFF};
  uint8_t poll_address_{0};
  uint8_t scan_address_{0};
  uint8_t unconfigured_scan_address_{0};
  uint32_t last_unconfigured_scan_{0};

  // Practical cap on rx_buffer_ growth (see loop()). std::vector::max_size()
  // is the allocator/address-space limit, effectively unbounded in practice,
  // so it can't serve as a growth cap. This is a real ceiling: comfortably
  // more than one full response frame (JKPB_RS485_RESPONSE_SIZE = 308 bytes,
  // defined in the .cpp) plus resync slack, but small enough to bound
  // worst-case memory use if the RS485 line feeds continuous noise that
  // never forms a recognized frame.
  static constexpr size_t RX_BUFFER_MAX_SIZE = 4 * 308;

  std::vector<uint8_t> rx_buffer_;
  std::vector<uint8_t> rx_frame_;  // last response received
  bool broadcast_changes_to_all_bms_{false};

  // Writes to the BMSs (numbers, switches), sent one per bus silence by loop()
  struct PendingWrite {
    uint8_t frame[13];
    uint8_t size;
    uint8_t address;
    uint8_t attempts;  // times sent so far
    uint32_t sent;     // when it was last sent
  };
  std::deque<PendingWrite> write_queue_;
  // Writes already sent, until the BMS reports the new value in its own settings
  std::vector<PendingWrite> unverified_writes_;
  uint32_t last_write_sent_{0};
  bool last_sent_was_write_{false};
  uint32_t writes_verified_{0};
  uint32_t writes_retried_{0};
  uint32_t writes_failed_{0};
  std::string last_failed_write_{"None"};
  bool device_accepts_(uint8_t address, uint8_t third_element_of_frame, uint16_t register_address, int32_t value);
  void report_broadcast_misses_(uint8_t origin, uint8_t third_element_of_frame, uint16_t register_address);
  static bool same_register_(const PendingWrite &write, const uint8_t *frame, uint8_t address);
  void verify_writes_(uint8_t address, uint8_t frame_type, const std::vector<uint8_t> &data);
  void expire_unverified_writes_();
  void send_frame_(const uint8_t *frame, size_t size, uint8_t address);
  void enqueue_write_(const uint8_t *frame, size_t size, uint8_t address);
  bool send_next_write_();
  uint32_t last_jk_rs485_network_activity_{0};
  uint32_t last_jk_rs485_pooling_trial_{0};
  bool rx_pending_{false};  // complete frames may be waiting in rx_buffer_ for the next loop
  uint32_t rx_truncated_{0};
  uint32_t polls_unanswered_{0};
  // Last request sent (11 bytes), to recognize it when the RS485 adapter returns it
  uint8_t sent_request_[11];
  bool echo_possible_{false};
  uint32_t rx_echoes_{0};
  uint32_t rx_discarded_bytes_{0};
  uint32_t rx_response_checksum_fail_{0};
  uint32_t rx_preamble_drop_{0};
  uint32_t rx_frames_ok_{0};
  std::vector<JkRS485SnifferDevice *> devices_;  

  // talk_pin_ is only meaningful when talk_pin_needed_ is true (real codegen
  // path always calls set_talk_pin_needed() before setup()/loop(), see
  // __init__.py). Guarded here too so this stays safe even if something ever
  // calls write_state() before that, or constructs this class outside codegen.
  void write_state(bool state) override {
    if (this->talk_pin_needed_ && this->talk_pin_ != nullptr) {
      this->talk_pin_->digital_write(state);
    }
  }
  GPIOPin *talk_pin_{nullptr};
  bool talk_pin_needed_{false};

  struct struct_rs485_network_node {
     bool available;
     uint32_t last_message_received;
     uint32_t last_request_sent;
     uint32_t last_device_settings_request_received_OK;
     uint32_t last_device_info_request_received_OK;
     uint32_t last_cell_info_request_received_OK;
     uint32_t last_poll_sent;   // last poll (not the writes), ESP acting as master only
     uint8_t last_polled_type;  // frame type of the last poll
     uint8_t missed_requests;   // consecutive polls without any frame received
     uint32_t last_live_sent;   // last short read
     uint8_t live_misses;       // consecutive short reads without answer, up to LIVE_MAX_MISSES
     bool live_works;           // it has answered one
     uint8_t scan_attempts;     // unanswered searches since it was last available, up to FAST_SCAN_ATTEMPTS
  };
  struct struct_rs485_network_node rs485_network_node[16];
  
  std::string nodes_available;
  uint8_t nodes_available_number;
};

class JkRS485SnifferDevice {
 public:
  void set_parent(JkRS485Sniffer *parent) { parent_ = parent; }
  virtual void on_jk_rs485_sniffer_data(const uint8_t &origin_address, const uint8_t &frame_type, const std::vector<uint8_t> &data, const std::string &nodes_available) = 0;
  // Short read: the LIVE_BLOCK_SIZE bytes from register LIVE_BLOCK_ADDRESS, big endian
  virtual void on_live_data(const uint8_t *data) {}
  virtual uint8_t get_address() const { return 0xFF; }
  // A write to this register is confirmed by the settings that the BMS reports
  virtual void on_write_verified(uint16_t reg) {}
  // Seconds over its discharge limit, discharge current and limit (A). False when not known
  virtual bool get_discharge(float *seconds_over, float *current, float *limit) const { return false; }
  // Settings to compare with those of the other BMSs, nullptr when not known
  virtual const int32_t *get_settings() const { return nullptr; }
  // Change broadcast from another BMS to a register shared by several settings: only the bits
  // in mask change, the rest keep the values of this BMS.
  virtual void on_broadcast_uint16(uint8_t third_element_of_frame, uint16_t register_address, uint16_t value,
                                   uint16_t mask) {}
  // False (and logged) if this value is not coherent with the other settings of this BMS
  virtual bool accepts_setting(uint8_t third_element_of_frame, uint16_t register_address, int32_t value) { return true; }

 protected:
  friend JkRS485Sniffer;

  JkRS485Sniffer *parent_{nullptr};
};

}  // namespace jk_rs485_sniffer
}  // namespace esphome
