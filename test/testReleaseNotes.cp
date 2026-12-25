// test/testReleaseNotes.cp
// Verifies Publication-Ready Open-Source Hardware Release Notes Generator across Flagships.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateCedaReleaseNotes } from "../src/mfg/releaseNotes.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. Publication-Ready Hardware Release Notes Generator across CapHost & CapDrive M1 (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        let h_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer h_dsl.~init();
        let h_rn = generateCedaReleaseNotes(alloc, h_dsl.asSlice(), "v1.6.0")?;
        defer h_rn.~init();
        expect_eq(h_rn.turnkey_qty100_cny > 300.0, true);
        expect_eq(has(h_rn.markdown.asSlice(), "# Hardware Release `v1.6.0`"), true);
        expect_eq(has(h_rn.markdown.asSlice(), "capeda verify-bundle"), true);
        let h_js = h_rn.toJson(alloc)?;
        defer h_js.~init();
        expect_eq(has(h_js.asSlice(), "\"tag\":\"v1.6.0\""), true);

        let d_dsl = readFileOwned(alloc, "oss/examples/capdrive-m1/capdrive_m1.ceda")?;
        defer d_dsl.~init();
        let d_rn = generateCedaReleaseNotes(alloc, d_dsl.asSlice(), "v1.0.0")?;
        defer d_rn.~init();
        expect_eq(d_rn.turnkey_qty100_cny < 100.0, true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
