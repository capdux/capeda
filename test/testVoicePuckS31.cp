// test/testVoicePuckS31.cp
// CapEDA Flagship #1 End-to-End Authoritative Test — Voice Puck S31 (Ø76mm Aluminum Tube):
//   1. Compiles 4-layer Ø68mm circular MAINBOARD (`voice_puck_main.ceda`):
//      ESP32-S31-WROOM-3U (99-pad LGA) + ES7210 (3-mic + 1 AEC ref) + ES8311 + AW87390 + BQ25601/0R + DPDT Hard Mute
//      -> Real KiCad 11.0.0 ERC = 0, DRC = 0, Unconnected = 0, real filled circular In1.Cu GND plane, 4L Gerbers!
//   2. Compiles 4-layer Ø68mm circular 3-MIC TOP BOARD (`voice_puck_mic.ceda`):
//      3x 120-deg analog MEMS mics (d = 45.0mm, R = 26.0mm) + 6x WS2812B-2020 DOA ring + AO3401A P-MOS + KEY_USER
//      -> Real KiCad 11.0.0 ERC = 0, DRC = 0, Unconnected = 0, real filled circular In1.Cu AGND shield plane!
//   3. Renders watertight Ø76mm anodized aluminum tube + RF plastic skylight top cap + 360-deg acoustic diffuser
//      via real pure-Rust `bin/sculta` -> `.step`, `.3mf`, `.glb`, 4-view `.png`!
//   4. 100% Strict-RAII compliant, 0 bytes leaked under DebugAllocator.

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
    generateVoicePuckCylindricalSculta,
    generateVoicePuckPcba3dSculta,
    generateVoicePuckCutaway3dSculta,
    generateVoicePuckPart1AluTubeSculta,
    generateVoicePuckPart2TopCapSculta,
    generateVoicePuckPart3AcousticBaseSculta,
    generateVoicePuckPart4LightPipeSculta,
} from "../src/cad3d/enclosure.cp";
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

