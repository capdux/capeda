// src/mcp/toolsExt.cp
// Extended MCP Tool Schemas & Dispatch Handlers (Tools #26 - #50+).
// Split out of src/mcp/server.cp to keep every CapEDA module cleanly modular & well below 1,500 lines.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { McpError, extractJsonString, wrapToolTextResult } from "./jsonUtil.cp";
import { generateCedaDiagScript } from "../dsl/bringupScript.cp";
import { generateCedaFwScaffold } from "../dsl/fwScaffold.cp";
import { auditCedaPdn } from "../kicad/pdnAudit.cp";
import { analyzeCedaBatteryLife } from "../kicad/batteryLife.cp";
import { auditCedaSpice } from "../kicad/spiceAudit.cp";
import { auditCedaSilkscreen } from "../kicad/silkAudit.cp";
import { auditGerberDirectory } from "../kicad/gerberAudit.cp";
import { computeCedaThermalMap } from "../kicad/thermalMap.cp";
import { analyzeCedaRfLink } from "../kicad/rfLink.cp";
import { auditCedaEsdCreepage } from "../kicad/esdCreepage.cp";
import { analyzeCedaPowerModes } from "../kicad/powerModes.cp";
import { compareCedaStackups } from "../kicad/stackupCompare.cp";
import { analyzeCedaReflow } from "../mfg/reflowProfile.cp";
import { computeCedaLogistics } from "../mfg/logistics.cp";
import { generateCedaExecutiveDossier } from "../mfg/dossier.cp";
import { generateCedaIbom } from "../mfg/ibomExport.cp";
import { generateCedaDatasheet } from "../mfg/datasheetGen.cp";
import { generateCedaCableBom } from "../mfg/cableBom.cp";
import { generateCedaCi } from "../mfg/ciGen.cp";
import { analyzeCedaCostOpt } from "../mfg/costOptimize.cp";
import { generateCedaLabels } from "../mfg/labelGen.cp";
import { generateCedaReleaseNotes } from "../mfg/releaseNotes.cp";
import { computeCedaKitFinance } from "../mfg/kitFinance.cp";
import { generateCedaRepairGuide } from "../mfg/repairGuide.cp";
import { computeCedaScorecard } from "../mfg/scorecard.cp";
import { rollupMultiBoardBom } from "../mfg/systemBom.cp";
import { preflightJlcpcbBundle } from "../mfg/jlcPreflight.cp";
import { auditCedaSmtCoverage } from "../mfg/bomCoverage.cp";
import { generateCedaMechBom } from "../cad3d/mechBom.cp";
import { readFileOwned } from "../kicad/partStore.cp";
import { checkCedaRules, auditPcbPhysicalRules } from "../rules/ruleChecker.cp";
import { learnFromCedaFix } from "../rules/pcbDiffLearner.cp";
import { autoHealCeda, generateAiPitfallGuide } from "../rules/autoHealer.cp";
import { auditKicadPcbGeometry } from "../rules/pcbGeometryAudit.cp";

