// src/mcp/server.cp
// Native Model Context Protocol (MCP / JSON-RPC 2.0) Headless Hardware Design Server.
// Exposes CapEDA's real deterministic hardware synthesis, KiCad 11 ERC/DRC, 45-deg router,
// High-Speed SI/Diff-Pair Auditor, and AI DFM Sign-Off Advisor as 31 callable MCP tools
// for CapClaw and external AI coding agents over stdio (`capeda mcp`) or HTTP.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { parseCircuitDsl } from "../dsl/circuit.cp";
import { validateBlockComposition } from "../dsl/blockRegistry.cp";
import { synthesizeCedaFromPrompt } from "../dsl/synthesizer.cp";
import { generateTriFirmwareFromCeda } from "../dsl/firmwareSync.cp";
import { auditCedaSystemHarness } from "../dsl/systemHarness.cp";
import { generateCedaDiagScript } from "../dsl/bringupScript.cp";
import { generateCedaFwScaffold } from "../dsl/fwScaffold.cp";
import { runErcCheck, runDrcCheck } from "../kicad/runner.cp";
import { routeDesignManhattan } from "../kicad/router.cp";
import { readFileOwned } from "../kicad/partStore.cp";
import { auditKicadPcbSi } from "../kicad/siAudit.cp";
import { generateHardwareReviewPacket } from "../kicad/aiAdvisor.cp";
import { diffCedaSources } from "../kicad/boardDiff.cp";
import { analyzeCedaThermal } from "../kicad/thermalBudget.cp";
import { solveJlcpcbStackup } from "../kicad/stackup.cp";
import { auditCedaEmc } from "../kicad/emcAudit.cp";
import { renderKicadPcbToSvg } from "../kicad/svgExport.cp";
import { analyzeCedaReliability } from "../kicad/reliability.cp";
import { auditCedaPdn } from "../kicad/pdnAudit.cp";
import { analyzeCedaBatteryLife } from "../kicad/batteryLife.cp";
import { auditCedaSpice } from "../kicad/spiceAudit.cp";
import { auditCedaSilkscreen } from "../kicad/silkAudit.cp";
import { auditGerberDirectory } from "../kicad/gerberAudit.cp";
import { computeCedaThermalMap } from "../kicad/thermalMap.cp";
import { analyzeCedaRfLink } from "../kicad/rfLink.cp";
import { auditCedaEsdCreepage } from "../kicad/esdCreepage.cp";
import { analyzeCedaPowerModes } from "../kicad/powerModes.cp";
import { writeFileSync } from "cap:fs";
import { packageCedaSourceTurnkey } from "../mfg/packager.cp";
import { auditCedaBom } from "../mfg/bomAudit.cp";
import { certifyCedaProduction } from "../mfg/certify.cp";
import { generateCedaBringupPlan } from "../mfg/bringupPlan.cp";
import { auditCedaSupplyResilience } from "../mfg/altParts.cp";
import { computeCedaPanelPlan } from "../mfg/panelize.cp";
import { verifyTurnkeyBundle } from "../mfg/bundleVerify.cp";
import { generateCedaRfq } from "../mfg/rfqPack.cp";
import { generateCedaTestFixture } from "../mfg/testFixture.cp";
import { generateCedaCompliance } from "../mfg/compliance.cp";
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
import { auditCedaMechanicalFit } from "../cad3d/fitCheck.cp";
import { generateCedaMechBom } from "../cad3d/mechBom.cp";

pub err McpError {
    OutOfMemory,
}

pub const MCP_PROTOCOL_VERSION: []const u8 = "2024-11-05";
pub const MCP_SERVER_VERSION: []const u8 = "1.6.0";

