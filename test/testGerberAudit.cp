// test/testGerberAudit.cp
// Verifies Independent RS-274X Gerber & Excellon Drill CAM Integrity Auditor on real KiCad 11 outputs.

import std from "std";
import { test, expect_eq } from "cap:test";
import { exists } from "cap:fs";
import { auditGerberDirectory } from "../src/kicad/gerberAudit.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. Independent RS-274X 4L Gerber & Excellon Drill CAM Audit on Real KiCad 11 Outputs (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        if (exists("temp/capsense-p1-e2e/gerbers/board-F_Cu.gtl")) {
            let rep = auditGerberDirectory(alloc, "temp/capsense-p1-e2e/gerbers")?;
            defer rep.~init();
            expect_eq(rep.cam_pass, true);
            expect_eq(rep.layers_present, 4);
            expect_eq(rep.layers_valid_rs274x, 4);
            expect_eq(rep.edge_cuts_ok, true);
            expect_eq(rep.drill_file_ok, true);
            expect_eq(rep.jlcpcb_free_drill_ok, true);
            expect_eq(rep.job_json_ok, true);
            expect_eq(rep.drill_hit_count >= 50, true);
            let js = rep.toJson(alloc)?;
            defer js.~init();
            expect_eq(has(js.asSlice(), "\"cam_pass\":true"), true);
            let md = rep.toMarkdown(alloc)?;
            defer md.~init();
            expect_eq(has(md.asSlice(), "CAM_GERBER_PASS"), true);
        }

        // Negative guardrail: missing directory must fail CAM cleanly (no crash/leak)
        let bad = auditGerberDirectory(alloc, "temp/nonexistent_gerber_dir_xyz")?;
        defer bad.~init();
        expect_eq(bad.cam_pass, false);
        expect_eq(bad.layers_present, 0);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
