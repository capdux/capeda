// test/testCiGen.cp
// Verifies Automated Hardware CI/CD Pipeline Generator (GitHub Actions & CapGit CI).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateCedaCi } from "../src/mfg/ciGen.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. Automated Hardware CI/CD Generator (GitHub Actions & CapGit) for Flagships (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        let d_dsl = readFileOwned(alloc, "oss/examples/capdrive-m1/capdrive_m1.ceda")?;
        defer d_dsl.~init();
        let ci = generateCedaCi(alloc, d_dsl.asSlice(), "oss/examples/capdrive-m1/capdrive_m1.ceda")?;
        defer ci.~init();
        expect_eq(ci.gate_count, 7);
        expect_eq(has(ci.github_actions_yml.asSlice(), "capeda certify"), true);
        expect_eq(has(ci.github_actions_yml.asSlice(), "capeda gerber-audit"), true);
        expect_eq(has(ci.github_actions_yml.asSlice(), "capeda ibom"), true);
        expect_eq(has(ci.capgit_ci_yml.asSlice(), "capdrive_m1_actuator"), true);
        let js = ci.toJson(alloc)?;
        defer js.~init();
        expect_eq(has(js.asSlice(), "\"gates\":7"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
