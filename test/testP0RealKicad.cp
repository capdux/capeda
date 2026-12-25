// test/testP0RealKicad.cp
// P0 Authoritative Production Verification:
// Compiles ESP32-S3 AI Voice Box -> runs REAL trimmed headless KiCad 11.0.0 (`bin/kicad-headless/kicad-cli`):
//   1. Real `kicad-cli sch erc --format json` -> strictly 0 errors!
//   2. Real `kicad-cli pcb drc --format json` -> strictly 0 errors & 0 unconnected items!
//   3. Real `kicad-cli pcb export gerbers` + `drill` -> all 4 copper layers + Edge.Cuts + Excellon .drl!
// Runs under DebugAllocator (0 bytes leaked).

import std from "std";
import { test, expect_eq } from "cap:test";
import { exists, statSize } from "cap:fs";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { runEndToEndPipeline } from "../src/pipeline.cp";
import {
    runRealKicadErc,
    runRealKicadDrc,
    runRealKicadExportManufacturing,
} from "../src/kicad/realKicad.cp";

fn testRealKicad11AuthoritativeGate(alloc: std.mem.Allocator): void! {
    let dsl = readFileOwned(alloc, "oss/examples/esp32-s3-voice-box/voice_box.ceda")?;
    defer dsl.~init();

    const out_dir = "temp/p0-real-kicad-voice-box";
    const summary = runEndToEndPipeline(alloc, dsl.asSlice(), out_dir, "temp/p0-cache")?;
    expect_eq(summary.erc_errors, 0);
    expect_eq(summary.drc_errors, 0);

    // 1. Authoritative Real KiCad 11.0.0 ERC
    let erc = runRealKicadErc(alloc, "temp/p0-real-kicad-voice-box/board.kicad_sch", "temp/p0-real-kicad-voice-box/real_erc.json")?;
    defer erc.~init();
    expect_eq(erc.error_count, 0);

    // 2. Authoritative Real KiCad 11.0.0 PCB DRC (0 errors, 0 unconnected items!)
    let drc = runRealKicadDrc(alloc, "temp/p0-real-kicad-voice-box/board.kicad_pcb", "temp/p0-real-kicad-voice-box/real_drc.json")?;
    defer drc.~init();
    expect_eq(drc.error_count, 0);
    expect_eq(drc.unconnected_count, 0);

    // 3. Authoritative Real KiCad 11.0.0 4-layer Gerber & Excellon Drill Export
    runRealKicadExportManufacturing(alloc, "temp/p0-real-kicad-voice-box/board.kicad_pcb", "temp/p0-real-kicad-voice-box/real_gerbers")?;
    expect_eq(exists("temp/p0-real-kicad-voice-box/real_gerbers/board-F_Cu.gtl"), true);
    expect_eq(exists("temp/p0-real-kicad-voice-box/real_gerbers/board-In1_Cu.g1"), true);
    expect_eq(exists("temp/p0-real-kicad-voice-box/real_gerbers/board-In2_Cu.g2"), true);
    expect_eq(exists("temp/p0-real-kicad-voice-box/real_gerbers/board-B_Cu.gbl"), true);
    expect_eq(exists("temp/p0-real-kicad-voice-box/real_gerbers/board-Edge_Cuts.gm1"), true);
    expect_eq(exists("temp/p0-real-kicad-voice-box/real_gerbers/board.drl"), true);
    expect_eq(statSize("temp/p0-real-kicad-voice-box/real_gerbers/board-F_Cu.gtl") > 500, true);
    expect_eq(statSize("temp/p0-real-kicad-voice-box/real_gerbers/board.drl") > 200, true);
}

fn main() {
    test("1. P0 Real KiCad 11.0.0 authoritative ERC=0, DRC=0, Unconnected=0 & 4-layer Gerbers (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        testRealKicad11AuthoritativeGate(alloc) catch @panic("testRealKicad11AuthoritativeGate failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
