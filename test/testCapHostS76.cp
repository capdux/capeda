// test/testCapHostS76.cp
// CapEDA Flagship #2 End-to-End Authoritative Test — CapHost S76 Pocket (84x84x28mm R12 Zero-Fan Unibody):
//   1. Compiles 4-layer 76x76mm RK3576 SOM Carrier Board (`caphost_s76_carrier.ceda`):
//      RK3576 SOM Mezzanine (64 pins) + 3x Type-C (PD 12V + Hub 5G + Cam 5G) + Mini-HDMI 2.1
//      + M.2 2242 NVMe + RTL8852BS Wi-Fi 6 / BT 5.4 + Dual IPEX-4 + HYM8563 RTC + 3x Cyan LEDs
//      -> Real KiCad 11.0.0 ERC = 0, DRC = 0, Unconnected = 0, real filled In1.Cu GND plane, 4L Gerbers!
//   2. Renders watertight 84x84x28mm R12 Aluminum Unibody, 90-deg Cutaway, 76x76mm PCBA,
//      3 Split Factory .STEP/.3MF Parts, AND Dual-Star Showcases (Side-by-Side + Stacked w/ Voice Puck S31)!
//   3. 100% Strict-RAII compliant, 0 bytes leaked under DebugAllocator.

import std from "std";
import { test, expect_eq } from "cap:test";
import { OwnedBytes } from "cap:col";
import { exists, mkdir, statSize, writeFileSync } from "cap:fs";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { parseCircuitDsl } from "../src/dsl/circuit.cp";
import {
    compileSchematic,
    compileNetlist,
    compileInitialPcb,
    compileBoardPinsHeader,
    compileJlcpcbBomCsv,
    compileJlcpcbCplCsv,
    compileJlcpcbDesignRules,
} from "../src/dsl/compiler.cp";
import { routeDesignManhattan } from "../src/kicad/router.cp";
import {
    runRealKicadErc,
    runRealKicadDrc,
    runRealKicadExportManufacturing,
} from "../src/kicad/realKicad.cp";
import {
    generateCapHostFullSculta,
    generateCapHostCutawaySculta,
    generateCapHostPcbaSculta,
    generateCapHostPart1AluUnibodySculta,
    generateCapHostPart2Pa12SkylightSculta,
    generateCapHostPart3LightSeamSculta,
    generateDualStarSideBySideSculta,
    generateDualStarStackedSculta,
} from "../src/cad3d/caphost3d.cp";
import { runScultaEval, ScultaExportPaths } from "../src/cad3d/scultaWorker.cp";

fn mergeTracks(alloc: std.mem.Allocator, base_pcb: []const u8, tracks: []const u8): OwnedBytes! {
    let out = OwnedBytes.init(alloc);
    let end_idx = base_pcb.len;
    while (end_idx > 0 && base_pcb[end_idx - 1] != ')') : (end_idx -= 1) {}
    if (end_idx == 0) {
        out.appendSlice(base_pcb)?;
        return out;
    }
    out.appendSlice(base_pcb[0 .. end_idx - 1])?;
    out.appendSlice("\n")?;
    out.appendSlice(tracks)?;
    out.appendSlice(")\n")?;
    return out;
}

fn joinPath(alloc: std.mem.Allocator, dir: []const u8, file: []const u8): OwnedBytes! {
    let out = OwnedBytes.init(alloc);
    out.appendFmt("{s}/{s}", .{ dir, file })?;
    return out;
}

