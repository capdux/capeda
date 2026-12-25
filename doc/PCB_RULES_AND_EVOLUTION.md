# CapEDA Industrial PCB Design Rules & Human-in-the-Loop Self-Evolution Architecture (v1.7.0)

> **Mission**: Codify senior hardware engineering rules into deterministic, executable software gates and auto-healers, while closing the **Human Expert Review → Automatic Diff Distillation → Persistent Rule Promotion → AI Pitfall Feedback** loop so AI can reliably generate first-pass manufacturable PCBs.

---

## 1. What Should a Human Expert Upload After Fixing a CapEDA Board? (`HumanFixPackage`)

Screenshots and free-text review comments cannot teach an EDA engine. CapEDA defines a minimal-friction, machine-learnable **4-part Human Fix Package**:

1. **Corrected Design Source (either format accepted)**:
   - **Path A (DSL level)**: Corrected `.ceda` file (added protection blocks, upgraded 2L→4L, added constraints/GPIOs).
   - **Path B (Desktop KiCad level)**: Engineer opens CapEDA's `board.kicad_pcb` directly in desktop KiCad 8/9/11, fixes traces, widens power rails, adds GND stitching vias / copper zones, and uploads **`fixed.kicad_pcb`**!
2. **Structured Attribution Tags (`review_attribution.json`, ~30s web form)**: Domain (`POWER_TREE` / `USBC_PD` / `RF_ANTENNA` / `HIGH_SPEED_SI` / `EMC_ESD` / etc.), Severity (`CRITICAL_SMOKE` / `HIGH_FUNCTIONAL` / `MEDIUM_DFM`), symptom & fix note.
3. **Auto-Computed Structural & Copper Diff Snapshot (0 effort)**: Automatically computed by `capeda learn-fix` comparing `before` vs `after` (power-rail width fixes, differential skew reductions, added stitching vias, added `In1.Cu` GND pour, dual `5.1k` CC resistors, ESD diodes, 4L upgrade).
4. **Optional Prototype Sign-Off (`hw_verified: true`)**: Verified powered-on prototype / 5-unit pilot evidence immediately promotes the distilled rule to **`MANDATORY_GATE`**.

---

## 2. How CapEDA Absorbs, Accumulates & Self-Evolves

1. **Diff Distillation (`src/rules/pcbDiffLearner.cp` / `capeda learn-fix` / MCP `eda_learn_human_fix`)**: Automatically translates `.ceda` or `.kicad_pcb` human fixes into structured `LearnedRule` records with machine-executable predicates.
2. **4-Stage Rule Maturity Promotion (`oss/rules/learned_rules.jsonl` + SQLite)**:
   - `CANDIDATE` (1st observation) → `VERIFIED` (re-observed `>= 2` times) → `MANDATORY_GATE` (`hw_verified` or `CRITICAL_SMOKE`) → `AUTO_FIXED` (codified into router/auto-healer so the mistake can never recur).
3. **Deterministic Auto-Healer (`src/rules/autoHealer.cp` / `capeda auto-fix` / MCP `eda_auto_fix_ceda`)**: Deterministically repairs flawed AI `.ceda` drafts in `<2 ms` with zero pinout hallucination (upgrades 2L→4L, injects verified `@eda/*` power/USB-C/ESD blocks, RF keepout & GPIO bindings) and re-audits to `100/100`.
4. **Dynamic AI Pitfall Prompt Injection (`capeda pitfall-guide` / MCP `eda_pitfall_guide`)**: Compiles the **36 Codified Golden Rules** + highest-hit **Human-Learned Rules** into a compact System Prompt injected into AI coding agents BEFORE they draw a new board.

---

## 3. The 36 Codified Industrial PCB Golden Rules (9 Domains)

Implemented in [`src/rules/catalog.cp`](../src/rules/catalog.cp) and enforced live by [`src/rules/ruleChecker.cp`](../src/rules/ruleChecker.cp):

- **`PWR-001..004`**: Dedicated 3.3V regulator isolation, `>=10uF` input bulk cap, IPC-2152 power trace widths, `>=22uF` buck LC filtering.
- **`BOOT-001..004`**: Reset/EN RC delay, I2C pull-ups, motor driver fail-safe `10k` pull-downs, factory flashing & GPIO bindings.
- **`USBC-001..004`**: Dual independent `5.1k` CC1/CC2 pull-downs, `USBLC6-2SC6` ESD guard, edge-aligned connector, USB 3.2 90Ω AC coupling.
- **`SI-001..004`**: RS-485/CAN-FD `120Ω` termination, 4-layer stackup for RF/HS, differential pair length skew, controlled-impedance `3313`/`7628` prepreg.
- **`RF-001..004`**: `>=12–15mm` PCB antenna copper keepout, perimeter RF placement, PA12 RF window for aluminum housings, GND stitching vias.
- **`DEC-001..004`**: `>=1` bypass cap per active IC, `<=5mm` decouple proximity, MEMS mic inductor isolation, short oscillator loops.
- **`GEO-001..004`**: Zero free 90° corners (100% 45°), zero unconnected nets, `>=0.5mm` edge clearance, `>=0.20mm` JLCPCB free-tier drill.
- **`EMC-001..004`**: External port TVS/ESD guard, `<=18mm` ESD proximity, IPC-2221B voltage creepage, unbroken `In1.Cu` GND reference plane.
- **`DFM-001..004`**: 100% real LCSC `C*` SKUs, MEMS `NO-WASH` reflow redline, silkscreen anti-collision + 3 optical fiducials, Basic passive library consolidation.
