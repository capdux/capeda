// src/cliExt.cp
// Extended CapEDA CLI subcommand dispatcher (manufacturing, physics, finance & compliance engines).
// Split out of src/main.cp to keep every CapEDA module cleanly modular & well below 1,500 lines.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { writeFileSync } from "cap:fs";
import { readFileOwned } from "./kicad/partStore.cp";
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
import { compareCedaStackups } from "./kicad/stackupCompare.cp";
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
import { rollupMultiBoardBom } from "./mfg/systemBom.cp";
import { preflightJlcpcbBundle } from "./mfg/jlcPreflight.cp";
import { auditCedaSmtCoverage } from "./mfg/bomCoverage.cp";
import { generateCedaMechBom } from "./cad3d/mechBom.cp";
import { auditCedaSystemHarness } from "./dsl/systemHarness.cp";
import { generateCedaDiagScript } from "./dsl/bringupScript.cp";
import { generateCedaFwScaffold } from "./dsl/fwScaffold.cp";
import { loadLearnedRuleBank, formatCatalogMarkdown } from "./rules/catalog.cp";
import { checkCedaRules, auditPcbPhysicalRules } from "./rules/ruleChecker.cp";
import { learnFromCedaFix, learnFromKicadPcbFix } from "./rules/pcbDiffLearner.cp";
import { autoHealCeda, generateAiPitfallGuide } from "./rules/autoHealer.cp";
import { auditKicadPcbGeometry } from "./rules/pcbGeometryAudit.cp";

@c extern fn write(fd: i32, buf: *const !, count: usize): isize;

fn outLine(msg: []const u8) {
    if (msg.len > 0) {
        unsafe { * = write(1, @ptrCast(msg.ptr), msg.len); }
    }
    const nl = "\n";
    unsafe { * = write(1, @ptrCast(nl.ptr), 1); }
}