fn renderScultaAsset(alloc: std.mem.Allocator, sculta_src: []const u8, dir: []const u8, stem: []const u8): void! {
    let p_sc = OwnedBytes.init(alloc); defer p_sc.~init();
    let p_step = OwnedBytes.init(alloc); defer p_step.~init();
    let p_3mf = OwnedBytes.init(alloc); defer p_3mf.~init();
    let p_glb = OwnedBytes.init(alloc); defer p_glb.~init();
    let p_png = OwnedBytes.init(alloc); defer p_png.~init();
    p_sc.appendFmt("{s}/{s}.sculta", .{ dir, stem })?;
    p_step.appendFmt("{s}/{s}.step", .{ dir, stem })?;
    p_3mf.appendFmt("{s}/{s}.3mf", .{ dir, stem })?;
    p_glb.appendFmt("{s}/{s}.glb", .{ dir, stem })?;
    p_png.appendFmt("{s}/{s}_4view.png", .{ dir, stem })?;

    let r = runScultaEval(alloc, sculta_src, ScultaExportPaths{
        script_path: p_sc.asSlice(),
        step_path: p_step.asSlice(),
        threemf_path: p_3mf.asSlice(),
        glb_path: p_glb.asSlice(),
        png_path: p_png.asSlice(),
    })?;
    defer r.~init();
    expect_eq(r.step_exists && r.threemf_exists, true);
    expect_eq(r.glb_exists && r.png_exists, true);
    expect_eq(statSize(p_glb.asSlice()) > 1000, true);
    expect_eq(statSize(p_png.asSlice()) > 1000, true);
}

