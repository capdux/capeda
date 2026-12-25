// test/testHumanLearner.cp
// Verifies end-to-end Self-Evolution: Human uploads a fixed `.ceda` OR fixed `.kicad_pcb` ->
// CapEDA automatically diffs & distills new pitfall rules -> persists & promotes them in JSONL ->
// Rule Checker immediately enforces the newly learned rules on future boards!

import std from "std";
import { test, expect_eq } from "cap:test";
import { loadLearnedRuleBank, RuleMaturity } from "../src/rules/catalog.cp";
import { learnFromCedaFix, learnFromKicadPcbFix } from "../src/rules/pcbDiffLearner.cp";
import { checkCedaRules } from "../src/rules/ruleChecker.cp";

test("Human-Fix Diff Learner Absorbs .ceda & .kicad_pcb Fixes, Promotes Rules & Blocks Future Mistakes (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}).init;
    const alloc = gpa.allocator();

    {
        const bad_dsl =
            "board \"rookie-iot\" 68 54 2\n" ++
            "use @eda/esp32-s3-core at 34 14\n";

        const human_fixed_dsl =
            "board \"rookie-iot\" 68 54 4\n" ++
            "use @eda/esp32-s3-core at 34 14\n" ++
            "use @eda/typec-lipo-charger at 34 49\n" ++
            "gpio PIN_STATUS_LED 2 STATUS_LED\n" ++
            "constraint diff_pair USB_DP USB_DM 90.0\n";

        const tmp_bank = "temp/test_learned_rules_evolve.jsonl";

        // 1st human review submission (not yet hw-verified -> CANDIDATE)
        let r1 = learnFromCedaFix(alloc, bad_dsl, human_fixed_dsl, "Upgraded 2L->4L, added power/USB-C charger block, diff_pair & GPIO binding", false, tmp_bank) catch {
            expect_eq(false, true);
            return;
        };
        defer r1.~init();
        expect_eq(r1.rules_extracted >= 4, true);

        // 2nd human review submission on same pitfall -> auto-promotes hit_count & maturity!
        let r2 = learnFromCedaFix(alloc, bad_dsl, human_fixed_dsl, "Confirmed on 5 prototype units", true, tmp_bank) catch {
            expect_eq(false, true);
            return;
        };
        defer r2.~init();
        expect_eq(r2.total_bank_rules >= 4, true);

        let bank = loadLearnedRuleBank(alloc, tmp_bank) catch { expect_eq(false, true); return; };
        defer bank.~init();
        expect_eq(bank.rules.length() >= 4, true);
        const first_rule = bank.rules.get(0) ?? return;
        expect_eq(first_rule.hit_count >= 2, true);
        expect_eq(first_rule.maturity == RuleMaturity.MandatoryGate, true);

        // Future bad board is now caught by BOTH Golden-36 AND the newly absorbed human-learned rules!
        let audit = checkCedaRules(alloc, bad_dsl, tmp_bank) catch { expect_eq(false, true); return; };
        defer audit.~init();
        expect_eq(audit.learned_rules_evaluated >= 4, true);
        expect_eq(audit.hasRuleViolation("HLR-AUTO-4L"), true);
        expect_eq(audit.hasRuleViolation("HLR-AUTO-PWR"), true);

        // KiCad .kicad_pcb physical diff learning (human added solid In1.Cu GND zone + stitching vias)
        const pcb_before =
            "(kicad_pcb (version 20240108) (net 1 \"GND\") (net 2 \"5V\")\n" ++
            "  (segment (start 10 10) (end 20 10) (width 0.15) (layer \"F.Cu\") (net 2))\n)\n";
        const pcb_after =
            "(kicad_pcb (version 20240108) (net 1 \"GND\") (net 2 \"5V\")\n" ++
            "  (segment (start 10 10) (end 20 10) (width 0.60) (layer \"F.Cu\") (net 2))\n" ++
            "  (via (at 10 10) (size 0.6) (drill 0.3) (layers \"F.Cu\" \"B.Cu\") (net 1))\n" ++
            "  (via (at 12 10) (size 0.6) (drill 0.3) (layers \"F.Cu\" \"B.Cu\") (net 1))\n" ++
            "  (via (at 14 10) (size 0.6) (drill 0.3) (layers \"F.Cu\" \"B.Cu\") (net 1))\n" ++
            "  (via (at 16 10) (size 0.6) (drill 0.3) (layers \"F.Cu\" \"B.Cu\") (net 1))\n" ++
            "  (via (at 18 10) (size 0.6) (drill 0.3) (layers \"F.Cu\" \"B.Cu\") (net 1))\n" ++
            "  (zone (net 1) (net_name \"GND\") (layer \"In1.Cu\"))\n)\n";

        let pr = learnFromKicadPcbFix(alloc, pcb_before, pcb_after, true, "") catch { expect_eq(false, true); return; };
        defer pr.~init();
        expect_eq(pr.rules_extracted >= 2, true);
    }

    expect_eq(gpa.deinit() == .ok, true);
});
