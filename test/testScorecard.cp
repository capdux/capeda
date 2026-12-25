// test/testScorecard.cp
// Verifies the 50th Crown-Jewel MCP Tool: 12-Engine Unified Hardware Readiness Index (HRI 0-1000)
// across ALL 4 Embodied-AI Open-Source Flagships (Voice Puck S31, CapHost S76, CapSense P1, CapDrive M1).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { computeCedaScorecard } from "../src/mfg/scorecard.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. 12-Engine Unified Hardware Readiness Index (HRI 0-1000) DIAMOND Score across All 4 Flagships (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        const paths: [4][]const u8 = .{
            "oss/examples/voice-puck-s31/voice_puck_main.ceda",
            "oss/examples/caphost-s76/caphost_s76_carrier.ceda",
            "oss/examples/capsense-p1/capsense_p1.ceda",
            "oss/examples/capdrive-m1/capdrive_m1.ceda",
        };
        let i: usize = 0;
        while (i < paths.len) : (i += 1) {
            let dsl = readFileOwned(alloc, paths[i])?;
            defer dsl.~init();
            let sc = computeCedaScorecard(alloc, dsl.asSlice())?;
            defer sc.~init();
            expect_eq(sc.engines_passed, 12);
            expect_eq(sc.hri_score_1000 >= 960, true);
            expect_eq(has(sc.tier_badge, "DIAMOND_MASS_PRODUCTION"), true);
            let js = sc.toJson(alloc)?;
            defer js.~init();
            expect_eq(has(js.asSlice(), "\"engines_passed\":12"), true);
        }
    }
    expect_eq(gpa.deinit() == .ok, true);
});
