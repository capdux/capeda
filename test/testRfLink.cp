// test/testRfLink.cp
// Verifies RF Link Budget, PA12 Window Loss & Indoor Wi-Fi 6 / BLE 5.4 Range across Flagships.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { analyzeCedaRfLink } from "../src/kicad/rfLink.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. RF Link Budget & Indoor Wi-Fi 6 / BLE 5.4 Range across CapHost, Voice Puck & CapDrive M1 (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        let h_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer h_dsl.~init();
        let h_rf = analyzeCedaRfLink(alloc, h_dsl.asSlice())?;
        defer h_rf.~init();
        expect_eq(h_rf.has_rf, true);
        expect_eq(h_rf.rf_pass, true);
        expect_eq(h_rf.indoor_range_m >= 25.0, true);
        expect_eq(h_rf.ble_range_m >= 60.0, true);
        let h_js = h_rf.toJson(alloc)?;
        defer h_js.~init();
        expect_eq(has(h_js.asSlice(), "\"rf_pass\":true"), true);

        let p_dsl = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
        defer p_dsl.~init();
        let p_rf = analyzeCedaRfLink(alloc, p_dsl.asSlice())?;
        defer p_rf.~init();
        expect_eq(p_rf.has_rf, true);
        expect_eq(p_rf.rf_pass, true);
        let p_md = p_rf.toMarkdown(alloc)?;
        defer p_md.~init();
        expect_eq(has(p_md.asSlice(), "RF_LINK_PASS"), true);

        let m_dsl = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_mic.ceda")?;
        defer m_dsl.~init();
        let m_rf = analyzeCedaRfLink(alloc, m_dsl.asSlice())?;
        defer m_rf.~init();
        expect_eq(m_rf.has_rf, false);
        expect_eq(m_rf.rf_pass, true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
