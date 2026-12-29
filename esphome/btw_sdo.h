#pragma once
// Passive decoder for the CANopen SDO polling between the control panel and the
// main board (CU-HW-01) of a Brötje BTW B domestic hot water heat pump (BDR Thermea).
//
//   0x241  control panel -> board   SDO upload requests
//   0x1C1  board -> control panel   SDO upload responses (expedited, segmented, abort)
//
// Listen-only: nothing is ever transmitted.
// Documentation: README.md of the esphome-broetje-btw repository.
#include "esphome.h"
#include <vector>
#include <string>

namespace btw {

static const char *const TAG = "sdo";

struct Obj {
  uint32_t key;               // index << 8 | subindex
  std::vector<uint8_t> data;  // last value
  bool abort;                 // last response was an SDO abort
  uint32_t count;             // number of responses seen
  uint32_t last_ms;           // time of last response
};

struct State {
  bool pending = false;
  uint16_t idx = 0;
  uint8_t sub = 0;
  bool seg = false;
  uint32_t len = 0;
  std::vector<uint8_t> buf;
};

inline std::vector<Obj> &objs() { static std::vector<Obj> v; return v; }
inline State &st() { static State s; return s; }

inline Obj *find(uint32_t key) {
  for (auto &o : objs())
    if (o.key == key) return &o;
  return nullptr;
}

inline std::string hex(const std::vector<uint8_t> &d) {
  std::string s;
  char b[4];
  for (auto c : d) { snprintf(b, sizeof(b), "%02X ", c); s += b; }
  return s;
}

// Store a value; logs it when it changed (and log == true).
inline void store(uint16_t idx, uint8_t sub, const std::vector<uint8_t> &d, bool abort, bool log) {
  uint32_t key = ((uint32_t) idx << 8) | sub;
  Obj *o = find(key);
  bool changed = true;
  if (o == nullptr) {
    if (objs().size() >= 200) return;
    objs().push_back(Obj{key, d, abort, 1, millis()});
  } else {
    o->count++;
    changed = (o->data != d) || (o->abort != abort);
    o->data = d;
    o->abort = abort;
    o->last_ms = millis();
  }
  if (changed && log)
    ESP_LOGI(TAG, "%04X/%02X %s[%u] %s", idx, sub, abort ? "ABORT " : "", (unsigned) d.size(), hex(d).c_str());
}

// Frame on 0x241 (request)
inline void on_req(const std::vector<uint8_t> &x) {
  if (x.size() < 4) return;
  if (x[0] == 0x40) {  // initiate upload
    auto &s = st();
    s.pending = true;
    s.idx = x[1] | (x[2] << 8);
    s.sub = x[3];
    s.seg = false;
    s.buf.clear();
  }
}

// Frame on 0x1C1 (response)
inline void on_resp(const std::vector<uint8_t> &x, bool log) {
  if (x.size() < 1) return;
  auto &s = st();
  uint8_t c = x[0];
  if ((c & 0xE0) == 0x40 && x.size() >= 8) {  // initiate upload response
    uint16_t idx = x[1] | (x[2] << 8);
    uint8_t sub = x[3];
    if (!s.pending || idx != s.idx || sub != s.sub) return;
    if (c & 0x02) {  // expedited
      size_t n = (c & 0x01) ? 4 - ((c >> 2) & 3) : 4;
      store(idx, sub, std::vector<uint8_t>(x.begin() + 4, x.begin() + 4 + n), false, log);
      s.pending = false;
    } else {  // segmented
      s.seg = true;
      s.len = x[4] | (x[5] << 8) | (x[6] << 16) | ((uint32_t) x[7] << 24);
      s.buf.clear();
    }
  } else if (c == 0x80 && x.size() >= 8) {  // abort
    uint16_t idx = x[1] | (x[2] << 8);
    if (s.pending && idx == s.idx && x[3] == s.sub)
      store(s.idx, s.sub, std::vector<uint8_t>(x.begin() + 4, x.begin() + 8), true, log);
    s.pending = false;
    s.seg = false;
  } else if ((c & 0xE0) == 0x00 && s.seg && x.size() >= 2) {  // upload segment
    size_t n = 7 - ((c >> 1) & 7);
    for (size_t i = 0; i < n && 1 + i < x.size(); i++) s.buf.push_back(x[1 + i]);
    if (c & 0x01) {  // last segment
      if (s.len == 0 || s.buf.size() >= s.len) {
        if (s.len && s.buf.size() > s.len) s.buf.resize(s.len);
        store(s.idx, s.sub, s.buf, false, log);
      } else {
        ESP_LOGW(TAG, "%04X/%02X incomplete (%u of %u)", s.idx, s.sub, (unsigned) s.buf.size(), (unsigned) s.len);
      }
      s.seg = false;
      s.pending = false;
    }
  }
}

// Dump all known objects to the log
inline void dump() {
  ESP_LOGI(TAG, "=== %u objects ===", (unsigned) objs().size());
  for (auto &o : objs())
    ESP_LOGI(TAG, "%04X/%02X %s[%u] n=%u %s", (unsigned) (o.key >> 8), (unsigned) (o.key & 0xFF), o.abort ? "ABORT " : "",
             (unsigned) o.data.size(), (unsigned) o.count, hex(o.data).c_str());
}

// Read a little-endian integer from an object. Returns false if the object is unknown,
// aborted, too short or older than max_age_ms (many objects are only polled while a
// menu is open on the control panel).
inline bool get_int(uint16_t idx, uint8_t sub, size_t off, size_t len, bool is_signed, int32_t &out,
                    uint32_t max_age_ms = 300000) {
  Obj *o = find(((uint32_t) idx << 8) | sub);
  if (o == nullptr || o->abort || o->data.size() < off + len) return false;
  if (millis() - o->last_ms > max_age_ms) return false;
  uint32_t v = 0;
  for (size_t i = 0; i < len; i++) v |= (uint32_t) o->data[off + i] << (8 * i);
  if (is_signed && len < 4 && (v & (1u << (8 * len - 1)))) v |= ~((1u << (8 * len)) - 1);
  out = (int32_t) v;
  return true;
}

// Appliance status AM012 (BDR Thermea status codes; 0, 1 and 4 confirmed on a BTW 250 B)
inline const char *status_text(int32_t v) {
  switch (v) {
    case 0: return "Standby";
    case 1: return "Heat demand";
    case 2: return "Generator start";
    case 3: return "Generator active (CH)";
    case 4: return "Generator active (DHW)";
    case 5: return "Generator stop";
    case 6: return "Pump post run";
    case 8: return "Controlled stop";
    case 9: return "Blocking";
    case 10: return "Locking";
    case 11: return "Test mode";
    case 15: return "Manual heat demand";
    case 16: return "Frost protection";
    case 17: return "Deaeration";
    case 19: return "Reset in progress";
    case 21: return "Paused";
    default: return "unknown";
  }
}

}  // namespace btw
