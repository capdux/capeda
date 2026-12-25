// test/testAutoHealer.cp
// Verifies Deterministic Rule-Driven Auto-Healer (`capeda auto-fix`) & Dynamic AI Pitfall Prompt Compiler
// (`capeda pitfall-guide`).

import std from "std";
import { test, expect_eq } from "cap:test";
import { autoHealCeda, generateAiPitfallGuide } from "../src/rules/autoHealer.cp";

test("Deterministic Auto-Healer Repairs Flawed AI .ceda Board & Compiles AI Pitfall Guide (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}).init;
    const alloc = gpa.allocator();

    {
        const bad_dsl =
            "board \"flawed-ai-draft\" 68 54 2\n" ++
            "use @eda/esp32-s3-core at 34 14\n";

        let heal = autoHealCeda(alloc, bad_dsl, "oss/rules/learned_rules.jsonl") catch {
            expect_eq(false, true);
            return;
        };
        defer heal.~init();

        expect_eq(heal.fixes_applied >= 3, true);
        expect_eq(heal.before_score < 70, true);
        expect_eq(heal.after_score, 100);
        expect_eq(heal.after_violations, 0);
        expect_eq(std.mem.indexOf(u8, heal.healed_dsl.asSlice(), "68 54 4") != null, true);
        expect_eq(std.mem.indexOf(u8, heal.healed_dsl.asSlice(), "@eda/typec-lipo-charger") != null, true);
        expect_eq(std.mem.indexOf(u8, heal.healed_dsl.asSlice(), "PIN_STATUS_LED") != null, true);

        let js = heal.toJson(alloc) catch { expect_eq(false, true); return; };
        defer js.~init();
        expect_eq(std.mem.indexOf(u8, js.asSlice(), "\"after_score\":100") != null, true);

        let guide = generateAiPitfallGuide(alloc, "oss/rules/learned_rules.jsonl", "") catch {
            expect_eq(false, true);
            return;
        };
        defer guide.~init();
        expect_eq(std.mem.indexOf(u8, guide.asSlice(), "HLR-2026-001") != null, true);
        expect_eq(std.mem.indexOf(u8, guide.asSlice(), "USBC-001") != null, true);
        expect_eq(std.mem.indexOf(u8, guide.asSlice(), "MANDATORY AI AGENT INSTRUCTIONS") != null, true);
    }

    expect_eq(gpa.deinit() == .ok, true);
});
