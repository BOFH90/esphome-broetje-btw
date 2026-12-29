# `broetje_btw` – ESPHome external component

Passive decoder for the L-BUS of Brötje BTW B heat pump water heaters (BDR Thermea board CU-HW-01).
Needs a `canbus` (e.g. `esp32_can` in `mode: LISTENONLY`, 1000 kbit/s). See the repository README for
hardware, wiring and the decoded objects, and [`esphome/btw-lbus.yaml`](../../esphome/btw-lbus.yaml) for a full example.

| Option | Default | Meaning |
|---|---|---|
| `canbus_id` | required | the CAN bus |
| `language` | `en` | `en` or `de` for the status text |
| `fault_led` | – | binary output that blinks on bus problems |
| `fault_timeout` | `60s` | no frame for this long = fault |
| `log_frames` | `true` | log changes of raw frames and SDO objects (tag `broetje_btw`) |
| `update_interval` | `10s` | how often sensors are published |

Sensors (`platform: broetje_btw`): `tank_temperature_bottom`, `tank_fill_level`, `showers`, `dhw_setpoint`,
`status_code`, `sub_status_code`; menu-only: `tank_temperature_top`, `ambient_temperature`,
`evaporation_temperature`. Text sensor: `status`. Binary sensors: `can_fault`, `pv_active`.