pub fn dispatchExtCli(alloc: std.mem.Allocator, cmd: []const u8, arg1: []const u8, arg2: []const u8): bool {
    if (std.mem.eql(u8, cmd, "diag-script")) {
        if (arg1.len == 0) { outLine("Error: capeda diag-script <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let ds = generateCedaDiagScript(alloc, dsl.asSlice()) catch { outLine("Error: diag-script failed"); return true; };
        defer ds.~init();
        outLine(ds.script_code.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "dossier")) {
        if (arg1.len == 0) { outLine("Error: capeda dossier <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let d = generateCedaExecutiveDossier(alloc, dsl.asSlice()) catch { outLine("Error: dossier failed"); return true; };
        defer d.~init();
        let md = d.toMarkdown(alloc) catch { outLine("Error: failed to format dossier"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "release-notes")) {
        const tag = if (arg2.len > 0) arg2 else "v1.7.0";
        if (arg1.len == 0) { outLine("Error: capeda release-notes <file.ceda> [tag]"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let rn = generateCedaReleaseNotes(alloc, dsl.asSlice(), tag) catch { outLine("Error: release-notes failed"); return true; };
        defer rn.~init();
        outLine(rn.markdown.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "power-modes")) {
        if (arg1.len == 0) { outLine("Error: capeda power-modes <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let pm = analyzeCedaPowerModes(alloc, dsl.asSlice()) catch { outLine("Error: power-modes failed"); return true; };
        defer pm.~init();
        let md = pm.toMarkdown(alloc) catch { outLine("Error: format power-modes failed"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "kit-finance")) {
        if (arg1.len == 0) { outLine("Error: capeda kit-finance <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let kf = computeCedaKitFinance(alloc, dsl.asSlice()) catch { outLine("Error: kit-finance failed"); return true; };
        defer kf.~init();
        outLine(kf.markdown.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "fw-scaffold")) {
        if (arg1.len == 0) { outLine("Error: capeda fw-scaffold <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let fw = generateCedaFwScaffold(alloc, dsl.asSlice()) catch { outLine("Error: fw-scaffold failed"); return true; };
        defer fw.~init();
        outLine(fw.main_source.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "repair-guide")) {
        if (arg1.len == 0) { outLine("Error: capeda repair-guide <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let rg = generateCedaRepairGuide(alloc, dsl.asSlice()) catch { outLine("Error: repair-guide failed"); return true; };
        defer rg.~init();
        outLine(rg.markdown.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "scorecard")) {
        if (arg1.len == 0) { outLine("Error: capeda scorecard <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let sc = computeCedaScorecard(alloc, dsl.asSlice()) catch { outLine("Error: scorecard failed"); return true; };
        defer sc.~init();
        outLine(sc.markdown.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "rf-link")) {
        if (arg1.len == 0) { outLine("Error: capeda rf-link <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let rf = analyzeCedaRfLink(alloc, dsl.asSlice()) catch { outLine("Error: rf-link failed"); return true; };
        defer rf.~init();
        let md = rf.toMarkdown(alloc) catch { outLine("Error: format rf-link failed"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "labels")) {
        if (arg1.len == 0) { outLine("Error: capeda labels <file.ceda> [out.svg]"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let lb = generateCedaLabels(alloc, dsl.asSlice(), 100) catch { outLine("Error: labels failed"); return true; };
        defer lb.~init();
        if (arg2.len > 0) writeFileSync(arg2, lb.laser_svg.asSlice());
        let js = lb.toJson(alloc) catch { outLine("LABELS OK"); return true; };
        defer js.~init();
        outLine(js.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "mech-bom")) {
        if (arg1.len == 0) { outLine("Error: capeda mech-bom <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let mb = generateCedaMechBom(alloc, dsl.asSlice()) catch { outLine("Error: mech-bom failed"); return true; };
        defer mb.~init();
        outLine(mb.markdown.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "esd-check")) {
        if (arg1.len == 0) { outLine("Error: capeda esd-check <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let es = auditCedaEsdCreepage(alloc, dsl.asSlice()) catch { outLine("Error: esd-check failed"); return true; };
        defer es.~init();
        let md = es.toMarkdown(alloc) catch { outLine("Error: format esd-check failed"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "thermal-map")) {
        if (arg1.len == 0) { outLine("Error: capeda thermal-map <file.ceda> [out.svg]"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let tm = computeCedaThermalMap(alloc, dsl.asSlice()) catch { outLine("Error: thermal-map failed"); return true; };
        defer tm.~init();
        if (arg2.len > 0) writeFileSync(arg2, tm.svg.asSlice());
        let md = tm.toMarkdown(alloc) catch { outLine("Error: format thermal-map failed"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "cable-bom")) {
        if (arg1.len == 0) { outLine("Error: capeda cable-bom <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let cb = generateCedaCableBom(alloc, dsl.asSlice()) catch { outLine("Error: cable-bom failed"); return true; };
        defer cb.~init();
        let md = cb.toMarkdown(alloc) catch { outLine("Error: format cable-bom failed"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "init-ci")) {
        if (arg1.len == 0) { outLine("Error: capeda init-ci <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let ci = generateCedaCi(alloc, dsl.asSlice(), arg1) catch { outLine("Error: init-ci failed"); return true; };
        defer ci.~init();
        outLine(ci.github_actions_yml.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "cost-opt")) {
        if (arg1.len == 0) { outLine("Error: capeda cost-opt <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let co = analyzeCedaCostOpt(alloc, dsl.asSlice()) catch { outLine("Error: cost-opt failed"); return true; };
        defer co.~init();
        let md = co.toMarkdown(alloc) catch { outLine("Error: format cost-opt failed"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "silk-audit")) {
        if (arg1.len == 0) { outLine("Error: capeda silk-audit <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let sk = auditCedaSilkscreen(alloc, dsl.asSlice()) catch { outLine("Error: silk audit failed"); return true; };
        defer sk.~init();
        let md = sk.toMarkdown(alloc) catch { outLine("Error: failed to format silk report"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "gerber-audit")) {
        if (arg1.len == 0) { outLine("Error: capeda gerber-audit <gerber_dir>"); return true; }
        let ga = auditGerberDirectory(alloc, arg1) catch { outLine("Error: gerber audit failed"); return true; };
        defer ga.~init();
        let md = ga.toMarkdown(alloc) catch { outLine("Error: failed to format gerber report"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "datasheet")) {
        if (arg1.len == 0) { outLine("Error: capeda datasheet <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let ds = generateCedaDatasheet(alloc, dsl.asSlice()) catch { outLine("Error: datasheet generation failed"); return true; };
        defer ds.~init();
        outLine(ds.markdown.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "spice-check")) {
        if (arg1.len == 0) { outLine("Error: capeda spice-check <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let sp = auditCedaSpice(alloc, dsl.asSlice()) catch { outLine("Error: spice audit failed"); return true; };
        defer sp.~init();
        let md = sp.toMarkdown(alloc) catch { outLine("Error: failed to format spice report"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "ibom")) {
        if (arg1.len == 0) { outLine("Error: capeda ibom <file.ceda> [out.html]"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let ib = generateCedaIbom(alloc, dsl.asSlice()) catch { outLine("Error: ibom export failed"); return true; };
        defer ib.~init();
        if (arg2.len > 0) {
            writeFileSync(arg2, ib.html.asSlice());
            let js = ib.toJson(alloc) catch { outLine("IBOM OK"); return true; };
            defer js.~init();
            outLine(js.asSlice());
        } else {
            outLine(ib.html.asSlice());
        }
        return true;
    }
    if (std.mem.eql(u8, cmd, "battery")) {
        if (arg1.len == 0) { outLine("Error: capeda battery <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let b = analyzeCedaBatteryLife(alloc, dsl.asSlice()) catch { outLine("Error: battery analysis failed"); return true; };
        defer b.~init();
        let md = b.toMarkdown(alloc) catch { outLine("Error: failed to format battery report"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "weight-ship")) {
        if (arg1.len == 0) { outLine("Error: capeda weight-ship <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let lg = computeCedaLogistics(alloc, dsl.asSlice()) catch { outLine("Error: failed to compute mass & logistics estimate"); return true; };
        defer lg.~init();
        let md = lg.toMarkdown(alloc) catch { outLine("Error: failed to format logistics markdown"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "reflow")) {
        if (arg1.len == 0) { outLine("Error: capeda reflow <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let rf = analyzeCedaReflow(alloc, dsl.asSlice()) catch { outLine("Error: failed to generate SMT reflow process card"); return true; };
        defer rf.~init();
        let md = rf.toMarkdown(alloc) catch { outLine("Error: failed to format reflow markdown"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "pdn")) {
        if (arg1.len == 0) { outLine("Error: capeda pdn <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let rep = auditCedaPdn(alloc, dsl.asSlice()) catch { outLine("Error: failed to run PDN power integrity audit"); return true; };
        defer rep.~init();
        let md = rep.toMarkdown(alloc) catch { outLine("Error: failed to format PDN report"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "compliance")) {
        if (arg1.len == 0) { outLine("Error: capeda compliance <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let cp = generateCedaCompliance(alloc, dsl.asSlice()) catch { outLine("Error: failed to generate compliance pack"); return true; };
        defer cp.~init();
        let md = cp.toMarkdown(alloc) catch { outLine("Error: failed to format compliance markdown"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "mtbf")) {
        if (arg1.len == 0) { outLine("Error: capeda mtbf <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let rep = analyzeCedaReliability(alloc, dsl.asSlice()) catch { outLine("Error: failed to compute reliability/MTBF forecast"); return true; };
        defer rep.~init();
        let md = rep.toMarkdown(alloc) catch { outLine("Error: failed to format MTBF report"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "harness")) {
        if (arg1.len == 0 || arg2.len == 0) { outLine("Error: capeda harness <board_a.ceda> <board_b.ceda>"); return true; }
        let da = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read board_a.ceda"); return true; };
        defer da.~init();
        let db = readFileOwned(alloc, arg2) catch { outLine("Error: failed to read board_b.ceda"); return true; };
        defer db.~init();
        let rep = auditCedaSystemHarness(alloc, da.asSlice(), db.asSlice()) catch { outLine("Error: failed to audit multi-board harness"); return true; };
        defer rep.~init();
        let md = rep.toMarkdown(alloc) catch { outLine("Error: failed to format harness report"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "test-plan")) {
        if (arg1.len == 0) { outLine("Error: capeda test-plan <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let fp = generateCedaTestFixture(alloc, dsl.asSlice()) catch { outLine("Error: failed to generate ICT/FCT test fixture plan"); return true; };
        defer fp.~init();
        let md = fp.toMarkdown(alloc) catch { outLine("Error: failed to format test fixture plan"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "rfq")) {
        if (arg1.len == 0) { outLine("Error: capeda rfq <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let pkt = generateCedaRfq(alloc, dsl.asSlice()) catch { outLine("Error: failed to generate bilingual factory RFQ"); return true; };
        defer pkt.~init();
        let md = pkt.toMarkdown(alloc) catch { outLine("Error: failed to format RFQ markdown"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "verify-bundle")) {
        if (arg1.len == 0) { outLine("Error: capeda verify-bundle <out_dir>"); return true; }
        let rep = verifyTurnkeyBundle(alloc, arg1) catch { outLine("Error: MANUFACTURING_MANIFEST.json missing or unreadable"); return true; };
        defer rep.~init();
        let md = rep.toMarkdown(alloc) catch { outLine("Error: failed to format bundle verification report"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "system-bom")) {
        if (arg1.len == 0 || arg2.len == 0) { outLine("Error: capeda system-bom <board_a.ceda> <board_b.ceda>"); return true; }
        let da = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read board_a.ceda"); return true; };
        defer da.~init();
        let db = readFileOwned(alloc, arg2) catch { outLine("Error: failed to read board_b.ceda"); return true; };
        defer db.~init();
        let sb = rollupMultiBoardBom(alloc, da.asSlice(), db.asSlice(), 100) catch { outLine("Error: system-bom failed"); return true; };
        defer sb.~init();
        let md = sb.toMarkdown(alloc) catch { outLine("Error: format system-bom failed"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "jlc-preflight")) {
        if (arg1.len == 0) { outLine("Error: capeda jlc-preflight <bundle_dir>"); return true; }
        let pf = preflightJlcpcbBundle(alloc, arg1) catch { outLine("Error: jlc-preflight failed"); return true; };
        defer pf.~init();
        let md = pf.toMarkdown(alloc) catch { outLine("Error: format jlc-preflight failed"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "stackup-compare")) {
        if (arg1.len == 0) { outLine("Error: capeda stackup-compare <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let sc = compareCedaStackups(alloc, dsl.asSlice()) catch { outLine("Error: stackup-compare failed"); return true; };
        defer sc.~init();
        let md = sc.toMarkdown(alloc) catch { outLine("Error: format stackup-compare failed"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "smt-coverage")) {
        if (arg1.len == 0) { outLine("Error: capeda smt-coverage <file.ceda>"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let cv = auditCedaSmtCoverage(alloc, dsl.asSlice()) catch { outLine("Error: smt-coverage failed"); return true; };
        defer cv.~init();
        outLine(cv.markdown.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "rules-list")) {
        const bank_p = if (arg1.len > 0) arg1 else "oss/rules/learned_rules.jsonl";
        let bank = loadLearnedRuleBank(alloc, bank_p) catch { outLine("Error: failed to load rules bank"); return true; };
        defer bank.~init();
        let md = formatCatalogMarkdown(alloc, &bank) catch { outLine("Error: failed to format rules catalog"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "rule-check")) {
        if (arg1.len == 0) { outLine("Error: capeda rule-check <file.ceda|board.kicad_pcb> [learned.jsonl]"); return true; }
        let src = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read input file"); return true; };
        defer src.~init();
        if (std.mem.endsWith(u8, arg1, ".kicad_pcb")) {
            let pr = auditPcbPhysicalRules(alloc, src.asSlice(), arg1) catch { outLine("Error: pcb rule check failed"); return true; };
            defer pr.~init();
            let md = pr.toMarkdown(alloc) catch { outLine("Error: format failed"); return true; };
            defer md.~init();
            outLine(md.asSlice());
        } else {
            const bank_p = if (arg2.len > 0) arg2 else "oss/rules/learned_rules.jsonl";
            let cr = checkCedaRules(alloc, src.asSlice(), bank_p) catch { outLine("Error: rule-check failed"); return true; };
            defer cr.~init();
            let md = cr.toMarkdown(alloc) catch { outLine("Error: format failed"); return true; };
            defer md.~init();
            outLine(md.asSlice());
        }
        return true;
    }
    if (std.mem.eql(u8, cmd, "learn-fix")) {
        if (arg1.len == 0 || arg2.len == 0) { outLine("Error: capeda learn-fix <before.ceda|pcb> <after.ceda|pcb>"); return true; }
        let before_s = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read before file"); return true; };
        defer before_s.~init();
        let after_s = readFileOwned(alloc, arg2) catch { outLine("Error: failed to read after file"); return true; };
        defer after_s.~init();
        if (std.mem.endsWith(u8, arg1, ".kicad_pcb")) {
            let lr = learnFromKicadPcbFix(alloc, before_s.asSlice(), after_s.asSlice(), true, "oss/rules/learned_rules.jsonl") catch { outLine("Error: learn-fix pcb failed"); return true; };
            defer lr.~init();
            outLine(lr.summary_md.asSlice());
        } else {
            let lr = learnFromCedaFix(alloc, before_s.asSlice(), after_s.asSlice(), "CLI human fix absorption", false, "oss/rules/learned_rules.jsonl") catch { outLine("Error: learn-fix ceda failed"); return true; };
            defer lr.~init();
            outLine(lr.summary_md.asSlice());
        }
        return true;
    }
    if (std.mem.eql(u8, cmd, "auto-fix")) {
        if (arg1.len == 0) { outLine("Error: capeda auto-fix <in.ceda> [out.ceda]"); return true; }
        let dsl = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .ceda file"); return true; };
        defer dsl.~init();
        let heal = autoHealCeda(alloc, dsl.asSlice(), "oss/rules/learned_rules.jsonl") catch { outLine("Error: auto-fix failed"); return true; };
        defer heal.~init();
        if (arg2.len > 0) writeFileSync(arg2, heal.healed_dsl.asSlice());
        outLine(heal.changelog_md.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "pitfall-guide")) {
        const domain_f = arg1;
        let guide = generateAiPitfallGuide(alloc, "oss/rules/learned_rules.jsonl", domain_f) catch { outLine("Error: pitfall-guide failed"); return true; };
        defer guide.~init();
        outLine(guide.asSlice());
        return true;
    }
    if (std.mem.eql(u8, cmd, "geom-check")) {
        if (arg1.len == 0) { outLine("Error: capeda geom-check <board.kicad_pcb>"); return true; }
        let pcb = readFileOwned(alloc, arg1) catch { outLine("Error: failed to read .kicad_pcb file"); return true; };
        defer pcb.~init();
        let g = auditKicadPcbGeometry(alloc, pcb.asSlice(), arg1) catch { outLine("Error: geom-check failed"); return true; };
        defer g.~init();
        let md = g.toMarkdown(alloc) catch { outLine("Error: format geom-check failed"); return true; };
        defer md.~init();
        outLine(md.asSlice());
        return true;
    }
    return false;
}
