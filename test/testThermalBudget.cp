// test/testThermalBudget.cp
// Verifies Hardware Power-Tree Current Margin & Passive CNC Aluminum Enclosure Thermal Analyzer
// on Flagship #1 (Voice Puck S31) & Flagship #2 (CapHost S76 Pocket 0dBA fanless unibody),
// verifying IEC 62368-1 touch limit (<= 48 C), SoC junction temp (<= 85 C), and regulator margins (0 leaks).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { analyzeCedaThermal } from "../src/kicad/thermalBudget.cp";

fn has(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

test("1. Flagship #2 CapHost S76 Pocket 0dBA Fanless Thermal & Power-Tree Margin Audit (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();
        let dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer dsl.~init();

        let rep = analyzeCedaThermal(alloc, dsl.asSlice(), 25.0)?;
        defer rep.~init();

        // 84x84x28mm CNC aluminum unibody must pass IEC 62368-1 touch (<= 48C), SoC T_j (<= 85C) & 100% power rail margins!
        expect_eq(rep.enclosure_area_cm2 >= 180.0, true);
        expect_eq(rep.typ_total_mw >= 3000, true);
        expect_eq(rep.iec62368_touch_pass, true);
        expect_eq(rep.soc_thermal_pass, true);
        expect_eq(rep.all_rails_pass, true);
        expect_eq(rep.rails.length() >= 2, true);

        let js = rep.toJson(alloc, "caphost_s76_carrier")?;
        defer js.~init();
        expect_eq(has(js.asSlice(), "\"TPS565201 (5A Sync Buck)\""), true);
        expect_eq(has(js.asSlice(), "\"TLV62569 (2A Sync Buck)\""), true);
        expect_eq(has(js.asSlice(), "\"all_rails_pass\":true"), true);
        expect_eq(has(js.asSlice(), "\"iec62368_touch_pass\":true"), true);

        let md = rep.toMarkdown(alloc, "caphost_s76_carrier")?;
        defer md.~init();
        expect_eq(has(md.asSlice(), "Power-Tree & Passive Thermal Audit"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});

test("2. Flagship #1 Voice Puck S31 Ø76mm Aluminum Tube Thermal & Regulator Margin Audit (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();
        let dsl = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
        defer dsl.~init();

        let rep = analyzeCedaThermal(alloc, dsl.asSlice(), 25.0)?;
        defer rep.~init();

        expect_eq(rep.iec62368_touch_pass, true);
        expect_eq(rep.soc_thermal_pass, true);
        expect_eq(rep.all_rails_pass, true);
        expect_eq(rep.est_case_temp_typ_c < 38.0, true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
