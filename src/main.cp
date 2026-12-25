// CapEDA CLI & Core Metadata, License Policy, Review Tiers & Group Buy Estimator.
// Production CLI subcommands:
//   capeda version
//   capeda doctor
//   capeda build <file.ceda> <out_dir>
//   capeda audit <board.kicad_pcb>
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { exists } from "cap:fs";
import { readFileOwned } from "./kicad/partStore.cp";
import { resolveHeadlessKicadCli } from "./kicad/realKicad.cp";
import { auditKicadPcbSi } from "./kicad/siAudit.cp";
import { generateHardwareReviewPacket } from "./kicad/aiAdvisor.cp";
import { diffCedaSources } from "./kicad/boardDiff.cp";
import { analyzeCedaThermal } from "./kicad/thermalBudget.cp";
import { solveJlcpcbStackup } from "./kicad/stackup.cp";
import { auditCedaEmc } from "./kicad/emcAudit.cp";
import { renderKicadPcbToSvg } from "./kicad/svgExport.cp";
import { analyzeCedaReliability } from "./kicad/reliability.cp";
import { auditCedaPdn } from "./kicad/pdnAudit.cp";
import { analyzeCedaBatteryLife } from "./kicad/batteryLife.cp";
import { auditCedaSpice } from "./kicad/spiceAudit.cp";
import { auditCedaSilkscreen } from "./kicad/silkAudit.cp";
import { auditGerberDirectory } from "./kicad/gerberAudit.cp";
import { computeCedaThermalMap } from "./kicad/thermalMap.cp";
import { analyzeCedaRfLink } from "./kicad/rfLink.cp";
import { auditCedaEsdCreepage } from "./kicad/esdCreepage.cp";
import { analyzeCedaPowerModes } from "./kicad/powerModes.cp";
import { writeFileSync } from "cap:fs";
import { handleMcpJsonRpc } from "./mcp/server.cp";
import { packageCedaTurnkey } from "./mfg/packager.cp";
import { auditCedaBom } from "./mfg/bomAudit.cp";
import { certifyCedaProduction } from "./mfg/certify.cp";
import { generateCedaBringupPlan } from "./mfg/bringupPlan.cp";
import { auditCedaSupplyResilience } from "./mfg/altParts.cp";
import { computeCedaPanelPlan } from "./mfg/panelize.cp";
import { verifyTurnkeyBundle } from "./mfg/bundleVerify.cp";
import { generateCedaRfq } from "./mfg/rfqPack.cp";
import { generateCedaTestFixture } from "./mfg/testFixture.cp";
import { generateCedaCompliance } from "./mfg/compliance.cp";
import { analyzeCedaReflow } from "./mfg/reflowProfile.cp";
import { computeCedaLogistics } from "./mfg/logistics.cp";
import { generateCedaExecutiveDossier } from "./mfg/dossier.cp";
import { generateCedaIbom } from "./mfg/ibomExport.cp";
import { generateCedaDatasheet } from "./mfg/datasheetGen.cp";
import { generateCedaCableBom } from "./mfg/cableBom.cp";
import { generateCedaCi } from "./mfg/ciGen.cp";
import { analyzeCedaCostOpt } from "./mfg/costOptimize.cp";
import { generateCedaLabels } from "./mfg/labelGen.cp";
import { generateCedaReleaseNotes } from "./mfg/releaseNotes.cp";
import { computeCedaKitFinance } from "./mfg/kitFinance.cp";
import { generateCedaRepairGuide } from "./mfg/repairGuide.cp";
import { computeCedaScorecard } from "./mfg/scorecard.cp";
import { auditCedaMechanicalFit } from "./cad3d/fitCheck.cp";
import { generateCedaMechBom } from "./cad3d/mechBom.cp";
import { validateBlockComposition } from "./dsl/blockRegistry.cp";
import { synthesizeCedaFromPrompt } from "./dsl/synthesizer.cp";
import { generateTriFirmwareFromCeda } from "./dsl/firmwareSync.cp";
import { auditCedaSystemHarness } from "./dsl/systemHarness.cp";
import { generateCedaDiagScript } from "./dsl/bringupScript.cp";
import { generateCedaFwScaffold } from "./dsl/fwScaffold.cp";

@c extern fn read(fd: i32, buf: *!, count: usize): isize;
@c extern fn write(fd: i32, buf: *const !, count: usize): isize;
@c extern fn fopen(path: [*:0]const u8, mode: [*:0]const u8): *!?;
@c extern fn fread(ptr: *!, size: usize, nmemb: usize, stream: *!): usize;
@c extern fn fclose(stream: *!): i32;

fn printOut(msg: []const u8) {
    if (msg.len > 0) {
        unsafe {
            * = write(1, @ptrCast(msg.ptr), msg.len);
        }
    }
    const nl = "\n";
    unsafe {
        * = write(1, @ptrCast(nl.ptr), 1);
    }
}

fn readProcCmdline(alloc: std.mem.Allocator): OwnedBytes {
    let out = OwnedBytes.init(alloc);
    let fp_opt: *!? = null;
    unsafe {
        fp_opt = fopen("/proc/self/cmdline", "rb");
    }
    const fp = fp_opt ?? return out;
    let buf: [4096]u8 = undefined;
    while (true) {
        let n: usize = 0;
        unsafe {
            n = fread(@ptrCast(&buf), 1, buf.len, fp);
        }
        if (n == 0) break;
        out.appendSlice(buf[0..n]) catch break;
    }
    unsafe {
        * = fclose(fp);
    }
    return out;
}

