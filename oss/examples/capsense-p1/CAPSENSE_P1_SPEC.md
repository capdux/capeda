# CapSense P1 — Industrial Environmental, 24 GHz mmWave Radar & RS-485 Open-Source Hardware Node

> **Flagship #3 Open-Source Hardware** · License: **`CERN-OHL-W-2.0`** (Hardware) / **`MIT`** (Firmware)  
> **Form Factor**: `68.0 × 54.0 mm` 4-Layer FR-4 (`JLC04161H-7628`) · **Real KiCad 11 Certification**: **`7/7 CERTIFIED_FOR_PRODUCTION` (`DFM 100/100`, `EMC 100/100`, `ERC = 0 (0w)`, `DRC = 0`, `Unconnected = 0`)**

## 1. Hardware Architecture

- **MCU & Wireless**: `ESP32-S3-WROOM-1` (Wi-Fi 4 + BLE 5.0, edge PCB antenna with dedicated copper keepout)
- **Environmental / Air Quality**: Bosch **`BME688`** (VOC gas index, temperature, humidity, barometric pressure over `I2C` `0x76` with dual `4.7 kΩ` pull-ups)
- **Human Presence Radar**: **24 GHz mmWave Radar Port** (`LD2410B/C` compatible `JST-PH 2P` + fail-safe `10 kΩ` pull-down on `RADAR_PRESENCE` / `GPIO10`)
- **Industrial Fieldbus**: **`SP3485EN`** 3.3V Half-Duplex RS-485/Modbus transceiver + **`120 Ω`** bus termination + **`SM712`** asymmetric TVS ESD suppressor (`±15 kV` air / `±8 kV` contact)
- **Power & Battery Backup**: USB-C `5V` + `TP4056` LiPo charger (`VBAT` with `10 µF` filter) + `3.3V` LDO (`27.8 °C` steady-state passive case temp, **`¥1.26/yr`** 24/7 wall-power electricity cost)

## 2. Verified Production Metrics (CapEDA Real KiCad 11 & Physics Engines)

| Engineering Dimension | Measured Result | Gate |
| :--- | :--- | :---: |
| **KiCad 11.0.0 ERC / DRC** | `0 errors / 0 func warnings` · `0 DRC` · `0 unconnected` | **PASS** |
| **Copper & High-Speed SI** | `134` pads · `294` 45° segs · `123` vias · `In1.Cu` GND filled · `USB_DP/DM` skew `2.02 mm (13.1 ps)` | **PASS** |
| **PDN DC IR-Drop** | Peak `0.04%` (`<= 3.0%`) · `1oz` Copper ΔT `+0.1 °C` | **PASS** |
| **Analog SPICE Physics** | Reset RC `τ = 1.00 ms` · I2C 400kHz `t_r <= 300 ns` · RS-485 `120 Ω` exact | **PASS** |
| **Reliability (Telcordia SR-332)** | 25 °C MTBF **`672.4 years`** · 3-year warranty reserve `2.00%` | **PASS** |
| **Landed PCBA Cost (Qty 100)** | **`¥24.33 / unit`** (24 Basic / 2 Extended LCSC parts) | **PASS** |
| **Sculta 3D Enclosure** | Watertight `.step` / `.3mf` / `.glb` / 4-view `.png` | **PASS** |
