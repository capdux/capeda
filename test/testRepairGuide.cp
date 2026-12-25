// test/testRepairGuide.cp
// Verifies Right-to-Repair & Field-Service Troubleshooting Manual Generator across Flagships.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateCedaRepairGuide } from "../src/mfg/repairGuide.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. Right-to-Repair & Field-Service Manual across CapHost, Voice Puck Mic Ring & CapDrive M1 (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        let h_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer h_dsl.~init();
        let h_rg = generateCedaRepairGuide(alloc, h_dsl.asSlice())?;
        defer h_rg.~init();
        expect_eq(h_rg.repairability_score_10, 10);
        expect_eq(h_rg.field_replaceable_skus >= 10, true);
        expect_eq(has(h_rg.markdown.asSlice(), "Fault-Tree Quick Diagnostics"), true);
        let h_js = h_rg.toJson(alloc)?;
        defer h_js.~init();
        expect_eq(has(h_js.asSlice(), "\"repairability_score_10\":10"), true);

        let m_dsl = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_mic.ceda")?;
        defer m_dsl.~init();
        let m_rg = generateCedaRepairGuide(alloc, m_dsl.asSlice())?;
        defer m_rg.~init();
        expect_eq(m_rg.has_mems_caution, true);
        expect_eq(has(m_rg.markdown.asSlice(), "DO NOT use IPA"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