fn compileAndVerifyCircularBoard(
    alloc: std.mem.Allocator,
    ceda_path: []const u8,
    out_dir: []const u8,
    min_pads: usize,
): void! {
    if (!exists("temp")) mkdir("temp");
    if (!exists("temp/voice-puck-s31")) mkdir("temp/voice-puck-s31");
    if (!exists(out_dir)) mkdir(out_dir);

    let src = readFileOwned(alloc, ceda_path)?;
    defer src.~init();
    let design = parseCircuitDsl(alloc, src.asSlice())?;
    defer design.~init();
    expect_eq(design.is_circular, true);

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

    // Verify circular Edge.Cuts + real physical SMD pad count
    const pcb_s = routed_pcb.asSlice();
    expect_eq(std.mem.indexOf(u8, pcb_s, "(gr_circle") != null, true);
    let pad_cnt: usize = 0;
    let pos: usize = 0;
    while (pos + 5 <= pcb_s.len) : (pos += 1) {
        if (std.mem.eql(u8, pcb_s[pos .. pos + 5], "(pad ")) pad_cnt += 1;
    }
    expect_eq(pad_cnt >= min_pads, true);

    let p_sch = joinPath(alloc, out_dir, "board.kicad_sch")?; defer p_sch.~init();
    let p_net = joinPath(alloc, out_dir, "board.net")?; defer p_net.~init();
    let p_pcb = joinPath(alloc, out_dir, "board.kicad_pcb")?; defer p_pcb.~init();
    let p_dru = joinPath(alloc, out_dir, "board.kicad_dru")?; defer p_dru.~init();
    let p_bom = joinPath(alloc, out_dir, "bom_jlcpcb.csv")?; defer p_bom.~init();
    let p_cpl = joinPath(alloc, out_dir, "cpl_jlcpcb.csv")?; defer p_cpl.~init();
    let p_hdr = joinPath(alloc, out_dir, "board_pins.h")?; defer p_hdr.~init();
    let p_erc = joinPath(alloc, out_dir, "real_erc.json")?; defer p_erc.~init();
    let p_drc = joinPath(alloc, out_dir, "real_drc.json")?; defer p_drc.~init();
    let p_gbr = joinPath(alloc, out_dir, "real_gerbers")?; defer p_gbr.~init();

    writeFileSync(p_sch.asSlice(), sch.asSlice());
    writeFileSync(p_net.asSlice(), net.asSlice());
    writeFileSync(p_pcb.asSlice(), pcb_s);
    writeFileSync(p_dru.asSlice(), dru.asSlice());
    writeFileSync(p_bom.asSlice(), bom.asSlice());
    writeFileSync(p_cpl.asSlice(), cpl.asSlice());
    writeFileSync(p_hdr.asSlice(), pins.asSlice());

    // 1. Authoritative Real KiCad 11.0.0 ERC = 0 (0 functional warnings!)
    let erc = runRealKicadErc(alloc, p_sch.asSlice(), p_erc.asSlice())?;
    defer erc.~init();
    expect_eq(erc.error_count, 0);
    expect_eq(erc.functional_warning_count, 0);

    // 2. Authoritative Real KiCad 11.0.0 DRC = 0, Unconnected = 0, + real `--refill-zones` circular GND plane!
    let drc = runRealKicadDrc(alloc, p_pcb.asSlice(), p_drc.asSlice())?;
    defer drc.~init();
    expect_eq(drc.error_count, 0);
    expect_eq(drc.unconnected_count, 0);

    // Verify KiCad 11 C++ Clipper2 filled the circular In1.Cu GND copper pour
    let filled_pcb = readFileOwned(alloc, p_pcb.asSlice())?;
    defer filled_pcb.~init();
    expect_eq(std.mem.indexOf(u8, filled_pcb.asSlice(), "(filled_polygon") != null, true);

    // 3. Authoritative Real KiCad 11.0.0 4-Layer Gerbers + Excellon Drill
    runRealKicadExportManufacturing(alloc, p_pcb.asSlice(), p_gbr.asSlice())?;
    let p_fcu = joinPath(alloc, p_gbr.asSlice(), "board-F_Cu.gtl")?; defer p_fcu.~init();
    let p_in1 = joinPath(alloc, p_gbr.asSlice(), "board-In1_Cu.g1")?; defer p_in1.~init();
    let p_in2 = joinPath(alloc, p_gbr.asSlice(), "board-In2_Cu.g2")?; defer p_in2.~init();
    let p_bcu = joinPath(alloc, p_gbr.asSlice(), "board-B_Cu.gbl")?; defer p_bcu.~init();
    let p_edg = joinPath(alloc, p_gbr.asSlice(), "board-Edge_Cuts.gm1")?; defer p_edg.~init();
    let p_drl = joinPath(alloc, p_gbr.asSlice(), "board.drl")?; defer p_drl.~init();
    expect_eq(exists(p_fcu.asSlice()), true);
    expect_eq(exists(p_in1.asSlice()), true);
    expect_eq(exists(p_in2.asSlice()), true);
    expect_eq(exists(p_bcu.asSlice()), true);
    expect_eq(exists(p_edg.asSlice()), true);
    expect_eq(exists(p_drl.asSlice()), true);
    expect_eq(statSize(p_in1.asSlice()) > 10000, true); // Filled circular GND plane!
}

