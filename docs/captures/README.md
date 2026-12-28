# Captures (BTW 250 B, 28 Dec 2026, 1000 kbit/s)

- `2026-12-28-main-screen-raw.txt` – ESPHome log, raw frames (each line logged only when the payload
  of that CAN ID changed, so identical consecutive frames are missing). Panel on its main screen.
- `2026-12-28-menus-decoded.txt` – ESPHome log with the on-device SDO decoder (`[sdo]` lines) while
  walking through the menus "Energy", "Setpoints / signal status", "Counters" and "Error history".
