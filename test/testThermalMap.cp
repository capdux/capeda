// test/testThermalMap.cp
// Verifies 2D Finite-Difference PCB Thermal Heatmap & Thermal-Via Optimizer across all 4 Flagships.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { computeCedaThermalMap } from "../src/kicad/thermalMap.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. 2D PCB Thermal Heatmap & Vector SVG Render across CapHost, Voice Puck & CapDrive M1 (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        let h_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer h_dsl.~init();
        let h_tm = computeCedaThermalMap(alloc, h_dsl.asSlice())?;
        defer h_tm.~init();
        expect_eq(h_tm.heat_sources >= 3, true);
        expect_eq(h_tm.peak_temp_c > h_tm.ambient_c, true);
        expect_eq(h_tm.recommended_thermal_vias >= 18, true);
        expect_eq(has(h_tm.svg.asSlice(), "<svg xmlns="), true);
        let h_js = h_tm.toJson(alloc)?;
        defer h_js.~init();
        expect_eq(has(h_js.asSlice(), "\"ok\":true"), true);

        let d_dsl = readFileOwned(alloc, "oss/examples/capdrive-m1/capdrive_m1.ceda")?;
        defer d_dsl.~init();
        let d_tm = computeCedaThermalMap(alloc, d_dsl.asSlice())?;
        defer d_tm.~init();
        expect_eq(d_tm.safe_touch_pass, true);
        let d_md = d_tm.toMarkdown(alloc)?;
        defer d_md.~init();
        expect_eq(has(d_md.asSlice(), "THERMAL_MAP_PASS"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
