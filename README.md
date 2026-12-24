# CapEDA (`eda.capdux.app`)

[中文文档](README_zh.md) | [Architecture Design](DESIGN.md) | [Roadmap & Rules](GEMINI.md)

**AI-Native Headless Electronic Design Automation (EDA) + 3D Enclosure + Paid Expert Review + Verified Group Buy Platform**, built in pure **CP** on **Capdux Container** (`Dux` runtime), powered by headless **KiCad C++** (`.so` isolated OS worker pool) and ultra-lightweight pure-Rust **Sculta** 3D/STEP engine.

## Why CapEDA?

- **Headless & Ultra-Light**: Strips wxWidgets GUI and heavy OpenCASCADE 3D from KiCad into an isolated OS Worker Pool (~30–100 MB USS/worker, 0 MB idle, crash-proof under Capdux Container supervision).
- **10 MB 3D & Enclosure Engine**: Uses pure-Rust **Sculta** (~1.7 MB binary, 6–14 MB RAM, 15 ms cold start) to generate PCB 3D assemblies, matching enclosures (`.step`/`.3mf`/`.stl`/`.glb`), and headless multi-angle `.png` renders for multimodal AI self-inspection.
- **Anti-Hallucination Code-as-Circuit**: AI never invents chip pinouts—it composes verified `@eda/*` hardware blocks backed by curated SQLite registries (KiCad + Espressif + JLCPCB/LCSC) and runs automated ERC/DRC self-healing loops.
- **Software-Hardware Sync**: Outputs manufacturing-ready **Gerber + BOM + CPL** (JLCPCB-ready), matching **3D enclosure**, and synchronized firmware **`board_pins.h`**.
- **Human-in-the-Loop Expert Review & Group Buy**: Integrates with **CapGit** (default private / one-click open-source with `CERN-OHL v2` / `CC-BY-NC-SA`) and **`capdux.org`** (`public` / `private` / `paid` hardware blocks), offering affordable senior engineer design reviews and verified DIY kit Group Buys.

## Quick Start

```bash
# Static Strict-RAII gate check
/root/.cap/bin/cpc brief --strict-raii src/main.cp

# Run parallel CP tests
/root/.cap/bin/cap test -m --jobs 4

# Run CLI
/root/.cap/bin/cap src/main.cp
```

## License (Open-Core)

- Open-Source Core (`oss/`): Pure-CP DSL/CLI under `MIT`; isolated KiCad/Sculta/FreeRouting worker bridges under `GPL-3.0`; official `@eda/*` hardware blocks under `CERN-OHL-W-2.0`.
- Cloud Commercial Platform (`cloud/`): Proprietary (`eda.capdux.app` multi-tenant SaaS, AI pitfall rulebase, paid expert review dispatch, Group Buy & private registry billing).
- User hardware projects created on CapEDA support `CERN-OHL-P/W/S-2.0`, `CC-BY-NC-SA-4.0`, and Private Commercial licenses.
