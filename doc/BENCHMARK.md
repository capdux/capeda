# CapEDA Architecture & Performance Benchmark Report

> **Platform**: `eda.capdux.app` ｜ **Runtime**: CP Language + Capdux Container (`Dux` Orchestration) + Isolated OS Worker Pools + Pure-Rust Sculta 3D  
> **Benchmark Target #1**: `esp32-s3-voice-box` (4-layer PCB, 68×54 mm, 19 verified parts, 21 nets, 10 synchronized GPIOs, watertight 3D enclosure)

---

## 1. Memory & Startup Footprint: CapEDA vs. Traditional Desktop EDA/CAD

| Metric | Traditional Desktop KiCad + OpenCASCADE 3D | CapEDA Headless Worker Pool + Pure-Rust Sculta | Improvement |
| :--- | :---: | :---: | :---: |
| **3D Engine Binary Size** | ~250–600 MB (OpenCASCADE + Qt/wxWidgets) | **5.5 MB** (`bin/sculta` release, zero GPU) | **~50–100× smaller** |
| **Idle Tenant Memory** | 400–900 MB RSS per kept-alive instance | **0 MB** (idle workers auto-reclaimed) | **100% idle savings** |
| **Active Worker Private Memory** | 450–1,200 MB per GUI/3D session | **~38 MB USS** per worker (+ shared `.text`) | **>10× lower RAM** |
| **3D Enclosure Eval + 4-Format Export** (`.glb`, `.step`, `.3mf`, 4-view `.png`) | 8–25 s (OCCT cold init + headless Xvfb) | **0.86 s** (measured in `testStage4Sculta.cp`) | **10–25× faster** |
| **Full E2E Pipeline** (`.ceda` → ERC/DRC=0 → Routed PCB → Gerbers → BOM/CPL → `board_pins.h` → 3D Enclosure) | Manual / multi-hour scripted toolchain | **1.12 s** (measured in `testStage5VoiceBoxE2e.cp`) | **Real-time AI loop** |

---

## 2. Measured End-to-End Verification Metrics (Stage 0 – Stage 7)

All measurements recorded on Linux x86_64 using `cap test -m --jobs 4` with Zig `DebugAllocator` leak detection enabled (**0 bytes leaked across all suites**):

| Stage | Module / Capability | Measured Test Time | Memory Leaks | Strict-RAII Gate |
| :--- | :--- | :---: | :---: | :---: |
| Stage 0 | Core Metadata, OSHWA Licenses, Review Tiers & Group Buy Estimator | 0.65 s | **0 bytes** | `PASS` (0 violations) |
| Stage 1 | KiCad S-Expr (58,178-line real `Espressif.kicad_sym` + `.kicad_mod`) & SQLite `PartStore` + CAS Cache | 0.87 s | **0 bytes** | `PASS` (0 violations) |
| Stage 2 | Code-as-Circuit `.ceda` DSL, 5 `@eda/*` Blocks & 6-Artifact Compiler | 0.81 s | **0 bytes** | `PASS` (0 violations) |
| Stage 3 | Isolated OS Worker Pool IPC (CRC32), ERC/DRC Self-Healing Loop, Autorouter & RS-274X Gerbers | 0.82 s | **0 bytes** | `PASS` (0 violations) |
| Stage 4 | Real Pure-Rust `bin/sculta` 3D Enclosure (59 KB `.step`, 57 KB `.3mf`, 38 KB `.glb`, 24 KB `.png`) | 0.86 s | **0 bytes** | `PASS` (0 violations) |
| Stage 5 | Benchmark #1 `esp32-s3-voice-box` Full 18-File E2E Engineering Package | 1.12 s | **0 bytes** | `PASS` (0 violations) |
| Stage 6 | Paid Expert Review PR Workflow, RLHF Rules, 3-Track Visibility & Zero-Node `CapPage` Web API | 0.88 s | **0 bytes** | `PASS` (0 violations) |
| Stage 7 | Verified Group Buy 3-Step Gate, Tiered Pricing & Zero-Fund-Pool Escrow Split | < 0.90 s | **0 bytes** | `PASS` (0 violations) |

---

## 3. Distribution & Storage Footprint Efficiency

| Asset Category | Size | Distribution Strategy |
| :--- | :---: | :--- |
| Curated JLCPCB Top-5,000 SQLite index + `@eda/*` blocks | ~10–25 MB | Hosted on `capdux.org` (`public`/`private`/`paid`) |
| Pure-Rust Sculta binary (`@cap/sculta`) | ~1.7–5.5 MB (< 2 MB zstd) | GitHub Releases / R2 mirror with SHA-256 verification |
| Full `kicad-packages3D` & rare LCSC parts (5–7 GB) | **0 MB bundled** | Lazy single-file fetch on demand into `~/.cap/eda-cache` |
