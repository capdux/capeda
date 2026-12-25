# CapEDA Architecture & Performance Benchmark Report (v1.6.0)

> **Platform**: `eda.capdux.app` ｜ **Runtime**: CP Language + Capdux Container (`Dux` Orchestration) + Isolated OS Worker Pools + Headless KiCad 11 + Pure-Rust Sculta 3D  
> **Flagship #1**: `Voice Puck S31` (Ø76×39 mm CNC 6063 Al tube + PA12 RF dome, dual Ø68 mm 4-layer circular PCBs: ESP32-S31-WROOM-3U + 3-Mic 120° Ring + Capacitive `VOL+/-` touch)  
> **Flagship #2**: `CapHost S76 Pocket` (84×84×28 mm R12 fanless 0 dBA CNC Al unibody + PA12 skylight, 76×76 mm 8 mm-chamfered 4-layer RK3576 SOM carrier: 2× 24P USB 3.2 Type-C, CH224K 12V PD, TPS565201 5V/5A, 4-lane Mini-HDMI 2.1, M.2 2242 NVMe, Wi-Fi 6 / BT 5.4)

---

## 1. Memory & Startup Footprint: CapEDA vs. Traditional Desktop EDA/CAD

| Metric | Traditional Desktop KiCad + OpenCASCADE 3D | CapEDA Headless Worker Pool + Pure-Rust Sculta | Improvement |
| :--- | :---: | :---: | :---: |
| **3D Engine Binary Size** | ~250–600 MB (OpenCASCADE + Qt/wxWidgets) | **3.5 MB** (`bin/sculta` LTO release; **1.26 MB** `zstd -19`, zero GPU) | **~70–170× smaller** |
| **Headless KiCad 11 Core** | ~1.2–2.0 GB full desktop install | **47.6 MB** (`zstd -19`, stripped GUI/OCCT/ngspice) | **~25–40× smaller** |
| **Idle Tenant Memory** | 400–900 MB RSS per kept-alive instance | **0 MB** (idle workers auto-reclaimed) | **100% idle savings** |
| **Active Worker Private Memory** | 450–1,200 MB per GUI/3D session | **~38 MB USS** per worker (+ shared `.text`) | **>10× lower RAM** |
| **3D Enclosure Eval + 4-Format Export** (`.glb`, `.step`, `.3mf`, 4-view `.png`) | 8–25 s (OCCT cold init + headless Xvfb) | **0.86 s** (measured in `testStage4Sculta.cp`) | **10–25× faster** |
| **Turnkey `.ceda` → Factory Bundle** (`capeda build`) | Multi-hour manual EDA workflow | **~4.2 s** (real KiCad 11 ERC+DRC+Zone Fill+Gerber+SI+SHA-256) | **Real-time AI loop** |

---

## 2. Authoritative Real KiCad 11.0.0 & High-Speed SI Audit Results

All three flagship production boards pass **real headless KiCad 11.0.0** (`kicad-cli sch erc`, `kicad-cli pcb drc --refill-zones --save-board`, RS-274X Gerber + Excellon Drill) and **`capeda audit`** High-Speed SI + IPC-2152 power-width verification:

| Flagship Board | Pads | 45° Segs | Vias | KiCad 11 ERC | KiCad 11 DRC | Unconn / HoleWarn / Free90° | In1.Cu Zone | IPC-2152 Power Rails | Diff Pairs |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **Voice Puck S31 — Mainboard** (Ø68 mm 4L) | 272 | 1,100 | 231 | **0 err / 0 func warn** | **0 err** | **0 / 0 / 0** | Filled | **6 / 6 PASS** | **2 / 2 PASS** (`100/100 PRODUCTION_READY`) |
| **Voice Puck S31 — 3-Mic Ring** (Ø68 mm 4L) | 100 | 457 | 147 | **0 err / 0 func warn** | **0 err** | **0 / 0 / 0** | Filled | **4 / 4 PASS** | 0 (`100/100 PRODUCTION_READY`) |
| **CapHost S76 — RK3576 Carrier** (76×76 mm 8 mm-chamfered 4L) | 334 | 2,749 | 408 | **0 err / 0 func warn** | **0 err** | **0 / 0 / 0** | Filled | **7 / 7 PASS** | **10 / 12 PASS** (4/4 HDMI 2.1, PCIe `REFCLK`/`RX`/`TX_SOM`, `USB_CAM_TX`, 2/2 USB2, **`96/100`**) |

---

## 3. Full Verification Suite & Code Quality Gates

All measurements recorded on Linux x86_64 via `cap test -m --jobs 4` with `DebugAllocator` leak detection enabled:

