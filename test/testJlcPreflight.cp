// test/testJlcPreflight.cp
// Verifies JLCPCB 1-Click Upload Factory EQ Pre-Flight Validator on a real turnkey bundle.

import std from "std";
import { test, expect_eq } from "cap:test";
import { packageCedaTurnkey } from "../src/mfg/packager.cp";
import { preflightJlcpcbBundle } from "../src/mfg/jlcPreflight.cp";

test("JLCPCB 1-Click Upload Factory EQ Pre-Flight Validator on Real 4L Turnkey Bundle (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}).init;
    const alloc = gpa.allocator();

    {
        const out_dir = "temp/test-jlc-preflight-m1";
        * = packageCedaTurnkey(alloc, "oss/examples/capdrive-m1/capdrive_m1.ceda", out_dir) catch {
            expect_eq(false, true);
            return;
        };

        let rep = preflightJlcpcbBundle(alloc, out_dir) catch {
            expect_eq(false, true);
            return;
        };
        defer rep.~init();

        expect_eq(rep.gerber_cam_pass, true);
        expect_eq(rep.bom_csv_pass, true);
        expect_eq(rep.cpl_csv_pass, true);
        expect_eq(rep.manifest_sha_pass, true);
        expect_eq(rep.firmware_sync_pass, true);
        expect_eq(rep.ibom_present, true);
        expect_eq(rep.checks_passed, 6);
        expect_eq(rep.eq_risk_pct, 0);
        expect_eq(std.mem.eql(u8, rep.verdict, "READY_FOR_JLCPCB_UPLOAD"), true);

        let js = rep.toJson(alloc) catch { expect_eq(false, true); return; };
        defer js.~init();
        expect_eq(std.mem.indexOf(u8, js.asSlice(), "READY_FOR_JLCPCB_UPLOAD") != null, true);

        let md = rep.toMarkdown(alloc) catch { expect_eq(false, true); return; };
        defer md.~init();
        expect_eq(std.mem.indexOf(u8, md.asSlice(), "6 / 6 PASS") != null, true);
    }

    expect_eq(gpa.deinit() == .ok, true);
});
