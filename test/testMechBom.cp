// test/testMechBom.cp
// Verifies Mechanical Enclosure, CNC Aluminum / PA12 MJF / SLA & Fastener BOM across all 3 Shell Styles.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateCedaMechBom } from "../src/cad3d/mechBom.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. Mechanical Enclosure, CNC/MJF/SLA & Fastener BOM across Circular, Chamfered & Industrial Flagships (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        let h_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer h_dsl.~init();
        let h_mb = generateCedaMechBom(alloc, h_dsl.asSlice())?;
        defer h_mb.~init();
        expect_eq(h_mb.part_count, 7);
        expect_eq(h_mb.qty100_cny < h_mb.qty5_cny, true);
        expect_eq(has(h_mb.markdown.asSlice(), "6061-T6"), true);
        let h_js = h_mb.toJson(alloc)?;
        defer h_js.~init();
        expect_eq(has(h_js.asSlice(), "\"mech_parts\":7"), true);

        let p_dsl = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
        defer p_dsl.~init();
        let p_mb = generateCedaMechBom(alloc, p_dsl.asSlice())?;
        defer p_mb.~init();
        expect_eq(p_mb.part_count, 6);
        expect_eq(has(p_mb.markdown.asSlice(), "6063-T5"), true);

        let d_dsl = readFileOwned(alloc, "oss/examples/capdrive-m1/capdrive_m1.ceda")?;
        defer d_dsl.~init();
        let d_mb = generateCedaMechBom(alloc, d_dsl.asSlice())?;
        defer d_mb.~init();
        expect_eq(d_mb.part_count, 5);
        expect_eq(has(d_mb.markdown.asSlice(), "DIN-Rail"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
