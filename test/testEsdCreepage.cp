// test/testEsdCreepage.cp
// 60th Test Suite Milestone! Verifies IPC-2221B Voltage Clearance & IEC 61000-4-2 ESD Diode Proximity
// across CapHost S76, CapSense P1 & CapDrive M1 (0 bytes leaked).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { auditCedaEsdCreepage } from "../src/kicad/esdCreepage.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. IPC-2221B Creepage/Clearance & IEC 61000-4-2 ESD Placement Distance across All Flagships (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        let h_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer h_dsl.~init();
        let h_esd = auditCedaEsdCreepage(alloc, h_dsl.asSlice())?;
        defer h_esd.~init();
        expect_eq(h_esd.clearance_pass, true);
        expect_eq(h_esd.esd_diodes >= 1, true);
        expect_eq(h_esd.external_ports >= 2, true);
        let h_js = h_esd.toJson(alloc)?;
        defer h_js.~init();
        expect_eq(has(h_js.asSlice(), "\"clearance_pass\":true"), true);

        let s_dsl = readFileOwned(alloc, "oss/examples/capsense-p1/capsense_p1.ceda")?;
        defer s_dsl.~init();
        let s_esd = auditCedaEsdCreepage(alloc, s_dsl.asSlice())?;
        defer s_esd.~init();
        expect_eq(s_esd.all_pass, true);
        expect_eq(s_esd.esd_diodes >= 2, true);
        let s_md = s_esd.toMarkdown(alloc)?;
        defer s_md.~init();
        expect_eq(has(s_md.asSlice(), "ESD_AND_CREEPAGE_PASS"), true);

        let d_dsl = readFileOwned(alloc, "oss/examples/capdrive-m1/capdrive_m1.ceda")?;
        defer d_dsl.~init();
        let d_esd = auditCedaEsdCreepage(alloc, d_dsl.asSlice())?;
        defer d_esd.~init();
        expect_eq(d_esd.all_pass, true);
        expect_eq(d_esd.esd_diodes >= 2, true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