pub fn appendExtMcpSchemas(out: *OwnedBytes): void!McpError {
    out.appendSlice(
        ",{\"name\":\"eda_audit_pdn\",\"description\":\"Audit Power Distribution Network (PDN) 1oz copper DC IR-drop (<=3%), IPC-2152 trace temperature rise (<=10C), bulk/HF decoupling & cascaded power sequencing from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_reflow_profile\",\"description\":\"Generate SMT stencil thickness, 60% EPAD aperture, J-STD-020E SAC305 lead-free reflow oven curve, MEMS no-wash redline & FPY yield card from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_weight_logistics\",\"description\":\"Compute physical FR-4 + CNC aluminum enclosure mass, retail ESD box gross weight, 20-unit export carton weight & domestic/global Group-Buy freight from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_battery_life\",\"description\":\"Estimate continuous/mixed battery runtime, deep-sleep standby days, 0-80% fast charge minutes & 24/7 annual electricity cost from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_executive_dossier\",\"description\":\"Orchestrate 8 CapEDA engines in <15ms to emit a unified 1-page Executive Hardware Dossier (Thermal, PDN, MTBF, BOM/Panel, Reflow FPY, Mass/Shipping & Compliance) from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_diag_script\",\"description\":\"Generate runnable board-exact on-device factory bring-up self-test scripts (Linux ARM64 bash i2cdetect/lspci or ESP-IDF C99 I2C probe) from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_export_ibom\",\"description\":\"Generate a zero-dependency single-file Interactive HTML BOM (ibom.html) with searchable LCSC table, persistent soldering checklist & live SVG PCB highlight from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_spice_check\",\"description\":\"Verify analog circuit physics (Reset RC tau, I2C 400kHz rise time, Buck LC cutoff & RS-485 120R termination) and emit runnable SPICE 3f5 .cir netlist from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_silk_audit\",\"description\":\"Audit PCB silkscreen RefDes collision (<1.5mm), Pin-1 polarity marking count & 3-corner global SMT optical fiducial readiness from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_gerber_audit\",\"description\":\"Independently verify RS-274X 4-layer copper Gerbers, Edge.Cuts, gbrjob & Excellon drill min-hole diameter before JLCPCB upload\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"gerber_dir\":{\"type\":\"string\"}},\"required\":[\"gerber_dir\"]}}," ++
        "{\"name\":\"eda_datasheet_md\",\"description\":\"Generate a publication-grade Hardware Product Datasheet (Thermal, PDN, SPICE, MTBF, BOM, GPIO pinout & Compliance) directly from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_thermal_map\",\"description\":\"Solve 2D finite-difference PCB lateral copper spreading thermal heatmap, locate peak hotspot (X,Y,C), recommend thermal vias & render vector SVG from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_cable_bom\",\"description\":\"Generate mating wire-harness, connector housing, crimp terminal, AWG gauge & Shenzhen cable assembly Qty100 BOM directly from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_init_ci\",\"description\":\"Generate ready-to-commit GitHub Actions & CapGit Hardware CI/CD YAML workflows automating KiCad 11 certification, Gerber CAM & SHA-256 checks\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_cost_optimizer\",\"description\":\"Analyze JLCPCB Basic vs Extended SMT feeder fees, panelization & Qty 5->500 volume curves to emit a ranked Hardware Cost-Down Playbook from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_rf_link\",\"description\":\"Compute Friis + indoor multi-wall RF link budget, PA12 window loss, Wi-Fi 6 / BLE 5.4 range & 15m fade margin from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_factory_labels\",\"description\":\"Generate CNC housing laser-engraving regulatory SVG (CE/FCC/RoHS/OSHWA) & pilot serial/QR batch CSV from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_mech_bom\",\"description\":\"Generate CNC aluminum, PA12 MJF, SLA light-pipe, fastener & thermal gap-pad mechanical BOM with Qty 5->500 pricing from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_esd_clearance\",\"description\":\"Audit IPC-2221B Table 6-1 voltage creepage/clearance & IEC 61000-4-2 ESD diode physical proximity (<=18mm) to external ports from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_release_notes\",\"description\":\"Generate publication-ready Open-Source Hardware Release Notes combining physics, PCBA/Mech/Cable COGS & CLI repro commands from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_power_modes\",\"description\":\"Model 4-state firmware power profile (DEEP_SLEEP/IDLE/ACTIVE/PEAK) & size 24h/7d LiPo battery cells from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_kit_finance\",\"description\":\"Compute 5-layer turnkey hardware unit economics (PCBA+CNC+Cable+Ship+Warranty), Group-Buy MSRP, Creator Royalty & Break-Even P&L from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_firmware_scaffold\",\"description\":\"Generate compilable Linux ARM64 Makefile/C or ESP-IDF CMake/app_main.c firmware skeleton wired to board_pins.h from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_repair_guide\",\"description\":\"Generate Right-to-Repair field-service manual, 0-10 repairability score, fault-tree & LCSC hot-air rework table from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_full_audit_scorecard\",\"description\":\"Orchestrate 12 CapEDA engines in <20ms to compute a unified 0-1000 Hardware Readiness Index (HRI) DIAMOND/GOLD Scorecard from .ceda\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_system_bom\",\"description\":\"Merge & deduplicate LCSC SKUs across two multi-board .ceda files, calculate shared JLCPCB Extended feeder savings & emit consolidated PO CSV\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl_a\":{\"type\":\"string\"},\"dsl_b\":{\"type\":\"string\"}},\"required\":[\"dsl_a\",\"dsl_b\"]}}," ++
        "{\"name\":\"eda_jlc_preflight\",\"description\":\"Run 6-gate JLCPCB 1-Click Factory EQ Pre-Flight check (Gerber CAM, bom_jlc.csv, cpl_jlc.csv, SHA-256 manifest, board_pins.h, ibom.html)\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"bundle_dir\":{\"type\":\"string\"}},\"required\":[\"bundle_dir\"]}}," ++
        "{\"name\":\"eda_stackup_compare\",\"description\":\"Compare 4 JLCPCB PCB stackups (2L 1oz, 4L 7628 1oz, 4L 3313 Imp 1oz, 4L 2oz Heavy Copper) for SI, PDN IR-drop, thermal & fab cost\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_smt_coverage\",\"description\":\"Audit JLCPCB footprint, 3D STEP model mapping & single-side F.Cu SMT assembly eligibility across all parts in a .ceda board\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_rule_check\",\"description\":\"Evaluate all 36 codified industrial PCB golden rules + dynamically learned human-review rules against a .ceda design and return 0-100 score + violations\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_learn_human_fix\",\"description\":\"Absorb a human engineer's hardware review fix (before_dsl -> after_dsl), automatically distill new reusable pitfall rules & promote maturity\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"before_dsl\":{\"type\":\"string\"},\"after_dsl\":{\"type\":\"string\"},\"note\":{\"type\":\"string\"}},\"required\":[\"before_dsl\",\"after_dsl\"]}}," ++
        "{\"name\":\"eda_auto_fix_ceda\",\"description\":\"Deterministically auto-heal flawed .ceda Code-as-Circuit designs against the 36 golden + human-learned rules (0 hallucination, upgrades 2L->4L, injects power/keepout/GPIO)\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dsl\":{\"type\":\"string\"}},\"required\":[\"dsl\"]}}," ++
        "{\"name\":\"eda_pitfall_guide\",\"description\":\"Compile the 36 golden industrial PCB rules + top human-learned pitfalls into a compact AI System Prompt Guide before designing a new circuit board\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"domain\":{\"type\":\"string\"}}}}," ++
        "{\"name\":\"eda_pcb_rule_audit\",\"description\":\"Audit a real KiCad 8/9/11 .kicad_pcb file against physical copper rules (IPC-2152 power widths, diff skew, solid In1.Cu GND zone & stitching vias)\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"pcb_path\":{\"type\":\"string\"}},\"required\":[\"pcb_path\"]}}," ++
        "{\"name\":\"eda_geom_audit\",\"description\":\"Deep physical KiCad .kicad_pcb copper geometry audit (exact 90-deg right-angle corner graph, <45-deg acid traps, <5mil trace width, via drill & annular ring)\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"pcb_path\":{\"type\":\"string\"}},\"required\":[\"pcb_path\"]}}"
    ) catch return McpError.OutOfMemory;
}

