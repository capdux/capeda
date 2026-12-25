// test/testSilkAudit.cp
// Verifies Automated PCB Silkscreen, Pin-1 Polarity, Global SMT Fiducial & RefDes Collision Auditor.

import std from "std";
import { test, expect_eq } from "cap:test";
import { exists } from "cap:fs";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { auditCedaSilkscreen, auditKicadPcbSilkscreen } from "../src/kicad/silkAudit.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. PCB Silkscreen, Pin-1 Polarity & SMT Optical Fiducial Audit across Flagships & Real KiCad PCBs (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        let host_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer host_dsl.~init();
        let h_rep = auditCedaSilkscreen(alloc, host_dsl.asSlice())?;
        defer h_rep.~init();
        expect_eq(h_rep.total_footprints >= 50, true);
        expect_eq(h_rep.polarized_parts >= 10, true);
        expect_eq(h_rep.fiducials_required, true);
        expect_eq(h_rep.fiducial_count_recommended, 3);
        expect_eq(h_rep.smt_ready, true);
        let hjs = h_rep.toJson(alloc)?;
        defer hjs.~init();
        expect_eq(has(hjs.asSlice(), "\"smt_ready\":true"), true);

        let sense_dsl = readFileOwned(alloc, "oss/examples/capsense-p1/capsense_p1.ceda")?;
        defer sense_dsl.~init();
        let s_rep = auditCedaSilkscreen(alloc, sense_dsl.asSlice())?;
        defer s_rep.~init();
        expect_eq(s_rep.smt_ready, true);
        let smd = s_rep.toMarkdown(alloc)?;
        defer smd.~init();
        expect_eq(has(smd.asSlice(), "SMT_SILK_PASS"), true);

        if (exists("temp/caphost-s76/carrier/board.kicad_pcb")) {
            let pcb = readFileOwned(alloc, "temp/caphost-s76/carrier/board.kicad_pcb")?;
            defer pcb.~init();
            let k_rep = auditKicadPcbSilkscreen(alloc, pcb.asSlice(), "caphost_s76_real_pcb")?;
            defer k_rep.~init();
            expect_eq(k_rep.total_footprints >= 50, true);
            expect_eq(k_rep.fiducials_required, true);
        }
    }
    expect_eq(gpa.deinit() == .ok, true);
});