fn testCapHostS76FullHardware(alloc: std.mem.Allocator): void! {
    const out_dir = "temp/caphost-s76/carrier";
    const cad_dir = "temp/caphost-s76/cad3d";
    const parts_dir = "temp/caphost-s76/cad3d/parts";
    if (!exists("temp")) mkdir("temp");
    if (!exists("temp/caphost-s76")) mkdir("temp/caphost-s76");
    if (!exists(out_dir)) mkdir(out_dir);
    if (!exists(cad_dir)) mkdir(cad_dir);
    if (!exists(parts_dir)) mkdir(parts_dir);

    let src = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    defer src.~init();
    let design = parseCircuitDsl(alloc, src.asSlice())?;
    defer design.~init();
    expect_eq(design.is_circular, false);

    let sch = compileSchematic(alloc, &design)?;
    defer sch.~init();
    let net = compileNetlist(alloc, &design)?;
    defer net.~init();
    let base_pcb = compileInitialPcb(alloc, &design)?;
    defer base_pcb.~init();
    let routed = routeDesignManhattan(alloc, &design)?;
    defer routed.~init();
    let tracks_sexp = routed.emitKicadTracksSexp(alloc)?;
    defer tracks_sexp.~init();
    let routed_pcb = mergeTracks(alloc, base_pcb.asSlice(), tracks_sexp.asSlice())?;
    defer routed_pcb.~init();
    let dru = compileJlcpcbDesignRules(alloc)?;
    defer dru.~init();
    let bom = compileJlcpcbBomCsv(alloc, &design)?;
    defer bom.~init();
    let cpl = compileJlcpcbCplCsv(alloc, &design)?;
    defer cpl.~init();
    let pins = compileBoardPinsHeader(alloc, &design)?;
    defer pins.~init();

    let p_sch = joinPath(alloc, out_dir, "board.kicad_sch")?; defer p_sch.~init();
    let p_net = joinPath(alloc, out_dir, "board.net")?; defer p_net.~init();
    let p_pcb = joinPath(alloc, out_dir, "board.kicad_pcb")?; defer p_pcb.~init();
    let p_dru = joinPath(alloc, out_dir, "board.kicad_dru")?; defer p_dru.~init();
    let p_bom = joinPath(alloc, out_dir, "bom_jlcpcb.csv")?; defer p_bom.~init();
    let p_cpl = joinPath(alloc, out_dir, "cpl_jlcpcb.csv")?; defer p_cpl.~init();
    let p_hdr = joinPath(alloc, out_dir, "board_pins.h")?; defer p_hdr.~init();
    let p_erc = joinPath(alloc, out_dir, "real_erc.json")?; defer p_erc.~init();
    let p_drc = joinPath(alloc, out_dir, "real_drc.json")?; defer p_drc.~init();
    let p_gerb = joinPath(alloc, out_dir, "real_gerbers")?; defer p_gerb.~init();
    if (!exists(p_gerb.asSlice())) mkdir(p_gerb.asSlice());

    * = writeFileSync(p_sch.asSlice(), sch.asSlice());
    * = writeFileSync(p_net.asSlice(), net.asSlice());
    * = writeFileSync(p_pcb.asSlice(), routed_pcb.asSlice());
    * = writeFileSync(p_dru.asSlice(), dru.asSlice());
    * = writeFileSync(p_bom.asSlice(), bom.asSlice());
    * = writeFileSync(p_cpl.asSlice(), cpl.asSlice());
    * = writeFileSync(p_hdr.asSlice(), pins.asSlice());

    // Authoritative Real KiCad 11.0.0 ERC = 0 (0 functional warnings!), DRC = 0, Unconnected = 0 & 4-Layer Gerbers
    let erc = runRealKicadErc(alloc, p_sch.asSlice(), p_erc.asSlice())?;
    defer erc.~init();
    expect_eq(erc.error_count, 0);
    expect_eq(erc.functional_warning_count, 0);

    let drc = runRealKicadDrc(alloc, p_pcb.asSlice(), p_drc.asSlice())?;
    defer drc.~init();
    expect_eq(drc.error_count, 0);
    expect_eq(drc.unconnected_count, 0);

    let filled_pcb = readFileOwned(alloc, p_pcb.asSlice())?;
    defer filled_pcb.~init();
    expect_eq(std.mem.indexOf(u8, filled_pcb.asSlice(), "(filled_polygon") != null, true);

    runRealKicadExportManufacturing(alloc, p_pcb.asSlice(), p_gerb.asSlice())?;
    let p_in1 = joinPath(alloc, p_gerb.asSlice(), "board-In1_Cu.g1")?; defer p_in1.~init();
    let p_drl = joinPath(alloc, p_gerb.asSlice(), "board.drl")?; defer p_drl.~init();
    expect_eq(exists(p_in1.asSlice()), true);
    expect_eq(exists(p_drl.asSlice()), true);
    expect_eq(statSize(p_in1.asSlice()) > 10000, true);

    // Real Pure-Rust Sculta 3D Renders: Full, Cutaway, Carrier PCBA, 3 Split Factory Parts & 2 Dual-Star Showcases
    let s_full = generateCapHostFullSculta(alloc)?; defer s_full.~init();
    renderScultaAsset(alloc, s_full.asSlice(), cad_dir, "caphost_s76_full")?;

    let s_cut = generateCapHostCutawaySculta(alloc)?; defer s_cut.~init();
    renderScultaAsset(alloc, s_cut.asSlice(), cad_dir, "caphost_s76_cutaway")?;

    let s_pcba = generateCapHostPcbaSculta(alloc)?; defer s_pcba.~init();
    renderScultaAsset(alloc, s_pcba.asSlice(), cad_dir, "caphost_s76_pcba")?;

    let s_p1 = generateCapHostPart1AluUnibodySculta(alloc)?; defer s_p1.~init();
    renderScultaAsset(alloc, s_p1.asSlice(), parts_dir, "caphost_part1_alu_unibody")?;

    let s_p2 = generateCapHostPart2Pa12SkylightSculta(alloc)?; defer s_p2.~init();
    renderScultaAsset(alloc, s_p2.asSlice(), parts_dir, "caphost_part2_pa12_skylight")?;

    let s_p3 = generateCapHostPart3LightSeamSculta(alloc)?; defer s_p3.~init();
    renderScultaAsset(alloc, s_p3.asSlice(), parts_dir, "caphost_part3_light_seam")?;

    let s_dual1 = generateDualStarSideBySideSculta(alloc)?; defer s_dual1.~init();
    renderScultaAsset(alloc, s_dual1.asSlice(), cad_dir, "dual_star_side_by_side")?;

    let s_dual2 = generateDualStarStackedSculta(alloc)?; defer s_dual2.~init();
    renderScultaAsset(alloc, s_dual2.asSlice(), cad_dir, "dual_star_stacked")?;
}

fn main() {
    test("1. Flagship #2 CapHost S76 Pocket 76x76mm 4L Carrier (Real KiCad 11 ERC=0/DRC=0) & 84x84x28mm R12 + Dual-Star 3D (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        testCapHostS76FullHardware(alloc) catch @panic("testCapHostS76FullHardware failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
