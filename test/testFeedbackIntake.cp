// test/testFeedbackIntake.cp
// Verifies the standardized 4-Part HumanFixPackage upload ingestion pipeline on a desktop KiCad fix
// where a human hardware engineer eliminates 90-degree corners, widens power rails & adds GND zone.

import std from "std";
import { test, expect_eq } from "cap:test";
import { RuleSeverity } from "../src/rules/catalog.cp";
import { HumanFixPackage, ingestHumanFixPackage } from "../src/rules/feedbackIntake.cp";

test("HumanFixPackage 4-Part Upload Ingestion Absorbs Desktop KiCad 90-Deg & Power Fixes (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}).init;
    const alloc = gpa.allocator();

    {
        const bad_pcb =
            "(kicad_pcb (version 20240108) (net 1 \"GND\") (net 2 \"5V\")\n" ++
            "  (segment (start 10.0 10.0) (end 20.0 10.0) (width 0.15) (layer \"F.Cu\") (net 2))\n" ++
            "  (segment (start 20.0 10.0) (end 20.0 20.0) (width 0.15) (layer \"F.Cu\") (net 2))\n" ++
            ")\n";

        const expert_fixed_pcb =
            "(kicad_pcb (version 20240108) (net 1 \"GND\") (net 2 \"5V\")\n" ++
            "  (segment (start 10.0 10.0) (end 18.0 10.0) (width 0.60) (layer \"F.Cu\") (net 2))\n" ++
            "  (segment (start 18.0 10.0) (end 20.0 12.0) (width 0.60) (layer \"F.Cu\") (net 2))\n" ++
            "  (segment (start 20.0 12.0) (end 20.0 20.0) (width 0.60) (layer \"F.Cu\") (net 2))\n" ++
            "  (via (at 12.0 10.0) (size 0.60) (drill 0.30) (layers \"F.Cu\" \"B.Cu\") (net 1))\n" ++
            "  (via (at 14.0 10.0) (size 0.60) (drill 0.30) (layers \"F.Cu\" \"B.Cu\") (net 1))\n" ++
            "  (via (at 16.0 10.0) (size 0.60) (drill 0.30) (layers \"F.Cu\" \"B.Cu\") (net 1))\n" ++
            "  (via (at 18.0 10.0) (size 0.60) (drill 0.30) (layers \"F.Cu\" \"B.Cu\") (net 1))\n" ++
            "  (zone (net 1) (net_name \"GND\") (layer \"In1.Cu\"))\n" ++
            ")\n";

        const pkg = HumanFixPackage{
            reviewer_id: "senior_ee_zhang",
            project_name: "esp32_custom_v1",
            domain: "ROUTING_GEOMETRY",
            severity: RuleSeverity.HighFunctional,
            custom_rule_id: "HLR-EXPERT-ZHANG-01",
            custom_predicate: "forbid_90deg_corners",
            symptom: "Replaced 90-deg 5V corner with 45-deg chamfer & 0.60mm copper trace",
            fix_action: "Always route 5V at >=0.60mm with 45-deg chamfers + In1.Cu GND pour",
            before_content: bad_pcb,
            after_content: expert_fixed_pcb,
            is_kicad_pcb: true,
            hw_verified: true,
        };

        const tmp_bank = "temp/test_intake_bank.jsonl";
        let rec = ingestHumanFixPackage(alloc, pkg, tmp_bank) catch {
            expect_eq(false, true);
            return;
        };
        defer rec.~init();

        expect_eq(rec.geom_90deg_eliminated >= 1, true);
        expect_eq(rec.auto_diff_rules_added >= 3, true);
        expect_eq(rec.explicit_rule_added, true);
        expect_eq(rec.promoted_to_mandatory, true);
        expect_eq(rec.total_bank_rules >= 4, true);

        let js = rec.toJson(alloc) catch { expect_eq(false, true); return; };
        defer js.~init();
        expect_eq(std.mem.indexOf(u8, js.asSlice(), "\"promoted_to_mandatory\":true") != null, true);
        expect_eq(std.mem.indexOf(u8, rec.receipt_md.asSlice(), "MANDATORY_GATE") != null, true);
    }

    expect_eq(gpa.deinit() == .ok, true);
});
