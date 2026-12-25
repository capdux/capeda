// test/testFixture.cp
// Phase AF Verification: Production ICT Bed-of-Nails Pogo-Pin & Automated FCT Test Fixture Planner
// Validates Voice Puck S31 and CapHost S76 test point synthesis, power/flash/bus probe coverage,
// FCT cycle time, and CNC jig NRE amortization with 0 bytes leaked.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateCedaTestFixture } from "../src/mfg/testFixture.cp";

fn contains(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

fn runFixtureTests(alloc: std.mem.Allocator): void! {
    // 1. Flagship #1 Voice Puck S31 Main
    let s31 = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
    defer s31.~init();
    let f1 = generateCedaTestFixture(alloc, s31.asSlice())?;
    defer f1.~init();
    expect_eq(f1.probe_count >= 10, true);
    expect_eq(f1.power_probes >= 3, true);
    expect_eq(f1.coverage_pct >= 50, true);
    expect_eq(f1.jig_nre_cny >= 700, true);

    let md1 = f1.toMarkdown(alloc)?;
    defer md1.~init();
    expect_eq(contains(md1.asSlice(), "Bed-of-Nails Pogo-Pin"), true);
    expect_eq(contains(md1.asSlice(), "TP1"), true);
    expect_eq(contains(md1.asSlice(), "P75-B1 Crown"), true);

    let js1 = f1.toJson(alloc)?;
    defer js1.~init();
    expect_eq(contains(js1.asSlice(), "\"min_pitch_mm\":2.54"), true);

    // 2. Flagship #2 CapHost S76 Carrier
    let s76 = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    defer s76.~init();
    let f2 = generateCedaTestFixture(alloc, s76.asSlice())?;
    defer f2.~init();
    expect_eq(f2.probe_count >= 20, true);
    expect_eq(f2.power_probes >= 5, true);
    expect_eq(f2.bus_probes >= 10, true);
    expect_eq(f2.fct_cycle_sec >= 20, true);
}

fn main() {
    test("1. Production ICT Bed-of-Nails & FCT Test Fixture Planner for Both Flagships (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runFixtureTests(alloc) catch @panic("runFixtureTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
