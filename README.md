# CapEDA (`eda.capdux.app`)

[中文文档](README_zh.md) | [Performance Benchmark](doc/BENCHMARK.md) | [36 PCB Rules & Self-Evolution](doc/PCB_RULES_AND_EVOLUTION.md) | [Voice Puck S31](oss/examples/voice-puck-s31/VOICE_PUCK_SPEC.md) | [CapHost S76](oss/examples/caphost-s76/CAPHOST_S76_SPEC.md) | [CapSense P1](oss/examples/capsense-p1/CAPSENSE_P1_SPEC.md) | [CapDrive M1](oss/examples/capdrive-m1/CAPDRIVE_M1_SPEC.md)

**AI-Native Headless Electronic Design Automation (EDA) + Pure-Rust 3D Enclosure + Paid Expert Review + Verified Group Buy Platform**, built in pure **CP** on **Capdux Container** (`Dux` runtime), powered by headless **KiCad 11** (isolated OS worker pool) and ultra-lightweight pure-Rust **Sculta** 3D/STEP engine.

## Production Flagship Hardware (Live on [`eda.capdux.app`](https://eda.capdux.app))

1. **Flagship #1 — `Voice Puck S31`**: Ø76×39 mm CNC 6063 anodized aluminum tube + PA12 RF dome, dual Ø68 mm 4-layer circular PCBs (`ESP32-S31-WROOM-3U`, `ES7210` + `ES8311` + `NS4150`, 3-mic 120° array, 6× WS2812B DOA ring, screwless capacitive `VOL-`/`VOL+` touch springs). Both boards pass real KiCad 11 **`ERC = 0 (0 func warn) / DRC = 0 / Unconnected = 0 / Free 90° = 0`**.
2. **Flagship #2 — `CapHost S76 Pocket`**: 84×84×28 mm R12 fanless 0 dBA CNC aluminum unibody + PA12 skylight, 76×76 mm 8 mm-chamfered 4-layer `RK3576` SOM carrier (`2×` 24-pin USB 3.2 Gen1 Type-C, `CH224K` 12V PD Sink, `TPS565201` 5V/5A sync buck, 4-lane Mini-HDMI 2.1, `M.2 2242` NVMe, `RTL8852BS` Wi-Fi 6 / BT 5.4, `HYM8563` RTC). Passes real KiCad 11 **`ERC = 0 (0 func warn) / DRC = 0 / Unconnected = 0 / Free 90° = 0`** + **7/7 IPC-2152 power rails PASS** + **IEC 62368-1 passive thermal PASS (41.7 °C case)**.
3. **Flagship #3 — `CapSense P1`**: 68×54 mm 4-layer industrial environmental & human presence node (`ESP32-S3-WROOM-1`, Bosch `BME688` VOC/Temp/Humidity/Pressure, 24 GHz mmWave radar header, `SP3485EN` RS-485/Modbus with `120 Ω` termination & `SM712` ESD). Passes real KiCad 11 **`7/7 CERTIFIED_FOR_PRODUCTION` (`DFM 100/100`, `EMC 100/100`, `ERC = 0`, `DRC = 0`, `Qty100 ¥24.33`)**.
4. **Flagship #4 — `CapDrive M1`**: 68×54 mm 4-layer embodied-AI robotics actuator & CAN-FD controller (`ESP32-S3-WROOM-1`, `DRV8833` dual H-bridge w/ fail-safe PWM pull-downs, `TJA1051T/3` 5 Mbps CAN-FD w/ `120 Ω` & `PESD1CAN` ESD, `AS5600` 12-bit magnetic angle encoder). Passes real KiCad 11 **`7/7 CERTIFIED_FOR_PRODUCTION` (`DFM 100/100`, `EMC 100/100`, `ERC = 0`, `DRC = 0`, `Qty100 ¥26.36`, `MTBF 618.3 yrs`)**.

## Key Capabilities

