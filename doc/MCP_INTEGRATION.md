# CapEDA Native MCP Integration Guide (CapClaw / Claude Code / AI Agents)

CapEDA ships a zero-dependency, native compiled stdio **Model Context Protocol (MCP / JSON-RPC 2.0, `2024-11-05`)** server inside `./bin/capeda mcp`. It exposes **60 real, deterministic hardware engineering tools**—including a **36-Rule Codified Industrial PCB Engine**, **Human-Fix Diff Learner**, **1ms Deterministic Auto-Healer**, **Dynamic AI Pitfall Prompt Compiler**, **Multi-Board System BOM Roll-Up**, and **JLCPCB 6-Gate Factory EQ Pre-Flight Validator**—allowing any AI coding agent to go from a natural-language idea to first-pass manufacturable KiCad 11 Gerbers, BOM/CPL, Linux/ESP-IDF firmware & Sculta 3D enclosures without hallucinating pinouts or repeating historical mistakes.

---

## 1. Quick Configuration (`mcpServers`)

Add CapEDA to **CapClaw**, **Claude Code**, **Cursor**, or **Antigravity**:

```json
{
  "mcpServers": {
    "capeda": {
      "command": "/data/dev/capeda/bin/capeda",
      "args": ["mcp"]
    }
  }
}
```

Verify all 60 tools live over stdio:

```bash
python3 scripts/mcp_e2e_smoke.py
```

---

## 2. Complete 60-Tool Production Hardware Catalog

