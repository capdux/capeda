// test/testDossier.cp
// Phase AQ Milestone Verification (45th Test Suite & 30th MCP Tool!):
// Orchestrates 8 deterministic hardware engines in a single <15ms Executive Hardware Dossier
// across all 3 Flagship Open-Source Hardware Platforms (Voice Puck S31, CapHost S76, CapSense P1)
// with 0 bytes leaked.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateCedaExecutiveDossier } from "../src/mfg/dossier.cp";

fn contains(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

fn checkFlagship(alloc: std.mem.Allocator, path: []const u8): void! {
    let raw = readFileOwned(alloc, path)?;
    defer raw.~init();
    let d = generateCedaExecutiveDossier(alloc, raw.asSlice())?;
    defer d.~init();
    expect_eq(d.all_gates_green, true);
    expect_eq(d.blocks_ok, true);
    expect_eq(d.thermal_ok, true);
    expect_eq(d.pdn_ok, true);
    expect_eq(d.bom_ok, true);
    expect_eq(d.mtbf_ok, true);
    expect_eq(d.mtbf_25c_years >= 11.4, true);
    expect_eq(d.pcba_qty100_cny > 10.0, true);

    let md = d.toMarkdown(alloc)?;
    defer md.~init();
    expect_eq(contains(md.asSlice(), "GO_FOR_PILOT_AND_GROUPBUY"), true);

    let js = d.toJson(alloc)?;
    defer js.~init();
    expect_eq(contains(js.asSlice(), "\"all_gates_green\":true"), true);
}

fn main() {
    test("1. Executive Hardware Dossier (8 Engines Orchestrated) Passes All 3 Flagships (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        checkFlagship(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda") catch @panic("S31 dossier failed");
        checkFlagship(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda") catch @panic("S76 dossier failed");
        checkFlagship(alloc, "oss/examples/capsense-p1/capsense_p1.ceda") catch @panic("P1 dossier failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
