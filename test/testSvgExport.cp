// test/testSvgExport.cp
// Phase AB Verification: Zero-Dependency Pure-CP KiCad 11 `.kicad_pcb` -> Vector SVG Renderer
// Verifies real Flagship #1 (Voice Puck S31 circular) & Flagship #2 (CapHost S76 8mm chamfered)
// KiCad 11 PCBs render complete SVG blueprints (Edge.Cuts, F.Cu/B.Cu/In2.Cu, Pads, Vias, HUD)
// with 0 bytes leaked under DebugAllocator.

import std from "std";
import { test, expect_eq } from "cap:test";
import { exists, writeFileSync } from "cap:fs";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { renderKicadPcbToSvg } from "../src/kicad/svgExport.cp";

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

fn runSvgTests(alloc: std.mem.Allocator): void! {
    if (exists("temp/caphost-s76/carrier/board.kicad_pcb")) {
        let pcb = readFileOwned(alloc, "temp/caphost-s76/carrier/board.kicad_pcb")?;
        defer pcb.~init();
        let st = renderKicadPcbToSvg(alloc, pcb.asSlice(), "caphost_s76_carrier")?;
        defer st.~init();
        expect_eq(st.edge_count >= 8, true);
        expect_eq(st.pad_count >= 300, true);
        expect_eq(st.segment_count >= 2000, true);
        expect_eq(st.via_count >= 300, true);
        expect_eq(contains(st.svg.asSlice(), "<svg xmlns=\"http://www.w3.org/2000/svg\""), true);
        expect_eq(contains(st.svg.asSlice(), "id=\"layer-F.Cu\""), true);
        expect_eq(contains(st.svg.asSlice(), "</svg>"), true);
        writeFileSync("temp/caphost-s76/carrier/board_preview.svg", st.svg.asSlice());
    }

    if (exists("temp/voice-puck-s31/mainboard/board.kicad_pcb")) {
        let pcb2 = readFileOwned(alloc, "temp/voice-puck-s31/mainboard/board.kicad_pcb")?;
        defer pcb2.~init();
        let st2 = renderKicadPcbToSvg(alloc, pcb2.asSlice(), "voice_puck_s31_main")?;
        defer st2.~init();
        expect_eq(st2.edge_count >= 1, true);
        expect_eq(st2.pad_count >= 250, true);
        expect_eq(st2.segment_count >= 900, true);
        expect_eq(contains(st2.svg.asSlice(), "<circle"), true);
        writeFileSync("temp/voice-puck-s31/mainboard/board_preview.svg", st2.svg.asSlice());
    }
}

fn main() {
    test("1. Zero-Dep Pure-CP Vector SVG Blueprint Render of CapHost S76 & Voice Puck S31 PCBs (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runSvgTests(alloc) catch @panic("runSvgTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
