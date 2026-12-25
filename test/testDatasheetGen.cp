// test/testDatasheetGen.cp
// Verifies Publication-Grade Hardware Datasheet generation across all 3 Flagships (0 leaks).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateCedaDatasheet } from "../src/mfg/datasheetGen.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. Automated Publication-Grade Hardware Datasheet Generator across All 3 Flagships (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        let h_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer h_dsl.~init();
        let h_ds = generateCedaDatasheet(alloc, h_dsl.asSlice())?;
        defer h_ds.~init();
        expect_eq(h_ds.all_physics_pass, true);
        expect_eq(h_ds.component_count >= 50, true);
        expect_eq(has(h_ds.markdown.asSlice(), "# Hardware Product Datasheet"), true);
        expect_eq(has(h_ds.markdown.asSlice(), "IEC 62368-1"), true);
        expect_eq(has(h_ds.markdown.asSlice(), "Telcordia SR-332"), true);
        let h_js = h_ds.toJson(alloc)?;
        defer h_js.~init();
        expect_eq(has(h_js.asSlice(), "\"all_physics_pass\":true"), true);

        let p_dsl = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
        defer p_dsl.~init();
        let p_ds = generateCedaDatasheet(alloc, p_dsl.asSlice())?;
        defer p_ds.~init();
        expect_eq(p_ds.all_physics_pass, true);
        expect_eq(has(p_ds.markdown.asSlice(), "Circular"), true);

        let s_dsl = readFileOwned(alloc, "oss/examples/capsense-p1/capsense_p1.ceda")?;
        defer s_dsl.~init();
        let s_ds = generateCedaDatasheet(alloc, s_dsl.asSlice())?;
        defer s_ds.~init();
        expect_eq(s_ds.all_physics_pass, true);
        expect_eq(has(s_ds.markdown.asSlice(), "PIN_RS485_DE"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