- **Test Suites**: **66 / 66 PASSED** (Stage 0–7, P0–P3, Voice Puck S31, CapHost S76, CapSense P1 Flagship #3 [2D 7/7 Certified + Sculta 3D], CapDrive M1 Flagship #4 [DRV8833 + TJA1051 5Mbps CAN-FD + AS5600, 7/7 Certified 100/100 + Gerber CAM + Sculta 3D], CapChat Bridge v1, High-Speed SI Auditor & 23-File Turnkey Packager, AI DFM Advisor & 45° Meander Tuner, Native MCP JSON-RPC 2.0 Server [50 tools], Semantic Hardware ECO Diff, Power-Tree & Passive Thermal Analyzer, JLCPCB 4L Impedance Stackup Solver, JLCPCB BOM/LCSC & SMT Feeder Auditor, PCB-to-Enclosure Mechanical Fit Checker, Unified 7-Dimension Production Certifier, `@eda/*` Block Dependency Resolver [17 blocks], NL-to-`.ceda` Hardware Synthesizer [6 platforms], Zero-Smoke Lab Bring-Up & Factory QA Planner, Tri-Target Firmware Synchronizer, FCC/CE/SRRC EMC & ESD Pre-Compliance Auditor, Supply-Chain AVL Pin-to-Pin Alternates, JLCPCB SMT Array Panelizer, Zero-Dep Vector SVG Blueprint Renderer, Cryptographic SHA-256 Factory Bundle Tamper Verifier, Bilingual CN+EN PCB/SMT + CNC Factory RFQ Packager, Production ICT Bed-of-Nails & FCT Test Fixture Planner, Multi-Board FPC/B2B System Harness Auditor, Telcordia SR-332 & Arrhenius MTBF Reliability Predictor, OSHWA/RoHS/UN38.3/Modular-RF Global Compliance Packager, PDN DC IR-Drop & Power-Sequencing Auditor, SMT Stencil & SAC305 Reflow Profile Advisor, Physical Mass & Global Group-Buy Logistics Estimator, Battery Runtime & 24/7 Electricity Estimator, 8-Engine Executive Hardware Dossier, Automated On-Device Bring-Up Self-Test Script Generator, Zero-Dep Interactive HTML BOM & Live SVG Placement Assistant, Automated Analog Circuit Physics & SPICE 3f5 Netlist Verifier, PCB Silkscreen / Pin-1 / Fiducial Auditor, Independent RS-274X Gerber & Excellon Drill CAM Auditor, Publication-Grade Hardware Datasheet Generator, 2D Finite-Difference PCB Thermal Heatmap & Via Optimizer, Wire-Harness & Mating Cable BOM Estimator, GitHub Actions & CapGit Hardware CI/CD Generator, BOM & SMT Feeder Cost-Down Optimizer, RF Link Budget & Indoor Wi-Fi 6 / BLE Range Calculator, CNC Laser-Engraving Label & Serial/QR Generator, Mechanical CNC/MJF/SLA Enclosure BOM Estimator, IPC-2221B Creepage/Clearance & ESD Proximity Auditor, Publication-Ready Hardware Release Notes Generator, 4-State Firmware Power Modes & LiPo Sizing Modeler, 5-Layer Turnkey Kit Unit Economics & Group-Buy Break-Even P&L, Ready-to-Compile Linux/ESP-IDF Firmware Scaffold Generator, Right-to-Repair & Field-Service Manual Generator, 12-Engine Unified 0–1000 Hardware Readiness Index [HRI DIAMOND])
- **Memory Safety**: **0 bytes leaked** across all 66 suites (142 / 142 `.cp` modules Strict-RAII 0 violations)
- **Strict-RAII Static Gate**: **100% PASS** (`raw_alloc: 0`, `zig_unmanaged: 0`, `var: 0`, `anyopaque: 0`)
- **Modularity Discipline**: **100% of `.cp` source files ≤ 1,500 lines**
- **Open-Core Hygiene Gate (`scripts/export_oss.py`)**: **0 leaks, 0 forbidden paths, 0 internal runtime terms**

---

## 4. Distribution & Storage Footprint Efficiency

| Asset Category | Size | Distribution Strategy |
| :--- | :---: | :--- |
| Verified JLCPCB SQLite index + `@eda/*` blocks | ~98 KB `zstd` (index) + thin `@eda/*` blocks | Hosted on `capdux.org` (`public`/`private`/`paid`) |
| Pure-Rust Sculta binary (`@cap/sculta`) | **1.26 MB** (`zstd -19`) | GitHub Releases + SHA-256 verification |
| Trimmed Headless KiCad 11 (`@cap/kicad`) | **47.6 MB** (`zstd -19`) | GitHub Releases + SHA-256 manifest on `capdux.org` |
| Full `kicad-packages3D` & rare LCSC parts (5–7 GB) | **0 MB bundled** | Lazy single-file fetch on demand into `~/.cap/eda-cache` |
