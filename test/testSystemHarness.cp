// test/testSystemHarness.cp
// Phase AG Verification: Multi-Board System Harness & Pin-to-Pin FPC Interconnect Auditor
// 1) Verifies Flagship #1 Voice Puck S31 Mainboard <-> Top 3-Mic Ring Board:
//    exact 12/12 pin-to-pin continuity, 0.00mm XY connector concentricity, 4/12 (33%) GND shielding.
// 2) Negative Guardrail: Mismatching boards without a mating FPC connector MUST fail cleanly (0 leaks).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { auditCedaSystemHarness } from "../src/dsl/systemHarness.cp";

fn contains(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

fn runHarnessTests(alloc: std.mem.Allocator): void! {
    let main_dsl = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
    defer main_dsl.~init();
    let mic_dsl = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_mic.ceda")?;
    defer mic_dsl.~init();
    let host_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    defer host_dsl.~init();

    // 1. Positive: Voice Puck S31 Dual-Board 12-Pin Shielded FPC Harness
    let rep = auditCedaSystemHarness(alloc, main_dsl.asSlice(), mic_dsl.asSlice())?;
    defer rep.~init();
    expect_eq(rep.has_mating_connector, true);
    expect_eq(rep.all_pass, true);
    expect_eq(rep.total_pins, 12);
    expect_eq(rep.matched_pins, 12);
    expect_eq(rep.mismatched_pins, 0);
    expect_eq(rep.gnd_pins, 4);
    expect_eq(rep.gnd_shield_pct, 33);
    expect_eq(rep.xy_aligned, true);
    expect_eq(rep.xy_offset_mm < 0.01, true);

    let md = rep.toMarkdown(alloc)?;
    defer md.~init();
    expect_eq(contains(md.asSlice(), "HARNESS_VERIFIED"), true);
    expect_eq(contains(md.asSlice(), "MIC1_IN"), true);
    expect_eq(contains(md.asSlice(), "C2856800"), true);

    let js = rep.toJson(alloc)?;
    defer js.~init();
    expect_eq(contains(js.asSlice(), "\"matched_pins\":12"), true);

    // 2. Negative Guardrail: Incompatible boards (Voice Puck Main vs CapHost S76) -> reject cleanly
    let bad = auditCedaSystemHarness(alloc, main_dsl.asSlice(), host_dsl.asSlice())?;
    defer bad.~init();
    expect_eq(bad.has_mating_connector, false);
    expect_eq(bad.all_pass, false);
}

fn main() {
    test("1. Multi-Board 12-Pin Shielded FPC Pin-to-Pin & XY Concentricity Harness Audit (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runHarnessTests(alloc) catch @panic("runHarnessTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
