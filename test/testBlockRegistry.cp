// test/testBlockRegistry.cp
// Phase R Verification: `@eda/*` 13-Block Registry & AI Dependency/Compatibility Resolver
// Verifies all 4 production flagship `.ceda` files pass with 0 errors and all 6 AI-hallucination
// negative guardrails (UNKNOWN_BLOCK, STACKUP_TOO_THIN, MISSING_POWER_SOURCE, MISSING_HOST_MCU,
// DUAL_HOST_CONFLICT, FAMILY_MISMATCH) catch and emit actionable fixes (0 bytes leaked).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { BLOCK_CATALOG, validateBlockComposition } from "../src/dsl/blockRegistry.cp";

fn contains(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (needle.len > hay.len) return false;
    let i: usize = 0;
    const lim = hay.len - needle.len + 1;
    while (i < lim) : (i += 1) {
        if (std.mem.eql(u8, hay[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn checkFilePass(alloc: std.mem.Allocator, path: []const u8): void! {
    let raw = readFileOwned(alloc, path)?;
    defer raw.~init();
    let rep = validateBlockComposition(alloc, raw.asSlice())?;
    defer rep.~init();
    expect_eq(rep.all_pass, true);
    expect_eq(rep.error_count, 0);
    let js = rep.toJson(alloc)?;
    defer js.~init();
    expect_eq(contains(js.asSlice(), "\"all_pass\":true"), true);
}

fn runBlockRegistryTests(alloc: std.mem.Allocator): void! {
    expect_eq(BLOCK_CATALOG.len, 17);

    // 1. All 6 production flagship `.ceda` designs pass 100% cleanly
    checkFilePass(alloc, "oss/examples/esp32-s3-voice-box/voice_box.ceda")?;
    checkFilePass(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
    checkFilePass(alloc, "oss/examples/voice-puck-s31/voice_puck_mic.ceda")?;
    checkFilePass(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    checkFilePass(alloc, "oss/examples/capsense-p1/capsense_p1.ceda")?;
    checkFilePass(alloc, "oss/examples/capdrive-m1/capdrive_m1.ceda")?;

    // 2. Negative Guardrail A: Unknown / hallucinated block
    let r_unk = validateBlockComposition(alloc, "board \"bad-unk\" 60 50 4\nuse @eda/quantum-flux-mcu at 30 25\n")?;
    defer r_unk.~init();
    expect_eq(r_unk.all_pass, false);
    expect_eq(r_unk.hasCode("UNKNOWN_BLOCK"), true);

    // 3. Negative Guardrail B: 4-layer RK3576 on 2-layer PCB -> STACKUP_TOO_THIN
    let r_2l = validateBlockComposition(alloc, "board \"bad-2l\" 76 76 2\nuse @eda/rk3576-som-core at 36 38\nuse @eda/caphost-pd-power at 14 50\n")?;
    defer r_2l.~init();
    expect_eq(r_2l.all_pass, false);
    expect_eq(r_2l.hasCode("STACKUP_TOO_THIN"), true);

    // 4. Negative Guardrail C: Missing power supply -> MISSING_POWER_SOURCE + recommends @eda/caphost-pd-power
    let r_pwr = validateBlockComposition(alloc, "board \"no-pwr\" 76 76 4\nuse @eda/rk3576-som-core at 36 38\n")?;
    defer r_pwr.~init();
    expect_eq(r_pwr.all_pass, false);
    expect_eq(r_pwr.hasCode("MISSING_POWER_SOURCE"), true);
    let md_pwr = r_pwr.toMarkdown(alloc)?;
    defer md_pwr.~init();
    expect_eq(contains(md_pwr.asSlice(), "@eda/caphost-pd-power"), true);

    // 5. Negative Guardrail D: Orphan peripheral without host MCU -> MISSING_HOST_MCU
    let r_orp = validateBlockComposition(alloc, "board \"orphan\" 76 76 4\nuse @eda/caphost-pd-power at 14 50\nuse @eda/caphost-io-ports at 40 70\n")?;
    defer r_orp.~init();
    expect_eq(r_orp.all_pass, false);
    expect_eq(r_orp.hasCode("MISSING_HOST_MCU"), true);

    // 6. Negative Guardrail E: Dual Host MCUs -> DUAL_HOST_CONFLICT
    let r_dual = validateBlockComposition(alloc, "board \"dual-host\" 76 76 4\nuse @eda/esp32-s31-core at 34 34\nuse @eda/rk3576-som-core at 36 38\nuse @eda/caphost-pd-power at 14 50\n")?;
    defer r_dual.~init();
    expect_eq(r_dual.all_pass, false);
    expect_eq(r_dual.hasCode("DUAL_HOST_CONFLICT"), true);

    // 7. Negative Guardrail F: Cross-family mismatch (RK3576 IO ports on ESP32-S31 host) -> FAMILY_MISMATCH
    let r_fam = validateBlockComposition(alloc, "board \"fam-mix\" 76 76 4\nuse @eda/esp32-s31-core at 34 34\nuse @eda/caphost-io-ports at 40 70\n")?;
    defer r_fam.~init();
    expect_eq(r_fam.all_pass, false);
    expect_eq(r_fam.hasCode("FAMILY_MISMATCH"), true);
}

fn main() {
    test("1. All 4 Flagship .ceda Pass & 6 AI Block Dependency Guardrails Trigger Correctly (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runBlockRegistryTests(alloc) catch @panic("runBlockRegistryTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
