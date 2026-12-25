// test/testRuleEngine.cp
// Verifies the 36 Codified Industrial PCB Golden Rules + Dynamic Human-Learned Rule Engine
// across all 4 production flagships (PASS) AND a deliberately flawed board (catches every smoke/EMC pitfall).

import std from "std";
import { test, expect_eq } from "cap:test";
import { exists } from "cap:fs";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { BUILTIN_RULE_COUNT, LearnedRuleBank, RuleSeverity, RuleMaturity, formatCatalogMarkdown } from "../src/rules/catalog.cp";
import { checkCedaRules, checkDesignRules, auditPcbPhysicalRules } from "../src/rules/ruleChecker.cp";
import { parseCircuitDsl } from "../src/dsl/circuit.cp";

test("36 Codified Industrial PCB Rules Pass All 4 Flagships & Catch Flawed AI Boards (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}).init;
    const alloc = gpa.allocator();

    expect_eq(BUILTIN_RULE_COUNT, 36);

    // 1. All 4 production flagship boards pass with high industrial rule compliance
    const flagships: [4][]const u8 = .{
        "oss/examples/voice-puck-s31/voice_puck_main.ceda",
        "oss/examples/caphost-s76/caphost_s76_carrier.ceda",
        "oss/examples/capsense-p1/capsense_p1.ceda",
        "oss/examples/capdrive-m1/capdrive_m1.ceda",
    };

    let i: usize = 0;
    while (i < 4) : (i += 1) {
        let dsl = readFileOwned(alloc, flagships[i]) catch { expect_eq(false, true); return; };
        defer dsl.~init();
        let rep = checkCedaRules(alloc, dsl.asSlice(), "oss/rules/learned_rules.jsonl") catch { expect_eq(false, true); return; };
        defer rep.~init();

        expect_eq(rep.rules_evaluated, 42); // 36 Golden + 6 pre-seeded human-learned rules!
        expect_eq(rep.critical_count, 0);
        expect_eq(rep.score_100 >= 90, true);
        expect_eq(rep.production_ready, true);
    }

    // 2. Deliberately flawed rookie AI board: 2-layer ESP32, no power regulator block, 0 GPIOs!
    {
        const bad_dsl =
            "board \"bad-rookie-board\" 68 54 2\n" ++
            "use @eda/esp32-s3-core at 34 14\n";

        let design = parseCircuitDsl(alloc, bad_dsl) catch { expect_eq(false, true); return; };
        defer design.~init();

        let bank = LearnedRuleBank.init(alloc);
        defer bank.~init();
        bank.addRule(
            "HLR-CUSTOM-001",
            "HIGH_SPEED_SI",
            RuleSeverity.CriticalSmoke,
            RuleMaturity.MandatoryGate,
            "require_4_layer_for_rf_hs",
            "Human review caught 2-layer RF board missing solid In1.Cu GND plane",
            "Upgrade board declaration to 4 layers",
            3,
            true,
        ) catch { expect_eq(false, true); return; };

        let rep = checkDesignRules(alloc, &design, &bank) catch { expect_eq(false, true); return; };
        defer rep.~init();

        expect_eq(rep.production_ready, false);
        expect_eq(rep.critical_count >= 2, true);
        expect_eq(rep.hasRuleViolation("PWR-001"), true);
        expect_eq(rep.hasRuleViolation("SI-002"), true);
        expect_eq(rep.hasRuleViolation("BOOT-004"), true);
        expect_eq(rep.hasRuleViolation("HLR-CUSTOM-001"), true);

        let cat_md = formatCatalogMarkdown(alloc, &bank) catch { expect_eq(false, true); return; };
        defer cat_md.~init();
        expect_eq(std.mem.indexOf(u8, cat_md.asSlice(), "HLR-CUSTOM-001") != null, true);
    }

    // 3. Real KiCad 11 PCB physical copper check
    {
        if (exists("temp/caphost-s76/carrier/board.kicad_pcb")) {
            let p_owned = readFileOwned(alloc, "temp/caphost-s76/carrier/board.kicad_pcb") catch { expect_eq(false, true); return; };
            defer p_owned.~init();
            let pr = auditPcbPhysicalRules(alloc, p_owned.asSlice(), "caphost_s76") catch { expect_eq(false, true); return; };
            defer pr.~init();
            expect_eq(pr.production_ready, true);
        }
    }

    expect_eq(gpa.deinit() == .ok, true);
});
