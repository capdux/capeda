// test/testBomCoverage.cp
// Verifies JLCPCB Footprint, 3D STEP Model & Single-Side SMT Coverage across All 4 Flagships.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { auditCedaSmtCoverage } from "../src/mfg/bomCoverage.cp";

test("JLCPCB Footprint, 3D STEP & Single-Side SMT Coverage across All 4 Flagships (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}).init;
    const alloc = gpa.allocator();

    const paths: [4][]const u8 = .{
        "oss/examples/voice-puck-s31/voice_puck_main.ceda",
        "oss/examples/caphost-s76/caphost_s76_carrier.ceda",
        "oss/examples/capsense-p1/capsense_p1.ceda",
        "oss/examples/capdrive-m1/capdrive_m1.ceda",
    };

    let i: usize = 0;
    while (i < 4) : (i += 1) {
        let dsl = readFileOwned(alloc, paths[i]) catch { expect_eq(false, true); return; };
        defer dsl.~init();
        let rep = auditCedaSmtCoverage(alloc, dsl.asSlice()) catch { expect_eq(false, true); return; };
        defer rep.~init();

        expect_eq(rep.total_parts > 15, true);
        expect_eq(rep.coverage_pct, 100);
        expect_eq(rep.single_side_smt_eligible, true);
        expect_eq(rep.step_3d_mapped_parts, rep.total_parts);
        expect_eq(std.mem.eql(u8, rep.verdict, "SMT_COVERAGE_100PCT"), true);

        let js = rep.toJson(alloc) catch { expect_eq(false, true); return; };
        defer js.~init();
        expect_eq(std.mem.indexOf(u8, js.asSlice(), "SMT_COVERAGE_100PCT") != null, true);
        expect_eq(std.mem.indexOf(u8, rep.markdown.asSlice(), "3D STEP Model") != null, true);
    }

    expect_eq(gpa.deinit() == .ok, true);
});