- **Headless & Ultra-Light**: Strips wxWidgets GUI, OpenCASCADE 3D, and ngspice from KiCad 11 into an isolated OS Worker Pool (~38 MB USS/worker, 0 MB idle, crash-proof under Capdux Container supervision, cleanly isolating GPL-3.0).
- **1.26 MB (`zstd`) Pure-Rust 3D Engine**: Uses pure-Rust **Sculta** (zero GPU) to generate watertight PCB 3D assemblies, split factory CNC/MJF/SLA `.step`/`.3mf`/`.glb` parts, and 4-view `.png` renders for visual inspection.
- **Anti-Hallucination Code-as-Circuit + 45° Multilayer Router**: AI composes verified `@eda/*` hardware blocks backed by real JLCPCB/LCSC & Espressif footprints, routes 100% 45°-chamfered multilayer copper with Clipper2 `In1.Cu` GND fills, and audits High-Speed SI differential-pair skew & IPC-2152 power widths.
- **One-Command Turnkey Manufacturing (`capeda build`)**: Emits JLCPCB **Gerber + Drill + BOM + rotation-calibrated CPL**, synchronized C99/ESP-IDF **`board_pins.h`**, **`SI_AUDIT.md`**, and a cryptographic SHA-256 **`MANUFACTURING_MANIFEST.json`**.

## Quick Start