pub const CAPEDA_VERSION: string = "1.6.0";
pub const CAPEDA_DOMAIN: string = "eda.capdux.app";

/// Open-source / private hardware licensing presets (OSHWA & CapEDA dual-track policy).
pub enum HardwareLicense {
    CernOhlP,     // CERN-OHL-P-2.0 (Permissive, ~MIT)
    CernOhlW,     // CERN-OHL-W-2.0 (Weakly Reciprocal, ~LGPL — recommended for @eda/* blocks)
    CernOhlS,     // CERN-OHL-S-2.0 (Strongly Reciprocal, ~GPL)
    CcByNcSa,     // CC-BY-NC-SA-4.0 (Non-Commercial Open Hardware + Paid Commercial License)
    PrivateCorp,  // Private commercial repo / registry package
}

pub enum ReviewTier {
    Standard2Layer, // 2-layer, <= 100 parts
    Advanced4Layer, // 4-layer, <= 300 parts
    HighSpeedRf,    // 6+ layers or complex RF / high-speed differential designs
}

pub struct BoardSpec {
    name: string,
    layers: u8,
    component_count: u32,
    has_rf_antenna: bool,
    unit_bom_cents: u32,       // Single-unit component BOM cost in CNY cents
    setup_nre_cents: u32,      // Fixed SMT stencil + setup + engineering NRE in CNY cents
    enclosure_unit_cents: u32, // Enclosure 3D print / molding amortized cost per unit
}

pub struct GroupBuyQuote {
    batch_size: u32,
    unit_total_cents: u32,
    creator_royalty_cents: u32,
    savings_pct: u32,
}

pub fn hardwareLicenseId(lic: HardwareLicense): string {
    return switch (lic) {
        HardwareLicense.CernOhlP => "CERN-OHL-P-2.0",
        HardwareLicense.CernOhlW => "CERN-OHL-W-2.0",
        HardwareLicense.CernOhlS => "CERN-OHL-S-2.0",
        HardwareLicense.CcByNcSa => "CC-BY-NC-SA-4.0",
        HardwareLicense.PrivateCorp => "PROPRIETARY-PRIVATE",
    };
}

pub fn isOpenHardware(lic: HardwareLicense): bool {
    return lic != HardwareLicense.PrivateCorp;
}

pub fn classifyReviewTier(spec: BoardSpec): ReviewTier {
    if (spec.layers >= 6 || (spec.layers >= 4 && spec.component_count > 300)) {
        return ReviewTier.HighSpeedRf;
    }
    if (spec.layers >= 4 || spec.component_count > 100 || spec.has_rf_antenna) {
        return ReviewTier.Advanced4Layer;
    }
    return ReviewTier.Standard2Layer;
}

/// Returns recommended expert design review price in CNY cents.
pub fn reviewPriceCnyCents(tier: ReviewTier): u32 {
    return switch (tier) {
        ReviewTier.Standard2Layer => 19900, // ¥199
        ReviewTier.Advanced4Layer => 49900, // ¥499
        ReviewTier.HighSpeedRf => 99900,    // ¥999
    };
}

/// Estimates tiered Group Buy unit cost (CNY cents) with volume BOM/enclosure discount & amortized NRE.
pub fn estimateGroupBuy(spec: BoardSpec, batch_size: u32, creator_royalty_cents: u32): GroupBuyQuote {
    const qty: u32 = if (batch_size == 0) 1 else batch_size;

    // Single-unit baseline (100% NRE + 100% BOM + 100% enclosure)
    const single_unit = spec.unit_bom_cents + spec.setup_nre_cents + spec.enclosure_unit_cents;

    // Volume discount factors (percent of baseline)
    let bom_pct: u32 = 100;
    let enc_pct: u32 = 100;
    if (qty >= 500) {
        bom_pct = 55;
        enc_pct = 25;
    } else if (qty >= 100) {
        bom_pct = 70;
        enc_pct = 45;
    } else if (qty >= 20) {
        bom_pct = 85;
        enc_pct = 70;
    }

    const discounted_bom = (spec.unit_bom_cents * bom_pct) / 100;
    const discounted_enc = (spec.enclosure_unit_cents * enc_pct) / 100;
    const amortized_nre = (spec.setup_nre_cents + qty - 1) / qty;
    const unit_total = discounted_bom + discounted_enc + amortized_nre + creator_royalty_cents;

    let savings_pct: u32 = 0;
    if (single_unit > unit_total && single_unit > 0) {
        savings_pct = ((single_unit - unit_total) * 100) / single_unit;
    }

    return GroupBuyQuote{
        batch_size: qty,
        unit_total_cents: unit_total,
        creator_royalty_cents: creator_royalty_cents,
        savings_pct: savings_pct,
    };
}

pub fn defaultEsp32VoiceBoxSpec(): BoardSpec {
    return BoardSpec{
        name: "esp32-s3-voice-box",
        layers: 4,
        component_count: 86,
        has_rf_antenna: true,
        unit_bom_cents: 4200,       // ¥42 BOM at qty=1
        setup_nre_cents: 26000,     // ¥260 SMT engineering + stencil + setup
        enclosure_unit_cents: 4500, // ¥45 single 3D-printed shell
    };
}

