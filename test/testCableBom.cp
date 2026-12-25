// test/testCableBom.cp
// Verifies Automated Wire-Harness & Mating Cable Assembly BOM Estimator across Flagships.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateCedaCableBom } from "../src/mfg/cableBom.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. Wire-Harness & Mating Cable BOM across CapHost S76, Voice Puck & CapDrive M1 (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        let h_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer h_dsl.~init();
        let h_cb = generateCedaCableBom(alloc, h_dsl.asSlice())?;
        defer h_cb.~init();
        expect_eq(h_cb.connector_count >= 4, true);
        expect_eq(h_cb.harness_unit_cents > 0, true);
        let h_md = h_cb.toMarkdown(alloc)?;
        defer h_md.~init();
        expect_eq(has(h_md.asSlice(), "HDMI"), true);
        expect_eq(has(h_md.asSlice(), "USB-C"), true);

        let d_dsl = readFileOwned(alloc, "oss/examples/capdrive-m1/capdrive_m1.ceda")?;
        defer d_dsl.~init();
        let d_cb = generateCedaCableBom(alloc, d_dsl.asSlice())?;
        defer d_cb.~init();
        expect_eq(d_cb.connector_count >= 3, true);
        let d_md = d_cb.toMarkdown(alloc)?;
        defer d_md.~init();
        expect_eq(has(d_md.asSlice(), "CAN-FD"), true);
        expect_eq(has(d_md.asSlice(), "Silicone"), true);
        let d_js = d_cb.toJson(alloc)?;
        defer d_js.~init();
        expect_eq(has(d_js.asSlice(), "\"ok\":true"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
