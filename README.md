# esphome-broetje-btw

Read-only **L-BUS (CAN) sniffer** for the **Brötje BTW B** heat pump water heater
(BTW 200 B / BTW 250 B, control board **CU-HW-01**), built with an ESP32, an SN65HVD230
transceiver and ESPHome. It brings tank temperature, fill level, available showers and the
appliance status into Home Assistant – without any official interface (the unit has no
Modbus, eBUS, WiFi or Bluetooth).

The board belongs to the **BDR Thermea** family (Brötje, Remeha, De Dietrich, Baxi), so
the findings below probably apply to related appliances as well.

> **Listen-only.** The transceiver's TX input is tied to 3V3 and the CAN controller runs in
> `LISTENONLY` mode. The ESP32 never transmits – not even ACK bits.

![status](https://img.shields.io/badge/status-working-brightgreen) Tested on a BTW 250 B
(2023, R290) with ESPHome 2026.12.

---

## What you get in Home Assistant

| Entity | Source | Availability |
|---|---|---|
| Status (text) + status code | PDO `0x482` (sent by the board every 10 s), fallback SDO `503F` | always |
| Sub status code | PDO `0x482` | always |
| Tank temperature bottom | SDO `503F/00` bytes 18–19 | always |
| Tank fill level (%) | SDO `562A/01` | always |
| Showers available (40 °C) | SDO `5629/01` | always |
| Tank temperature top | SDO `5606/00` | only while a menu that shows it is open |
| Ambient air temperature | SDO `435F/00` | only while a menu that shows it is open |
| DHW setpoint (50 °C comfort, 60 °C with PV input) | SDO `5610/00` | always |
| PV input active | PDO `0x482` sub status 93 | always |
| CAN fault (problem sensor) + blinking blue LED | ESP32 TWAI: no frames for 60 s, bus-off, error counters | always |

"Always" means: polled by the control panel's main screen or broadcast by the board.
Everything else (operating hours, starts, defrost counters …) only appears on the bus while
the corresponding menu is open on the panel – see [Limitations](#limitations).

---

## Hardware

- ESP32 with a classic TWAI controller (e.g. ESP32-WROOM-32 DevKit)
- SN65HVD230 3.3 V CAN transceiver module
- own USB power supply for the ESP32 (no protective earth)

### Wiring

![Wiring: ESP32, SN65HVD230 and X7](docs/wiring.svg)

![Location and pinout of X7 on the CU-HW-01 board](docs/board-x7.svg)

The free L-BUS socket **X7** sits on the low-voltage side of the CU-HW-01 board next to X8
(X8 goes to the control panel). Pins counted left to right:

| X7 pin | Measured (unit on) | Meaning | Connect to |
|---|---|---|---|
| 1 | 2.5 V | CAN-H | module **CANH** |
| 2 | 2.5 V | CAN-L | module **CANL** |
| 3 | 5 V | logic / wake – **do not connect** | – |
| 4 | 0 V | GND | module **GND** + ESP32 GND |
| 5 | 24 V | panel supply – **do not connect** | – |

| SN65HVD230 module | ESP32 |
|---|---|
| 3V3 | 3V3 |
| GND | GND |
| CRX | GPIO21 |
| **CTX** | **3V3** (makes transmitting physically impossible) |

**Remove the 120 Ω termination resistor** (SMD `121`, labelled R2 on common modules). The bus
is already terminated; after removal the resistance CANH–CANL on the module should be several kΩ.
Do **not** bridge the pads.

### Safety

- Work only with the unit **disconnected from mains**. The board's 230 V section is right next to X7.
- The refrigerant is **R290 (propane)** – never work on the refrigerant circuit.
- Keep CANH/CANL short and twisted, add strain relief at the solder joints, mount the ESP32
  outside the electronics compartment.
- Power the ESP32 from its own USB supply. Don't connect it to an earthed PC while it is wired
  to the bus (flash at the desk, then use OTA).

---

## Firmware

The decoder is an ESPHome **external component**, no files to copy:

```yaml
external_components:
  - source: github://BOFH90/esphome-broetje-btw@main
    components: [broetje_btw]

canbus:
  - platform: esp32_can
    id: can_bus
    rx_pin: GPIO21
    tx_pin: GPIO22        # not connected, CTX is tied to 3V3
    mode: LISTENONLY
    can_id: 0
    bit_rate: 1000KBPS

broetje_btw:
  canbus_id: can_bus

sensor:
  - platform: broetje_btw
    tank_temperature_bottom:
      name: "Tank temperature bottom"
    tank_fill_level:
      name: "Tank fill level"
```

For a fixed version use `@v1.0.0` instead of `@main` (releases are tagged).

A complete configuration (WiFi, API, all sensors, fault LED) is in
[`esphome/btw-lbus.yaml`](esphome/btw-lbus.yaml); all options are listed in
[`components/broetje_btw/README.md`](components/broetje_btw/README.md).

The log (tag `broetje_btw`) shows every *change* of raw frames and decoded SDO objects:

```
[I][broetje_btw]: sdo 503F/00 [40] 03 00 10 08 00 00 00 00 01 15 FF FF FF FF 00 00 00 00 CE 10 ...
[I][broetje_btw]: frame 482 [8] 01 01 01 15 FF FF FF 00
```

[`tools/sdo_decode.py`](tools/sdo_decode.py) decodes raw frame logs offline.

---

## Bus findings

- **1000 kbit/s**, 11-bit IDs, CANopen. Pins 1/2 = CAN-H/CAN-L as listed above.
- Roughly 1,600 frames/min with the panel on its main screen.

| CAN ID | Meaning |
|---|---|
| `0x241` / `0x1C1` | SDO **requests from the control panel** / **responses from the board** (non-standard COB-IDs) |
| `0x482` | PDO from the board every 10 s, byte 0 = multiplexer; `01 01 <status> <sub status> …` (`03 …` = second channel, unused) – **the reliable source for the sub status** |
| `0x281` | PDO, `<status> <sub status> FF FF FF <int16>`; all `00`/`FF` in standby, e.g. `04 5D FF FF FF 06 10` (4 / 93 / 41.02 °C?) while the PV input is active |
| `0x100` | CANopen TIME (ms since midnight + days since 1984-01-01; follows the panel clock) |
| `0x080` | SYNC |
| `0x703` | heartbeat node 3 (`05` = operational) |
| `0x076` | 1-byte counter |
| `0x402`, `0x382`, `0x282`, `0x7E5` | constant so far |

The control panel polls about 45 objects cyclically via SDO upload (expedited and segmented),
about half of them answered with abort `0x06020000` (object does not exist). Since the
responses are on the bus, the values can be read **passively**.

When a menu is built, the panel uploads menu descriptors (`502B/xx`) that contain the
**parameter codes from the manual** (AM012, DM001 …). That made the mapping unambiguous.

### Object dictionary (excerpt)

Little endian. Temperatures are int16 in 0.01 °C.

| Object | Code | Meaning | Example | On the bus |
|---|---|---|---|---|
| PDO `0x482` byte 2 / 3 | AM012 / AM014 | status / sub status | 1 / 21 | always |
| `503F/00` byte 8 / 9 | AM012 / (AM014) | status / sub status – byte 9 lagged behind `0x482` (stayed 30 while `0x482` showed 93), use `0x482` | 1 / 21 | always |
| `503F/00` bytes 18–19 | DM001 | tank temperature bottom | 4301 = 43.01 °C | always |
| `562A/01` | DM104 | tank fill level % | 35 | always |
| `5629/01` | DM094 | showers available at 40 °C | 8 | always |
| `5610/00` | – | active DHW setpoint (comfort 50 °C, **60 °C while the PV input is active**) | 5000 / 6000 | always |
| `363E…3644/01` | – | time program 1, Mon–Sun (see below) | | main screen |
| `3645…364B/01`, `364C…3652/01` | – | time programs 2 and 3 (factory: comfort 06:00, eco 22:00) | | menu "DHW" |
| `3654/01` / `3655/01` | – | comfort / reduced DHW setpoint | 5000 / 4500 (= 50 / 45 °C) | menu "DHW" |
| `500F/00` / `5011/00` | AM012 / AM014 | status / sub status | | menu "Setpoints / signal status" |
| `50A9/00` | AM101 | internal setpoint | 5000 | menu |
| `5601/00` / `5606/00` | DM001 / DM006 | tank bottom / top | 4301 / 4109 | menu |
| `433C/00` / `435F/00` | – | evaporation / ambient air temperature | 2381 / 2160 | menu |
| `560C/00` / `560D/00` | – | DHW starts / DHW operating hours | 5395 / 10270 | menu "Counters" |
| `50AF/00` / `50B1/00` | – | backup heater hours / starts | 1854 / 5472 | counters |
| `436B/00` / `436C/00` | – | defrost time / defrost cycles | 0 / 0 | counters |
| `5040/00` / `5041/00` | – | operating hours / hours since service, **unit 2 h** | 5275 (= 10550 h) | counters |
| `5042/00` | – | starts since service | 5651 | counters |
| `1003/xx`, `2002/xx`, `2004/xx` | – | error history (`2002` = CANopen time stamp) | | menu "Error history" |
| `5044…5089` | – | energy counters → **not supported** by the unit (display shows `--kWh`) | abort / `FFFFFFFF` | |

**Status codes** (AM012), observed on a BTW 250 B: 0 = standby, 1 = heat demand, 4 = generator active (DHW), 8 = briefly at the end of a run.
The texts for all other codes in `components/broetje_btw/broetje_btw.cpp` follow the usual BDR Thermea list and are **not verified**
(the text for 4 is also only inferred – the code itself was seen while the compressor ran).

**Sub status codes** (AM014, from PDO `0x482` byte 3) – meaning inferred from timing, display texts not yet confirmed:

| Sub status | Observed when |
|---|---|
| 0 | standby |
| 21 | heat demand, waiting for compressor start (≈ 5.5 min; display: "Erzeuger startet" / generator starting) |
| 107 | compressor starting |
| 30 | compressor heating normally |
| 93 | PV input (X18) active – 5 s after the signal |
| 44 | with status 8 for a few seconds when the compressor stops (end of a run) |

**PV input (X18):** switching the PV / SG signal on (here via a Shelly controlled by evcc) changed, within 5 s:
the active setpoint `5610` from 50 °C to **60 °C**, sub status 30 → **93**, `5628/01` 1 → 4, `560E/01` 0 → 3,
`503F` byte 1 → `06`, PDO `0x281` became active – and the unit switched on the **electric backup heater in addition to the
compressor** (≈ 2.3 kW instead of ≈ 0.45 kW). Only feed the PV input when there really is surplus.

**Time program** (`363E…3644/01`, one object per weekday, 19 bytes):
`02 E6 10 1E E6 00 78 …` = 2 switch points of `<flag> <activity> <time in 10 min>` →
`10 1E` = comfort from 05:00, `00 78` = eco from 20:00 (programs 2/3 use flag `00` instead of `E6`: `02 00 10 24 00 00 84` = comfort 06:00, eco 22:00).

With the display dark, the panel polls only `503F`; other objects come back once someone uses the panel.

**Main object `503F/00`** (40 bytes, polled every ~2 s on the main screen), observed states:

| State | Bytes 0–3 | Byte 8 / 9 | Bytes 15–16 | Bytes 18–19 |
|---|---|---|---|---|
| standby | `03 00 00 08` | `00 00` | `00 00` | tank bottom |
| heat demand, waiting | `03 00 10 08` | `01 15` | `00 00` | tank bottom |
| compressor running | `03 02 10 08` | `04 1E` | `10 27` (10000) | tank bottom |
| compressor + PV input | `03 06 10 08` | `04 5D` | `10 27` | tank bottom |

So byte 1 looks like a bit field (bit 1 = compressor, bit 2 = PV input) and byte 2 = `10` while there is a heat demand.
Bytes 15–16 = 10000 only while the compressor runs (100.00 %?). Byte 9 can lag behind PDO `0x482`.

Full captures: [`docs/captures/`](docs/captures/).

### Operating observations (BTW 250 B, December, unit in a cellar at ~21 °C)

- Compressor run: 0.3–0.5 kW electrical; with the PV input active the backup heater adds ~1.8 kW (≈ 2.3 kW total).
- After a heat demand the compressor starts after ≈ 5.5 min (sub status 21 → 107 → 30).
- Reheating the tank from 36 °C to 50 °C (bottom sensor) took about 4 h.
- With the time program in eco (reduced setpoint 30 °C) the unit stays in standby even with the tank at 36 °C.
- Daily consumption in winter ≈ 4–6 kWh, in spring/summer with PV-triggered heater use ≈ 7–9 kWh.
- Datasheet standby power (Pes, EN 16147) of the BTW 250 B: 0.025–0.029 kW.

---

## Limitations

- Values the control panel doesn't display are never requested, so they never appear on the bus.
  Counters and the top/air temperatures could only be read continuously by **sending SDO
  requests** – deliberately not done here. If you want to try: use a transceiver with
  **dominant time-out** (e.g. TCAN1042, MCP2562) so a crashed ESP32 cannot block the bus,
  and only ever send upload (read) requests.
- No energy counter in the appliance; use an external power meter.
- Not affiliated with Brötje or BDR Thermea. Use at your own risk; tampering with the appliance
  may void the warranty.

## Related projects

- RemehaCAN ESPHome component (CANopen on Remeha boilers):
  <https://community.home-assistant.io/t/remehacan-component-reading-remeha-can-bus-from-esphome/881870>
- BDR Thermea object dictionary via BLE: <https://github.com/d-lebed/esphome-bdr-ble>
- ESP32RET, generic CAN sniffer: <https://github.com/collin80/ESP32RET>

## License

[MIT](LICENSE)
