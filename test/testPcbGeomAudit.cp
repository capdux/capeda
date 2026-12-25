// test/testPcbGeomAudit.cp
// Verifies Deep Physical KiCad Copper Geometry Auditor (`GEO-001` 90-degree detector,
// `GEO-005` acute acid-trap detector, `GEO-006` 5-mil width & `GEO-004` via drill/annular ring).

import std from "std";
import { test, expect_eq } from "cap:test";
import { exists } from "cap:fs";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { auditKicadPcbGeometry } from "../src/rules/pcbGeometryAudit.cp";

test("Deep KiCad Copper Geometry Auditor Catches 90-Deg/Acid-Trap/Sub-5mil & Passes 45-Deg Boards (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}).init;
    const alloc = gpa.allocator();

    {
        // 1. Clean 45-degree chamfered PCB passes 100%
        const good_45_pcb =
            "(kicad_pcb (version 20240108)\n" ++
            "  (segment (start 10.0 10.0) (end 20.0 10.0) (width 0.25) (layer \"F.Cu\") (net 1))\n" ++
            "  (segment (start 20.0 10.0) (end 22.0 12.0) (width 0.25) (layer \"F.Cu\") (net 1))\n" ++
            "  (segment (start 22.0 12.0) (end 22.0 20.0) (width 0.25) (layer \"F.Cu\") (net 1))\n" ++
            "  (via (at 22.0 20.0) (size 0.60) (drill 0.30) (layers \"F.Cu\" \"B.Cu\") (net 1))\n" ++
            ")\n";
        let g = auditKicadPcbGeometry(alloc, good_45_pcb, "clean_45") catch { expect_eq(false, true); return; };
        defer g.~init();
        expect_eq(g.free_90deg_corners, 0);
        expect_eq(g.acute_acid_traps, 0);
        expect_eq(g.sub_5mil_traces, 0);
        expect_eq(g.sub_020_drills, 0);
        expect_eq(g.weak_annular_rings, 0);
        expect_eq(g.geom_pass, true);

        // 2. Flawed PCB with 90-deg corner, acute acid trap, 0.08mm sub-5mil trace & tiny 0.15mm drill!
        const bad_pcb =
            "(kicad_pcb (version 20240108)\n" ++
            "  (segment (start 10.0 10.0) (end 20.0 10.0) (width 0.25) (layer \"F.Cu\") (net 1))\n" ++
            "  (segment (start 20.0 10.0) (end 20.0 20.0) (width 0.08) (layer \"F.Cu\") (net 1))\n" ++
            "  (segment (start 20.0 20.0) (end 18.0 10.0) (width 0.20) (layer \"F.Cu\") (net 1))\n" ++
            "  (via (at 10.0 10.0) (size 0.28) (drill 0.15) (layers \"F.Cu\" \"B.Cu\") (net 1))\n" ++
            ")\n";
        let b = auditKicadPcbGeometry(alloc, bad_pcb, "flawed_90") catch { expect_eq(false, true); return; };
        defer b.~init();
        expect_eq(b.free_90deg_corners >= 1, true);
        expect_eq(b.acute_acid_traps >= 1, true);
        expect_eq(b.sub_5mil_traces >= 1, true);
        expect_eq(b.sub_020_drills >= 1, true);
        expect_eq(b.weak_annular_rings >= 1, true);
        expect_eq(b.geom_pass, false);

        // 3. Real KiCad 11 CapHost S76 board passes with 0 sub-5mil, 0 sub-0.20mm drills, 0 weak annular rings!
        if (exists("temp/caphost-s76/carrier/board.kicad_pcb")) {
            let real_pcb = readFileOwned(alloc, "temp/caphost-s76/carrier/board.kicad_pcb") catch { expect_eq(false, true); return; };
            defer real_pcb.~init();
            let r = auditKicadPcbGeometry(alloc, real_pcb.asSlice(), "caphost_s76") catch { expect_eq(false, true); return; };
            defer r.~init();
            expect_eq(r.total_segments > 1000, true);
            expect_eq(r.total_vias > 200, true);
            expect_eq(r.sub_5mil_traces, 0);
            expect_eq(r.sub_020_drills, 0);
            expect_eq(r.weak_annular_rings, 0);
        }
    }

    expect_eq(gpa.deinit() == .ok, true);
});
