#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include "jk_rs485_sniffer.h"


namespace esphome {
namespace jk_rs485_sniffer {

namespace {
// ESPHome 2026.11 removed the std::string-returning format_hex_pretty(). This
// local helper keeps the same output ("AA.BB.CC (N)") on every ESPHome version.
std::string jk_hex_dump(const uint8_t *data, size_t length) {
  static const char HEX_CHARS[] = "0123456789ABCDEF";
  if (data == nullptr || length == 0)
    return "";
  std::string out;
  out.reserve(length * 3 + 8);
  for (size_t i = 0; i < length; i++) {
    if (i > 0)
      out += '.';
    out += HEX_CHARS[(data[i] >> 4) & 0x0F];
    out += HEX_CHARS[data[i] & 0x0F];
  }
  out += " (" + std::to_string(length) + ")";
  return out;
}
}  // namespace


static const char *const TAG = "jk_rs485_sniffer";

static const uint16_t JKPB_RS485_MASTER_SHORT_REQUEST_SIZE = 8;
static const uint16_t JKPB_RS485_MASTER_REQUEST_SIZE = 11;
static const uint16_t JKPB_RS485_RESPONSE_SIZE = 308;

static const uint16_t JKPB_RS485_NUMBER_OF_ELEMENTS_TO_COMPUTE_CHECKSUM = 299;
static const uint16_t JKPB_RS485_FRAME_TYPE_ADDRESS = 4;
static const uint16_t JKPB_RS485_FRAME_TYPE_ADDRESS_FOR_FRAME_TYPE_x01 = 264;
static const uint16_t JKPB_RS485_FRAME_COUNTER_ADDRESS = 5;
static const uint16_t JKPB_RS485_CHECKSUM_INDEX = 299;
static const uint16_t JKPB_RS485_ADDRESS_OF_RS485_ADDRESS = 300;

static const uint16_t MIN_SILENCE_MILLISECONDS = 150;                           //MIN TIME THAT MEANS THAT THERE IS A SILENCE
static const uint16_t MIN_SILENCE_NEEDED_BEFORE_SPEAKING_MILLISECONDS = 250;

// Holds the charge and float times, written together: a change made in the JK app must be read
// before one of them is written from here
static const uint32_t TIME_BETWEEN_DEVICE_INFO_REQUESTS_MILLISECONDS     = 300000;
// With a real master on the bus each request may collide with its traffic
static const uint32_t TIME_BETWEEN_DEVICE_INFO_REQUESTS_REAL_MASTER_MILLISECONDS = 3600000;

static const uint16_t SILENCE_BEFORE_ACTING_AS_MASTER = 2000;
static const uint16_t SILENCE_BEFORE_REUSING_NETWORK_ACTING_AS_MASTER=400;


// Search of BMSs: often for the configured ones that are missing, seldom for the addresses
// that no jk_rs485_bms uses, since each unanswered request keeps the bus busy for nothing
static const uint16_t TIME_BETWEEN_NETWORK_SCAN_MILLISECONDS=500;
static const uint16_t TIME_BETWEEN_UNCONFIGURED_SCAN_MILLISECONDS=5000;
// Once a missing BMS has not answered a few times, or an unused address has been asked once,
// they are asked less often: the bus time is for the BMSs that do answer.
static const uint8_t FAST_SCAN_ATTEMPTS = 3;
static const uint16_t TIME_BETWEEN_SLOW_SCAN_MILLISECONDS = 2000;
static const uint16_t TIME_BETWEEN_SLOW_UNCONFIGURED_SCAN_MILLISECONDS = 60000;
static const uint16_t NO_MESSAGE_RECEIVED_TIME_SET_AS_UNAVAILABLE_MILLISECONDS = 10000;
// ESP acting as master: a node is set unavailable after this many consecutive polls
// without answer, and never before the time above. A time limit alone does not work there: with many BMSs on the bus each one
// is only polled every few seconds.
static const uint8_t MAX_MISSED_REQUESTS = 3;
// Writes waiting for a bus silence. A broadcast change takes one entry per BMS: with 15 BMSs
// this is enough for 8 settings changed in a row.
static const size_t WRITE_QUEUE_MAX_SIZE = 128;
// A write is sent again when the BMS still reports another value, up to this many times
static const uint8_t WRITE_MAX_ATTEMPTS = 3;
// Frames received sooner than this after a write may still carry the previous value
static const uint32_t WRITE_SETTLE_TIME_MILLISECONDS = 1000;
static const uint32_t WRITE_VERIFY_TIMEOUT_MILLISECONDS = 30000;

// Short reads: a BMS that does not answer this many in a row is only asked again after a while.
// The complete frames are read as always, so nothing is lost with a JK that does not support them.
static const uint8_t LIVE_MAX_MISSES = 3;
static const uint32_t LIVE_RETRY_MILLISECONDS = 300000;
static const size_t LIVE_ANSWER_SIZE = 3 + LIVE_BLOCK_SIZE + 2;
static const size_t LIVE_REFUSAL_SIZE = 5;  // Modbus exception

static const uint8_t RESPONSE_PREAMBLE[4] = {0x55, 0xAA, 0xEB, 0x90};

// Reversed CRC-16/MODBUS polynomial (0xA001), used below.
static const uint16_t CRC16_MODBUS_POLY_REVERSED = 0xA001;

uint16_t crc16_c(const uint8_t data[], const uint16_t len) {
    uint16_t crc = 0xFFFF;
    for (uint16_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int j = 0; j < 8; ++j) {
            if ((crc & 0x1) == 1) {
                crc = (crc >> 1) ^ CRC16_MODBUS_POLY_REVERSED;
            } else {
                crc = crc >> 1;
            }
        }
    }
    return (((crc & 0x00FF)<<8) | ((crc & 0xFF00))>>8);
}

uint16_t chksum(const uint8_t data[], const uint16_t len) {
  uint16_t checksum = 0;
  for (uint16_t i = 0; i < len; i++) {
    checksum = checksum + data[i];
  }
  return checksum;
}


void JkRS485Sniffer::set_broadcast_changes_to_all_bms(bool state) {
    this->broadcast_changes_to_all_bms_ = state;
    ESP_LOGD(TAG, state ? "Broadcast to All BMSs ACTIVATED" : "Broadcast to All BMSs DEACTIVATED");
}



bool JkRS485Sniffer::get_broadcast_changes_to_all_bms() const {
    return this->broadcast_changes_to_all_bms_;
}


void JkRS485Sniffer::handle_bms2sniffer_event(std::uint8_t slave_address, std::string event, std::uint8_t frame_type){
  // Maneja el evento aquí. Por ejemplo, puedes imprimir el evento:
  ESP_LOGD(TAG,"Received Event from BMS.. [address:0x%02X] @ %d -->  %s", slave_address, frame_type, event.c_str());
  const uint32_t now=millis();

  // rs485_network_node[] only has 16 slots (valid addresses 0-15).
  // slave_address comes from the BMS's own configured `bms_address`
  // (YAML, not range-validated there either) - guard here too so a
  // stray/typo'd address can't write past the end of the array.
  // Same class of bug as the one fixed in manage_rx_buffer_(), 2026-08-18.
  if (slave_address > 15) {
    ESP_LOGE(TAG, "slave_address 0x%02X out of range (max 15), ignoring event", slave_address);
    return;
  }

  if (frame_type==1){
    this->rs485_network_node[slave_address].last_device_settings_request_received_OK=now;  
    ESP_LOGD(TAG, "updated last_device_settings_request_received_OK");
  } else if (frame_type==2){
    this->rs485_network_node[slave_address].last_cell_info_request_received_OK=now;  
    ESP_LOGD(TAG, "updated last_cell_info_request_received_OK");
  } else if (frame_type==3){
    this->rs485_network_node[slave_address].last_device_info_request_received_OK=now;  
    ESP_LOGD(TAG, "updated last_device_info_request_received_OK");
  } else {

  }


  this->last_jk_rs485_network_activity_=now;
  if (this->act_as_master==true){
    this->last_message_received_acting_as_master=now;
  }  
}

void JkRS485Sniffer::handle_bms2sniffer_switch_or_number_uint32_event(std::uint8_t slave_address, std::uint8_t third_element_of_frame, std::uint16_t register_address, std::uint32_t value) {

  // 02.10.10.78.00.02.04.00.00.00.00.37.A9
  // 02.10.10.78.00.02.04.00.00.00.01.F6.69.

  // 02.10.10.78.00.02.04.00.00.00.00.37.A9

  // 02.10.10.00.00.02.04.00.00.0D.AC.35.C6 (13)

  // rs485_network_node[] only has 16 slots - see handle_bms2sniffer_event().
  if (slave_address > 15) {
    ESP_LOGE(TAG, "slave_address 0x%02X out of range (max 15), ignoring", slave_address);
    return;
  }

  if (rs485_network_node[slave_address].available) {
    send_command_switch_or_number_to_slave_uint32(slave_address,third_element_of_frame,register_address,value);
  }

  // The charging (0x1070) and discharging (0x1074) switches are never broadcast: with
  // batteries in parallel, one click would cut the whole bank. Neither is the battery
  // capacity (0x107C): it belongs to each pack, and a copy would spoil the SoC of the others.
  const bool never_broadcast =
      third_element_of_frame == 0x10 && (register_address == 0x0070 || register_address == 0x0074 || register_address == 0x007C);
  if (this->broadcast_changes_to_all_bms_ && never_broadcast) {
    ESP_LOGI(TAG, "Setting 0x%04X written to address 0x%02X only, not broadcast", 0x1000 + register_address, slave_address);
  }

  if (this->broadcast_changes_to_all_bms_ && !never_broadcast){
    for (uint8_t j = 1; j < 16; ++j) {
        if (rs485_network_node[j].available && slave_address!=j) {
            if (this->device_accepts_(j, third_element_of_frame, register_address, (int32_t) value))
              send_command_switch_or_number_to_slave_uint32(j,third_element_of_frame,register_address,value);
        }
    }
    this->report_broadcast_misses_(slave_address, third_element_of_frame, register_address);
  }


  

//  return (status == 0);
}


void JkRS485Sniffer::handle_bms2sniffer_switch_or_number_int32_event(std::uint8_t slave_address, std::uint8_t third_element_of_frame, std::uint16_t register_address, std::int32_t value) {

  // 02.10.10.78.00.02.04.00.00.00.00.37.A9
  // 02.10.10.78.00.02.04.00.00.00.01.F6.69.

  // 02.10.10.78.00.02.04.00.00.00.00.37.A9

  // rs485_network_node[] only has 16 slots - see handle_bms2sniffer_event().
  if (slave_address > 15) {
    ESP_LOGE(TAG, "slave_address 0x%02X out of range (max 15), ignoring", slave_address);
    return;
  }

  if (rs485_network_node[slave_address].available) {
    send_command_switch_or_number_to_slave_int32(slave_address,third_element_of_frame,register_address,value);
  }

  if (this->broadcast_changes_to_all_bms_==true){
    for (uint8_t j = 1; j < 16; ++j) {
        if (rs485_network_node[j].available && slave_address!=j) {
            if (this->device_accepts_(j, third_element_of_frame, register_address, value))
              send_command_switch_or_number_to_slave_int32(j,third_element_of_frame,register_address,value);
        }
    }
    this->report_broadcast_misses_(slave_address, third_element_of_frame, register_address);
  }


  

//  return (status == 0);
}

// value is the whole register for slave_address. The register is shared by several settings, so
// the other BMSs only take the bits in mask: a copy would also overwrite their other settings.
void JkRS485Sniffer::handle_bms2sniffer_switch_or_number_uint16_event(std::uint8_t slave_address, std::uint8_t third_element_of_frame, std::uint16_t register_address, std::uint16_t value, std::uint16_t mask) {

  // rs485_network_node[] only has 16 slots - see handle_bms2sniffer_event().
  if (slave_address > 15) {
    ESP_LOGE(TAG, "slave_address 0x%02X out of range (max 15), ignoring", slave_address);
    return;
  }

  if (rs485_network_node[slave_address].available) {
    send_command_switch_or_number_to_slave_uint16(slave_address,third_element_of_frame,register_address,value);
  }

  if (this->broadcast_changes_to_all_bms_) {
    for (auto *device : this->devices_) {
      if (device->get_address() != slave_address && this->is_node_available(device->get_address())) {
        device->on_broadcast_uint16(third_element_of_frame, register_address, value, mask);
      }
    }
    this->report_broadcast_misses_(slave_address, third_element_of_frame, register_address);
  }
}

// The other BMSs can have other settings: a value that is right for one may not be for the rest
bool JkRS485Sniffer::device_accepts_(uint8_t address, uint8_t third_element_of_frame, uint16_t register_address,
                                     int32_t value) {
  for (auto *device : this->devices_) {
    if (device->get_address() == address)
      return device->accepts_setting(third_element_of_frame, register_address, value);
  }
  return true;
}

// A broadcast change does not reach the configured BMSs that are not connected
void JkRS485Sniffer::report_broadcast_misses_(uint8_t origin, uint8_t third_element_of_frame,
                                              uint16_t register_address) {
  for (auto *device : this->devices_) {
    const uint8_t address = device->get_address();
    if (address < 16 && address != origin && !this->is_node_available(address)) {
      this->write_failed(address, third_element_of_frame, register_address, "BMS not connected");
    }
  }
}

const int32_t *JkRS485Sniffer::get_settings_of_first(const JkRS485SnifferDevice *asking, uint8_t *address) const {
  if (this->devices_.empty() || this->devices_.front() == asking)
    return nullptr;
  *address = this->devices_.front()->get_address();
  return this->devices_.front()->get_settings();
}

float JkRS485Sniffer::limit_discharge(float total, float normal) {
  const uint32_t now = millis();
  for (auto *device : this->devices_) {
    float seconds_over, current, limit;
    if (device->get_discharge(&seconds_over, &current, &limit))
      this->discharge_relief_.add(now, seconds_over, current, limit, total);
  }
  return std::isnan(normal) ? normal : this->discharge_relief_.get(now, normal);
}

void JkRS485Sniffer::write_failed(uint8_t address, uint8_t third_element_of_frame, uint16_t register_address,
                                  const char *reason) {
  char text[140];
  snprintf(text, sizeof(text), "BMS %u, register 0x%02X%02X: %s", (unsigned) address,
           (unsigned) third_element_of_frame, (unsigned) (register_address & 0xFF), reason);
  this->writes_failed_++;
  this->last_failed_write_ = text;
  ESP_LOGE(TAG, "Write failed. %s", text);
}

bool JkRS485Sniffer::get_pending_uint16(uint8_t address, uint8_t third_element_of_frame, uint16_t register_address,
                                        uint16_t *value) const {
  const uint8_t wanted[4] = {address, 0x10, third_element_of_frame, (uint8_t) (register_address & 0xFF)};
  const auto matches = [&](const PendingWrite &write) {
    if (!same_register_(write, wanted, address) || write.frame[6] != 2)
      return false;
    *value = (uint16_t(write.frame[7]) << 8) | write.frame[8];
    return true;
  };
  return std::any_of(this->write_queue_.begin(), this->write_queue_.end(), matches) ||
         std::any_of(this->unverified_writes_.begin(), this->unverified_writes_.end(), matches);
}

bool JkRS485Sniffer::get_pending_int32(uint8_t address, uint8_t third_element_of_frame, uint16_t register_address,
                                       int32_t *value) const {
  const uint8_t wanted[4] = {address, 0x10, third_element_of_frame, (uint8_t) (register_address & 0xFF)};
  const auto matches = [&](const PendingWrite &write) {
    if (!same_register_(write, wanted, address) || write.frame[6] != 4)
      return false;
    *value = (int32_t) ((uint32_t(write.frame[7]) << 24) | (uint32_t(write.frame[8]) << 16) |
                        (uint32_t(write.frame[9]) << 8) | write.frame[10]);
    return true;
  };
  return std::any_of(this->write_queue_.begin(), this->write_queue_.end(), matches) ||
         std::any_of(this->unverified_writes_.begin(), this->unverified_writes_.end(), matches);
}

void JkRS485Sniffer::send_frame_(const uint8_t *frame, size_t size, uint8_t address) {
  if (talk_pin_needed_) { this->talk_pin_->digital_write(1); }
  delayMicroseconds(50); //50us
  this->write_array(frame, size);
  this->flush();
  if (talk_pin_needed_) { this->talk_pin_->digital_write(0); }
  delayMicroseconds(50); //50us

  this->echo_possible_ = size == sizeof(this->sent_request_);
  if (this->echo_possible_)
    memcpy(this->sent_request_, frame, size);

  this->answered_ = false;
  this->last_asked_ = address;
  const uint32_t now=millis();
  this->rs485_network_node[address].last_request_sent=now;
  this->last_jk_rs485_network_activity_=now;
}

// Queues a write. loop() sends it once the bus is silent, instead of right away from the
// number/switch control() call, where it could collide with a frame already on the bus.
void JkRS485Sniffer::enqueue_write_(const uint8_t *frame, size_t size, uint8_t address) {
  if (size > sizeof(PendingWrite::frame) || address > 15) {
    ESP_LOGE(TAG, "Invalid write (address 0x%02X, %u bytes), ignoring", address, (unsigned) size);
    return;
  }
  // A newer value for a register that is still waiting replaces the older one: dragging a
  // slider in Home Assistant would otherwise fill the queue and drop the final value.
  // The same goes for one already sent: it must not be sent again over the new value.
  this->unverified_writes_.erase(
      std::remove_if(this->unverified_writes_.begin(), this->unverified_writes_.end(),
                     [&](const PendingWrite &write) { return same_register_(write, frame, address); }),
      this->unverified_writes_.end());
  for (auto &queued : this->write_queue_) {
    if (same_register_(queued, frame, address)) {
      memcpy(queued.frame, frame, size);
      queued.attempts = 0;
      return;
    }
  }
  if (this->write_queue_.size() >= WRITE_QUEUE_MAX_SIZE) {
    this->write_failed(address, frame[2], frame[3], "too many writes waiting");
    return;
  }
  PendingWrite pending{};
  memcpy(pending.frame, frame, size);
  pending.size = size;
  pending.address = address;
  this->write_queue_.push_back(pending);
}

// Sends the oldest pending write. Returns true when a frame was sent.
bool JkRS485Sniffer::send_next_write_() {
  while (!this->write_queue_.empty()) {
    PendingWrite pending = this->write_queue_.front();
    this->write_queue_.pop_front();
    if (!this->rs485_network_node[pending.address].available) {
      this->write_failed(pending.address, pending.frame[2], pending.frame[3], "BMS not connected");
      continue;
    }
    this->send_frame_(pending.frame, pending.size, pending.address);
    pending.attempts++;
    pending.sent = this->last_write_sent_ = millis();
    this->unverified_writes_.push_back(pending);
    return true;
  }
  return false;
}

bool JkRS485Sniffer::same_register_(const PendingWrite &write, const uint8_t *frame, uint8_t address) {
  return write.address == address && write.frame[2] == frame[2] && write.frame[3] == frame[3];
}

// Whether a write to this BMS waits to be compared with a frame of this type. The frame is asked
// for once the BMS has had time to apply the write, and again until the write is settled.
bool JkRS485Sniffer::needs_read_back_(uint8_t address, uint8_t frame_type, uint32_t now) const {
  return std::any_of(this->unverified_writes_.begin(), this->unverified_writes_.end(), [&](const PendingWrite &write) {
    return write.address == address && frame_type == (write.frame[2] >= 0x14 ? 3 : 1) &&
           now - write.sent >= WRITE_SETTLE_TIME_MILLISECONDS;
  });
}

// Compares the writes sent to this BMS with the settings it has just reported. The short
// answer to a write only says that it was received, so it is not taken as a confirmation.
void JkRS485Sniffer::verify_writes_(uint8_t address, uint8_t frame_type, const std::vector<uint8_t> &data) {
  const uint32_t now = millis();
  for (auto it = this->unverified_writes_.begin(); it != this->unverified_writes_.end();) {
    // Block 0x1000 is reported by frame type 1 and block 0x1400 by type 3, both from byte 6
    const uint16_t reg = (uint16_t(it->frame[2]) << 8) | it->frame[3];
    const uint8_t reported_by = reg >= 0x1400 ? 3 : 1;
    const size_t at = 6 + reg - (reg >= 0x1400 ? 0x1400 : 0x1000);
    const uint8_t length = it->frame[6];
    if (it->address != address || reported_by != frame_type || now - it->sent < WRITE_SETTLE_TIME_MILLISECONDS ||
        at + length > JKPB_RS485_CHECKSUM_INDEX) {
      ++it;
      continue;
    }
    // Writes are big endian. Settings are reported little endian, but the pair of times of
    // the device info frame (one byte each) keeps its order.
    bool same = true;
    for (uint8_t i = 0; i < length; i++) {
      same &= data[at + i] == it->frame[7 + (reported_by == 3 ? i : length - 1 - i)];
    }
    if (same) {
      this->writes_verified_++;
      for (auto *device : this->devices_) {
        if (device->get_address() == address)
          device->on_write_verified(reg);
      }
      ESP_LOGI(TAG, "Write to address 0x%02X register 0x%04X verified", address, reg);
    } else if (it->attempts < WRITE_MAX_ATTEMPTS) {
      this->writes_retried_++;
      ESP_LOGW(TAG, "Write to address 0x%02X register 0x%04X not applied, sending it again (%u of %u)", address, reg,
               (unsigned) it->attempts + 1, (unsigned) WRITE_MAX_ATTEMPTS);
      this->write_queue_.push_back(*it);
    } else {
      this->write_failed(address, it->frame[2], it->frame[3], "not applied, the BMS keeps its value");
    }
    it = this->unverified_writes_.erase(it);
  }
}

// Gives up on the writes whose settings never came back. The time counts from the last write
// sent to any BMS: with many waiting, each BMS is read back less often.
void JkRS485Sniffer::expire_unverified_writes_() {
  if (this->unverified_writes_.empty() || !this->write_queue_.empty())
    return;
  const uint32_t now = millis();
  for (auto it = this->unverified_writes_.begin(); it != this->unverified_writes_.end();) {
    if (now - this->last_write_sent_ <= WRITE_VERIFY_TIMEOUT_MILLISECONDS) {
      ++it;
      continue;
    }
    this->write_failed(it->address, it->frame[2], it->frame[3], "not verified, no settings received");
    it = this->unverified_writes_.erase(it);
  }
}

void JkRS485Sniffer::send_command_switch_or_number_to_slave_uint32(std::uint8_t slave_address, std::uint8_t third_element_of_frame, std::uint16_t register_address, std::uint32_t value) {
  uint8_t frame[13];
  uint8_t size=0;

  //[0x0000, 0x10,   0x04,  3,  0],
  //SENT:02.10.00.04.00.02.04.00.00.0D.AC.F9.F5 (13)
      // 02.10.10.78.00.02.04.00.00.00.00.37.A9
      // 02.10.10.78.00.02.04.00.00.00.01.F6.69.
      // 02.10.10.78.00.02.04.00.00.00.00.37.A9


  frame[0]  = slave_address ;                   // Slave Address
  frame[1]  = 0x10;                             //
  frame[2]  = third_element_of_frame;           // High byte of the register's absolute Modbus
                                                 // address (block_base + offset) - see register
                                                 // map PDF. NOT an arbitrary "verb": e.g. offset
                                                 // 0x010C in the 0x1000 block is absolute 0x110C,
                                                 // so its third_element_of_frame must be 0x11.
  frame[3]  = (register_address & 0x00FF) >> 0; // Low byte of the register's absolute address
                                                 // (i.e. of block_base + offset - the high byte
                                                 // already travels in third_element_of_frame above).
  frame[4]  = 0x00;                             // Fixed filler, not part of the address.
  frame[5]  = 0x02;                             //
  frame[6]  = 4;                                // Length of data in number of Bytes
  frame[7]  = (value & 0xFF000000) >> 24;       // Data Byte 1
  frame[8]  = (value & 0x00FF0000) >> 16;       // Data Byte 2
  frame[9]  = (value & 0x0000FF00) >> 8;        // Data Byte 3
  frame[10] = (value & 0x000000FF) >> 0;        // Data Byte 4
  size=13;

  uint16_t computed_checksum = crc16_c(frame, size-2);
  frame[11] = ((computed_checksum & 0xFF00)>>8);
  frame[12] = ((computed_checksum & 0x00FF)>>0);


  ESP_LOGD(TAG, "MESSAGE REQUEST TO SEND switch >>: %s",jk_hex_dump(frame, size).c_str());
  this->enqueue_write_(frame, size, slave_address);
}

void JkRS485Sniffer::send_command_switch_or_number_to_slave_uint16(std::uint8_t slave_address, std::uint8_t third_element_of_frame, std::uint16_t register_address, std::uint16_t value) {
  uint8_t frame[13];
  uint8_t size=0;

  //02.10.11.14.00.01.   02.  02.10.   B0.19

  frame[0]  = slave_address ;                   // Slave Address
  frame[1]  = 0x10;                             //
  frame[2]  = third_element_of_frame;           // High byte of the register's absolute Modbus
                                                 // address - see send_command_switch_or_number_to_slave_uint32().
  frame[3]  = (register_address & 0x00FF) >> 0; // Low byte of the register's absolute address.
  frame[4]  = 0x00;                             // Fixed filler, not part of the address.
  frame[5]  = 0x01;                             //
  frame[6]  = 2;                                // Length of data in number of Bytes
  frame[7]  = (value & 0xFF00) >> 8;            // Data Byte 1
  frame[8]  = (value & 0x00FF) >> 0;            // Data Byte 2
  size=11; 

  uint16_t computed_checksum = crc16_c(frame, size-2);
  frame[9] = ((computed_checksum & 0xFF00)>>8);
  frame[10] = ((computed_checksum & 0x00FF)>>0);
     


  ESP_LOGD(TAG, "MESSAGE REQUEST TO SEND switch or number >>: %s",jk_hex_dump(frame, size).c_str());
  this->enqueue_write_(frame, size, slave_address);
}

void JkRS485Sniffer::send_command_switch_or_number_to_slave_int32(std::uint8_t slave_address, std::uint8_t third_element_of_frame, std::uint16_t register_address, std::int32_t value) {
  uint8_t frame[13];
  uint8_t size=0;

  frame[0]  = slave_address ;                   // Slave Address
  frame[1]  = 0x10;                             //
  frame[2]  = third_element_of_frame;           // High byte of the register's absolute Modbus
                                                 // address - see send_command_switch_or_number_to_slave_uint32().
  frame[3]  = (register_address & 0x00FF) >> 0; // Low byte of the register's absolute address.
  frame[4]  = 0x00;                             // Fixed filler, not part of the address.
  frame[5]  = 0x02;                             //
  frame[6]  = 4;                                // Length of data in number of Bytes
  frame[7]  = (value & 0xFF000000) >> 24;       // Data Byte 1
  frame[8]  = (value & 0x00FF0000) >> 16;       // Data Byte 2
  frame[9]  = (value & 0x0000FF00) >> 8;        // Data Byte 3
  frame[10] = (value & 0x000000FF) >> 0;        // Data Byte 4
  size=13;

  uint16_t computed_checksum = crc16_c(frame, size-2);
  frame[11] = ((computed_checksum & 0xFF00)>>8);
  frame[12] = ((computed_checksum & 0x00FF)>>0);



  ESP_LOGD(TAG, "MESSAGE REQUEST TO SEND switch or number >>: %s",jk_hex_dump(frame, size).c_str());
  this->enqueue_write_(frame, size, slave_address);
}


void JkRS485Sniffer::send_request_to_slave(uint8_t address, uint8_t frame_type){

    uint8_t frame[11];
    frame[0] = address ;        // start sequence
    frame[1] = 0x10;            // start sequence
    frame[2] = 0x16;            // start sequence
    
    if (frame_type==1){
      frame[3] = 0x1E;          // start sequence
    } else if (frame_type==2){
      frame[3] = 0x20;          // start sequence
    } else if (frame_type==3){
      frame[3] = 0x1C;          // start sequence
    } else {
      return;
    }  
    frame[4] = 0x00;            // holding register
    frame[5] = 0x01;            // size of the value in byte
    frame[6] = 0x02;            // command word: 0x01 (activation), 0x02 (write), 0x03 (read), 0x05 (password), 0x06 (read all)
    frame[7] = 0x00;
    frame[8] = 0x00;
    
    uint16_t computed_checksum = crc16_c(frame, 9);
    frame[9] = ((computed_checksum & 0xFF00)>>8);
    frame[10] = ((computed_checksum & 0x00FF)>>0);

    ESP_LOGV(TAG, "MESSAGE REQUEST TO SEND>>: %s",jk_hex_dump(frame, 11).c_str());
    // ESP acting as master: count the polls of an available node that got no frame since its
    // previous poll. Only polls count: a write is answered by a short frame, which does not
    // update last_message_received, and the scan targets nodes already unavailable.
    if (this->act_as_master && address <= 15 && this->rs485_network_node[address].available) {
      auto &node = this->rs485_network_node[address];
      if (node.last_poll_sent != 0 && (int32_t) (node.last_message_received - node.last_poll_sent) < 0) {
        node.missed_requests++;
        this->polls_unanswered_++;
        if (node.missed_requests >= MAX_MISSED_REQUESTS &&
            millis() - node.last_message_received > NO_MESSAGE_RECEIVED_TIME_SET_AS_UNAVAILABLE_MILLISECONDS) {
          ESP_LOGW(TAG, "No answer from address 0x%02X to %u consecutive requests, set as unavailable", address,
                   (unsigned) node.missed_requests);
          node.missed_requests = 0;
          this->set_node_availability(address, 0);
        }
      }
      node.last_poll_sent = millis();
    }

    this->send_frame_(frame, sizeof(frame), address);
}


// Frame type to ask this node for, 0 when nothing is due. The most overdue goes first, in
// relation to its interval: a fixed priority would leave the cells unread on a bus with many
// BMSs. The same type is not repeated while another is due, or a frame that is never answered
// or accepted (cells before the settings, for example) would block the others.
uint8_t JkRS485Sniffer::next_frame_type_(uint8_t node, uint32_t now) const {
  const auto &n = this->rs485_network_node[node];
  // Only polls count: a BMS just written would miss its turn
  if (!n.available || (n.last_poll_sent != 0 && now - n.last_poll_sent <= this->bms_poll_gap_))
    return 0;
  const struct {
    uint8_t type;
    uint32_t last;
    uint32_t interval;
  } frames[] = {
      {3, n.last_device_info_request_received_OK, TIME_BETWEEN_DEVICE_INFO_REQUESTS_MILLISECONDS},
      {1, n.last_device_settings_request_received_OK, this->settings_interval_},
      {2, n.last_cell_info_request_received_OK, this->cell_info_interval_},
  };
  uint8_t type = 0;
  bool repeated_due = false;
  float most_overdue = 1.0f;
  for (const auto &frame : frames) {
    const float overdue = frame.last == 0 || this->needs_read_back_(node, frame.type, now)
                              ? INFINITY
                              : (float) (now - frame.last) / frame.interval;
    if (overdue <= 1.0f)
      continue;
    if (frame.type == n.last_polled_type) {
      repeated_due = true;
    } else if (overdue > most_overdue) {
      most_overdue = overdue;
      type = frame.type;
    }
  }
  return type == 0 && repeated_due ? n.last_polled_type : type;
}

// Polls the next BMS with something due, starting after the last one polled
bool JkRS485Sniffer::poll_next_(uint32_t now) {
  if (this->nodes_available_number == 0 || now - this->last_jk_rs485_pooling_trial_ <= this->poll_interval_)
    return false;
  for (uint8_t i = 0; i < 15; i++) {
    const uint8_t node = 1 + (this->poll_address_ + i) % 15;
    const uint8_t frame_type = this->next_frame_type_(node, now);
    if (frame_type == 0)
      continue;
    ESP_LOGD(TAG, "Polling address 0x%02X, frame type %u", node, (unsigned) frame_type);
    this->poll_address_ = node;
    this->rs485_network_node[node].last_polled_type = frame_type;
    this->last_jk_rs485_pooling_trial_ = now;
    this->send_request_to_slave(node, frame_type);
    return true;
  }
  return false;
}

// Short read of the next BMS that is due. It never counts for the availability of the BMS, which
// depends on the complete frames only.
bool JkRS485Sniffer::live_next_(uint32_t now) {
  if (this->live_interval_ == 0)
    return false;
  for (uint8_t i = 0; i < 15; i++) {
    const uint8_t address = 1 + (this->live_address_ + i) % 15;
    auto &node = this->rs485_network_node[address];
    const uint32_t interval = node.live_misses >= LIVE_MAX_MISSES ? LIVE_RETRY_MILLISECONDS : this->live_interval_;
    // Without a complete frame there is nothing to compare the values with
    if (!node.available || node.last_cell_info_request_received_OK == 0 || !this->is_configured_(address) ||
        (node.last_live_sent != 0 && now - node.last_live_sent < interval))
      continue;
    uint8_t frame[8] = {address, 0x03, LIVE_BLOCK_ADDRESS >> 8, LIVE_BLOCK_ADDRESS & 0xFF, 0, LIVE_BLOCK_SIZE / 2};
    const uint16_t crc = crc16_c(frame, 6);
    frame[6] = crc >> 8;
    frame[7] = crc & 0xFF;
    this->live_address_ = address;
    node.last_live_sent = now;
    this->send_frame_(frame, sizeof(frame), address);
    this->live_waiting_ = true;
    return true;
  }
  return false;
}

void JkRS485Sniffer::live_missed_(uint8_t address, bool refused) {
  auto &node = this->rs485_network_node[address];
  this->live_waiting_ = false;
  this->live_unanswered_++;
  const bool already_paused = node.live_misses >= LIVE_MAX_MISSES;
  if (refused) {
    node.live_misses = LIVE_MAX_MISSES;
  } else if (!already_paused) {
    node.live_misses++;
  }
  if (!already_paused && node.live_misses >= LIVE_MAX_MISSES) {
    ESP_LOGW(TAG, "Address 0x%02X %s the short reads, using only the complete frames for %u minutes", address,
             refused ? "refuses" : "does not answer", (unsigned) (LIVE_RETRY_MILLISECONDS / 60000));
  }
}

// Looks for the answer to the last short read in the first `end` bytes of rx_buffer_. Returns false
// when there is none, and *result must be returned otherwise.
bool JkRS485Sniffer::manage_live_answer_(size_t end, RxResult *result) {
  const uint8_t *raw = this->rx_buffer_.data();
  const uint8_t address = this->live_address_;
  for (size_t i = 0; i < end; i++) {
    const size_t left = end - i;
    if (raw[i] != address)
      continue;
    const bool refusal = left >= 2 && raw[i + 1] == 0x83;
    if (!refusal && ((left >= 2 && raw[i + 1] != 0x03) || (left >= 3 && raw[i + 2] != LIVE_BLOCK_SIZE)))
      continue;
    const size_t length = refusal ? LIVE_REFUSAL_SIZE : LIVE_ANSWER_SIZE;
    if (left < length) {
      if (end < this->rx_buffer_.size())
        continue;  // cut: another frame follows
      // Not complete yet. What is before can only be the echo of the request or noise
      this->discard_rx_(i);
      *result = RxResult::RX_WAIT;
      return true;
    }
    if (crc16_c(raw + i, length - 2) != ((uint16_t(raw[i + length - 2]) << 8) | raw[i + length - 1]))
      continue;
    this->live_waiting_ = false;
    this->answered_ = true;
    if (refusal) {
      this->discard_rx_(i);
      this->consume_rx_(length);
      this->live_missed_(address, true);
      *result = RxResult::RX_CONTINUE;
      return true;
    }
    uint8_t data[LIVE_BLOCK_SIZE];
    memcpy(data, raw + i + 3, sizeof(data));
    this->discard_rx_(i);
    this->consume_rx_(length);
    this->live_received_++;
    auto &node = this->rs485_network_node[address];
    node.live_misses = 0;
    if (!node.live_works) {
      node.live_works = true;
      ESP_LOGI(TAG, "Address 0x%02X answers the short reads", address);
    }
    for (auto *device : this->devices_) {
      if (device->get_address() == address)
        device->on_live_data(data);
    }
    *result = RxResult::RX_RESPONSE;
    return true;
  }
  return false;
}

bool JkRS485Sniffer::is_configured_(uint8_t address) const {
  return this->devices_.empty() || std::any_of(this->devices_.begin(), this->devices_.end(),
                                               [address](auto *device) { return device->get_address() == address; });
}

// Asks the next address without a known BMS
bool JkRS485Sniffer::scan_next_(uint32_t now) {
  const uint32_t since_scan = now - this->last_network_scan;
  if (since_scan <= TIME_BETWEEN_NETWORK_SCAN_MILLISECONDS)
    return false;
  const uint32_t since_unconfigured = now - this->last_unconfigured_scan_;
  const bool any_address = since_unconfigured > TIME_BETWEEN_UNCONFIGURED_SCAN_MILLISECONDS;
  for (const bool configured : {false, true}) {
    if (!configured && !any_address)
      continue;
    uint8_t &last = configured ? this->scan_address_ : this->unconfigured_scan_address_;
    for (uint8_t i = 0; i < 15; i++) {
      const uint8_t node = 1 + (last + i) % 15;
      if (this->rs485_network_node[node].available || this->is_configured_(node) != configured)
        continue;
      uint8_t &attempts = this->rs485_network_node[node].scan_attempts;
      if (configured ? attempts >= FAST_SCAN_ATTEMPTS && since_scan <= TIME_BETWEEN_SLOW_SCAN_MILLISECONDS
                     : attempts > 0 && since_unconfigured <= TIME_BETWEEN_SLOW_UNCONFIGURED_SCAN_MILLISECONDS)
        continue;
      if (attempts < FAST_SCAN_ATTEMPTS)
        attempts++;
      ESP_LOGD(TAG, "Looking for a BMS at address 0x%02X [%s]", node, this->nodes_available.c_str());
      last = node;
      this->last_network_scan = now;
      if (!configured)
        this->last_unconfigured_scan_ = now;
      this->send_request_to_slave(node, 2);
      return true;
    }
  }
  return false;
}

// A real master polls the BMSs and the ESP listens
void JkRS485Sniffer::follow_real_master_(uint32_t now) {
  for (uint8_t address = 0; address < 16; address++) {
    if (now - this->rs485_network_node[address].last_message_received > NO_MESSAGE_RECEIVED_TIME_SET_AS_UNAVAILABLE_MILLISECONDS)
      this->set_node_availability(address, false);
  }
  // The real master never asks for the device info frame, so request it from each slave
  // that has never sent it, then once an hour. The master itself (0x00) does not answer
  // this request, and the search rotates so that a silent slave cannot block the others.
  for (uint8_t i = 0; i < 15; i++) {
    const uint8_t address = 1 + (this->device_info_index_ + i) % 15;
    const auto &node = this->rs485_network_node[address];
    if (!node.available || now - node.last_request_sent < this->bms_poll_gap_)
      continue;
    if (node.last_device_info_request_received_OK == 0 || this->needs_read_back_(address, 3, now) ||
        now - node.last_device_info_request_received_OK > TIME_BETWEEN_DEVICE_INFO_REQUESTS_REAL_MASTER_MILLISECONDS) {
      this->device_info_index_ = address;
      this->send_request_to_slave(address, 3);
      return;
    }
  }
}

// Moves the received bytes to rx_buffer_ and processes them. Returns false when there was nothing to do.
bool JkRS485Sniffer::read_bus_() {
  const size_t pending = this->available();
  if (pending == 0 && !this->rx_pending_)
    return false;

  if (pending > 0) {
    // What does not fit stays in the UART buffer until the next loop. There is always room:
    // the parser never leaves a complete frame, nor more than one partial one, behind.
    const size_t previous_size = this->rx_buffer_.size();
    const size_t count = std::min(pending, RX_BUFFER_MAX_SIZE - previous_size);
    this->rx_buffer_.resize(previous_size + count);
    if (!this->read_array(this->rx_buffer_.data() + previous_size, count))
      this->rx_buffer_.resize(previous_size);
    this->last_jk_rs485_network_activity_ = millis();
  }

  // Each RX_CONTINUE has consumed bytes, so this always ends. Decoding a response publishes
  // many entities: only one per loop, the rest wait for the next.
  RxResult result;
  do {
    result = this->manage_rx_buffer_();
  } while (result == RxResult::RX_CONTINUE);
  this->rx_pending_ = result == RxResult::RX_RESPONSE && !this->rx_buffer_.empty();
  return true;
}

// Reads the bus and, once it is silent, sends one frame at most
void JkRS485Sniffer::loop() {
  this->expire_unverified_writes_();
  if (this->read_bus_())
    return;

  const uint32_t now = millis();
  // As master, once the whole answer is here the bus is free: a short silence is enough. The long
  // waits are for a missing answer, one that comes in parts, or the traffic of a real master.
  const bool bus_free = this->act_as_master && this->answered_;
  if (now - this->last_jk_rs485_network_activity_ <=
      (bus_free ? this->silence_after_answer_ : MIN_SILENCE_NEEDED_BEFORE_SPEAKING_MILLISECONDS))
    return;

  // The bus is idle, so whatever is left is a truncated frame that will never be completed.
  // Drop it instead of letting it corrupt the next one.
  if (!this->rx_buffer_.empty()) {
    this->discard_rx_(this->rx_buffer_.size());
    this->rx_truncated_++;
    ESP_LOGD(TAG, "Truncated frame dropped after a silence (%u so far)", (unsigned) this->rx_truncated_);
  }

  // As master, leave time for the answer to the last request
  if (this->act_as_master && !bus_free &&
      now - this->last_message_received_acting_as_master <= SILENCE_BEFORE_REUSING_NETWORK_ACTING_AS_MASTER)
    return;

  if (this->live_waiting_)
    this->live_missed_(this->live_address_, false);

  // Writes go before any poll but, as master, they take turns: a long burst of writes would
  // leave the BMSs unread until they count as offline.
  const bool poll_turn = this->act_as_master && this->last_sent_was_write_;
  this->last_sent_was_write_ = !poll_turn && this->send_next_write_();
  if (this->last_sent_was_write_) {
    this->last_message_received_acting_as_master = now;
    return;
  }

  if (!this->act_as_master) {
    if (now - this->last_master_activity <= SILENCE_BEFORE_ACTING_AS_MASTER) {
      this->follow_real_master_(now);
      return;
    }
    this->act_as_master = true;
    this->set_node_availability(0, false);
    ESP_LOGI(TAG, "NO JK MASTER DETECTED IN THE NETWORK. ESP WILL ACT AS MASTER");
  }

  if ((poll_turn && this->poll_next_(now)) || this->scan_next_(now) || this->poll_next_(now) ||
      this->live_next_(now))
    this->last_message_received_acting_as_master = now;
}

std::string JkRS485Sniffer::nodes_available_to_string() const {
  std::string nodes;
  for (const auto &node : this->rs485_network_node) {
    nodes.push_back(node.available ? '1' : '0');
  }
  return nodes;
}

void JkRS485Sniffer::set_node_availability(uint8_t address,bool value){
  // rs485_network_node[] only has 16 slots - see handle_bms2sniffer_event().
  // All current call sites already pass a bounds-checked address; this guard
  // is defense-in-depth so this function stays safe on its own, since it's
  // the single place that writes rs485_network_node[address].available.
  if (address > 15) {
    ESP_LOGE(TAG, "address 0x%02X out of range (max 15), ignoring", address);
    return;
  }

  auto &node = this->rs485_network_node[address];
  if (node.available == value)
    return;
  node.available = value;
  node.scan_attempts = 0;
  node.live_misses = 0;
  this->nodes_available_number += value ? 1 : -1;
  this->nodes_available = this->nodes_available_to_string();
  ESP_LOGI(TAG, "NODES AVAILABLE CHANGED: address 0x%02X (%d->%d) [%s]", address, !value, value,
           this->nodes_available.c_str());
}

void JkRS485Sniffer::detected_master_activity_now(void){
  const uint32_t now = millis();

  if (this->act_as_master){
    this->act_as_master=false;
    ESP_LOGI(TAG, "JK MASTER DETECTED IN THE NETWORK");
  }
  this->last_master_activity=now;
}



// Removes bytes that belong to no valid frame
void JkRS485Sniffer::discard_rx_(size_t count) {
  this->rx_discarded_bytes_ += count;
  this->consume_rx_(count);
}

void JkRS485Sniffer::consume_rx_(size_t count) {
  count = std::min(count, this->rx_buffer_.size());
  this->rx_buffer_.erase(this->rx_buffer_.begin(), this->rx_buffer_.begin() + count);
}

// Takes one step on rx_buffer_. Besides the answer to a short read, only expected right after one,
// the bus carries three kinds of frames:
//   short     8 bytes, CRC16 on the first 6: answer of a BMS to a write or to a poll
//   request  11 bytes, CRC16 on the first 9: poll or write sent by the real master
//   response 308 bytes, 55 AA EB 90 preamble and 8-bit sum: data sent by a BMS
// The first two have no preamble, so they are searched at every offset ahead of the first
// preamble. Bytes that cannot start a frame are dropped at once: noise or the remains of a
// damaged frame never hide the valid frames that follow.
RxResult JkRS485Sniffer::manage_rx_buffer_() {
  if (this->rx_buffer_.empty())
    return RxResult::RX_WAIT;

  const uint8_t *raw = this->rx_buffer_.data();
  const size_t size = this->rx_buffer_.size();
  // Position of the first preamble in [from, to), or `to` when there is none
  auto find_preamble = [raw](size_t from, size_t to) -> size_t {
    return std::search(raw + from, raw + to, std::begin(RESPONSE_PREAMBLE), std::end(RESPONSE_PREAMBLE)) - raw;
  };
  const size_t preamble_index = find_preamble(0, size);
  const bool preamble_found = preamble_index < size;

  RxResult live_result;
  if (this->live_waiting_ && this->manage_live_answer_(preamble_index, &live_result))
    return live_result;

  auto crc_ok = [raw](size_t at, size_t length) {
    return crc16_c(raw + at, length - 2) == ((uint16_t(raw[at + length - 2]) << 8) | raw[at + length - 1]);
  };

  for (size_t i = 0; i + JKPB_RS485_MASTER_SHORT_REQUEST_SIZE <= preamble_index; i++) {
    // Away from the start of the buffer, also require a plausible address and function: it
    // makes a chance match of the CRC inside damaged data very unlikely.
    if (i > 0 && (raw[i] > 0x0F || raw[i + 1] != 0x10)) {
      continue;
    }
    const uint8_t address = raw[i];
    if (crc_ok(i, JKPB_RS485_MASTER_SHORT_REQUEST_SIZE)) {
      ESP_LOGD(TAG, "Short answer for address 0x%02X received", address);
      this->discard_rx_(i);
      this->consume_rx_(JKPB_RS485_MASTER_SHORT_REQUEST_SIZE);
      return RxResult::RX_CONTINUE;
    }
    if (i + JKPB_RS485_MASTER_REQUEST_SIZE <= preamble_index && crc_ok(i, JKPB_RS485_MASTER_REQUEST_SIZE)) {
      // Some RS485 adapters return what the ESP sends: that is not a real master
      const bool echo = this->echo_possible_ && memcmp(raw + i, this->sent_request_, sizeof(this->sent_request_)) == 0;
      this->discard_rx_(i);
      if (echo) {
        this->consume_rx_(JKPB_RS485_MASTER_REQUEST_SIZE);
        this->echo_possible_ = false;
        this->rx_echoes_++;
        return RxResult::RX_CONTINUE;
      }
      ESP_LOGD(TAG, "REAL master is speaking to address 0x%02X (request)", address);
      this->consume_rx_(JKPB_RS485_MASTER_REQUEST_SIZE);
      this->rs485_network_node[0].last_message_received = millis();
      this->detected_master_activity_now();
      this->set_node_availability(0, 1);
      return RxResult::RX_CONTINUE;
    }
  }

  if (!preamble_found) {
    // Only the last bytes can still be the start of a frame (or of a preamble)
    const size_t keep = JKPB_RS485_MASTER_REQUEST_SIZE - 1;
    if (size <= keep) {
      return RxResult::RX_WAIT;
    }
    this->discard_rx_(size - keep);
    return RxResult::RX_CONTINUE;
  }
  if (preamble_index > 0) {
    this->discard_rx_(preamble_index);
    this->rx_preamble_drop_++;
    return RxResult::RX_CONTINUE;
  }

  if (size < JKPB_RS485_RESPONSE_SIZE)
    return RxResult::RX_WAIT;

  // A second preamble inside the frame means that it was cut and the next one follows. The
  // 8-bit sum alone would accept 1 in 256 of these joined frames and lose the good one.
  if (find_preamble(sizeof(RESPONSE_PREAMBLE), JKPB_RS485_RESPONSE_SIZE) != JKPB_RS485_RESPONSE_SIZE) {
    // Only the preamble is dropped: a request may sit between the two
    this->discard_rx_(sizeof(RESPONSE_PREAMBLE));
    this->rx_truncated_++;
    return RxResult::RX_CONTINUE;
  }

  const uint8_t computed_checksum = chksum(raw, JKPB_RS485_NUMBER_OF_ELEMENTS_TO_COMPUTE_CHECKSUM);
  const uint8_t remote_checksum = raw[JKPB_RS485_CHECKSUM_INDEX];
  if (computed_checksum != remote_checksum) {
    this->rx_response_checksum_fail_++;
    ESP_LOGW(TAG, "CHECKSUM failed! 0x%02X != 0x%02X (resp_fail=%u)", computed_checksum, remote_checksum,
             (unsigned) this->rx_response_checksum_fail_);
    // Drop the preamble only: if the frame was truncated, valid ones may follow in the buffer
    this->discard_rx_(sizeof(RESPONSE_PREAMBLE));
    return RxResult::RX_CONTINUE;
  }

  const uint8_t frame_type = raw[JKPB_RS485_FRAME_TYPE_ADDRESS];
  const uint8_t address = frame_type == 1 ? raw[JKPB_RS485_FRAME_TYPE_ADDRESS_FOR_FRAME_TYPE_x01 + 6]
                                          : raw[JKPB_RS485_ADDRESS_OF_RS485_ADDRESS];
  // The address is a raw byte from the wire and rs485_network_node[] only has 16 slots. An
  // impossible one means damaged data that got past the sum: look for a valid frame inside.
  if (address > 15) {
    ESP_LOGW(TAG, "Response with invalid address 0x%02X ignored", address);
    this->discard_rx_(sizeof(RESPONSE_PREAMBLE));
    return RxResult::RX_CONTINUE;
  }

  this->echo_possible_ = false;  // answered: the same request later comes from a real master

  // Reuses the same memory for every frame
  const std::vector<uint8_t> &data = this->rx_frame_;
  this->rx_frame_.assign(raw, raw + JKPB_RS485_RESPONSE_SIZE);
  this->consume_rx_(JKPB_RS485_RESPONSE_SIZE);

  const uint32_t now = millis();
  this->rx_frames_ok_++;
  // A late answer of another BMS says nothing about the one asked last
  if (address == this->last_asked_)
    this->answered_ = true;
  this->rs485_network_node[address].last_message_received = now;
  this->rs485_network_node[address].missed_requests = 0;
  if (address == 0) {
    this->last_master_activity = now;
  } else {
    this->set_node_availability(address, 1);
  }

  ESP_LOGD(TAG, "Response from address 0x%02X (type 0x%02X)", address, frame_type);
  ESP_LOGVV(TAG, "  %s", jk_hex_dump(data.data(), data.size()).c_str());
  this->verify_writes_(address, frame_type, data);
  if (this->devices_.empty()) {
    ESP_LOGW(TAG, "Response from address 0x%02X but no jk_rs485_bms is configured", address);
  }
  for (auto *device : this->devices_) {
    device->on_jk_rs485_sniffer_data(address, frame_type, data, this->nodes_available);
  }
  return RxResult::RX_RESPONSE;
}


void JkRS485Sniffer::dump_config() {
  ESP_LOGCONFIG(TAG, "JkRS485Sniffer:");
  ESP_LOGCONFIG(TAG, "  Cell info every %u ms, settings every %u ms, polls every %u ms (same BMS: %u ms)",
                (unsigned) this->cell_info_interval_, (unsigned) this->settings_interval_,
                (unsigned) this->poll_interval_, (unsigned) this->bms_poll_gap_);
  ESP_LOGCONFIG(TAG, "  Silence after an answer: %u ms", (unsigned) this->silence_after_answer_);
  if (this->live_interval_ > 0) {
    ESP_LOGCONFIG(TAG, "  Short reads every %u ms: %u received, %u unanswered", (unsigned) this->live_interval_,
                  (unsigned) this->live_received_, (unsigned) this->live_unanswered_);
  }
  ESP_LOGCONFIG(TAG, "  RX frames OK: %u, checksum failures: %u", (unsigned) this->rx_frames_ok_,
                (unsigned) this->rx_response_checksum_fail_);
  ESP_LOGCONFIG(TAG, "  RX resyncs: %u, truncated: %u, discarded bytes: %u", (unsigned) this->rx_preamble_drop_,
                (unsigned) this->rx_truncated_, (unsigned) this->rx_discarded_bytes_);
  ESP_LOGCONFIG(TAG, "  Own requests returned by the RS485 adapter: %u", (unsigned) this->rx_echoes_);
  ESP_LOGCONFIG(TAG, "  Writes verified: %u, sent again: %u, failed: %u", (unsigned) this->writes_verified_,
                (unsigned) this->writes_retried_, (unsigned) this->writes_failed_);
}
float JkRS485Sniffer::get_setup_priority() const {
  // After UART bus
  return setup_priority::BUS - 1.0f;
}

}  // namespace jk_rs485_sniffer
}  // namespace esphome