fn printUsage() {
    printOut("CapEDA v" + CAPEDA_VERSION + " (" + CAPEDA_DOMAIN + ") — AI-Native Headless EDA & 3D CAD CLI");
    printOut("Usage:");
    printOut("  capeda version");
    printOut("  capeda doctor");
    printOut("  capeda build <file.ceda> <out_dir>");
    printOut("  capeda audit <board.kicad_pcb>");
    printOut("  capeda review <board.kicad_pcb> [real_erc.json] [real_drc.json]");
    printOut("  capeda diff <base.ceda> <head.ceda>");
    printOut("  capeda thermal <file.ceda>");
    printOut("  capeda stackup [JLC04161H-7628|JLC04161H-3313|JLC04121H-3313]");
    printOut("  capeda bom-audit <file.ceda>");
    printOut("  capeda fit-check <file.ceda>");
    printOut("  capeda check-blocks <file.ceda>       (@eda/* dependency & stackup pre-flight check)");
    printOut("  capeda synth \"<prompt>\"               (Natural-language -> verified .ceda synthesizer)");
    printOut("  capeda bringup <file.ceda>            (Zero-smoke lab bring-up & 5-unit factory QA plan)");
    printOut("  capeda firmware <file.ceda>           (Tri-target firmware sync: Linux .dtsi + Native CP)");
    printOut("  capeda emc <file.ceda> [board.pcb]    (FCC/CE/SRRC EMC & ESD pre-compliance audit)");
    printOut("  capeda alternates <file.ceda>         (Supply-chain AVL & pin-to-pin LCSC alternates)");
    printOut("  capeda panelize <file.ceda> [qty]     (JLCPCB SMT array panelizer: V-Score vs Tab-Route)");
    printOut("  capeda svg <board.pcb> [out.svg]      (Zero-dep pure-CP PCB vector SVG blueprint)");
    printOut("  capeda verify-bundle <out_dir>        (Cryptographic SHA-256 turnkey bundle & Gerber verifier)");
    printOut("  capeda rfq <file.ceda>                (Bilingual CN+EN PCB/SMT + Aluminum CNC factory RFQ)");
    printOut("  capeda test-plan <file.ceda>          (Production ICT Bed-of-Nails & FCT test fixture spec)");
    printOut("  capeda harness <a.ceda> <b.ceda>      (Multi-board FPC/B2B pin-to-pin & XY harness auditor)");
    printOut("  capeda mtbf <file.ceda>               (Telcordia SR-332 FIT & Arrhenius 25C/40C MTBF forecast)");
    printOut("  capeda compliance <file.ceda>         (OSHWA, RoHS/REACH, UN38.3 battery & modular RF pack)");
    printOut("  capeda pdn <file.ceda>                (PDN DC IR-Drop <=3%, IPC-2152 copper dT & sequencing)");
    printOut("  capeda reflow <file.ceda>             (SMT stencil aperture, SAC305 reflow & MEMS no-wash guard)");
    printOut("  capeda weight-ship <file.ceda>        (Physical mass, ESD box tare & Group-Buy global shipping)");
    printOut("  capeda battery <file.ceda>            (Battery runtime, fast charge & 24/7 electricity cost)");
    printOut("  capeda dossier <file.ceda>            (1-page 8-engine Executive Hardware Dossier brief)");
    printOut("  capeda diag-script <file.ceda>        (Runnable Linux Bash / ESP-IDF C99 factory self-test)");
    printOut("  capeda certify <file.ceda> <out_dir>  (7-Dimension Production Hardware Certificate)");
    printOut("  capeda mcp   (stdio JSON-RPC 2.0 MCP server for CapClaw / AI agents)");
}

fn runDoctor() {
    const has_kicad = resolveHeadlessKicadCli() != null;
    const has_sculta = exists("bin/sculta");
    const has_lcsc = exists("data/jlcpcb_basic_top5000.sqlite");
    const has_puck = exists("oss/examples/voice-puck-s31/voice_puck_main.ceda");
    const has_host = exists("oss/examples/caphost-s76/caphost_s76_carrier.ceda");

    printOut("CapEDA Doctor v" + CAPEDA_VERSION + ":");
    printOut(if (has_kicad) "  [OK] Headless KiCad 11 CLI (bin/kicad-headless/kicad-cli)" else "  [WARN] Headless KiCad CLI not installed");
    printOut(if (has_sculta) "  [OK] Pure-Rust Sculta 3D Engine (bin/sculta)" else "  [WARN] Sculta 3D binary not installed");
    printOut(if (has_lcsc) "  [OK] JLCPCB Real LCSC SQLite Index (data/jlcpcb_basic_top5000.sqlite)" else "  [WARN] JLCPCB SQLite index missing");
    printOut(if (has_puck) "  [OK] Flagship #1 Voice Puck S31 (.ceda)" else "  [WARN] Voice Puck S31 example missing");
    printOut(if (has_host) "  [OK] Flagship #2 CapHost S76 Pocket (.ceda)" else "  [WARN] CapHost S76 example missing");
}