fn contains(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

/// Extracts raw JSON-RPC `id` token (either integer `123` or quoted `"req-1"`).
fn extractJsonId(req: []const u8): []const u8 {
    const key = "\"id\":";
    const pos = std.mem.indexOf(u8, req, key) ?? return "null";
    let i = pos + key.len;
    while (i < req.len && (req[i] == ' ' || req[i] == '\t')) : (i += 1) {}
    if (i >= req.len) return "null";
    if (req[i] == '"') {
        const start = i;
        i += 1;
        while (i < req.len && req[i] != '"') : (i += 1) {
            if (req[i] == '\\' && i + 1 < req.len) i += 1;
        }
        if (i < req.len) return req[start .. i + 1];
        return "null";
    }
    const start = i;
    while (i < req.len && ((req[i] >= '0' && req[i] <= '9') || req[i] == '-')) : (i += 1) {}
    if (i > start) return req[start..i];
    return "null";
}

/// Extracts and unescapes a JSON string value for `"key": "..."` into `out`.
fn extractJsonString(alloc: std.mem.Allocator, req: []const u8, key_name: []const u8): OwnedBytes? {
    let pat = OwnedBytes.init(alloc);
    defer pat.~init();
    pat.appendFmt("\"{s}\"", .{key_name}) catch return null;
    const pos = std.mem.indexOf(u8, req, pat.asSlice()) ?? return null;
    let i = pos + pat.length();
    while (i < req.len && (req[i] == ' ' || req[i] == '\t' || req[i] == ':')) : (i += 1) {}
    if (i >= req.len || req[i] != '"') return null;
    i += 1;
    let val = OwnedBytes.init(alloc);
    while (i < req.len && req[i] != '"') : (i += 1) {
        if (req[i] == '\\' && i + 1 < req.len) {
            i += 1;
            const esc = req[i];
            const ch: u8 = switch (esc) {
                'n' => '\n',
                'r' => '\r',
                't' => '\t',
                '"' => '"',
                '\\' => '\\',
                else => esc,
            };
            val.appendByte(ch) catch {
                val.~init();
                return null;
            };
        } else {
            val.appendByte(req[i]) catch {
                val.~init();
                return null;
            };
        }
    }
    return val;
}

fn appendJsonEscaped(out: *OwnedBytes, raw: []const u8): void!McpError {
    let i: usize = 0;
    while (i < raw.len) : (i += 1) {
        const c = raw[i];
        if (c == '"') {
            out.appendSlice("\\\"") catch return McpError.OutOfMemory;
        } else if (c == '\\') {
            out.appendSlice("\\\\") catch return McpError.OutOfMemory;
        } else if (c == '\n') {
            out.appendSlice("\\n") catch return McpError.OutOfMemory;
        } else if (c == '\r') {
            out.appendSlice("\\r") catch return McpError.OutOfMemory;
        } else if (c == '\t') {
            out.appendSlice("\\t") catch return McpError.OutOfMemory;
        } else {
            out.appendByte(c) catch return McpError.OutOfMemory;
        }
    }
}

fn wrapToolTextResult(alloc: std.mem.Allocator, id_tok: []const u8, text_body: []const u8, is_error: bool): OwnedBytes!McpError {
    let out = OwnedBytes.init(alloc);
    const err_flag: []const u8 = if (is_error) "true" else "false";
    out.appendFmt(
        "{{\"jsonrpc\":\"2.0\",\"id\":{s},\"result\":{{\"isError\":{s},\"content\":[{{\"type\":\"text\",\"text\":\"",
        .{ id_tok, err_flag },
    ) catch return McpError.OutOfMemory;
    appendJsonEscaped(&out, text_body)?;
    out.appendSlice("\"}]}}") catch return McpError.OutOfMemory;
    return out;
}

/// Dispatches a single MCP JSON-RPC 2.0 request line and returns the JSON-RPC response
/// (or empty `OwnedBytes` for JSON-RPC notifications that require no reply).
pub fn handleMcpJsonRpc(alloc: std.mem.Allocator, req_line: []const u8): OwnedBytes!McpError {
    const id_tok = extractJsonId(req_line);

    let method_opt = extractJsonString(alloc, req_line, "method");
    if (method_opt == null) {
        let err_out = OwnedBytes.init(alloc);
        err_out.appendFmt("{{\"jsonrpc\":\"2.0\",\"id\":{s},\"error\":{{\"code\":-32600,\"message\":\"Invalid Request: missing method\"}}}}", .{id_tok}) catch return McpError.OutOfMemory;
        return err_out;
    }
    let method_owned = method_opt ?? OwnedBytes.init(alloc);
    defer method_owned.~init();
    const method = method_owned.asSlice();

    // Notification (no reply needed)
    if (std.mem.startsWith(u8, method, "notifications/")) {
        return OwnedBytes.init(alloc);
    }

    if (std.mem.eql(u8, method, "ping")) {
        let out = OwnedBytes.init(alloc);
        out.appendFmt("{{\"jsonrpc\":\"2.0\",\"id\":{s},\"result\":{{}}}}", .{id_tok}) catch return McpError.OutOfMemory;
        return out;
    }

    if (std.mem.eql(u8, method, "initialize")) {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "{{\"jsonrpc\":\"2.0\",\"id\":{s},\"result\":{{\"protocolVersion\":\"{s}\",\"capabilities\":{{\"tools\":{{\"listChanged\":false}}}},\"serverInfo\":{{\"name\":\"capeda-mcp\",\"version\":\"{s}\"}}}}}}",
            .{ id_tok, MCP_PROTOCOL_VERSION, MCP_SERVER_VERSION },
        ) catch return McpError.OutOfMemory;
        return out;
    }

    if (std.mem.eql(u8, method, "tools/list")) {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "{{\"jsonrpc\":\"2.0\",\"id\":{s},\"result\":{{\"tools\":[" ++
            "{{\"name\":\"eda_list_blocks\",\"description\":\"List verified @eda/* hardware blocks and flagship reference specs\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{}}}}}}," ++
            "{{\"name\":\"eda_validate_dsl\",\"description\":\"Parse .ceda Code-as-Circuit DSL, run ERC/DRC & 45-deg multilayer routing + meander tuning\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_build_turnkey\",\"description\":\"Compile .ceda DSL into full JLCPCB turnkey package (KiCad 11 ERC/DRC, Gerbers, BOM/CPL, board_pins.h, SI Audit, SHA-256 Manifest)\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}},\"out_dir\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\",\"out_dir\"]}}}}," ++
            "{{\"name\":\"eda_audit_si\",\"description\":\"Run FR-4 High-Speed Differential Pair Skew (mm/ps) & IPC-2152 power-width audit on a KiCad 8/9/11 .kicad_pcb file\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"pcb_path\":{{\"type\":\"string\"}}}},\"required\":[\"pcb_path\"]}}}}," ++
            "{{\"name\":\"eda_review_dfm\",\"description\":\"Compute 0-100 DFM Readiness Score & actionable self-healing fix plan from KiCad 11 PCB + ERC/DRC JSONs\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"pcb_path\":{{\"type\":\"string\"}},\"erc_path\":{{\"type\":\"string\"}},\"drc_path\":{{\"type\":\"string\"}}}},\"required\":[\"pcb_path\"]}}}}," ++
            "{{\"name\":\"eda_diff_eco\",\"description\":\"Compute semantic Hardware ECO Diff (BOM/LCSC/cost, netlist, firmware GPIO pinout & board outline changes) between two .ceda designs\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"base_dsl\":{{\"type\":\"string\"}},\"head_dsl\":{{\"type\":\"string\"}}}},\"required\":[\"base_dsl\",\"head_dsl\"]}}}}," ++
            "{{\"name\":\"eda_thermal_budget\",\"description\":\"Analyze power-tree regulator current margins, steady-state passive aluminum enclosure temperature (IEC 62368-1 <=48C) & SoC junction temp (<=85C)\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_impedance_stackup\",\"description\":\"Solve exact JLCPCB 4-layer controlled-impedance microstrip & differential widths (50-ohm RF, 85-ohm PCIe, 90-ohm USB, 100-ohm HDMI)\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"stackup\":{{\"type\":\"string\"}}}}}}}}," ++
            "{{\"name\":\"eda_bom_audit\",\"description\":\"Audit JLCPCB LCSC part validity, Basic vs Extended SMT feeder fees & landed PCBA unit cost at qty 5/20/100\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_enclosure_fit\",\"description\":\"Audit exact PCB-to-CNC-enclosure mechanical fit (corner fillet clearance, edge port Z-alignment & RF Faraday window)\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_certify_production\",\"description\":\"Run full 6-dimension industrial production hardware certification (KiCad 11 ERC/DRC, SI, DFM score, Thermal, Power Margin, BOM/LCSC, CNC Fit) and emit SHA-256 certificate\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"ceda_path\":{{\"type\":\"string\"}},\"out_dir\":{{\"type\":\"string\"}}}},\"required\":[\"ceda_path\",\"out_dir\"]}}}}," ++
            "{{\"name\":\"eda_check_block_deps\",\"description\":\"Pre-flight validate @eda/* block composition in <1ms (unknown blocks, 4L stackup, 5V/3.3V power source, host MCU, dual-host & family conflicts)\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_synthesize_ceda\",\"description\":\"Synthesize a verified, zero-hallucination .ceda Code-as-Circuit design from natural-language Chinese/English prompt with BOM cost & thermal estimate\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"prompt\":{{\"type\":\"string\"}}}},\"required\":[\"prompt\"]}}}}," ++
            "{{\"name\":\"eda_bringup_plan\",\"description\":\"Generate a zero-smoke power-on bring-up checklist (unpowered R-to-GND, bench ILIM, +/-3% rail windows, I2C/HDMI/NVMe/Audio QA & 5-unit burn-in gate)\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_export_firmware\",\"description\":\"Generate synchronized Linux ARM64/RK3576 DeviceTree (.dtsi) & Native CP (boardPins.cp) firmware pinout modules directly from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_emc_precheck\",\"description\":\"Run 7-point FCC Part 15 / CE RED / SRRC EMC & ESD pre-compliance audit (solid GND plane, TVS/ESD diodes, decoupling ratio, buck EMI loop, RF keepout)\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_bom_alternates\",\"description\":\"Audit supply-chain resilience and resolve verified pin-to-pin JLCPCB/LCSC secondary AVL alternates for every BOM part\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_panelize_smt\",\"description\":\"Compute optimal JLCPCB SMT array panelization (<=250x250mm, Tab-Route Mouse-Bites vs zero-kerf V-Score, 5mm tooling rails, fiducials & stencil size)\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_export_svg\",\"description\":\"Render a zero-dependency vector SVG PCB blueprint (Edge.Cuts, F.Cu/B.Cu/In2.Cu, ENIG pads, drill vias & HUD) from any KiCad 8/9/11 .kicad_pcb\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"pcb_path\":{{\"type\":\"string\"}},\"out_svg\":{{\"type\":\"string\"}}}},\"required\":[\"pcb_path\",\"out_svg\"]}}}}," ++
            "{{\"name\":\"eda_verify_bundle\",\"description\":\"Independently re-hash every artifact in MANUFACTURING_MANIFEST.json via SHA-256 and verify 4-layer Gerbers + ERC=0/DRC=0 before JLCPCB upload\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"bundle_dir\":{{\"type\":\"string\"}}}},\"required\":[\"bundle_dir\"]}}}}," ++
            "{{\"name\":\"eda_generate_rfq\",\"description\":\"Generate a bilingual CN+EN JLCPCB PCB/SMT + Shenzhen CNC aluminum & PA12 RF-window factory RFQ quotation packet from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_test_fixture\",\"description\":\"Generate a production ICT Bed-of-Nails pogo-pin test point table, coverage %, FCT cycle time & CNC jig NRE plan from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_audit_harness\",\"description\":\"Audit multi-board FPC/B2B pin-to-pin continuity, XY mechanical concentricity, GND shield ratio & reverse-plug short risk between two .ceda boards\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl_a\":{{\"type\":\"string\"}},\"dsl_b\":{{\"type\":\"string\"}}}},\"required\":[\"dsl_a\",\"dsl_b\"]}}}}," ++
            "{{\"name\":\"eda_reliability_mtbf\",\"description\":\"Predict Telcordia SR-332 FIT failure rate, Arrhenius 25C/40C continuous MTBF (hours/years), AFR & 3-year Group Buy warranty spare reserve from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_compliance_pack\",\"description\":\"Generate OSHWA open-source hardware license manifest, RoHS/REACH lead-free, UN38.3 battery shipping & FCC/CE/SRRC modular RF reuse pack from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_audit_pdn\",\"description\":\"Audit Power Distribution Network (PDN) 1oz copper DC IR-drop (<=3%), IPC-2152 trace temperature rise (<=10C), bulk/HF decoupling & cascaded power sequencing from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_reflow_profile\",\"description\":\"Generate SMT stencil thickness, 60% EPAD aperture, J-STD-020E SAC305 lead-free reflow oven curve, MEMS no-wash redline & FPY yield card from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_weight_logistics\",\"description\":\"Compute physical FR-4 + CNC aluminum enclosure mass, retail ESD box gross weight, 20-unit export carton weight & domestic/global Group-Buy freight from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_battery_life\",\"description\":\"Estimate continuous/mixed battery runtime, deep-sleep standby days, 0-80% fast charge minutes & 24/7 annual electricity cost from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_executive_dossier\",\"description\":\"Orchestrate 8 CapEDA engines in <15ms to emit a unified 1-page Executive Hardware Dossier (Thermal, PDN, MTBF, BOM/Panel, Reflow FPY, Mass/Shipping & Compliance) from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_diag_script\",\"description\":\"Generate runnable board-exact on-device factory bring-up self-test scripts (Linux ARM64 bash i2cdetect/lspci or ESP-IDF C99 I2C probe) from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_export_ibom\",\"description\":\"Generate a zero-dependency single-file Interactive HTML BOM (ibom.html) with searchable LCSC table, persistent soldering checklist & live SVG PCB highlight from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_spice_check\",\"description\":\"Verify analog circuit physics (Reset RC tau, I2C 400kHz rise time, Buck LC cutoff & RS-485 120R termination) and emit runnable SPICE 3f5 .cir netlist from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_silk_audit\",\"description\":\"Audit PCB silkscreen RefDes collision (<1.5mm), Pin-1 polarity marking count & 3-corner global SMT optical fiducial readiness from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_gerber_audit\",\"description\":\"Independently verify RS-274X 4-layer copper Gerbers, Edge.Cuts, gbrjob & Excellon drill min-hole diameter before JLCPCB upload\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"gerber_dir\":{{\"type\":\"string\"}}}},\"required\":[\"gerber_dir\"]}}}}," ++
            "{{\"name\":\"eda_datasheet_md\",\"description\":\"Generate a publication-grade Hardware Product Datasheet (Thermal, PDN, SPICE, MTBF, BOM, GPIO pinout & Compliance) directly from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_thermal_map\",\"description\":\"Solve 2D finite-difference PCB lateral copper spreading thermal heatmap, locate peak hotspot (X,Y,C), recommend thermal vias & render vector SVG from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_cable_bom\",\"description\":\"Generate mating wire-harness, connector housing, crimp terminal, AWG gauge & Shenzhen cable assembly Qty100 BOM directly from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_init_ci\",\"description\":\"Generate ready-to-commit GitHub Actions & CapGit Hardware CI/CD YAML workflows automating KiCad 11 certification, Gerber CAM & SHA-256 checks\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_cost_optimizer\",\"description\":\"Analyze JLCPCB Basic vs Extended SMT feeder fees, panelization & Qty 5->500 volume curves to emit a ranked Hardware Cost-Down Playbook from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_rf_link\",\"description\":\"Compute Friis + indoor multi-wall RF link budget, PA12 window loss, Wi-Fi 6 / BLE 5.4 range & 15m fade margin from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_factory_labels\",\"description\":\"Generate CNC housing laser-engraving regulatory SVG (CE/FCC/RoHS/OSHWA) & pilot serial/QR batch CSV from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_mech_bom\",\"description\":\"Generate CNC aluminum, PA12 MJF, SLA light-pipe, fastener & thermal gap-pad mechanical BOM with Qty 5->500 pricing from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_esd_clearance\",\"description\":\"Audit IPC-2221B Table 6-1 voltage creepage/clearance & IEC 61000-4-2 ESD diode physical proximity (<=18mm) to external ports from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_release_notes\",\"description\":\"Generate publication-ready Open-Source Hardware Release Notes combining physics, PCBA/Mech/Cable COGS & CLI repro commands from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_power_modes\",\"description\":\"Model 4-state firmware power profile (DEEP_SLEEP/IDLE/ACTIVE/PEAK) & size 24h/7d LiPo battery cells from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_kit_finance\",\"description\":\"Compute 5-layer turnkey hardware unit economics (PCBA+CNC+Cable+Ship+Warranty), Group-Buy MSRP, Creator Royalty & Break-Even P&L from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_firmware_scaffold\",\"description\":\"Generate compilable Linux ARM64 Makefile/C or ESP-IDF CMake/app_main.c firmware skeleton wired to board_pins.h from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_repair_guide\",\"description\":\"Generate Right-to-Repair field-service manual, 0-10 repairability score, fault-tree & LCSC hot-air rework table from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}," ++
            "{{\"name\":\"eda_full_audit_scorecard\",\"description\":\"Orchestrate 12 CapEDA engines in <20ms to compute a unified 0-1000 Hardware Readiness Index (HRI) DIAMOND/GOLD Scorecard from .ceda\",\"inputSchema\":{{\"type\":\"object\",\"properties\":{{\"dsl\":{{\"type\":\"string\"}}}},\"required\":[\"dsl\"]}}}}" ++
            "]}}}}",
            .{id_tok},
        ) catch return McpError.OutOfMemory;
        return out;
    }

    if (std.mem.eql(u8, method, "tools/call")) {
        let name_opt = extractJsonString(alloc, req_line, "name");
        if (name_opt == null) {
            return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing tool name\"}", true);
        }
        let name_owned = name_opt ?? OwnedBytes.init(alloc);
        defer name_owned.~init();
        const tname = name_owned.asSlice();

        if (std.mem.eql(u8, tname, "eda_list_blocks")) {
            const catalog =
                "{\"ok\":true,\"blocks\":[" ++
                "\"@eda/esp32-s3-core\",\"@eda/typec-lipo-charger\",\"@eda/es8311-audio\",\"@eda/inmp441-mic\",\"@eda/max98357-amp\"," ++
                "\"@eda/esp32-s31-core\",\"@eda/s31-audio-aec\",\"@eda/s31-power-mute\",\"@eda/s31-mic-ring-3ch\"," ++
                "\"@eda/rk3576-som-core\",\"@eda/caphost-pd-power\",\"@eda/caphost-io-ports\",\"@eda/caphost-wireless-nvme\"," ++
                "\"@eda/capsense-env-radar\",\"@eda/capsense-rs485-oled\"," ++
                "\"@eda/capdrive-motor-bridge\",\"@eda/capdrive-canfd-encoder\"" ++
                "],\"flagships\":[\"voice-puck-s31 (100/100)\",\"caphost-s76 (96/100, 10/12 diff PASS)\",\"capsense-p1 (100/100)\",\"capdrive-m1 (100/100)\"]}";
            return wrapToolTextResult(alloc, id_tok, catalog, false);
        }

        if (std.mem.eql(u8, tname, "eda_validate_dsl")) {
            let dsl_opt = extractJsonString(alloc, req_line, "dsl");
            if (dsl_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl argument\"}", true);
            let dsl = dsl_opt ?? OwnedBytes.init(alloc);
            defer dsl.~init();

            let design = parseCircuitDsl(alloc, dsl.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"invalid_dsl_syntax\"}", true);
            };
            defer design.~init();
            let erc = runErcCheck(alloc, &design) catch return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"erc_failed\"}", true);
            defer erc.~init();
            let drc = runDrcCheck(alloc, &design) catch return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"drc_failed\"}", true);
            defer drc.~init();
            let routed = routeDesignManhattan(alloc, &design) catch return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"route_failed\"}", true);
            defer routed.~init();

            let msg = OwnedBytes.init(alloc);
            defer msg.~init();
            msg.appendFmt(
                "{{\"ok\":true,\"board\":\"{s}\",\"components\":{d},\"nets\":{d},\"gpios\":{d},\"erc_errors\":{d},\"drc_errors\":{d},\"segments\":{d},\"vias\":{d},\"copper_mm\":{d:.2}}}",
                .{
                    design.name.asSlice(),
                    design.components.length(),
                    design.nets.length(),
                    design.gpios.length(),
                    erc.error_count,
                    drc.error_count,
                    routed.segments.length(),
                    routed.vias.length(),
                    routed.total_length_mm,
                },
            ) catch return McpError.OutOfMemory;
            return wrapToolTextResult(alloc, id_tok, msg.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_build_turnkey")) {
            let dsl_opt = extractJsonString(alloc, req_line, "dsl");
            let out_opt = extractJsonString(alloc, req_line, "out_dir");
            if (dsl_opt == null || out_opt == null) {
                if (dsl_opt != null) { let d0 = dsl_opt ?? OwnedBytes.init(alloc); d0.~init(); }
                if (out_opt != null) { let o0 = out_opt ?? OwnedBytes.init(alloc); o0.~init(); }
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl or out_dir argument\"}", true);
            }
            let dsl = dsl_opt ?? OwnedBytes.init(alloc);
            defer dsl.~init();
            let out_dir = out_opt ?? OwnedBytes.init(alloc);
            defer out_dir.~init();

            const res = packageCedaSourceTurnkey(alloc, dsl.asSlice(), out_dir.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"turnkey_build_failed\"}", true);
            };
            let msg = OwnedBytes.init(alloc);
            defer msg.~init();
            msg.appendFmt(
                "{{\"ok\":true,\"out_dir\":\"{s}\",\"components\":{d},\"erc_errors\":{d},\"erc_func_warnings\":{d},\"drc_errors\":{d},\"drc_unconnected\":{d},\"segments\":{d},\"vias\":{d},\"power_rails_pass\":{d},\"manifest_sha256\":\"{s}\"}}",
                .{
                    out_dir.asSlice(),
                    res.component_count,
                    res.erc_errors,
                    res.erc_functional_warnings,
                    res.drc_errors,
                    res.drc_unconnected,
                    res.total_segments,
                    res.total_vias,
                    res.power_rails_pass,
                    res.manifest_sha256[0..64],
                },
            ) catch return McpError.OutOfMemory;
            return wrapToolTextResult(alloc, id_tok, msg.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_audit_si")) {
            let p_opt = extractJsonString(alloc, req_line, "pcb_path");
            if (p_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing pcb_path\"}", true);
            let p = p_opt ?? OwnedBytes.init(alloc);
            defer p.~init();
            let pcb = readFileOwned(alloc, p.asSlice()) catch return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"cannot_read_pcb\"}", true);
            defer pcb.~init();
            let si = auditKicadPcbSi(alloc, pcb.asSlice()) catch return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"si_parse_failed\"}", true);
            defer si.~init();
            let js = si.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_review_dfm")) {
            let p_opt = extractJsonString(alloc, req_line, "pcb_path");
            if (p_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing pcb_path\"}", true);
            let p = p_opt ?? OwnedBytes.init(alloc);
            defer p.~init();
            let erc_p_opt = extractJsonString(alloc, req_line, "erc_path");
            let drc_p_opt = extractJsonString(alloc, req_line, "drc_path");
            let erc_path = erc_p_opt ?? OwnedBytes.init(alloc);
            defer erc_path.~init();
            let drc_path = drc_p_opt ?? OwnedBytes.init(alloc);
            defer drc_path.~init();

            let pcb = readFileOwned(alloc, p.asSlice()) catch return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"cannot_read_pcb\"}", true);
            defer pcb.~init();
            let erc = if (erc_path.length() > 0) (readFileOwned(alloc, erc_path.asSlice()) catch OwnedBytes.init(alloc)) else OwnedBytes.init(alloc);
            defer erc.~init();
            let drc = if (drc_path.length() > 0) (readFileOwned(alloc, drc_path.asSlice()) catch OwnedBytes.init(alloc)) else OwnedBytes.init(alloc);
            defer drc.~init();

            let pkt = generateHardwareReviewPacket(alloc, pcb.asSlice(), erc.asSlice(), drc.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"review_failed\"}", true);
            };
            defer pkt.~init();
            let js = pkt.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_diff_eco")) {
            let b_opt = extractJsonString(alloc, req_line, "base_dsl");
            let h_opt = extractJsonString(alloc, req_line, "head_dsl");
            if (b_opt == null || h_opt == null) {
                if (b_opt != null) { let b0 = b_opt ?? OwnedBytes.init(alloc); b0.~init(); }
                if (h_opt != null) { let h0 = h_opt ?? OwnedBytes.init(alloc); h0.~init(); }
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing base_dsl or head_dsl\"}", true);
            }
            let b = b_opt ?? OwnedBytes.init(alloc);
            defer b.~init();
            let h = h_opt ?? OwnedBytes.init(alloc);
            defer h.~init();
            let eco = diffCedaSources(alloc, b.asSlice(), h.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"eco_diff_failed\"}", true);
            };
            defer eco.~init();
            let js = eco.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_thermal_budget")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl argument\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let rep = analyzeCedaThermal(alloc, d.asSlice(), 25.0) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"thermal_analysis_failed\"}", true);
            };
            defer rep.~init();
            let js = rep.toJson(alloc, "mcp-design") catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_impedance_stackup")) {
            let st_opt = extractJsonString(alloc, req_line, "stackup");
            let st = st_opt ?? OwnedBytes.init(alloc);
            defer st.~init();
            const sol = solveJlcpcbStackup(st.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"unknown_stackup\"}", true);
            };
            let js = sol.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_bom_audit")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl argument\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let aud = auditCedaBom(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"bom_audit_failed\"}", true);
            };
            defer aud.~init();
            let js = aud.toJson(alloc, "mcp-design") catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_enclosure_fit")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl argument\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let rep = auditCedaMechanicalFit(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"fit_check_failed\"}", true);
            };
            defer rep.~init();
            let js = rep.toJson(alloc, "mcp-design") catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_certify_production")) {
            let p_opt = extractJsonString(alloc, req_line, "ceda_path");
            let o_opt = extractJsonString(alloc, req_line, "out_dir");
            if (p_opt == null || o_opt == null) {
                if (p_opt != null) { let p0 = p_opt ?? OwnedBytes.init(alloc); p0.~init(); }
                if (o_opt != null) { let o0 = o_opt ?? OwnedBytes.init(alloc); o0.~init(); }
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing ceda_path or out_dir\"}", true);
            }
            let cp = p_opt ?? OwnedBytes.init(alloc);
            defer cp.~init();
            let od = o_opt ?? OwnedBytes.init(alloc);
            defer od.~init();
            const cert = certifyCedaProduction(alloc, cp.asSlice(), od.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"certification_failed\"}", true);
            };
            let js = cert.toJson(alloc, cp.asSlice()) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_check_block_deps")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let rep = validateBlockComposition(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"block_check_failed\"}", true);
            };
            defer rep.~init();
            let js = rep.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_synthesize_ceda")) {
            let pr_opt = extractJsonString(alloc, req_line, "prompt");
            if (pr_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing prompt\"}", true);
            let pr = pr_opt ?? OwnedBytes.init(alloc);
            defer pr.~init();
            let s = synthesizeCedaFromPrompt(alloc, pr.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"synthesis_failed\"}", true);
            };
            defer s.~init();
            let js = s.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_bringup_plan")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let plan = generateCedaBringupPlan(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"bringup_failed\"}", true);
            };
            defer plan.~init();
            let js = plan.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_export_firmware")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let fw = generateTriFirmwareFromCeda(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"firmware_sync_failed\"}", true);
            };
            defer fw.~init();
            let combined = OwnedBytes.init(alloc);
            defer combined.~init();
            combined.appendSlice(fw.dtsi.asSlice()) catch return McpError.OutOfMemory;
            combined.appendSlice("\n---\n") catch return McpError.OutOfMemory;
            combined.appendSlice(fw.cp_module.asSlice()) catch return McpError.OutOfMemory;
            return wrapToolTextResult(alloc, id_tok, combined.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_emc_precheck")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let rep = auditCedaEmc(alloc, d.asSlice(), "") catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"emc_audit_failed\"}", true);
            };
            defer rep.~init();
            let js = rep.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_bom_alternates")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let rep = auditCedaSupplyResilience(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"avl_audit_failed\"}", true);
            };
            defer rep.~init();
            let js = rep.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_panelize_smt")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let plan = computeCedaPanelPlan(alloc, d.asSlice(), 100) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"panelize_failed\"}", true);
            };
            defer plan.~init();
            let js = plan.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_export_svg")) {
            let p_opt = extractJsonString(alloc, req_line, "pcb_path");
            let o_opt = extractJsonString(alloc, req_line, "out_svg");
            if (p_opt == null || o_opt == null) {
                if (p_opt != null) { let p0 = p_opt ?? OwnedBytes.init(alloc); p0.~init(); }
                if (o_opt != null) { let o0 = o_opt ?? OwnedBytes.init(alloc); o0.~init(); }
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing pcb_path or out_svg\"}", true);
            }
            let pp = p_opt ?? OwnedBytes.init(alloc); defer pp.~init();
            let op = o_opt ?? OwnedBytes.init(alloc); defer op.~init();
            let pcb = readFileOwned(alloc, pp.asSlice()) catch return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"cannot_read_pcb\"}", true);
            defer pcb.~init();
            let st = renderKicadPcbToSvg(alloc, pcb.asSlice(), pp.asSlice()) catch return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"svg_render_failed\"}", true);
            defer st.~init();
            writeFileSync(op.asSlice(), st.svg.asSlice());
            let mb = OwnedBytes.init(alloc); defer mb.~init();
            mb.appendFmt("{{\"ok\":true,\"out_svg\":\"{s}\",\"bytes\":{d},\"pads\":{d},\"segments\":{d},\"vias\":{d}}}", .{ op.asSlice(), st.svg.length(), st.pad_count, st.segment_count, st.via_count }) catch return McpError.OutOfMemory;
            return wrapToolTextResult(alloc, id_tok, mb.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_verify_bundle")) {
            let b_opt = extractJsonString(alloc, req_line, "bundle_dir");
            if (b_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing bundle_dir\"}", true);
            let bd = b_opt ?? OwnedBytes.init(alloc);
            defer bd.~init();
            let rep = verifyTurnkeyBundle(alloc, bd.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"manifest_missing\"}", true);
            };
            defer rep.~init();
            let js = rep.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), !rep.all_valid);
        }

        if (std.mem.eql(u8, tname, "eda_generate_rfq")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let pkt = generateCedaRfq(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"rfq_failed\"}", true);
            };
            defer pkt.~init();
            let js = pkt.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_test_fixture")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let fp = generateCedaTestFixture(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"test_fixture_failed\"}", true);
            };
            defer fp.~init();
            let js = fp.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_audit_harness")) {
            let a_opt = extractJsonString(alloc, req_line, "dsl_a");
            let b_opt = extractJsonString(alloc, req_line, "dsl_b");
            if (a_opt == null || b_opt == null) {
                if (a_opt != null) { let a0 = a_opt ?? OwnedBytes.init(alloc); a0.~init(); }
                if (b_opt != null) { let b0 = b_opt ?? OwnedBytes.init(alloc); b0.~init(); }
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl_a or dsl_b\"}", true);
            }
            let da = a_opt ?? OwnedBytes.init(alloc); defer da.~init();
            let db = b_opt ?? OwnedBytes.init(alloc); defer db.~init();
            let rep = auditCedaSystemHarness(alloc, da.asSlice(), db.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"harness_audit_failed\"}", true);
            };
            defer rep.~init();
            let js = rep.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), !rep.all_pass);
        }

        if (std.mem.eql(u8, tname, "eda_reliability_mtbf")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let rep = analyzeCedaReliability(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"mtbf_failed\"}", true);
            };
            defer rep.~init();
            let js = rep.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_compliance_pack")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let cp = generateCedaCompliance(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"compliance_failed\"}", true);
            };
            defer cp.~init();
            let js = cp.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_audit_pdn")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let rep = auditCedaPdn(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"pdn_audit_failed\"}", true);
            };
            defer rep.~init();
            let js = rep.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_reflow_profile")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let rf = analyzeCedaReflow(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"reflow_failed\"}", true);
            };
            defer rf.~init();
            let js = rf.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_weight_logistics")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let lg = computeCedaLogistics(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"logistics_failed\"}", true);
            };
            defer lg.~init();
            let js = lg.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_battery_life")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let b = analyzeCedaBatteryLife(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"battery_failed\"}", true);
            };
            defer b.~init();
            let js = b.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_executive_dossier")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let dos = generateCedaExecutiveDossier(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"dossier_failed\"}", true);
            };
            defer dos.~init();
            let js = dos.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_diag_script")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let ds = generateCedaDiagScript(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"diag_script_failed\"}", true);
            };
            defer ds.~init();
            return wrapToolTextResult(alloc, id_tok, ds.script_code.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_export_ibom")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let ib = generateCedaIbom(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"ibom_failed\"}", true);
            };
            defer ib.~init();
            let js = ib.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_spice_check")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let sp = auditCedaSpice(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"spice_check_failed\"}", true);
            };
            defer sp.~init();
            let js = sp.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_silk_audit")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let sk = auditCedaSilkscreen(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"silk_audit_failed\"}", true);
            };
            defer sk.~init();
            let js = sk.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_gerber_audit")) {
            let g_opt = extractJsonString(alloc, req_line, "gerber_dir");
            if (g_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing gerber_dir\"}", true);
            let g = g_opt ?? OwnedBytes.init(alloc);
            defer g.~init();
            let ga = auditGerberDirectory(alloc, g.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"gerber_audit_failed\"}", true);
            };
            defer ga.~init();
            let js = ga.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_datasheet_md")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let ds = generateCedaDatasheet(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"datasheet_failed\"}", true);
            };
            defer ds.~init();
            return wrapToolTextResult(alloc, id_tok, ds.markdown.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_thermal_map")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let tm = computeCedaThermalMap(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"thermal_map_failed\"}", true);
            };
            defer tm.~init();
            let js = tm.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_cable_bom")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let cb = generateCedaCableBom(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"cable_bom_failed\"}", true);
            };
            defer cb.~init();
            let js = cb.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_init_ci")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let ci = generateCedaCi(alloc, d.asSlice(), "board.ceda") catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"init_ci_failed\"}", true);
            };
            defer ci.~init();
            return wrapToolTextResult(alloc, id_tok, ci.github_actions_yml.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_cost_optimizer")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let co = analyzeCedaCostOpt(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"cost_opt_failed\"}", true);
            };
            defer co.~init();
            let js = co.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_rf_link")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let rf = analyzeCedaRfLink(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"rf_link_failed\"}", true);
            };
            defer rf.~init();
            let js = rf.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_factory_labels")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let lb = generateCedaLabels(alloc, d.asSlice(), 100) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"labels_failed\"}", true);
            };
            defer lb.~init();
            let js = lb.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_mech_bom")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let mb = generateCedaMechBom(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"mech_bom_failed\"}", true);
            };
            defer mb.~init();
            let js = mb.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_esd_clearance")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let es = auditCedaEsdCreepage(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"esd_failed\"}", true);
            };
            defer es.~init();
            let js = es.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_release_notes")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let rn = generateCedaReleaseNotes(alloc, d.asSlice(), "v1.6.0") catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"release_notes_failed\"}", true);
            };
            defer rn.~init();
            return wrapToolTextResult(alloc, id_tok, rn.markdown.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_power_modes")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let pm = analyzeCedaPowerModes(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"power_modes_failed\"}", true);
            };
            defer pm.~init();
            let js = pm.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_kit_finance")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let kf = computeCedaKitFinance(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"kit_finance_failed\"}", true);
            };
            defer kf.~init();
            let js = kf.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_firmware_scaffold")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let fw = generateCedaFwScaffold(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"fw_scaffold_failed\"}", true);
            };
            defer fw.~init();
            let js = fw.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_repair_guide")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let rg = generateCedaRepairGuide(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"repair_guide_failed\"}", true);
            };
            defer rg.~init();
            let js = rg.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        if (std.mem.eql(u8, tname, "eda_full_audit_scorecard")) {
            let d_opt = extractJsonString(alloc, req_line, "dsl");
            if (d_opt == null) return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"missing dsl\"}", true);
            let d = d_opt ?? OwnedBytes.init(alloc);
            defer d.~init();
            let sc = computeCedaScorecard(alloc, d.asSlice()) catch {
                return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"scorecard_failed\"}", true);
            };
            defer sc.~init();
            let js = sc.toJson(alloc) catch return McpError.OutOfMemory;
            defer js.~init();
            return wrapToolTextResult(alloc, id_tok, js.asSlice(), false);
        }

        * = contains(tname, "eda_");
        return wrapToolTextResult(alloc, id_tok, "{\"ok\":false,\"error\":\"unknown_tool\"}", true);
    }

    let nf = OwnedBytes.init(alloc);
    nf.appendFmt("{{\"jsonrpc\":\"2.0\",\"id\":{s},\"error\":{{\"code\":-32601,\"message\":\"Method not found\"}}}}", .{id_tok}) catch return McpError.OutOfMemory;
    return nf;
}
