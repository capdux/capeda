// test/testKitFinance.cp
// Verifies 5-Layer Turnkey Hardware Unit Economics & Group-Buy Break-Even P&L across all Flagships.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { computeCedaKitFinance } from "../src/mfg/kitFinance.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. 5-Layer Turnkey Hardware Unit Economics & Group-Buy Break-Even P&L across Flagships (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        let h_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer h_dsl.~init();
        let h_kf = computeCedaKitFinance(alloc, h_dsl.asSlice())?;
        defer h_kf.~init();
        expect_eq(h_kf.cogs_qty500_cny < h_kf.cogs_qty100_cny, true);
        expect_eq(h_kf.cogs_qty100_cny < h_kf.cogs_qty20_cny, true);
        expect_eq(h_kf.groupbuy_msrp_cny > h_kf.cogs_qty100_cny, true);
        expect_eq(h_kf.breakeven_units >= 1, true);
        let h_js = h_kf.toJson(alloc)?;
        defer h_js.~init();
        expect_eq(has(h_js.asSlice(), "\"ok\":true"), true);

        let d_dsl = readFileOwned(alloc, "oss/examples/capdrive-m1/capdrive_m1.ceda")?;
        defer d_dsl.~init();
        let d_kf = computeCedaKitFinance(alloc, d_dsl.asSlice())?;
        defer d_kf.~init();
        expect_eq(d_kf.cogs_qty100_cny < 120.0, true);
        expect_eq(has(d_kf.markdown.asSlice(), "Total Landed COGS"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