```bash
# Build native capeda CLI (v1.0.0)
/root/.cap/bin/cap build

# Environment health check
./bin/capeda doctor

# One-command 7-Dimension Production Hardware Certification (KiCad 11 + SI + Thermal + Power + BOM + CNC Fit + EMC + SHA-256)
./bin/capeda certify oss/examples/caphost-s76/caphost_s76_carrier.ceda temp/cert-out

# One-command turnkey JLCPCB build (KiCad 11 ERC/DRC + Gerbers + BOM/CPL + SI Audit + SHA-256)
./bin/capeda build oss/examples/voice-puck-s31/voice_puck_mic.ceda temp/out

# High-Speed SI / Diff-Pair / IPC-2152 Power Width Audit on any KiCad 8/9/11 PCB
./bin/capeda audit temp/caphost-s76/carrier/board.kicad_pcb

# AI Hardware DFM Readiness Sign-Off Score (0-100) & Actionable Fix Plan
./bin/capeda review temp/caphost-s76/carrier/board.kicad_pcb temp/caphost-s76/carrier/real_erc.json temp/caphost-s76/carrier/real_drc.json

# Semantic Hardware ECO Diff (BOM/Cost, Netlist, Firmware GPIO & Outline changes)
./bin/capeda diff base.ceda head.ceda

# Power-Tree Regulator Margin & Passive CNC Aluminum Thermal Audit (IEC 62368-1 <= 48 C)
./bin/capeda thermal oss/examples/caphost-s76/caphost_s76_carrier.ceda

# JLCPCB 4-Layer Controlled-Impedance Stackup Solver (50Ω RF / 85Ω PCIe / 90Ω USB / 100Ω HDMI)
./bin/capeda stackup JLC04161H-7628

# JLCPCB BOM/LCSC Compliance, Basic-vs-Extended SMT Feeder Fee & Tiered Cost Audit (Qty 5/20/100)
./bin/capeda bom-audit oss/examples/caphost-s76/caphost_s76_carrier.ceda

# PCB-to-CNC-Enclosure Mechanical Fit, Corner Fillet Clearance & Port Z-Alignment Audit
./bin/capeda fit-check oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Synthesize a verified .ceda board directly from natural-language Chinese/English prompt (<1 ms)
./bin/capeda synth "Fanless RK3576 Linux AI mini host with Mini-HDMI 2.1, dual USB-C, NVMe SSD and Wi-Fi 6"

# Pre-flight @eda/* block dependency, voltage domain & 4-layer stackup check (<1 ms)
./bin/capeda check-blocks oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Generate zero-smoke lab power-on bring-up & 5-prototype factory QA checklist
./bin/capeda bringup oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Export synchronized Linux ARM64/RK3576 DeviceTree (.dtsi) & Native CP (boardPins.cp) firmware pin maps
./bin/capeda firmware oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Run 7-point FCC Part 15 / CE RED / SRRC EMC & ESD pre-compliance audit
./bin/capeda emc oss/examples/caphost-s76/caphost_s76_carrier.ceda temp/caphost-s76/carrier/board.kicad_pcb

# Generate Supply-Chain AVL & Pin-to-Pin LCSC Alternate Matrix (dual-source resilience)
./bin/capeda alternates oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Compute JLCPCB SMT array panelization (<=250x250mm, Tab-Route Mouse-Bites vs V-Score, fiducials & stencil)
./bin/capeda panelize oss/examples/caphost-s76/caphost_s76_carrier.ceda 100

# Render zero-dependency pure-CP vector SVG PCB blueprint from any KiCad 8/9/11 .kicad_pcb
./bin/capeda svg temp/caphost-s76/carrier/board.kicad_pcb temp/caphost_s76_blueprint.svg

# Cryptographically verify SHA-256 integrity of all 21 turnkey factory files + 4L Gerbers before JLCPCB upload
./bin/capeda verify-bundle temp/verify-bundle-cli

# Generate bilingual CN+EN JLCPCB PCB/SMT + Shenzhen CNC aluminum enclosure factory RFQ quotation sheet
./bin/capeda rfq oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Generate production ICT Bed-of-Nails pogo-pin test point table & automated FCT factory test fixture spec
./bin/capeda test-plan oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Audit multi-board FPC/B2B pin-to-pin continuity, XY concentricity & GND shielding between two .ceda boards
./bin/capeda harness oss/examples/voice-puck-s31/voice_puck_main.ceda oss/examples/voice-puck-s31/voice_puck_mic.ceda

# Predict Telcordia SR-332 FIT & Arrhenius 25C/40C continuous MTBF + 3-year warranty spare reserve
./bin/capeda mtbf oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Generate OSHWA open-hardware, RoHS 2.0/REACH, UN38.3 battery & FCC/CE/SRRC modular RF compliance pack
./bin/capeda compliance oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Audit Power Distribution Network (PDN) 1oz copper DC IR-drop (<=3%), IPC-2152 trace dT & sequencing
./bin/capeda pdn oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Generate SMT stencil aperture, J-STD-020E SAC305 reflow oven curve & MEMS no-wash process card
./bin/capeda reflow oss/examples/voice-puck-s31/voice_puck_mic.ceda

# Estimate physical PCBA + CNC aluminum enclosure mass, ESD box tare & global Group-Buy shipping
./bin/capeda weight-ship oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Estimate battery runtime, 0-80% fast charge & annual 24/7 electricity cost
./bin/capeda battery oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Synthesize 1-page 8-engine Executive Hardware Dossier (<15ms GO/HOLD decision brief)
./bin/capeda dossier oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Generate runnable RK3576 Linux Bash or ESP-IDF C99 I2C on-device factory bring-up self-test scripts
./bin/capeda diag-script oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Export zero-dependency offline Interactive HTML BOM (ibom.html) with live SVG PCB highlight & soldering checklist
./bin/capeda ibom oss/examples/caphost-s76/caphost_s76_carrier.ceda temp/caphost_s76_ibom.html

# Verify analog physics (Reset RC tau, I2C 400kHz rise time, Buck LC cutoff, RS-485 120R) & emit SPICE 3f5 .cir deck
./bin/capeda spice-check oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Audit PCB silkscreen RefDes collisions, Pin-1 polarity marks & 3-corner SMT optical fiducials
./bin/capeda silk-audit oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Independently verify RS-274X 4L copper Gerbers, Edge.Cuts, gbrjob & Excellon drill CAM integrity
./bin/capeda gerber-audit temp/capsense-p1-e2e/gerbers

# Generate a publication-grade Hardware Product Datasheet directly from .ceda
./bin/capeda datasheet oss/examples/capsense-p1/capsense_p1.ceda

# Solve 2D PCB copper-spreading thermal heatmap & export vector SVG + thermal via count
./bin/capeda thermal-map oss/examples/caphost-s76/caphost_s76_carrier.ceda temp/caphost_thermal.svg

# Generate mating wire-harness, connector housing, AWG gauge & Qty100 cable assembly BOM
./bin/capeda cable-bom oss/examples/capdrive-m1/capdrive_m1.ceda

# Generate ready-to-commit 7-gate GitHub Actions & CapGit Hardware CI/CD YAML pipeline
./bin/capeda init-ci oss/examples/capdrive-m1/capdrive_m1.ceda

# Generate ranked JLCPCB Basic/Extended SMT feeder & Qty 5->500 volume Cost-Down Playbook
./bin/capeda cost-opt oss/examples/capdrive-m1/capdrive_m1.ceda

# Compute Friis + indoor multi-wall Wi-Fi 6 / BLE 5.4 RF link budget & PA12 window loss
./bin/capeda rf-link oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Generate CNC housing laser-engraving regulatory SVG & 100-unit serial/QR batch CSV
./bin/capeda labels oss/examples/caphost-s76/caphost_s76_carrier.ceda temp/caphost_label.svg

# Generate CNC aluminum / PA12 MJF / SLA light-pipe & fastener mechanical BOM (Qty 5->500)
./bin/capeda mech-bom oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Audit IPC-2221B voltage creepage/clearance & IEC 61000-4-2 ESD diode proximity
./bin/capeda esd-check oss/examples/capdrive-m1/capdrive_m1.ceda

# Generate publication-ready hardware Release Notes (BOM, MTBF, OSHWA & 12-engine summary)
./bin/capeda release-notes oss/examples/caphost-s76/caphost_s76_carrier.ceda v1.6.0

# Model 4-state firmware power profile (DEEP_SLEEP/IDLE/ACTIVE/PEAK) & 72h LiPo sizing
./bin/capeda power-modes oss/examples/capsense-p1/capsense_p1.ceda

# Compute 5-layer turnkey COGS, Group-Buy MSRP, 10% creator OSHWA royalty & break-even backers
./bin/capeda kit-finance oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Emit ready-to-compile Linux ARM64 (Makefile+main.c) or ESP-IDF (CMake+app_main.c) firmware scaffold
./bin/capeda fw-scaffold oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Generate Right-to-Repair & field-service manual (0-10 score, fault tree & hot-air rework table)
./bin/capeda repair-guide oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Orchestrate all 12 physics/mfg/finance engines into a unified 0-1000 Hardware Readiness Index (HRI)
./bin/capeda scorecard oss/examples/caphost-s76/caphost_s76_carrier.ceda

# Multi-board System BOM Roll-Up & Unified LCSC Purchase Order (deduplicates shared feeder fees)
./bin/capeda system-bom oss/examples/voice-puck-s31/voice_puck_main.ceda oss/examples/voice-puck-s31/voice_puck_mic.ceda

# JLCPCB 1-Click Upload 6-Gate Factory EQ Pre-Flight Validator & Stackup/SMT Coverage Audit
./bin/capeda jlc-preflight temp/test-jlc-preflight-m1
./bin/capeda stackup-compare oss/examples/caphost-s76/caphost_s76_carrier.ceda
./bin/capeda smt-coverage oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 36 Codified Industrial PCB Golden Rules + Human-in-the-Loop Self-Evolution Engine (see doc/PCB_RULES_AND_EVOLUTION.md)
./bin/capeda rules-list
./bin/capeda rule-check oss/examples/caphost-s76/caphost_s76_carrier.ceda
./bin/capeda learn-fix before.ceda fixed_by_expert.ceda
./bin/capeda auto-fix flawed_draft.ceda healed_ready.ceda
./bin/capeda pitfall-guide

# Launch native stdio MCP (JSON-RPC 2.0) server (59 live hardware tools; see doc/MCP_INTEGRATION.md)
./bin/capeda mcp

# Unified 4-gate check (160 .cp files Strict-RAII, <=1500 lines, OSS hygiene, Web JS) & 59-tool MCP E2E
python3 scripts/check_gates.py
python3 scripts/mcp_e2e_smoke.py
```

## License (Open-Core)

- Open-Source Core (`oss/` & core engine): Pure-CP DSL/CLI/SI Auditor under `MIT`; isolated KiCad/Sculta/FreeRouting worker bridges under `GPL-3.0`; official `@eda/*` hardware blocks under `CERN-OHL-W-2.0`.
- Cloud Commercial Platform (`cloud/`): Proprietary (`eda.capdux.app` multi-tenant SaaS, AI pitfall rulebase, paid expert review dispatch, Group Buy & private registry billing).
- User hardware projects created on CapEDA support `CERN-OHL-P/W/S-2.0`, `CC-BY-NC-SA-4.0`, and Private Commercial licenses.