fn testVoicePuckS31FullHardware(alloc: std.mem.Allocator): void! {
    // 1. Mainboard: Ø68mm 4-layer circular PCB (ESP32-S31-WROOM-3U + ES7210 + ES8311 + AW87390 + BQ25601 + DPDT)
    compileAndVerifyCircularBoard(
        alloc,
        "oss/examples/voice-puck-s31/voice_puck_main.ceda",
        "temp/voice-puck-s31/mainboard",
        180,
    )?;

    // 2. Top 3-Mic Board: Ø68mm 4-layer circular PCB (3x 120-deg analog MEMS mics d=45mm + 6x WS2812B DOA ring)
    compileAndVerifyCircularBoard(
        alloc,
        "oss/examples/voice-puck-s31/voice_puck_mic.ceda",
        "temp/voice-puck-s31/mic_ring",
        50,
    )?;

    // 3. Real Pure-Rust Sculta 3D Cylindrical Ø76mm Aluminum Tube + RF Skylight Cap + Acoustic Base (--scene multi-material)
    if (!exists("temp/voice-puck-s31/cad3d")) mkdir("temp/voice-puck-s31/cad3d");
    let sculta_src = generateVoicePuckCylindricalSculta(alloc)?;
    defer sculta_src.~init();
    let cad = runScultaEval(alloc, sculta_src.asSlice(), ScultaExportPaths{
        script_path: "temp/voice-puck-s31/cad3d/voice_puck_76mm.sculta",
        glb_path: "temp/voice-puck-s31/cad3d/voice_puck_76mm.glb",
        step_path: "temp/voice-puck-s31/cad3d/voice_puck_76mm.step",
        threemf_path: "temp/voice-puck-s31/cad3d/voice_puck_76mm.3mf",
        png_path: "temp/voice-puck-s31/cad3d/voice_puck_76mm_4view.png",
    })?;
    defer cad.~init();
    expect_eq(cad.glb_exists, true);
    expect_eq(cad.step_exists, true);
    expect_eq(cad.threemf_exists, true);
    expect_eq(cad.png_exists, true);
    expect_eq(statSize("temp/voice-puck-s31/cad3d/voice_puck_76mm.glb") > 10000, true);

    // 4. Real Pure-Rust Sculta Dual Ø68mm Circular 3D PCBA Assembly (Green PCBs + ESP32-S31 + QFN ICs + 3x Gold Mics + 6x LEDs + 40mm Speaker!)
    let pcba_src = generateVoicePuckPcba3dSculta(alloc)?;
    defer pcba_src.~init();
    let pcba_cad = runScultaEval(alloc, pcba_src.asSlice(), ScultaExportPaths{
        script_path: "temp/voice-puck-s31/cad3d/voice_puck_pcba.sculta",
        glb_path: "temp/voice-puck-s31/cad3d/voice_puck_pcba.glb",
        step_path: "temp/voice-puck-s31/cad3d/voice_puck_pcba.step",
        threemf_path: "temp/voice-puck-s31/cad3d/voice_puck_pcba.3mf",
        png_path: "temp/voice-puck-s31/cad3d/voice_puck_pcba_4view.png",
    })?;
    defer pcba_cad.~init();
    expect_eq(pcba_cad.glb_exists, true);
    expect_eq(pcba_cad.step_exists, true);
    expect_eq(pcba_cad.png_exists, true);
    expect_eq(statSize("temp/voice-puck-s31/cad3d/voice_puck_pcba.glb") > 15000, true);

    // 5. Real Pure-Rust Sculta 90-deg Cutaway Assembly (Shell + Dual Ø68mm Circular PCBs + Speaker stacked together!)
    let cut_src = generateVoicePuckCutaway3dSculta(alloc)?;
    defer cut_src.~init();
    let cut_cad = runScultaEval(alloc, cut_src.asSlice(), ScultaExportPaths{
        script_path: "temp/voice-puck-s31/cad3d/voice_puck_cutaway.sculta",
        glb_path: "temp/voice-puck-s31/cad3d/voice_puck_cutaway.glb",
        step_path: "temp/voice-puck-s31/cad3d/voice_puck_cutaway.step",
        threemf_path: "temp/voice-puck-s31/cad3d/voice_puck_cutaway.3mf",
        png_path: "temp/voice-puck-s31/cad3d/voice_puck_cutaway_4view.png",
    })?;
    defer cut_cad.~init();
    expect_eq(cut_cad.glb_exists, true);
    expect_eq(cut_cad.png_exists, true);
    expect_eq(statSize("temp/voice-puck-s31/cad3d/voice_puck_cutaway.glb") > 15000, true);

    // 6. Export 4 Split Single-Part Factory Manufacturing CAD Files (Ready for JLCPCB CNC + 三维猴 3D Print!)
    if (!exists("temp/voice-puck-s31/cad3d/parts")) mkdir("temp/voice-puck-s31/cad3d/parts");

    let p1_src = generateVoicePuckPart1AluTubeSculta(alloc)?; defer p1_src.~init();
    let p1_cad = runScultaEval(alloc, p1_src.asSlice(), ScultaExportPaths{
        script_path: "temp/voice-puck-s31/cad3d/parts/part1_alu_tube_cnc.sculta",
        glb_path: "temp/voice-puck-s31/cad3d/parts/part1_alu_tube_cnc.glb",
        step_path: "temp/voice-puck-s31/cad3d/parts/part1_alu_tube_cnc.step",
        threemf_path: "temp/voice-puck-s31/cad3d/parts/part1_alu_tube_cnc.3mf",
        png_path: "temp/voice-puck-s31/cad3d/parts/part1_alu_tube_cnc_4view.png",
    })?; defer p1_cad.~init();
    expect_eq(p1_cad.step_exists && p1_cad.threemf_exists, true);

    let p2_src = generateVoicePuckPart2TopCapSculta(alloc)?; defer p2_src.~init();
    let p2_cad = runScultaEval(alloc, p2_src.asSlice(), ScultaExportPaths{
        script_path: "temp/voice-puck-s31/cad3d/parts/part2_pa12_top_cap.sculta",
        glb_path: "temp/voice-puck-s31/cad3d/parts/part2_pa12_top_cap.glb",
        step_path: "temp/voice-puck-s31/cad3d/parts/part2_pa12_top_cap.step",
        threemf_path: "temp/voice-puck-s31/cad3d/parts/part2_pa12_top_cap.3mf",
        png_path: "temp/voice-puck-s31/cad3d/parts/part2_pa12_top_cap_4view.png",
    })?; defer p2_cad.~init();
    expect_eq(p2_cad.step_exists && p2_cad.threemf_exists, true);

    let p3_src = generateVoicePuckPart3AcousticBaseSculta(alloc)?; defer p3_src.~init();
    let p3_cad = runScultaEval(alloc, p3_src.asSlice(), ScultaExportPaths{
        script_path: "temp/voice-puck-s31/cad3d/parts/part3_pa12_acoustic_base.sculta",
        glb_path: "temp/voice-puck-s31/cad3d/parts/part3_pa12_acoustic_base.glb",
        step_path: "temp/voice-puck-s31/cad3d/parts/part3_pa12_acoustic_base.step",
        threemf_path: "temp/voice-puck-s31/cad3d/parts/part3_pa12_acoustic_base.3mf",
        png_path: "temp/voice-puck-s31/cad3d/parts/part3_pa12_acoustic_base_4view.png",
    })?; defer p3_cad.~init();
    expect_eq(p3_cad.step_exists && p3_cad.threemf_exists, true);

    let p4_src = generateVoicePuckPart4LightPipeSculta(alloc)?; defer p4_src.~init();
    let p4_cad = runScultaEval(alloc, p4_src.asSlice(), ScultaExportPaths{
        script_path: "temp/voice-puck-s31/cad3d/parts/part4_doa_light_pipe.sculta",
        glb_path: "temp/voice-puck-s31/cad3d/parts/part4_doa_light_pipe.glb",
        step_path: "temp/voice-puck-s31/cad3d/parts/part4_doa_light_pipe.step",
        threemf_path: "temp/voice-puck-s31/cad3d/parts/part4_doa_light_pipe.3mf",
        png_path: "temp/voice-puck-s31/cad3d/parts/part4_doa_light_pipe_4view.png",
    })?; defer p4_cad.~init();
    expect_eq(p4_cad.step_exists && p4_cad.threemf_exists, true);
}

fn main() {
    test("1. Flagship #1 Voice Puck S31 Dual Circular PCBs (Real KiCad 11 ERC=0/DRC=0) & Ø76mm Aluminum Tube 3D (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        testVoicePuckS31FullHardware(alloc) catch @panic("testVoicePuckS31FullHardware failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
