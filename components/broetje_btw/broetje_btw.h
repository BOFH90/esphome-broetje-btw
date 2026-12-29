#pragma once

#include "esphome/core/component.h"
#include "esphome/components/canbus/canbus.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#ifdef USE_OUTPUT
#include "esphome/components/output/binary_output.h"
#endif

#include <array>
#include <string>
#include <vector>

namespace esphome::broetje_btw {

/// Last value of one object of the board's object dictionary, as seen in an SDO upload response.
struct SdoObject {
  uint32_t key;               // index << 8 | subindex
  std::vector<uint8_t> data;  // last value (little endian)
  bool abort;                 // last response was an SDO abort
  uint32_t last_ms;           // millis() of the last response
};

/// Passive reader for the L-BUS of a Brötje BTW B (BDR Thermea CU-HW-01).
///
/// The control panel polls the board via SDO upload requests on CAN ID 0x241, the board answers
/// on 0x1C1 (expedited, segmented or abort). The board also broadcasts a status PDO on 0x482.
/// This component decodes both from the bus. It never transmits.
class BroetjeBTW : public PollingComponent {
 public:
  void setup() override;
  void loop() override;
  void update() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  void set_canbus(canbus::Canbus *canbus) { this->canbus_ = canbus; }
  void set_log_frames(bool log_frames) { this->log_frames_ = log_frames; }
  void set_language_de(bool de) { this->language_de_ = de; }
  void set_fault_timeout(uint32_t ms) { this->fault_timeout_ms_ = ms; }
#ifdef USE_OUTPUT
  void set_fault_led(output::BinaryOutput *led) { this->fault_led_ = led; }
#endif

  void set_tank_temperature_bottom_sensor(sensor::Sensor *s) { this->tank_bottom_ = s; }
  void set_tank_temperature_top_sensor(sensor::Sensor *s) { this->tank_top_ = s; }
  void set_ambient_temperature_sensor(sensor::Sensor *s) { this->ambient_ = s; }
  void set_evaporation_temperature_sensor(sensor::Sensor *s) { this->evaporation_ = s; }
  void set_dhw_setpoint_sensor(sensor::Sensor *s) { this->setpoint_ = s; }
  void set_tank_fill_level_sensor(sensor::Sensor *s) { this->fill_level_ = s; }
  void set_showers_sensor(sensor::Sensor *s) { this->showers_ = s; }
  void set_status_code_sensor(sensor::Sensor *s) { this->status_code_ = s; }
  void set_sub_status_code_sensor(sensor::Sensor *s) { this->sub_status_code_ = s; }
  void set_status_text_sensor(text_sensor::TextSensor *s) { this->status_text_ = s; }
  void set_can_fault_binary_sensor(binary_sensor::BinarySensor *s) { this->can_fault_ = s; }
  void set_pv_active_binary_sensor(binary_sensor::BinarySensor *s) { this->pv_active_ = s; }

  /// Read a little-endian integer from a decoded object. False if unknown, aborted, too short
  /// or older than max_age_ms (many objects are only polled while a menu is open on the panel).
  bool get_int(uint16_t index, uint8_t subindex, size_t offset, size_t len, bool is_signed, int32_t &out,
               uint32_t max_age_ms = 300000) const;

  /// Text for an AM012 status code (BDR Thermea list; only 0, 1 and 4 verified on a BTW 250 B).
  const char *status_text(int32_t code) const;

 protected:
  void on_frame_(const canbus::CanFrame &frame);
  void on_sdo_request_(const uint8_t *d, uint8_t len);
  void on_sdo_response_(const uint8_t *d, uint8_t len);
  void store_(uint16_t index, uint8_t subindex, const uint8_t *data, size_t len, bool abort, bool log);
  void log_raw_(uint32_t can_id, const uint8_t *d, uint8_t len);
  const SdoObject *find_(uint32_t key) const;
  void publish_temp_(sensor::Sensor *s, uint16_t index, uint8_t subindex, size_t offset);
  void publish_int_(sensor::Sensor *s, uint16_t index, uint8_t subindex, size_t offset, size_t len,
                    uint32_t max_age_ms = 300000);

  canbus::Canbus *canbus_{nullptr};
  bool log_frames_{true};
  bool language_de_{false};
  uint32_t fault_timeout_ms_{60000};
#ifdef USE_OUTPUT
  output::BinaryOutput *fault_led_{nullptr};
#endif

  sensor::Sensor *tank_bottom_{nullptr};
  sensor::Sensor *tank_top_{nullptr};
  sensor::Sensor *ambient_{nullptr};
  sensor::Sensor *evaporation_{nullptr};
  sensor::Sensor *setpoint_{nullptr};
  sensor::Sensor *fill_level_{nullptr};
  sensor::Sensor *showers_{nullptr};
  sensor::Sensor *status_code_{nullptr};
  sensor::Sensor *sub_status_code_{nullptr};
  text_sensor::TextSensor *status_text_{nullptr};
  binary_sensor::BinarySensor *can_fault_{nullptr};
  binary_sensor::BinarySensor *pv_active_{nullptr};

  // SDO decoder state
  std::vector<SdoObject> objects_;
  bool pending_{false};
  uint16_t pending_index_{0};
  uint8_t pending_sub_{0};
  bool segmented_{false};
  uint32_t seg_len_{0};
  std::vector<uint8_t> seg_buf_;

  // raw frames: last payload per CAN ID (logged on change)
  std::vector<uint32_t> raw_ids_;
  std::vector<std::array<uint8_t, 9>> raw_data_;

  // fault indicator
  uint32_t last_frame_ms_{0};
  uint32_t bus_err_last_{0};
  uint32_t err_until_ms_{0};
  uint32_t last_led_ms_{0};
  bool led_on_{false};
  bool fault_{false};
};

}  // namespace esphome::broetje_btw
