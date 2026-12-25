// test/testReliability.cp
// Phase AH Verification: Telcordia SR-332 FIT & Arrhenius Thermal-Accelerated MTBF Predictor
// Validates both Voice Puck S31 and CapHost S76 achieve >= 100,000 hr industrial 24/7 MTBF at 25°C,
// verifies physical Arrhenius thermal acceleration (40°C FIT > 25°C FIT, 40°C MTBF < 25°C MTBF),
// and checks 3-year Group Buy warranty spare reserve calculation with 0 bytes leaked.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { analyzeCedaReliability } from "../src/kicad/reliability.cp";

fn contains(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

fn runReliabilityTests(alloc: std.mem.Allocator): void! {
    // 1. Flagship #1 Voice Puck S31
    let s31 = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
    defer s31.~init();
    let r1 = analyzeCedaReliability(alloc, s31.asSlice())?;
    defer r1.~init();
    expect_eq(r1.grade_pass, true);
    expect_eq(r1.mtbf_25c_hours >= 100000, true);
    expect_eq(r1.total_fit_40c > r1.total_fit_25c, true);
    expect_eq(r1.mtbf_40c_hours < r1.mtbf_25c_hours, true);
    expect_eq(r1.warranty_3yr_reserve_pct >= 2.0, true);

    let md1 = r1.toMarkdown(alloc)?;
    defer md1.~init();
    expect_eq(contains(md1.asSlice(), "INDUSTRIAL_24X7_READY"), true);
    expect_eq(contains(md1.asSlice(), "Telcordia SR-332"), true);

    let js1 = r1.toJson(alloc)?;
    defer js1.~init();
    expect_eq(contains(js1.asSlice(), "\"grade_pass\":true"), true);

    // 2. Flagship #2 CapHost S76 Pocket (0dBA passive aluminum cooling)
    let s76 = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    defer s76.~init();
    let r2 = analyzeCedaReliability(alloc, s76.asSlice())?;
    defer r2.~init();
    expect_eq(r2.grade_pass, true);
    expect_eq(r2.mtbf_25c_hours >= 100000, true);
    expect_eq(r2.total_fit_40c > r2.total_fit_25c, true);
    expect_eq(r2.mtbf_40c_hours < r2.mtbf_25c_hours, true);
}

fn main() {
    test("1. Telcordia SR-332 FIT & Arrhenius 25C/40C MTBF Reliability Prediction for Both Flagships (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runReliabilityTests(alloc) catch @panic("runReliabilityTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