| # | Tool Name | Purpose | Typical Latency |
|---:|---|---|---:|
| 1 | `eda_list_blocks` | List verified `@eda/*` hardware blocks (17 official CERN-OHL-W-2.0 blocks) & 4 flagship specs | `< 1 ms` |
| 2 | `eda_synthesize_ceda` | Convert natural-language CN/EN prompt into verified zero-hallucination `.ceda` Code-as-Circuit | `< 2 ms` |
| 3 | `eda_check_block_deps` | Pre-flight validate `@eda/*` composition (power rails, 4L stackup, MCU host conflicts) | `< 1 ms` |
| 4 | `eda_validate_dsl` | Parse `.ceda`, run ERC/DRC & 45-degree multilayer wavefront routing + meander tuning | `~10–40 ms` |
| 5 | `eda_build_turnkey` | Compile full 20-file JLCPCB turnkey package + real KiCad 11 ERC/DRC + Gerbers + SHA-256 manifest | `~2–6 s` |
| 6 | `eda_audit_si` | Audit FR-4 high-speed differential pair skew (mm/ps) & IPC-2152 power-rail width | `< 5 ms` |
| 7 | `eda_review_dfm` | Compute 0–100 DFM Readiness Score & self-healing fix plan from KiCad 11 PCB + ERC/DRC JSON | `< 5 ms` |
| 8 | `eda_diff_eco` | Compute semantic Hardware ECO Diff (BOM/LCSC/cost, netlist, GPIO pinout & outline changes) | `< 2 ms` |
| 9 | `eda_thermal_budget` | Analyze regulator load margins, IEC 62368-1 passive aluminum case temp & SoC Tj | `< 2 ms` |
| 10 | `eda_impedance_stackup` | Solve exact JLCPCB 4-layer microstrip/diff widths (50Ω RF, 85Ω PCIe, 90Ω USB, 100Ω HDMI) | `< 1 ms` |
| 11 | `eda_bom_audit` | Validate real LCSC SKUs, Basic vs Extended SMT feeder fees & Qty 5/20/100 landed PCBA costs | `< 2 ms` |
| 12 | `eda_enclosure_fit` | Audit PCB-to-CNC-aluminum corner fillet clearance, port Z-alignment & PA12 RF window | `< 2 ms` |
| 13 | `eda_certify_production` | Run unified 7-dimension production certification & emit SHA-256 production certificate | `~2–6 s` |
| 14 | `eda_bringup_plan` | Generate zero-smoke lab bring-up checklist (R-to-GND, ILIM, ±3% rails, 5-unit QA gate) | `< 2 ms` |
| 15 | `eda_export_firmware` | Generate synchronized Linux ARM64/RK3576 `.dtsi` & Native CP `boardPins.cp` firmware modules | `< 2 ms` |
| 16 | `eda_emc_precheck` | Run 7-point FCC Part 15 / CE RED / SRRC EMC & ESD pre-compliance audit | `< 3 ms` |
| 17 | `eda_bom_alternates` | Resolve verified Pin-to-Pin JLCPCB/LCSC secondary AVL alternates for supply-chain resilience | `< 2 ms` |
| 18 | `eda_panelize_smt` | Compute optimal `<=250×250mm` JLCPCB SMT array (Tab-Route Mouse-Bites vs V-Score, fiducials) | `< 2 ms` |
| 19 | `eda_export_svg` | Render zero-dependency pure-CP vector SVG PCB blueprint directly from `.kicad_pcb` | `< 15 ms` |
| 20 | `eda_verify_bundle` | Independently re-hash all 20 turnkey artifacts via SHA-256 + verify 4L Gerbers & ERC=0/DRC=0 | `< 10 ms` |
| 21 | `eda_generate_rfq` | Generate bilingual CN+EN JLCPCB PCB/SMT + Shenzhen CNC aluminum & PA12 factory RFQ sheet | `< 4 ms` |
| 22 | `eda_test_fixture` | Generate ICT Bed-of-Nails pogo-pin test points, coverage %, FCT cycle time & CNC jig NRE | `< 4 ms` |
| 23 | `eda_audit_harness` | Audit multi-board FPC/B2B pin-to-pin continuity, XY concentricity & GND shield ratio | `< 5 ms` |
| 24 | `eda_reliability_mtbf` | Predict Telcordia SR-332 FIT, Arrhenius 25°C/40°C MTBF & 3-year warranty spare reserve | `< 6 ms` |
| 25 | `eda_compliance_pack` | Generate OSHWA hybrid license, RoHS/REACH, UN38.3 battery & modular RF compliance pack | `< 4 ms` |
| 26 | `eda_audit_pdn` | Audit PDN 1oz copper DC IR-drop (<=3%), IPC-2152 copper ΔT (<=10°C) & power sequencing | `< 5 ms` |
| 27 | `eda_reflow_profile` | Generate SMT stencil thickness, 60% EPAD aperture, SAC305 reflow curve & MEMS no-wash card | `< 3 ms` |
| 28 | `eda_weight_logistics` | Compute FR-4 + CNC aluminum mass, ESD box gross weight, 20-pc carton & global freight | `< 4 ms` |
| 29 | `eda_battery_life` | Estimate active/mixed battery runtime, sleep days, fast charge & 24/7 annual power cost | `< 5 ms` |
| 30 | `eda_executive_dossier` | Orchestrate 8 engines in ~10ms into a 1-page GO/HOLD Executive Hardware Dossier brief | `~10 ms` |
| 31 | `eda_diag_script` | Generate runnable RK3576 Linux Bash or ESP-IDF C99 I2C on-device bring-up self-test scripts | `< 3 ms` |
| 32 | `eda_export_ibom` | Export zero-dependency single-file Interactive HTML BOM (`ibom.html`) with live SVG highlight | `~12 ms` |
| 33 | `eda_spice_check` | Audit Reset RC, I2C 400kHz tr, Buck LC cutoff & RS-485 120R and emit SPICE 3f5 `.cir` deck | `~6 ms` |
| 34 | `eda_silk_audit` | Audit PCB silkscreen RefDes collision (<1.5mm), Pin-1 polarity marks & 3-corner SMT fiducials | `~4 ms` |
| 35 | `eda_gerber_audit` | Independently validate RS-274X 4L Gerbers, Edge.Cuts, gbrjob & Excellon drill CAM integrity | `~47 ms` |
| 36 | `eda_datasheet_md` | Generate publication-grade Hardware Product Datasheet (physics, GPIO pinout, BOM & compliance) | `~11 ms` |
| 37 | `eda_thermal_map` | Solve 2D finite-difference PCB copper-spreading thermal heatmap & emit vector SVG + via count | `~7 ms` |
| 38 | `eda_cable_bom` | Generate mating wire-harness, connector housing, AWG gauge & Shenzhen Qty100 cable BOM | `~3 ms` |
| 39 | `eda_init_ci` | Emit ready-to-commit 7-gate GitHub Actions & CapGit Hardware CI/CD YAML workflows | `~3 ms` |
| 40 | `eda_cost_optimizer` | Analyze JLCPCB Basic/Extended SMT feeder fees & Qty 5->500 curves into a Cost-Down Playbook | `~4 ms` |
| 41 | `eda_rf_link` | Compute Friis + indoor multi-wall Wi-Fi 6 / BLE 5.4 RF link budget & PA12 window loss | `~3 ms` |
| 42 | `eda_factory_labels` | Generate CNC housing laser-engraving regulatory SVG & 100-unit serial/QR batch CSV | `~4 ms` |
| 43 | `eda_mech_bom` | Generate CNC aluminum, PA12 MJF, SLA light-pipe & fastener mechanical BOM (Qty 5->500) | `~3 ms` |
| 44 | `eda_esd_clearance` | Audit IPC-2221B voltage creepage/clearance & IEC 61000-4-2 ESD diode port proximity | `~4 ms` |
| 45 | `eda_release_notes` | Generate bilingual GitHub/CapGit hardware Release Notes from BOM, MTBF & OSHWA | `~7 ms` |
| 46 | `eda_power_modes` | Model 4-state firmware power profile (DEEP_SLEEP/IDLE/ACTIVE/PEAK) & 72h LiPo sizing | `~4 ms` |
| 47 | `eda_kit_finance` | Compute 5-layer turnkey COGS, Group-Buy MSRP, 10% creator OSHWA royalty & break-even | `~6 ms` |
| 48 | `eda_firmware_scaffold` | Emit ready-to-compile Linux ARM64 (Makefile+main.c) or ESP-IDF (CMake+app_main.c) scaffold | `~3 ms` |
| 49 | `eda_repair_guide` | Generate Right-to-Repair field-service manual (0-10 score, fault tree & hot-air rework) | `~4 ms` |
| 50 | `eda_full_audit_scorecard` | Orchestrate 12 hardware verification engines into unified 0-1000 HRI (`DIAMOND`) | `~21 ms` |
| 51 | `eda_system_bom` | Merge & deduplicate LCSC SKUs across dual-PCB products & emit consolidated PO CSV | `~4 ms` |
| 52 | `eda_jlc_preflight` | Run 6-gate JLCPCB 1-Click Factory EQ Pre-Flight check on turnkey output folder | `~95 ms` |
| 53 | `eda_stackup_compare` | Compare 4 JLCPCB PCB stackups (2L/4L 7628/3313/2oz) for SI, PDN, thermal & cost | `~4 ms` |
| 54 | `eda_smt_coverage` | Audit JLCPCB footprint, 3D STEP model mapping & single-side F.Cu SMT readiness | `~4 ms` |
| 55 | `eda_rule_check` | Evaluate 36 codified golden industrial PCB rules + learned human-review rules | `~4 ms` |
| 56 | `eda_learn_human_fix` | Distill reusable pitfall rules from a human expert's `.ceda` fix & promote maturity | `~1 ms` |
| 57 | `eda_auto_fix_ceda` | Deterministically heal flawed `.ceda` code to 100/100 (0 pinout hallucination) | `~2 ms` |
| 58 | `eda_pitfall_guide` | Compile Golden-36 + top Human-Learned rules into an AI System Prompt Pitfall Guide | `~1 ms` |
| 59 | `eda_pcb_rule_audit` | Audit real KiCad `.kicad_pcb` physical copper (IPC-2152, diff skew, GND zone, vias) | `~94 ms` |
| 60 | `eda_geom_audit` | Deep KiCad `.kicad_pcb` copper geometry (exact 90° corners, acid traps, 5mil, annular ring) | `~25 ms` |

---

## 3. Recommended Zero-Hallucination AI Hardware Workflow

1. **Synthesize & Pre-Flight**: Call `eda_synthesize_ceda` → `eda_check_block_deps` → `eda_thermal_budget` + `eda_enclosure_fit`.
2. **Compile & Sign-Off**: Call `eda_certify_production` (runs real KiCad 11 headless ERC/DRC, 45° router, SI/DFM/EMC/BOM/Thermal/Fit gates).
3. **Inspect & Verify**: Call `eda_export_svg` for PR/chat preview → `eda_verify_bundle` to confirm 0 tampered bytes across all 20 artifacts.
4. **Procure & Manufacture**: Call `eda_panelize_smt`, `eda_bom_alternates`, and `eda_generate_rfq` to send directly to JLCPCB and Shenzhen CNC factories.