fn runMcpLoop(alloc: std.mem.Allocator) {
    let line_buf = OwnedBytes.init(alloc);
    defer line_buf.~init();
    let ch_buf: [1]u8 = undefined;
    while (true) {
        let nr: isize = 0;
        unsafe {
            nr = read(0, @ptrCast(&ch_buf), 1);
        }
        if (nr <= 0) {
            if (line_buf.length() > 0) {
                let resp = handleMcpJsonRpc(alloc, line_buf.asSlice()) catch break;
                defer resp.~init();
                if (resp.length() > 0) printOut(resp.asSlice());
            }
            break;
        }
        if (ch_buf[0] == '\n') {
            if (line_buf.length() > 0) {
                let resp = handleMcpJsonRpc(alloc, line_buf.asSlice()) catch {
                    line_buf.clear();
                    continue;
                };
                defer resp.~init();
                if (resp.length() > 0) printOut(resp.asSlice());
                line_buf.clear();
            }
        } else if (ch_buf[0] != '\r') {
            line_buf.appendByte(ch_buf[0]) catch break;
        }
    }
}

fn printDefaultSummary() {
    const spec = defaultEsp32VoiceBoxSpec();
    const tier = classifyReviewTier(spec);
    const review_fee = reviewPriceCnyCents(tier);
    const q100 = estimateGroupBuy(spec, 100, 1500);
    printUsage();
    printOut("Recommended Block License: " + hardwareLicenseId(HardwareLicense.CernOhlW));
    * = review_fee;
    * = q100;
}

