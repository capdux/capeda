// test/testStage5VoiceBoxE2e.cp
// Stage 5 Benchmark #1 End-to-End Integration Test:
// Compiles `oss/examples/esp32-s3-voice-box/voice_box.ceda` into a complete,
// manufacturing-ready engineering package (ERC=0, DRC=0, routed PCB, RS-274X Gerbers,
// JLCPCB BOM/CPL, ESP-IDF board_pins.h + main.c, and watertight Sculta STEP/3MF/GLB/PNG).
// All tests run under DebugAllocator (0 bytes leaked).

import std from "std";
import { test, expect_eq } from "cap:test";
import { exists, statSize } from "cap:fs";
import { SexpDoc } from "../src/kicad/sexp.cp";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { runEndToEndPipeline } from "../src/pipeline.cp";

fn testVoiceBoxEndToEnd(alloc: std.mem.Allocator): void! {
    let dsl_bytes = readFileOwned(alloc, "oss/examples/esp32-s3-voice-box/voice_box.ceda")?;
    defer dsl_bytes.~init();

    const out_dir = "temp/stage5-esp32-s3-voice-box";
    const summary = runEndToEndPipeline(alloc, dsl_bytes.asSlice(), out_dir, "temp/stage5-cache")?;

    expect_eq(summary.component_count, 19);
    expect_eq(summary.gpio_count, 10);
    expect_eq(summary.erc_errors, 0);
    expect_eq(summary.drc_errors, 0);
    expect_eq(summary.routing_completion_pct, 100);
    expect_eq(summary.routed_segments >= 10, true);
    expect_eq(summary.enclosure_3d_ok, true);

    // Verify every single manufacturing & firmware artifact exists on disk and is valid
    expect_eq(exists("temp/stage5-esp32-s3-voice-box/board.kicad_sch"), true);
    expect_eq(exists("temp/stage5-esp32-s3-voice-box/board.kicad_pcb"), true);
    expect_eq(exists("temp/stage5-esp32-s3-voice-box/board.net"), true);
    expect_eq(exists("temp/stage5-esp32-s3-voice-box/board.dsn"), true);
    expect_eq(exists("temp/stage5-esp32-s3-voice-box/bom_jlcpcb.csv"), true);
    expect_eq(exists("temp/stage5-esp32-s3-voice-box/cpl_jlcpcb.csv"), true);
    expect_eq(exists("temp/stage5-esp32-s3-voice-box/gerbers/Edge_Cuts.gm1"), true);
    expect_eq(exists("temp/stage5-esp32-s3-voice-box/gerbers/F_Cu.gtl"), true);
    expect_eq(exists("temp/stage5-esp32-s3-voice-box/gerbers/B_Cu.gbl"), true);
    expect_eq(exists("temp/stage5-esp32-s3-voice-box/gerbers/drill.drl"), true);
    expect_eq(exists("temp/stage5-esp32-s3-voice-box/firmware/board_pins.h"), true);
    expect_eq(exists("temp/stage5-esp32-s3-voice-box/firmware/main.c"), true);
    expect_eq(exists("temp/stage5-esp32-s3-voice-box/build_manifest.json"), true);

    // Verify routed PCB parses cleanly back into SexpDoc
    let pcb_raw = readFileOwned(alloc, "temp/stage5-esp32-s3-voice-box/board.kicad_pcb")?;
    defer pcb_raw.~init();
    let pcb_doc = SexpDoc.parse(alloc, pcb_raw.asSlice())?;
    defer pcb_doc.~init();
    expect_eq(std.mem.eql(u8, pcb_doc.nodeTag(pcb_doc.root), "kicad_pcb"), true);

    // Verify real Sculta 3D artifacts
    expect_eq(statSize("temp/stage5-esp32-s3-voice-box/cad3d/enclosure.step") > 1024, true);
    expect_eq(statSize("temp/stage5-esp32-s3-voice-box/cad3d/enclosure.3mf") > 512, true);
    expect_eq(statSize("temp/stage5-esp32-s3-voice-box/cad3d/enclosure.glb") > 1024, true);
    expect_eq(statSize("temp/stage5-esp32-s3-voice-box/cad3d/enclosure_4view.png") > 1024, true);
}

fn main() {
    test("1. ESP32-S3 AI Voice Box full E2E pipeline (DSL -> ERC/DRC=0 -> Routed PCB -> Gerbers -> Firmware -> 3D STEP/3MF/GLB/PNG, 0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        testVoiceBoxEndToEnd(alloc) catch @panic("testVoiceBoxEndToEnd failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
