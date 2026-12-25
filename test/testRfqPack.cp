// test/testRfqPack.cp
// Phase AD Verification: Bilingual (CN+EN) PCB/SMT + Aluminum CNC/PA12 Factory RFQ Generator
// Validates Voice Puck S31 (Ø76mm 6063-T5 tube + JLC04161H-7628) and CapHost S76 (82x82mm
// 6061-T6 + JLC04161H-3313) produce accurate bilingual RFQs with 0 bytes leaked.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateCedaRfq } from "../src/mfg/rfqPack.cp";

fn contains(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

fn runRfqTests(alloc: std.mem.Allocator): void! {
    // 1. Flagship #1 Voice Puck S31 Main
    let s31_src = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
    defer s31_src.~init();
    let r1 = generateCedaRfq(alloc, s31_src.asSlice())?;
    defer r1.~init();
    expect_eq(r1.layers, 4);
    expect_eq(r1.is_circular, true);
    expect_eq(r1.boards_per_panel, 9);
    expect_eq(r1.unique_skus > 10, true);
    expect_eq(r1.pcba_qty100_cents > 0 && r1.pcba_qty500_cents < r1.pcba_qty100_cents, true);

    let md1 = r1.toMarkdown(alloc)?;
    defer md1.~init();
    expect_eq(contains(md1.asSlice(), "6063-T5"), true);
    expect_eq(contains(md1.asSlice(), "JLC04161H-7628"), true);
    expect_eq(contains(md1.asSlice(), "PA12 MJF"), true);
    expect_eq(contains(md1.asSlice(), "English International Turnkey RFQ"), true);

    let js1 = r1.toJson(alloc)?;
    defer js1.~init();
    expect_eq(contains(js1.asSlice(), "\"boards_per_panel\":9"), true);

    // 2. Flagship #2 CapHost S76 Carrier
    let s76_src = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    defer s76_src.~init();
    let r2 = generateCedaRfq(alloc, s76_src.asSlice())?;
    defer r2.~init();
    expect_eq(r2.layers, 4);
    expect_eq(r2.boards_per_panel, 9);
    expect_eq(r2.unique_skus > 15, true);

    let md2 = r2.toMarkdown(alloc)?;
    defer md2.~init();
    expect_eq(contains(md2.asSlice(), "6061-T6"), true);
    expect_eq(contains(md2.asSlice(), "JLC04161H-3313"), true);
    expect_eq(contains(md2.asSlice(), "ISO 2768-m"), true);
}

fn main() {
    test("1. Bilingual CN+EN PCB/SMT + CNC Aluminum Factory RFQ Generator for Both Flagships (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runRfqTests(alloc) catch @panic("runRfqTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