fn main() {
    const alloc = std.heap.page_allocator;
    let cmdline = readProcCmdline(alloc);
    defer cmdline.~init();

    let it = std.mem.splitScalar(u8, cmdline.asSlice(), 0);
    * = it.next(); // skip argv[0]
    const cmd_opt = it.next();
    if (cmd_opt == null || (cmd_opt ?? "").len == 0) {
        printDefaultSummary();
        return;
    }

    const cmd = cmd_opt ?? "";
    if (std.mem.eql(u8, cmd, "version") || std.mem.eql(u8, cmd, "--version") || std.mem.eql(u8, cmd, "-v")) {
        printOut("capeda " + CAPEDA_VERSION + " (" + CAPEDA_DOMAIN + ")");
        return;
    }
    if (std.mem.eql(u8, cmd, "doctor")) {
        runDoctor();
        return;
    }
    if (std.mem.eql(u8, cmd, "mcp")) {
        runMcpLoop(alloc);
        return;
    }
    if (std.mem.eql(u8, cmd, "audit")) {
        const pcb_path = it.next() ?? "";
        if (pcb_path.len == 0) {
            printOut("Error: capeda audit <board.kicad_pcb>");
            return;
        }
        let pcb = readFileOwned(alloc, pcb_path) catch {
            printOut("Error: failed to read PCB file");
            return;
        };
        defer pcb.~init();
        let rep = auditKicadPcbSi(alloc, pcb.asSlice()) catch {
            printOut("Error: failed to parse KiCad PCB S-Expression");
            return;
        };
        defer rep.~init();
        let md = rep.toMarkdown(alloc, pcb_path) catch {
            printOut("Error: failed to format SI report");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "review")) {
        const pcb_path = it.next() ?? "";
        if (pcb_path.len == 0) {
            printOut("Error: capeda review <board.kicad_pcb> [real_erc.json] [real_drc.json]");
            return;
        }
        const erc_path = it.next() ?? "";
        const drc_path = it.next() ?? "";
        let pcb = readFileOwned(alloc, pcb_path) catch {
            printOut("Error: failed to read PCB file");
            return;
        };
        defer pcb.~init();
        let erc_buf = if (erc_path.len > 0) (readFileOwned(alloc, erc_path) catch OwnedBytes.init(alloc)) else OwnedBytes.init(alloc);
        defer erc_buf.~init();
        let drc_buf = if (drc_path.len > 0) (readFileOwned(alloc, drc_path) catch OwnedBytes.init(alloc)) else OwnedBytes.init(alloc);
        defer drc_buf.~init();
        let pkt = generateHardwareReviewPacket(alloc, pcb.asSlice(), erc_buf.asSlice(), drc_buf.asSlice()) catch {
            printOut("Error: failed to generate AI hardware review packet");
            return;
        };
        defer pkt.~init();
        let md = pkt.toMarkdown(alloc, pcb_path) catch {
            printOut("Error: failed to format review report");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "diff")) {
        const base_p = it.next() ?? "";
        const head_p = it.next() ?? "";
        if (base_p.len == 0 || head_p.len == 0) {
            printOut("Error: capeda diff <base.ceda> <head.ceda>");
            return;
        }
        let base_b = readFileOwned(alloc, base_p) catch {
            printOut("Error: failed to read base .ceda file");
            return;
        };
        defer base_b.~init();
        let head_b = readFileOwned(alloc, head_p) catch {
            printOut("Error: failed to read head .ceda file");
            return;
        };
        defer head_b.~init();
        let eco = diffCedaSources(alloc, base_b.asSlice(), head_b.asSlice()) catch {
            printOut("Error: failed to diff .ceda files");
            return;
        };
        defer eco.~init();
        let md = eco.toMarkdown(alloc, base_p, head_p) catch {
            printOut("Error: failed to format ECO diff");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "thermal")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda thermal <file.ceda>");
            return;
        }
        let dsl_b = readFileOwned(alloc, ceda_p) catch {
            printOut("Error: failed to read .ceda file");
            return;
        };
        defer dsl_b.~init();
        let rep = analyzeCedaThermal(alloc, dsl_b.asSlice(), 25.0) catch {
            printOut("Error: failed to analyze thermal budget");
            return;
        };
        defer rep.~init();
        let md = rep.toMarkdown(alloc, ceda_p) catch {
            printOut("Error: failed to format thermal report");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "stackup")) {
        const preset_name = it.next() ?? "JLC04161H-7628";
        const sol = solveJlcpcbStackup(preset_name) catch {
            printOut("Error: unknown JLCPCB stackup (use JLC04161H-7628, JLC04161H-3313, or JLC04121H-3313)");
            return;
        };
        let md = sol.toMarkdown(alloc) catch {
            printOut("Error: failed to format stackup table");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "bom-audit")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda bom-audit <file.ceda>");
            return;
        }
        let dsl_b = readFileOwned(alloc, ceda_p) catch {
            printOut("Error: failed to read .ceda file");
            return;
        };
        defer dsl_b.~init();
        let aud = auditCedaBom(alloc, dsl_b.asSlice()) catch {
            printOut("Error: failed to audit BOM");
            return;
        };
        defer aud.~init();
        let md = aud.toMarkdown(alloc, ceda_p) catch {
            printOut("Error: failed to format BOM report");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "fit-check")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda fit-check <file.ceda>");
            return;
        }
        let dsl_b = readFileOwned(alloc, ceda_p) catch {
            printOut("Error: failed to read .ceda file");
            return;
        };
        defer dsl_b.~init();
        let rep = auditCedaMechanicalFit(alloc, dsl_b.asSlice()) catch {
            printOut("Error: failed to run mechanical fit check");
            return;
        };
        defer rep.~init();
        let md = rep.toMarkdown(alloc, ceda_p) catch {
            printOut("Error: failed to format fit-check report");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "svg")) {
        const pcb_p = it.next() ?? "";
        const out_p = it.next() ?? "";
        if (pcb_p.len == 0) {
            printOut("Error: capeda svg <board.kicad_pcb> [out.svg]");
            return;
        }
        let pcb = readFileOwned(alloc, pcb_p) catch {
            printOut("Error: failed to read PCB file");
            return;
        };
        defer pcb.~init();
        let st = renderKicadPcbToSvg(alloc, pcb.asSlice(), pcb_p) catch {
            printOut("Error: failed to render PCB SVG");
            return;
        };
        defer st.~init();
        if (out_p.len > 0) {
            writeFileSync(out_p, st.svg.asSlice());
            let sbuf: [160]u8 = undefined;
            const sline = std.fmt.bufPrint(&sbuf, "SVG OK: {s} ({d} bytes, pads={d}, segs={d}, vias={d})", .{ out_p, st.svg.length(), st.pad_count, st.segment_count, st.via_count }) catch "SVG OK";
            printOut(sline);
        } else {
            printOut(st.svg.asSlice());
        }
        return;
    }
    if (std.mem.eql(u8, cmd, "panelize")) {
        const ceda_p = it.next() ?? "";
        const qty_s = it.next() ?? "100";
        if (ceda_p.len == 0) {
            printOut("Error: capeda panelize <file.ceda> [qty]");
            return;
        }
        const qty: u32 = std.fmt.parseInt(u32, qty_s, 10) catch 100;
        let dsl = readFileOwned(alloc, ceda_p) catch {
            printOut("Error: failed to read .ceda file");
            return;
        };
        defer dsl.~init();
        let plan = computeCedaPanelPlan(alloc, dsl.asSlice(), qty) catch {
            printOut("Error: failed to compute SMT panelization plan");
            return;
        };
        defer plan.~init();
        let md = plan.toMarkdown(alloc) catch {
            printOut("Error: failed to format panelization plan");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "alternates")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda alternates <file.ceda>");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch {
            printOut("Error: failed to read .ceda file");
            return;
        };
        defer dsl.~init();
        let rep = auditCedaSupplyResilience(alloc, dsl.asSlice()) catch {
            printOut("Error: failed to compute supply-chain AVL alternates");
            return;
        };
        defer rep.~init();
        let md = rep.toMarkdown(alloc) catch {
            printOut("Error: failed to format AVL report");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "emc")) {
        const ceda_p = it.next() ?? "";
        const pcb_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda emc <file.ceda> [board.kicad_pcb]");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch {
            printOut("Error: failed to read .ceda file");
            return;
        };
        defer dsl.~init();
        let pcb = if (pcb_p.len > 0) (readFileOwned(alloc, pcb_p) catch OwnedBytes.init(alloc)) else OwnedBytes.init(alloc);
        defer pcb.~init();
        let rep = auditCedaEmc(alloc, dsl.asSlice(), pcb.asSlice()) catch {
            printOut("Error: failed to run EMC pre-compliance audit");
            return;
        };
        defer rep.~init();
        let md = rep.toMarkdown(alloc) catch {
            printOut("Error: failed to format EMC report");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "firmware")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda firmware <file.ceda>");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch {
            printOut("Error: failed to read .ceda file");
            return;
        };
        defer dsl.~init();
        let fw = generateTriFirmwareFromCeda(alloc, dsl.asSlice()) catch {
            printOut("Error: failed to synthesize firmware artifacts");
            return;
        };
        defer fw.~init();
        printOut("/* === board_pins.dtsi (Linux DeviceTree) === */");
        printOut(fw.dtsi.asSlice());
        printOut("/* === boardPins.cp (Native CP Strict-RAII Module) === */");
        printOut(fw.cp_module.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "bringup")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda bringup <file.ceda>");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch {
            printOut("Error: failed to read .ceda file");
            return;
        };
        defer dsl.~init();
        let plan = generateCedaBringupPlan(alloc, dsl.asSlice()) catch {
            printOut("Error: failed to generate bring-up QA plan");
            return;
        };
        defer plan.~init();
        let md = plan.toMarkdown(alloc) catch {
            printOut("Error: failed to format bring-up plan");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "synth")) {
        const prompt = it.next() ?? "";
        if (prompt.len == 0) {
            printOut("Error: capeda synth \"<natural language hardware description>\"");
            return;
        }
        let s = synthesizeCedaFromPrompt(alloc, prompt) catch {
            printOut("Error: failed to synthesize .ceda from prompt");
            return;
        };
        defer s.~init();
        let md = s.toMarkdown(alloc) catch {
            printOut("Error: failed to format synthesized design");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "check-blocks")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda check-blocks <file.ceda>");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch {
            printOut("Error: failed to read .ceda file");
            return;
        };
        defer dsl.~init();
        let rep = validateBlockComposition(alloc, dsl.asSlice()) catch {
            printOut("Error: failed to validate block composition");
            return;
        };
        defer rep.~init();
        let md = rep.toMarkdown(alloc) catch {
            printOut("Error: failed to format block check report");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "diag-script")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda diag-script <file.ceda>");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let ds = generateCedaDiagScript(alloc, dsl.asSlice()) catch { printOut("Error: diag-script failed"); return; };
        defer ds.~init();
        printOut(ds.script_code.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "dossier")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda dossier <file.ceda>");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let d = generateCedaExecutiveDossier(alloc, dsl.asSlice()) catch { printOut("Error: dossier failed"); return; };
        defer d.~init();
        let md = d.toMarkdown(alloc) catch { printOut("Error: failed to format dossier"); return; };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "release-notes")) {
        const ceda_p = it.next() ?? "";
        const tag = it.next() ?? "v1.0.0";
        if (ceda_p.len == 0) { printOut("Error: capeda release-notes <file.ceda> [tag]"); return; }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let rn = generateCedaReleaseNotes(alloc, dsl.asSlice(), tag) catch { printOut("Error: release-notes failed"); return; };
        defer rn.~init();
        printOut(rn.markdown.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "power-modes")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) { printOut("Error: capeda power-modes <file.ceda>"); return; }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let pm = analyzeCedaPowerModes(alloc, dsl.asSlice()) catch { printOut("Error: power-modes failed"); return; };
        defer pm.~init();
        let md = pm.toMarkdown(alloc) catch { printOut("Error: format power-modes failed"); return; };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "kit-finance")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) { printOut("Error: capeda kit-finance <file.ceda>"); return; }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let kf = computeCedaKitFinance(alloc, dsl.asSlice()) catch { printOut("Error: kit-finance failed"); return; };
        defer kf.~init();
        printOut(kf.markdown.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "fw-scaffold")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) { printOut("Error: capeda fw-scaffold <file.ceda>"); return; }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let fw = generateCedaFwScaffold(alloc, dsl.asSlice()) catch { printOut("Error: fw-scaffold failed"); return; };
        defer fw.~init();
        printOut(fw.main_source.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "repair-guide")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) { printOut("Error: capeda repair-guide <file.ceda>"); return; }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let rg = generateCedaRepairGuide(alloc, dsl.asSlice()) catch { printOut("Error: repair-guide failed"); return; };
        defer rg.~init();
        printOut(rg.markdown.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "scorecard")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) { printOut("Error: capeda scorecard <file.ceda>"); return; }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let sc = computeCedaScorecard(alloc, dsl.asSlice()) catch { printOut("Error: scorecard failed"); return; };
        defer sc.~init();
        printOut(sc.markdown.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "rf-link")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) { printOut("Error: capeda rf-link <file.ceda>"); return; }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let rf = analyzeCedaRfLink(alloc, dsl.asSlice()) catch { printOut("Error: rf-link failed"); return; };
        defer rf.~init();
        let md = rf.toMarkdown(alloc) catch { printOut("Error: format rf-link failed"); return; };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "labels")) {
        const ceda_p = it.next() ?? "";
        const out_svg = it.next() ?? "";
        if (ceda_p.len == 0) { printOut("Error: capeda labels <file.ceda> [out.svg]"); return; }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let lb = generateCedaLabels(alloc, dsl.asSlice(), 100) catch { printOut("Error: labels failed"); return; };
        defer lb.~init();
        if (out_svg.len > 0) writeFileSync(out_svg, lb.laser_svg.asSlice());
        let js = lb.toJson(alloc) catch { printOut("LABELS OK"); return; };
        defer js.~init();
        printOut(js.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "mech-bom")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) { printOut("Error: capeda mech-bom <file.ceda>"); return; }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let mb = generateCedaMechBom(alloc, dsl.asSlice()) catch { printOut("Error: mech-bom failed"); return; };
        defer mb.~init();
        printOut(mb.markdown.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "esd-check")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) { printOut("Error: capeda esd-check <file.ceda>"); return; }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let es = auditCedaEsdCreepage(alloc, dsl.asSlice()) catch { printOut("Error: esd-check failed"); return; };
        defer es.~init();
        let md = es.toMarkdown(alloc) catch { printOut("Error: format esd-check failed"); return; };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "thermal-map")) {
        const ceda_p = it.next() ?? "";
        const out_svg = it.next() ?? "";
        if (ceda_p.len == 0) { printOut("Error: capeda thermal-map <file.ceda> [out.svg]"); return; }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let tm = computeCedaThermalMap(alloc, dsl.asSlice()) catch { printOut("Error: thermal-map failed"); return; };
        defer tm.~init();
        if (out_svg.len > 0) writeFileSync(out_svg, tm.svg.asSlice());
        let md = tm.toMarkdown(alloc) catch { printOut("Error: format thermal-map failed"); return; };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "cable-bom")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) { printOut("Error: capeda cable-bom <file.ceda>"); return; }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let cb = generateCedaCableBom(alloc, dsl.asSlice()) catch { printOut("Error: cable-bom failed"); return; };
        defer cb.~init();
        let md = cb.toMarkdown(alloc) catch { printOut("Error: format cable-bom failed"); return; };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "init-ci")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) { printOut("Error: capeda init-ci <file.ceda>"); return; }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let ci = generateCedaCi(alloc, dsl.asSlice(), ceda_p) catch { printOut("Error: init-ci failed"); return; };
        defer ci.~init();
        printOut(ci.github_actions_yml.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "cost-opt")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) { printOut("Error: capeda cost-opt <file.ceda>"); return; }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let co = analyzeCedaCostOpt(alloc, dsl.asSlice()) catch { printOut("Error: cost-opt failed"); return; };
        defer co.~init();
        let md = co.toMarkdown(alloc) catch { printOut("Error: format cost-opt failed"); return; };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "silk-audit")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) { printOut("Error: capeda silk-audit <file.ceda>"); return; }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let sk = auditCedaSilkscreen(alloc, dsl.asSlice()) catch { printOut("Error: silk audit failed"); return; };
        defer sk.~init();
        let md = sk.toMarkdown(alloc) catch { printOut("Error: failed to format silk report"); return; };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "gerber-audit")) {
        const gdir = it.next() ?? "";
        if (gdir.len == 0) { printOut("Error: capeda gerber-audit <gerber_dir>"); return; }
        let ga = auditGerberDirectory(alloc, gdir) catch { printOut("Error: gerber audit failed"); return; };
        defer ga.~init();
        let md = ga.toMarkdown(alloc) catch { printOut("Error: failed to format gerber report"); return; };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "datasheet")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) { printOut("Error: capeda datasheet <file.ceda>"); return; }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let ds = generateCedaDatasheet(alloc, dsl.asSlice()) catch { printOut("Error: datasheet generation failed"); return; };
        defer ds.~init();
        printOut(ds.markdown.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "spice-check")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda spice-check <file.ceda>");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let sp = auditCedaSpice(alloc, dsl.asSlice()) catch { printOut("Error: spice audit failed"); return; };
        defer sp.~init();
        let md = sp.toMarkdown(alloc) catch { printOut("Error: failed to format spice report"); return; };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "ibom")) {
        const ceda_p = it.next() ?? "";
        const out_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda ibom <file.ceda> [out.html]");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let ib = generateCedaIbom(alloc, dsl.asSlice()) catch { printOut("Error: ibom export failed"); return; };
        defer ib.~init();
        if (out_p.len > 0) {
            writeFileSync(out_p, ib.html.asSlice());
            let js = ib.toJson(alloc) catch { printOut("IBOM OK"); return; };
            defer js.~init();
            printOut(js.asSlice());
        } else {
            printOut(ib.html.asSlice());
        }
        return;
    }
    if (std.mem.eql(u8, cmd, "battery")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda battery <file.ceda>");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch { printOut("Error: failed to read .ceda file"); return; };
        defer dsl.~init();
        let b = analyzeCedaBatteryLife(alloc, dsl.asSlice()) catch { printOut("Error: battery analysis failed"); return; };
        defer b.~init();
        let md = b.toMarkdown(alloc) catch { printOut("Error: failed to format battery report"); return; };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "weight-ship")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda weight-ship <file.ceda>");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch {
            printOut("Error: failed to read .ceda file");
            return;
        };
        defer dsl.~init();
        let lg = computeCedaLogistics(alloc, dsl.asSlice()) catch {
            printOut("Error: failed to compute mass & logistics estimate");
            return;
        };
        defer lg.~init();
        let md = lg.toMarkdown(alloc) catch {
            printOut("Error: failed to format logistics markdown");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "reflow")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda reflow <file.ceda>");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch {
            printOut("Error: failed to read .ceda file");
            return;
        };
        defer dsl.~init();
        let rf = analyzeCedaReflow(alloc, dsl.asSlice()) catch {
            printOut("Error: failed to generate SMT reflow process card");
            return;
        };
        defer rf.~init();
        let md = rf.toMarkdown(alloc) catch {
            printOut("Error: failed to format reflow markdown");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "pdn")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda pdn <file.ceda>");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch {
            printOut("Error: failed to read .ceda file");
            return;
        };
        defer dsl.~init();
        let rep = auditCedaPdn(alloc, dsl.asSlice()) catch {
            printOut("Error: failed to run PDN power integrity audit");
            return;
        };
        defer rep.~init();
        let md = rep.toMarkdown(alloc) catch {
            printOut("Error: failed to format PDN report");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "compliance")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda compliance <file.ceda>");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch {
            printOut("Error: failed to read .ceda file");
            return;
        };
        defer dsl.~init();
        let cp = generateCedaCompliance(alloc, dsl.asSlice()) catch {
            printOut("Error: failed to generate compliance pack");
            return;
        };
        defer cp.~init();
        let md = cp.toMarkdown(alloc) catch {
            printOut("Error: failed to format compliance markdown");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "mtbf")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda mtbf <file.ceda>");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch {
            printOut("Error: failed to read .ceda file");
            return;
        };
        defer dsl.~init();
        let rep = analyzeCedaReliability(alloc, dsl.asSlice()) catch {
            printOut("Error: failed to compute reliability/MTBF forecast");
            return;
        };
        defer rep.~init();
        let md = rep.toMarkdown(alloc) catch {
            printOut("Error: failed to format MTBF report");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "harness")) {
        const pa = it.next() ?? "";
        const pb = it.next() ?? "";
        if (pa.len == 0 || pb.len == 0) {
            printOut("Error: capeda harness <board_a.ceda> <board_b.ceda>");
            return;
        }
        let da = readFileOwned(alloc, pa) catch { printOut("Error: failed to read board_a.ceda"); return; };
        defer da.~init();
        let db = readFileOwned(alloc, pb) catch { printOut("Error: failed to read board_b.ceda"); return; };
        defer db.~init();
        let rep = auditCedaSystemHarness(alloc, da.asSlice(), db.asSlice()) catch {
            printOut("Error: failed to audit multi-board harness");
            return;
        };
        defer rep.~init();
        let md = rep.toMarkdown(alloc) catch { printOut("Error: failed to format harness report"); return; };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "test-plan")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda test-plan <file.ceda>");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch {
            printOut("Error: failed to read .ceda file");
            return;
        };
        defer dsl.~init();
        let fp = generateCedaTestFixture(alloc, dsl.asSlice()) catch {
            printOut("Error: failed to generate ICT/FCT test fixture plan");
            return;
        };
        defer fp.~init();
        let md = fp.toMarkdown(alloc) catch {
            printOut("Error: failed to format test fixture plan");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "rfq")) {
        const ceda_p = it.next() ?? "";
        if (ceda_p.len == 0) {
            printOut("Error: capeda rfq <file.ceda>");
            return;
        }
        let dsl = readFileOwned(alloc, ceda_p) catch {
            printOut("Error: failed to read .ceda file");
            return;
        };
        defer dsl.~init();
        let pkt = generateCedaRfq(alloc, dsl.asSlice()) catch {
            printOut("Error: failed to generate bilingual factory RFQ");
            return;
        };
        defer pkt.~init();
        let md = pkt.toMarkdown(alloc) catch {
            printOut("Error: failed to format RFQ markdown");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "verify-bundle")) {
        const bdir = it.next() ?? "";
        if (bdir.len == 0) {
            printOut("Error: capeda verify-bundle <out_dir>");
            return;
        }
        let rep = verifyTurnkeyBundle(alloc, bdir) catch {
            printOut("Error: MANUFACTURING_MANIFEST.json missing or unreadable");
            return;
        };
        defer rep.~init();
        let md = rep.toMarkdown(alloc) catch {
            printOut("Error: failed to format bundle verification report");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "certify")) {
        const ceda_p = it.next() ?? "";
        const out_d = it.next() ?? "";
        if (ceda_p.len == 0 || out_d.len == 0) {
            printOut("Error: capeda certify <file.ceda> <out_dir>");
            return;
        }
        const cert = certifyCedaProduction(alloc, ceda_p, out_d) catch {
            printOut("Error: 6-dimension production certification failed");
            return;
        };
        let md = cert.toMarkdown(alloc, ceda_p) catch {
            printOut("Error: failed to format production certificate");
            return;
        };
        defer md.~init();
        printOut(md.asSlice());
        return;
    }
    if (std.mem.eql(u8, cmd, "build")) {
        const ceda_path = it.next() ?? "";
        const out_dir = it.next() ?? "";
        if (ceda_path.len == 0 || out_dir.len == 0) {
            printOut("Error: capeda build <file.ceda> <out_dir>");
            return;
        }
        const res = packageCedaTurnkey(alloc, ceda_path, out_dir) catch {
            printOut("Error: turnkey build failed");
            return;
        };
        let buf: [256]u8 = undefined;
        const line = std.fmt.bufPrint(
            &buf,
            "BUILD OK: comps={d} nets={d} gpios={d} ERC={d}({d}w) DRC={d} unconn={d} segs={d} vias={d} diff={d} pwr={d}/{d} sha256={s}",
            .{
                res.component_count,
                res.net_count,
                res.gpio_count,
                res.erc_errors,
                res.erc_functional_warnings,
                res.drc_errors,
                res.drc_unconnected,
                res.total_segments,
                res.total_vias,
                res.diff_pairs_total,
                res.power_rails_pass,
                res.power_rails_pass + res.power_rails_fail,
                res.manifest_sha256[0..16],
            },
        ) catch "BUILD OK";
        printOut(line);
        return;
    }

    printUsage();
}
