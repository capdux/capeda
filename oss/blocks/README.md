# CapEDA Open-Source Standard Hardware Blocks (`@eda/*`)

> **License**: `CERN-OHL-W-2.0` (Weakly Reciprocal Open Hardware License)  
> **Registry**: `capdux.org` (`type: "eda-module"`, `visibility: "public"`)  
> **Anti-Hallucination Guarantee**: Every block references verified KiCad symbols/footprints and real JLCPCB/LCSC part numbers.

| Package | Category | Key Verified Parts (LCSC) | Built-in Constraints |
| :--- | :--- | :--- | :--- |
| `@eda/esp32-s3-core` | MCU Core | `ESP32-S3-WROOM-1-N16R8` (`C2913202`), EN RC (`C25744`, `C1525`), Decoupling (`C19702`, `C1525`) | `antenna_keepout` (18mm), `decouple_close` (3mm), `diff_pair` (USB 90Ω) |
| `@eda/typec-lipo-charger` | Power & USB-C | `TYPE-C-31-M-12` (`C2765186`), 2× 5.1k CC (`C25905`), `USBLC6-2SC6` (`C7519`), `TP4056` (`C16581`), `ME6211C33M5G` (`C82942`) | `edge_connector` (BOTTOM), `decouple_close` (2.5mm) |
| `@eda/es8311-audio` | Audio Codec | `ES8311` (`C2920990`), 100nF decoupling (`C1525`) | `decouple_close` (2.5mm) |
| `@eda/inmp441-mic` | MEMS Mic | `INMP441ACEZ-R7` (`C2895154`), 100nF decoupling (`C1525`) | `decouple_close` (2.0mm) |
| `@eda/max98357-amp` | Class-D Amp | `MAX98357AETE+T` (`C2682619`), 10uF bulk cap (`C19702`) | `decouple_close` (2.5mm) |
