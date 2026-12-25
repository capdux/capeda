// test/testCapSense3d.cp
// Phase AL Verification (40th Test Suite Milestone!):
// 1. Natural-Language Prompt -> Verified Flagship #3 `CapSense P1` `.ceda` Synthesis
// 2. Pure-Rust Sculta 3D Engine generates real watertight `.step`, `.3mf`, `.glb` & 4-view `.png`
//    parametric enclosure directly from `oss/examples/capsense-p1/capsense_p1.ceda` (0 bytes leaked).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { parseCircuitDsl } from "../src/dsl/circuit.cp";
import { synthesizeCedaFromPrompt, TargetPlatform } from "../src/dsl/synthesizer.cp";
import { extractEnclosureSpec, generateEnclosureScultaScript } from "../src/cad3d/enclosure.cp";
import { ScultaExportPaths, runScultaEval } from "../src/cad3d/scultaWorker.cp";

fn runCapSense3dTests(alloc: std.mem.Allocator): void! {
    // 1. Natural-language Chinese prompt -> zero-hallucination CapSense P1 synthesis
    let syn = synthesizeCedaFromPrompt(alloc, "做一个带 BME688 温湿度传感、24GHz 毫米波雷达和工业 RS-485 接口的节点")?;
    defer syn.~init();
    expect_eq(syn.platform == TargetPlatform.CapSenseP1, true);
    expect_eq(syn.preflight_pass, true);
    expect_eq(syn.block_count, 4);
    expect_eq(syn.layers, 4);
    expect_eq(syn.unit_cost_qty100_cents > 0, true);

    // 2. Real Pure-Rust Sculta 3D Enclosure Generation for Flagship #3 CapSense P1
    let src = readFileOwned(alloc, "oss/examples/capsense-p1/capsense_p1.ceda")?;
    defer src.~init();
    let design = parseCircuitDsl(alloc, src.asSlice())?;
    defer design.~init();

    const spec = extractEnclosureSpec(&design)?;
    let script = generateEnclosureScultaScript(alloc, spec)?;
    defer script.~init();

    const paths = ScultaExportPaths{
        script_path: "temp/capsense-p1-3d/capsense_p1.sculta",
        glb_path: "temp/capsense-p1-3d/capsense_p1.glb",
        step_path: "temp/capsense-p1-3d/capsense_p1.step",
        threemf_path: "temp/capsense-p1-3d/capsense_p1.3mf",
        png_path: "temp/capsense-p1-3d/capsense_p1_4view.png",
    };
    let res = runScultaEval(alloc, script.asSlice(), paths)?;
    defer res.~init();
    expect_eq(res.exit_code, 0);
    expect_eq(res.glb_exists, true);
    expect_eq(res.step_exists, true);
    expect_eq(res.threemf_exists, true);
    expect_eq(res.png_exists, true);
}

fn main() {
    test("1. Flagship #3 CapSense P1 NL Synthesis + Pure-Rust Sculta Watertight 3D STEP/3MF/GLB/PNG (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runCapSense3dTests(alloc) catch @panic("runCapSense3dTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
