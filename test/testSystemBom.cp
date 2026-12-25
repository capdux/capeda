// test/testSystemBom.cp
// Verifies Multi-Board System BOM Roll-Up & Unified LCSC Purchase Order across
// Voice Puck S31 (Mainboard + 3-Mic Ring) and Dual-Star Kit (CapHost S76 + Voice Puck S31).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { rollupMultiBoardBom } from "../src/mfg/systemBom.cp";

test("Multi-Board System BOM Roll-Up & Shared LCSC Feeder Deduplication (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}).init;
    const alloc = gpa.allocator();

    {
        let vp_main = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda") catch {
            expect_eq(false, true);
            return;
        };
        defer vp_main.~init();

        let vp_mic = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_mic.ceda") catch {
            expect_eq(false, true);
            return;
        };
        defer vp_mic.~init();

        let ch_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda") catch {
            expect_eq(false, true);
            return;
        };
        defer ch_dsl.~init();

        let r1 = rollupMultiBoardBom(alloc, vp_main.asSlice(), vp_mic.asSlice(), 100) catch {
            expect_eq(false, true);
            return;
        };
        defer r1.~init();

        expect_eq(r1.placements_a > 20, true);
        expect_eq(r1.placements_b > 10, true);
        expect_eq(r1.merged_unique_skus < r1.raw_unique_skus, true);
        expect_eq(r1.shared_skus >= 2, true);
        expect_eq(r1.combined_qty100_cents < r1.combined_qty5_cents, true);
        expect_eq(std.mem.indexOf(u8, r1.csv.asSlice(), "LCSC Part #,Value,Feeder Class") != null, true);

        let js = r1.toJson(alloc) catch { expect_eq(false, true); return; };
        defer js.~init();
        expect_eq(std.mem.indexOf(u8, js.asSlice(), "\"shared_skus\":") != null, true);

        let md = r1.toMarkdown(alloc) catch { expect_eq(false, true); return; };
        defer md.~init();
        expect_eq(std.mem.indexOf(u8, md.asSlice(), "Multi-Board System BOM Roll-Up") != null, true);

        let r2 = rollupMultiBoardBom(alloc, ch_dsl.asSlice(), vp_main.asSlice(), 50) catch {
            expect_eq(false, true);
            return;
        };
        defer r2.~init();

        expect_eq(r2.kit_qty, 50);
        expect_eq(r2.shared_skus >= 3, true);
        expect_eq(r2.combined_qty500_cents < r2.combined_qty100_cents, true);
    }

    expect_eq(gpa.deinit() == .ok, true);
});
