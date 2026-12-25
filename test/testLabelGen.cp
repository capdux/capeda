// test/testLabelGen.cp
// Verifies CNC Bottom-Housing Laser-Engraving SVG & Serial/QR Batch CSV Generator across Flagships.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateCedaLabels } from "../src/mfg/labelGen.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. Factory CNC Laser-Engraving SVG & Serial/QR Batch CSV across CapHost & CapDrive M1 (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        let h_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer h_dsl.~init();
        let h_lb = generateCedaLabels(alloc, h_dsl.asSlice(), 25)?;
        defer h_lb.~init();
        expect_eq(h_lb.batch_count, 25);
        expect_eq(has(h_lb.laser_svg.asSlice(), "CAP-HS76-2026-0001"), true);
        expect_eq(has(h_lb.laser_svg.asSlice(), "CERN-OHL-W-2.0"), true);
        expect_eq(has(h_lb.serials_csv.asSlice(), "CAP-HS76-2026-0025"), true);
        let h_js = h_lb.toJson(alloc)?;
        defer h_js.~init();
        expect_eq(has(h_js.asSlice(), "\"batch_count\":25"), true);

        let d_dsl = readFileOwned(alloc, "oss/examples/capdrive-m1/capdrive_m1.ceda")?;
        defer d_dsl.~init();
        let d_lb = generateCedaLabels(alloc, d_dsl.asSlice(), 10)?;
        defer d_lb.~init();
        expect_eq(has(d_lb.serials_csv.asSlice(), "CAP-DM01-2026-0010"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
