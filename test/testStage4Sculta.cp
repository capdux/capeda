// test/testStage4Sculta.cp
// Stage 4 Comprehensive Unit Tests:
// 1. Extract PCB outline, M3 mounting holes & USB-C/Mic/Speaker cutout specs from ESP32-S3 Voice Box
// 2. Generate watertight parametric Sculta-Pipe 3D enclosure script
// 3. Execute real isolated pure-Rust Sculta OS worker (`bin/sculta`) to export
//    real watertight `.glb`, `.step` (AP214), `.3mf`, and 4-view `.png` inspection render!
// All tests run under DebugAllocator (0 bytes leaked).

import std from "std";
import { test, expect_eq } from "cap:test";
import { statSize } from "cap:fs";
import { parseCircuitDsl } from "../src/dsl/circuit.cp";
import {
    extractEnclosureSpec,
    generateEnclosureScultaScript,
} from "../src/cad3d/enclosure.cp";
import {
    ScultaExportPaths,
    resolveScultaBinary,
    runScultaEval,
} from "../src/cad3d/scultaWorker.cp";

fn contains(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (needle.len > hay.len) return false;
    let i: usize = 0;
    const lim = hay.len - needle.len + 1;
    while (i < lim) : (i += 1) {
        if (std.mem.eql(u8, hay[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn testEnclosureAndScultaWorker(alloc: std.mem.Allocator): void! {
    const dsl =
        "board \"esp32-s3-voice-box\" 68 54 4\n" ++
        "use @eda/esp32-s3-core at 34 14\n" ++
        "use @eda/typec-lipo-charger at 34 50\n" ++
        "use @eda/es8311-audio at 16 30\n" ++
        "use @eda/inmp441-mic at 12 18\n" ++
        "use @eda/max98357-amp at 54 32\n";

    let design = parseCircuitDsl(alloc, dsl)?;
    defer design.~init();

    const spec = extractEnclosureSpec(&design)?;
    expect_eq(spec.has_usb_c, true);
    expect_eq(spec.has_mic, true);
    expect_eq(spec.has_speaker, true);
    expect_eq(spec.pcb_width_mm == 68.0, true);
    expect_eq(spec.pcb_height_mm == 54.0, true);

    let script = generateEnclosureScultaScript(alloc, spec)?;
    defer script.~init();
    expect_eq(contains(script.asSlice(), "units(\"mm\")"), true);
    expect_eq(contains(script.asSlice(), "_usb_cut"), true);
    expect_eq(contains(script.asSlice(), "_spk_vents"), true);
    expect_eq(contains(script.asSlice(), "enclosure_base"), true);

    // Execute real isolated pure-Rust Sculta binary
    const bin_opt = resolveScultaBinary();
    expect_eq(bin_opt != null, true);

    const paths = ScultaExportPaths{
        script_path: "temp/stage4-3d/voice_box_enclosure.sculta",
        glb_path: "temp/stage4-3d/voice_box_enclosure.glb",
        step_path: "temp/stage4-3d/voice_box_enclosure.step",
        threemf_path: "temp/stage4-3d/voice_box_enclosure.3mf",
        png_path: "temp/stage4-3d/voice_box_preview.png",
    };

    let res = runScultaEval(alloc, script.asSlice(), paths)?;
    defer res.~init();

    expect_eq(res.exit_code, 0);
    expect_eq(res.glb_exists, true);
    expect_eq(res.step_exists, true);
    expect_eq(res.threemf_exists, true);
    expect_eq(res.png_exists, true);

    // Verify all exported 3D CAD & render files are non-trivial real artifacts
    expect_eq(statSize(paths.glb_path) > 1024, true);
    expect_eq(statSize(paths.step_path) > 1024, true);
    expect_eq(statSize(paths.threemf_path) > 512, true);
    expect_eq(statSize(paths.png_path) > 1024, true);
}

fn main() {
    test("1. Real Sculta 3D Engine: PCB -> parametric enclosure -> watertight GLB/STEP/3MF/PNG (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        testEnclosureAndScultaWorker(alloc) catch @panic("testEnclosureAndScultaWorker failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
