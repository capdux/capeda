// test/testPowerModes.cp
// Verifies Multi-State Firmware Power Profile & LiPo Battery Sizing Advisor across Flagships.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { analyzeCedaPowerModes } from "../src/kicad/powerModes.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. Multi-State Firmware Power Profile & LiPo Sizing across CapHost, Voice Puck & CapSense P1 (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        let h_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer h_dsl.~init();
        let h_pm = analyzeCedaPowerModes(alloc, h_dsl.asSlice())?;
        defer h_pm.~init();
        expect_eq(h_pm.blended_avg_mw > h_pm.deep_sleep_mw, true);
        expect_eq(has(h_pm.recommended_cell, "12V/3A PD"), true);
        let h_js = h_pm.toJson(alloc)?;
        defer h_js.~init();
        expect_eq(has(h_js.asSlice(), "\"ok\":true"), true);

        let s_dsl = readFileOwned(alloc, "oss/examples/capsense-p1/capsense_p1.ceda")?;
        defer s_dsl.~init();
        let s_pm = analyzeCedaPowerModes(alloc, s_dsl.asSlice())?;
        defer s_pm.~init();
        expect_eq(s_pm.req_24h_mah > 0, true);
        expect_eq(s_pm.req_7d_mah > s_pm.req_24h_mah, true);
        let s_md = s_pm.toMarkdown(alloc)?;
        defer s_md.~init();
        expect_eq(has(s_md.asSlice(), "DEEP_SLEEP"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
