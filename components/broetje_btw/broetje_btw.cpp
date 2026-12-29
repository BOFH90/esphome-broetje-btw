#include "broetje_btw.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include <cmath>

namespace esphome::broetje_btw {

static const char *const TAG = "broetje_btw";

static const uint32_t CAN_ID_SDO_REQUEST = 0x241;   // control panel -> board
static const uint32_t CAN_ID_SDO_RESPONSE = 0x1C1;  // board -> control panel
static const uint32_t CAN_ID_STATUS_PDO = 0x482;    // board, byte 0 = multiplexer
static const uint16_t PSEUDO_INDEX_STATUS_PDO = 0xF482;

// Objects (see README of esphome-broetje-btw)
static const uint16_t OBJ_MAIN = 0x503F;        // byte 18-19 = tank bottom (DM001); always polled
static const uint16_t OBJ_FILL = 0x562A;        // sub 1, DM104 tank fill level %
static const uint16_t OBJ_SHOWERS = 0x5629;     // sub 1, DM094 showers available at 40 °C
static const uint16_t OBJ_SETPOINT = 0x5610;    // active DHW setpoint, 0.01 °C
static const uint16_t OBJ_TANK_TOP = 0x5606;    // DM006, menu only
static const uint16_t OBJ_AMBIENT = 0x435F;     // menu only
static const uint16_t OBJ_EVAPORATION = 0x433C; // menu only
static const int32_t SUB_STATUS_PV = 93;        // observed while the PV input (X18) is active

void BroetjeBTW::setup() {
  this->canbus_->add_frame_callback([this](const canbus::CanFrame &frame) { this->on_frame_(frame); });
#ifdef USE_OUTPUT
  if (this->fault_led_ != nullptr)
    this->fault_led_->turn_off();
#endif
}

void BroetjeBTW::dump_config() {
  ESP_LOGCONFIG(TAG, "Brötje BTW L-BUS reader (listen-only)");
  ESP_LOGCONFIG(TAG, "  Log frames: %s", YESNO(this->log_frames_));
  ESP_LOGCONFIG(TAG, "  Fault timeout: %u ms", (unsigned) this->fault_timeout_ms_);
  LOG_UPDATE_INTERVAL(this);
}

void BroetjeBTW::on_frame_(const canbus::CanFrame &frame) {
  if (frame.use_extended_id || frame.remote_transmission_request)
    return;
  this->last_frame_ms_ = millis();
  const uint8_t len = frame.payload_length();
  switch (frame.can_id) {
    case CAN_ID_SDO_REQUEST:
      this->on_sdo_request_(frame.data, len);
      return;
    case CAN_ID_SDO_RESPONSE:
      this->on_sdo_response_(frame.data, len);
      return;
    case CAN_ID_STATUS_PDO:
      if (len >= 4 && frame.data[0] == 0x01)
        this->store_(PSEUDO_INDEX_STATUS_PDO, 0x01, frame.data, len, false, false);
      break;
    default:
      break;
  }
  this->log_raw_(frame.can_id, frame.data, len);
}

void BroetjeBTW::log_raw_(uint32_t can_id, const uint8_t *d, uint8_t len) {
  std::array<uint8_t, 9> cur{};
  cur[0] = len;
  for (uint8_t i = 0; i < len && i < 8; i++)
    cur[i + 1] = d[i];
  size_t n = 0;
  while (n < this->raw_ids_.size() && this->raw_ids_[n] != can_id)
    n++;
  bool changed = true;
  if (n == this->raw_ids_.size()) {
    if (this->raw_ids_.size() >= 64)
      return;
    this->raw_ids_.push_back(can_id);
    this->raw_data_.push_back(cur);
  } else {
    changed = this->raw_data_[n] != cur;
    this->raw_data_[n] = cur;
  }
  if (changed && this->log_frames_) {
    char buf[3 * 8 + 1] = {0};
    for (uint8_t i = 0; i < len && i < 8; i++)
      snprintf(buf + 3 * i, 4, "%02X ", d[i]);
    ESP_LOGI(TAG, "frame %03X [%u] %s", (unsigned) can_id, len, buf);
  }
}

void BroetjeBTW::on_sdo_request_(const uint8_t *d, uint8_t len) {
  if (len < 4 || d[0] != 0x40)  // only "initiate upload"
    return;
  this->pending_ = true;
  this->pending_index_ = d[1] | (d[2] << 8);
  this->pending_sub_ = d[3];
  this->segmented_ = false;
  this->seg_buf_.clear();
}

void BroetjeBTW::on_sdo_response_(const uint8_t *d, uint8_t len) {
  if (len < 1)
    return;
  const uint8_t c = d[0];
  if ((c & 0xE0) == 0x40 && len >= 8) {  // initiate upload response
    const uint16_t index = d[1] | (d[2] << 8);
    if (!this->pending_ || index != this->pending_index_ || d[3] != this->pending_sub_)
      return;
    if (c & 0x02) {  // expedited
      const size_t n = (c & 0x01) ? 4 - ((c >> 2) & 3) : 4;
      this->store_(index, d[3], d + 4, n, false, this->log_frames_);
      this->pending_ = false;
    } else {  // segmented
      this->segmented_ = true;
      this->seg_len_ = d[4] | (d[5] << 8) | (d[6] << 16) | ((uint32_t) d[7] << 24);
      this->seg_buf_.clear();
    }
  } else if (c == 0x80 && len >= 8) {  // abort
    const uint16_t index = d[1] | (d[2] << 8);
    if (this->pending_ && index == this->pending_index_ && d[3] == this->pending_sub_)
      this->store_(index, d[3], d + 4, 4, true, this->log_frames_);
    this->pending_ = false;
    this->segmented_ = false;
  } else if ((c & 0xE0) == 0x00 && this->segmented_ && len >= 2) {  // upload segment
    const size_t n = 7 - ((c >> 1) & 7);
    for (size_t i = 0; i < n && 1 + i < len; i++)
      this->seg_buf_.push_back(d[1 + i]);
    if (c & 0x01) {  // last segment
      if (this->seg_len_ == 0 || this->seg_buf_.size() >= this->seg_len_) {
        if (this->seg_len_ && this->seg_buf_.size() > this->seg_len_)
          this->seg_buf_.resize(this->seg_len_);
        this->store_(this->pending_index_, this->pending_sub_, this->seg_buf_.data(), this->seg_buf_.size(), false,
                     this->log_frames_);
      } else {
        ESP_LOGW(TAG, "%04X/%02X incomplete (%u of %u)", this->pending_index_, this->pending_sub_,
                 (unsigned) this->seg_buf_.size(), (unsigned) this->seg_len_);
      }
      this->segmented_ = false;
      this->pending_ = false;
    }
  }
}

void BroetjeBTW::store_(uint16_t index, uint8_t subindex, const uint8_t *data, size_t len, bool abort, bool log) {
  const uint32_t key = ((uint32_t) index << 8) | subindex;
  std::vector<uint8_t> v(data, data + len);
  bool changed = true;
  SdoObject *found = nullptr;
  for (auto &o : this->objects_) {
    if (o.key == key) {
      found = &o;
      break;
    }
  }
  if (found != nullptr) {
    changed = found->data != v || found->abort != abort;
    found->data = std::move(v);
    found->abort = abort;
    found->last_ms = millis();
  } else {
    if (this->objects_.size() >= 200)
      return;
    this->objects_.push_back(SdoObject{key, std::move(v), abort, millis()});
  }
  if (!changed || !log)
    return;
  std::string hex;
  char b[4];
  for (size_t i = 0; i < len; i++) {
    snprintf(b, sizeof(b), "%02X ", data[i]);
    hex += b;
  }
  ESP_LOGI(TAG, "sdo %04X/%02X %s[%u] %s", index, subindex, abort ? "ABORT " : "", (unsigned) len, hex.c_str());
}

const SdoObject *BroetjeBTW::find_(uint32_t key) const {
  for (const auto &o : this->objects_)
    if (o.key == key)
      return &o;
  return nullptr;
}

bool BroetjeBTW::get_int(uint16_t index, uint8_t subindex, size_t offset, size_t len, bool is_signed, int32_t &out,
                         uint32_t max_age_ms) const {
  const SdoObject *o = this->find_(((uint32_t) index << 8) | subindex);
  if (o == nullptr || o->abort || o->data.size() < offset + len)
    return false;
  if (millis() - o->last_ms > max_age_ms)
    return false;
  uint32_t v = 0;
  for (size_t i = 0; i < len; i++)
    v |= (uint32_t) o->data[offset + i] << (8 * i);
  if (is_signed && len < 4 && (v & (1u << (8 * len - 1))))
    v |= ~((1u << (8 * len)) - 1);
  out = (int32_t) v;
  return true;
}

void BroetjeBTW::publish_temp_(sensor::Sensor *s, uint16_t index, uint8_t subindex, size_t offset) {
  if (s == nullptr)
    return;
  int32_t v;
  s->publish_state(this->get_int(index, subindex, offset, 2, true, v) ? v / 100.0f : NAN);
}

void BroetjeBTW::publish_int_(sensor::Sensor *s, uint16_t index, uint8_t subindex, size_t offset, size_t len,
                              uint32_t max_age_ms) {
  if (s == nullptr)
    return;
  int32_t v;
  s->publish_state(this->get_int(index, subindex, offset, len, false, v, max_age_ms) ? (float) v : NAN);
}

void BroetjeBTW::update() {
  this->publish_temp_(this->tank_bottom_, OBJ_MAIN, 0x00, 18);
  this->publish_temp_(this->tank_top_, OBJ_TANK_TOP, 0x00, 0);
  this->publish_temp_(this->ambient_, OBJ_AMBIENT, 0x00, 0);
  this->publish_temp_(this->evaporation_, OBJ_EVAPORATION, 0x00, 0);
  this->publish_temp_(this->setpoint_, OBJ_SETPOINT, 0x00, 0);
  this->publish_int_(this->fill_level_, OBJ_FILL, 0x01, 0, 1);
  this->publish_int_(this->showers_, OBJ_SHOWERS, 0x01, 0, 1);

  // status from the PDO (fresh, sent every 10 s); fall back to the polled main object
  int32_t status, sub;
  const bool have_status = this->get_int(PSEUDO_INDEX_STATUS_PDO, 0x01, 2, 1, false, status, 60000) ||
                           this->get_int(OBJ_MAIN, 0x00, 8, 1, false, status);
  const bool have_sub = this->get_int(PSEUDO_INDEX_STATUS_PDO, 0x01, 3, 1, false, sub, 60000);
  if (this->status_code_ != nullptr)
    this->status_code_->publish_state(have_status ? (float) status : NAN);
  if (this->sub_status_code_ != nullptr)
    this->sub_status_code_->publish_state(have_sub ? (float) sub : NAN);
  if (this->status_text_ != nullptr) {
    const std::string text = have_status ? this->status_text(status) : (this->language_de_ ? "unbekannt" : "unknown");
    if (!this->status_text_->has_state() || this->status_text_->state != text)
      this->status_text_->publish_state(text);
  }
  if (this->pv_active_ != nullptr && have_sub)
    this->pv_active_->publish_state(sub == SUB_STATUS_PV);
}

void BroetjeBTW::loop() {
  const uint32_t now = millis();
  if (now - this->last_led_ms_ < 500)
    return;
  this->last_led_ms_ = now;

  const auto st = this->canbus_->get_status();
  if (st.bus_error_count != canbus::CAN_STATUS_UNSET && st.bus_error_count != this->bus_err_last_) {
    this->bus_err_last_ = st.bus_error_count;
    this->err_until_ms_ = now + 60000;
  }
  const bool fault = (now - this->last_frame_ms_ > this->fault_timeout_ms_) || st.bus_off ||
                     st.rx_error_counter >= 96 || (int32_t) (this->err_until_ms_ - now) > 0;
  if (this->can_fault_ != nullptr && (fault != this->fault_ || !this->can_fault_->has_state()))
    this->can_fault_->publish_state(fault);
  this->fault_ = fault;
#ifdef USE_OUTPUT
  if (this->fault_led_ != nullptr) {
    this->led_on_ = fault ? !this->led_on_ : false;
    if (this->led_on_)
      this->fault_led_->turn_on();
    else
      this->fault_led_->turn_off();
  }
#endif
}

const char *BroetjeBTW::status_text(int32_t code) const {
  const bool de = this->language_de_;
  switch (code) {
    case 0: return "Standby";
    case 1: return de ? "Wärmeanforderung" : "Heat demand";
    case 2: return de ? "Erzeuger startet" : "Generator start";
    case 3: return de ? "Erzeuger aktiv Heizung" : "Generator active (CH)";
    case 4: return de ? "Erzeuger aktiv Warmwasser" : "Generator active (DHW)";
    case 5: return de ? "Erzeuger stoppt" : "Generator stop";
    case 6: return de ? "Pumpe aktiv" : "Pump post run";
    case 8: return de ? "Abschaltverzögerung" : "Controlled stop";
    case 9: return de ? "Blockierung" : "Blocking";
    case 10: return de ? "Sperrung" : "Locking";
    case 11: return de ? "Testbetrieb" : "Test mode";
    case 15: return de ? "Manuelle Wärmeanforderung" : "Manual heat demand";
    case 16: return de ? "Frostschutz" : "Frost protection";
    case 17: return de ? "Entlüftung" : "Deaeration";
    case 19: return de ? "Reset läuft" : "Reset in progress";
    case 21: return de ? "Pause" : "Paused";
    default: return de ? "unbekannt" : "unknown";
  }
}

}  // namespace esphome::broetje_btw
