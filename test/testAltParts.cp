// test/testAltParts.cp
// Phase Z Verification: Supply-Chain Resilience & Pin-to-Pin AVL Alternate LCSC Matrix
// Verifies Flagship #2 (CapHost S76: TPS565201 -> TPS565208, HYM8563 -> PCF8563T, USBLC6 -> SRV05-4)
// and Flagship #1 (Voice Puck S31) compute accurate dual-source resilience ratios (0 bytes leaked).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { auditCedaSupplyResilience, VERIFIED_AVL_TABLE } from "../src/mfg/altParts.cp";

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

fn runAltPartsTests(alloc: std.mem.Allocator): void! {
    expect_eq(VERIFIED_AVL_TABLE.len, 15);

    let host_src = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    defer host_src.~init();
    let host_avl = auditCedaSupplyResilience(alloc, host_src.asSlice())?;
    defer host_avl.~init();

    expect_eq(host_avl.total_placements, 54);
    expect_eq(host_avl.dual_source_skus >= 10, true);
    expect_eq(host_avl.resilience_pct >= 50, true);

    let hmd = host_avl.toMarkdown(alloc)?;
    defer hmd.~init();
    expect_eq(contains(hmd.asSlice(), "TPS565208DDCR"), true);
    expect_eq(contains(hmd.asSlice(), "PCF8563T"), true);
    expect_eq(contains(hmd.asSlice(), "SRV05-4"), true);

    let hjs = host_avl.toJson(alloc)?;
    defer hjs.~init();
    expect_eq(contains(hjs.asSlice(), "\"resilience_pct\":"), true);

    let puck_src = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
    defer puck_src.~init();
    let puck_avl = auditCedaSupplyResilience(alloc, puck_src.asSlice())?;
    defer puck_avl.~init();
    expect_eq(puck_avl.dual_source_skus >= 5, true);
}

fn main() {
    test("1. Flagship #1 & #2 Supply-Chain AVL Pin-to-Pin Alternate Matrix & Resilience Score (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runAltPartsTests(alloc) catch @panic("runAltPartsTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
