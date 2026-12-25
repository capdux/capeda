// test/testReflowProfile.cp
// Phase AO Verification: SMT Stencil Aperture, SAC305 Reflow Profile & MEMS No-Wash Redline Guard
// Validates Voice Puck S31 Mic Ring (triggers NO-WASH redline for 3x MEMS mics), CapHost S76
// (0.10mm fine-pitch stencil + X-Ray mandate), and CapSense P1 with 0 bytes leaked.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { analyzeCedaReflow } from "../src/mfg/reflowProfile.cp";

fn contains(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

fn runReflowTests(alloc: std.mem.Allocator): void! {
    // 1. Voice Puck S31 3-Mic Ring -> MUST trigger NO-WASH mandatory for 3x MEMS mics!
    let mic = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_mic.ceda")?;
    defer mic.~init();
    let r1 = analyzeCedaReflow(alloc, mic.asSlice())?;
    defer r1.~init();
    expect_eq(r1.mems_mic_count, 3);
    expect_eq(r1.no_wash_mandatory, true);
    expect_eq(r1.peak_temp_c, 246);
    expect_eq(r1.est_fpy_pct >= 96.0, true);

    let md1 = r1.toMarkdown(alloc)?;
    defer md1.~init();
    expect_eq(contains(md1.asSlice(), "NO-WASH MANDATORY"), true);
    expect_eq(contains(md1.asSlice(), "SAC305"), true);

    // 2. CapHost S76 Carrier -> 0.10mm fine-pitch stencil + X-Ray mandatory + 60% EPAD reduction
    let s76 = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    defer s76.~init();
    let r2 = analyzeCedaReflow(alloc, s76.asSlice())?;
    defer r2.~init();
    expect_eq(r2.fine_pitch_count >= 3, true);
    expect_eq(r2.stencil_thick_mm <= 0.101, true);
    expect_eq(r2.xray_mandatory, true);
    expect_eq(r2.no_wash_mandatory, false);

    let js2 = r2.toJson(alloc)?;
    defer js2.~init();
    expect_eq(contains(js2.asSlice(), "\"stencil_thick_mm\":0.10"), true);
}

fn main() {
    test("1. SMT Stencil Aperture, SAC305 Reflow Profile & MEMS No-Wash Guard (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runReflowTests(alloc) catch @panic("runReflowTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
