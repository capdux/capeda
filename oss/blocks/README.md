# CapEDA Open-Source Standard Hardware Blocks (`@eda/*`)

> **License**: `CERN-OHL-W-2.0` (Weakly Reciprocal Open Hardware License)  
> **Registry**: `capdux.org` (`type: "eda-module"`, `visibility: "public"`)  
> **Anti-Hallucination Guarantee**: All 15 blocks reference verified KiCad symbols/footprints and real JLCPCB/LCSC part numbers, validated by `capeda check-blocks` & `capeda certify`.

| Package | Family | Min Layers | Key Verified Parts (LCSC) | Built-in Constraints & Power Contract |
| :--- | :--- | :---: | :--- | :--- |
| `@eda/esp32-s3-core` | `esp32-s3` | 2 | `ESP32-S3-WROOM-1-N16R8` (`C2913202`), EN RC (`C25744`, `C1525`) | Requires `3V3`; `antenna_keepout` (18mm), USB 90Ω |
| `@eda/typec-lipo-charger` | `shared` | 2 | `TYPE-C-31-M-12` (`C2765186`), 2× 5.1k CC (`C25905`), `TP4056` (`C16581`), `ME6211` (`C82942`) | Provides `VBUS_5V`, `3V3`; `edge_connector` |
| `@eda/es8311-audio` | `esp32-s3` | 2 | `ES8311` (`C2920990`), 100nF (`C1525`) | Requires `3V3` + MCU host; `decouple_close` |
| `@eda/inmp441-mic` | `esp32-s3` | 2 | `INMP441ACEZ-R7` (`C2895154`), 100nF (`C1525`) | Requires `3V3` + MCU host; `decouple_close` |
| `@eda/max98357-amp` | `esp32-s3` | 2 | `MAX98357AETE+T` (`C2682619`), 10uF (`C19702`) | Requires `VBUS_5V`/`3V3` + MCU host |
| `@eda/esp32-s31-core` | `esp32-s31` | **4** | `ESP32-S31-WROOM-3U` (`C2913202`), Dual `ME6211` (`C82942`), `USB-C 16P` (`C2765186`), `USBLC6` (`C7519`) | Provides `VDD_DIG_3V3`, `VDD_ANA_3V3`, `VBUS_5V`; Wi-Fi 6 RF keepout |
| `@eda/s31-audio-aec` | `esp32-s31` | **4** | `ES7210` (`C2920991`), `ES8311` (`C2920990`), `NS4150` (`C84965`) | Requires `@eda/esp32-s31-core`, `VDD_ANA_3V3`, `VBUS_5V`; HW AEC ref |
| `@eda/s31-power-mute` | `esp32-s31` | **4** | `DPDT Mute` (`C128955`), `FPC-12P` (`C2856800`), `2.2k` bleed (`C25879`) | Hardware physical mic mute + 12P FPC link to 3-Mic Ring |
| `@eda/s31-mic-ring-3ch` | `esp32-s31-daughter` | **4** | 3× `MEMS Mic` (`C2895154`), 6× `WS2812B` (`C2976072`), `AO3401A` (`C15127`) | 120° 3-Mic array + DOA ring + capacitive `VOL+/-` touch springs |
| `@eda/rk3576-som-core` | `rk3576` | **4** | `RK3576 SOM Mezz`, `HYM8563` (`C14331`), `32.768kHz` (`C32346`), `BAT54C` (`C37704`) | Requires `VSYS_5V`, `VDD_3V3` (`@eda/caphost-pd-power`) |
| `@eda/caphost-pd-power` | `rk3576` | **4** | `CH224K` (`C970725`), **`TPS565201` 5V/5A** (`C160000`), `TLV62569` (`C2990944`) | Provides `VBUS_PD_12V`, `VSYS_5V`, `VDD_3V3`; 59% peak margin PASS |
| `@eda/caphost-io-ports` | `rk3576` | **4** | 2× `24P USB3 Type-C` (`C2927038`), `Mini-HDMI 2.1` (`C2895432`), `TPS2553` (`C132291`), `1N5819W` (`C8598`) | Requires `@eda/rk3576-som-core`, `VSYS_5V`, `VDD_3V3` |
| `@eda/caphost-wireless-nvme` | `rk3576` | **4** | `M.2 2242` (`C2895410`), `RTL8852BS` (`C5122556`), 2× `IPEX4` (`C88373`), 3× `WS2812B` (`C2976072`) | Requires `@eda/rk3576-som-core`, `VSYS_5V`, `VDD_3V3`; 100nF PCIe TX AC |
| `@eda/capsense-env-radar` | `esp32-s3` | 2 | `BME688` (`C2918231`), 2× 4.7k (`C25900`), `24GHz mmWave Header` (`C295747`), `10uF VBAT` (`C19702`) | Requires `3V3` + `@eda/esp32-s3-core`; I2C 0x76 + radar presence |
| `@eda/capsense-rs485-oled` | `esp32-s3` | 2 | `SP3485EN` (`C8963`), `SM712 ESD` (`C135714`), `120Ω Term` (`C25079`), `RS485-AB` (`C295747`) | Requires `3V3` + `@eda/esp32-s3-core`; industrial half-duplex RS-485 |
