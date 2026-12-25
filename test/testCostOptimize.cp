// test/testCostOptimize.cp
// Verifies Automated BOM, SMT Feeder-Fee & Panelization Cost-Down Optimizer across Flagships.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { analyzeCedaCostOpt } from "../src/mfg/costOptimize.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. Automated BOM, SMT Feeder & Volume Cost-Down Optimizer across CapHost & CapDrive M1 (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        let h_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer h_dsl.~init();
        let h_co = analyzeCedaCostOpt(alloc, h_dsl.asSlice())?;
        defer h_co.~init();
        expect_eq(h_co.qty100_unit_cny < h_co.qty5_unit_cny, true);
        expect_eq(h_co.max_volume_savings_pct >= 15, true);
        let h_js = h_co.toJson(alloc)?;
        defer h_js.~init();
        expect_eq(has(h_js.asSlice(), "\"ok\":true"), true);

        let d_dsl = readFileOwned(alloc, "oss/examples/capdrive-m1/capdrive_m1.ceda")?;
        defer d_dsl.~init();
        let d_co = analyzeCedaCostOpt(alloc, d_dsl.asSlice())?;
        defer d_co.~init();
        expect_eq(d_co.panel_boards >= 9, true);
        let d_md = d_co.toMarkdown(alloc)?;
        defer d_md.~init();
        expect_eq(has(d_md.asSlice(), "Cost-Down Playbook"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