fn writeExtResult(alloc: std.mem.Allocator, out: *OwnedBytes, id_tok: []const u8, body: []const u8, is_err: bool): bool!McpError {
    let r = wrapToolTextResult(alloc, id_tok, body, is_err)?;
    defer r.~init();
    out.appendSlice(r.asSlice()) catch return McpError.OutOfMemory;
    return true;
}

pub fn dispatchExtMcpTool(alloc: std.mem.Allocator, out: *OwnedBytes, id_tok: []const u8, tname: []const u8, req_line: []const u8): bool!McpError {
    if (std.mem.eql(u8, tname, "eda_audit_pdn")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let rep = auditCedaPdn(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"pdn_audit_failed\"}", true);
        defer rep.~init();
        let js = rep.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_reflow_profile")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let rf = analyzeCedaReflow(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"reflow_failed\"}", true);
        defer rf.~init();
        let js = rf.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_weight_logistics")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let lg = computeCedaLogistics(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"logistics_failed\"}", true);
        defer lg.~init();
        let js = lg.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_battery_life")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let b = analyzeCedaBatteryLife(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"battery_failed\"}", true);
        defer b.~init();
        let js = b.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_executive_dossier")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let dos = generateCedaExecutiveDossier(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"dossier_failed\"}", true);
        defer dos.~init();
        let js = dos.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_diag_script")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let ds = generateCedaDiagScript(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"diag_script_failed\"}", true);
        defer ds.~init();
        return writeExtResult(alloc, out, id_tok, ds.script_code.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_export_ibom")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let ib = generateCedaIbom(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"ibom_failed\"}", true);
        defer ib.~init();
        let js = ib.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_spice_check")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let sp = auditCedaSpice(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"spice_check_failed\"}", true);
        defer sp.~init();
        let js = sp.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_silk_audit")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let sk = auditCedaSilkscreen(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"silk_audit_failed\"}", true);
        defer sk.~init();
        let js = sk.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_gerber_audit")) {
        let g_opt = extractJsonString(alloc, req_line, "gerber_dir");
        if (g_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing gerber_dir\"}", true);
        let g = g_opt ?? OwnedBytes.init(alloc); defer g.~init();
        let ga = auditGerberDirectory(alloc, g.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"gerber_audit_failed\"}", true);
        defer ga.~init();
        let js = ga.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_datasheet_md")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let ds = generateCedaDatasheet(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"datasheet_failed\"}", true);
        defer ds.~init();
        return writeExtResult(alloc, out, id_tok, ds.markdown.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_thermal_map")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let tm = computeCedaThermalMap(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"thermal_map_failed\"}", true);
        defer tm.~init();
        let js = tm.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_cable_bom")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let cb = generateCedaCableBom(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"cable_bom_failed\"}", true);
        defer cb.~init();
        let js = cb.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_init_ci")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let ci = generateCedaCi(alloc, d.asSlice(), "board.ceda") catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"init_ci_failed\"}", true);
        defer ci.~init();
        return writeExtResult(alloc, out, id_tok, ci.github_actions_yml.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_cost_optimizer")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let co = analyzeCedaCostOpt(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"cost_opt_failed\"}", true);
        defer co.~init();
        let js = co.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_rf_link")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let rf = analyzeCedaRfLink(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"rf_link_failed\"}", true);
        defer rf.~init();
        let js = rf.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_factory_labels")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let lb = generateCedaLabels(alloc, d.asSlice(), 100) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"labels_failed\"}", true);
        defer lb.~init();
        let js = lb.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_mech_bom")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let mb = generateCedaMechBom(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"mech_bom_failed\"}", true);
        defer mb.~init();
        let js = mb.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_esd_clearance")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let es = auditCedaEsdCreepage(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"esd_failed\"}", true);
        defer es.~init();
        let js = es.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_release_notes")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let rn = generateCedaReleaseNotes(alloc, d.asSlice(), "v1.7.0") catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"release_notes_failed\"}", true);
        defer rn.~init();
        return writeExtResult(alloc, out, id_tok, rn.markdown.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_power_modes")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let pm = analyzeCedaPowerModes(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"power_modes_failed\"}", true);
        defer pm.~init();
        let js = pm.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_kit_finance")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let kf = computeCedaKitFinance(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"kit_finance_failed\"}", true);
        defer kf.~init();
        let js = kf.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_firmware_scaffold")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let fw = generateCedaFwScaffold(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"fw_scaffold_failed\"}", true);
        defer fw.~init();
        let js = fw.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_repair_guide")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let rg = generateCedaRepairGuide(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"repair_guide_failed\"}", true);
        defer rg.~init();
        let js = rg.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_full_audit_scorecard")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let sc = computeCedaScorecard(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"scorecard_failed\"}", true);
        defer sc.~init();
        let js = sc.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_system_bom")) {
        let a_opt = extractJsonString(alloc, req_line, "dsl_a");
        let b_opt = extractJsonString(alloc, req_line, "dsl_b");
        if (a_opt == null || b_opt == null) {
            if (a_opt != null) { let a0 = a_opt ?? OwnedBytes.init(alloc); a0.~init(); }
            if (b_opt != null) { let b0 = b_opt ?? OwnedBytes.init(alloc); b0.~init(); }
            return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl_a or dsl_b\"}", true);
        }
        let da = a_opt ?? OwnedBytes.init(alloc); defer da.~init();
        let db = b_opt ?? OwnedBytes.init(alloc); defer db.~init();
        let sb = rollupMultiBoardBom(alloc, da.asSlice(), db.asSlice(), 100) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"system_bom_failed\"}", true);
        defer sb.~init();
        let js = sb.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_jlc_preflight")) {
        let b_opt = extractJsonString(alloc, req_line, "bundle_dir");
        if (b_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing bundle_dir\"}", true);
        let bd = b_opt ?? OwnedBytes.init(alloc); defer bd.~init();
        let pf = preflightJlcpcbBundle(alloc, bd.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"jlc_preflight_failed\"}", true);
        defer pf.~init();
        let js = pf.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_stackup_compare")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let sc = compareCedaStackups(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"stackup_compare_failed\"}", true);
        defer sc.~init();
        let js = sc.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_smt_coverage")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let cv = auditCedaSmtCoverage(alloc, d.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"smt_coverage_failed\"}", true);
        defer cv.~init();
        let js = cv.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_rule_check")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let rep = checkCedaRules(alloc, d.asSlice(), "oss/rules/learned_rules.jsonl") catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"rule_check_failed\"}", true);
        defer rep.~init();
        let js = rep.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_learn_human_fix")) {
        let b_opt = extractJsonString(alloc, req_line, "before_dsl");
        let a_opt = extractJsonString(alloc, req_line, "after_dsl");
        if (b_opt == null || a_opt == null) {
            if (b_opt != null) { let b0 = b_opt ?? OwnedBytes.init(alloc); b0.~init(); }
            if (a_opt != null) { let a0 = a_opt ?? OwnedBytes.init(alloc); a0.~init(); }
            return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing before_dsl or after_dsl\"}", true);
        }
        let bd = b_opt ?? OwnedBytes.init(alloc); defer bd.~init();
        let ad = a_opt ?? OwnedBytes.init(alloc); defer ad.~init();
        let n_opt = extractJsonString(alloc, req_line, "note");
        let note_s = n_opt ?? OwnedBytes.init(alloc); defer note_s.~init();
        let lr = learnFromCedaFix(alloc, bd.asSlice(), ad.asSlice(), note_s.asSlice(), false, "") catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"learn_fix_failed\"}", true);
        defer lr.~init();
        let js = lr.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_auto_fix_ceda")) {
        let d_opt = extractJsonString(alloc, req_line, "dsl");
        if (d_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
        let d = d_opt ?? OwnedBytes.init(alloc); defer d.~init();
        let hl = autoHealCeda(alloc, d.asSlice(), "oss/rules/learned_rules.jsonl") catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"auto_fix_failed\"}", true);
        defer hl.~init();
        let js = hl.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_pitfall_guide")) {
        let f_opt = extractJsonString(alloc, req_line, "domain");
        let dom = f_opt ?? OwnedBytes.init(alloc); defer dom.~init();
        let gd = generateAiPitfallGuide(alloc, "oss/rules/learned_rules.jsonl", dom.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"pitfall_guide_failed\"}", true);
        defer gd.~init();
        return writeExtResult(alloc, out, id_tok, gd.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_pcb_rule_audit")) {
        let p_opt = extractJsonString(alloc, req_line, "pcb_path");
        if (p_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing pcb_path\"}", true);
        let pp = p_opt ?? OwnedBytes.init(alloc); defer pp.~init();
        let pcb = readFileOwned(alloc, pp.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"cannot_read_pcb\"}", true);
        defer pcb.~init();
        let pr = auditPcbPhysicalRules(alloc, pcb.asSlice(), pp.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"pcb_rule_audit_failed\"}", true);
        defer pr.~init();
        let js = pr.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    if (std.mem.eql(u8, tname, "eda_geom_audit")) {
        let p_opt = extractJsonString(alloc, req_line, "pcb_path");
        if (p_opt == null) return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"missing pcb_path\"}", true);
        let pp = p_opt ?? OwnedBytes.init(alloc); defer pp.~init();
        let pcb = readFileOwned(alloc, pp.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"cannot_read_pcb\"}", true);
        defer pcb.~init();
        let g = auditKicadPcbGeometry(alloc, pcb.asSlice(), pp.asSlice()) catch return writeExtResult(alloc, out, id_tok, "{\"ok\":false,\"error\":\"geom_audit_failed\"}", true);
        defer g.~init();
        let js = g.toJson(alloc) catch return McpError.OutOfMemory; defer js.~init();
        return writeExtResult(alloc, out, id_tok, js.asSlice(), false);
    }

    return false;
}
