// test/testPdnAudit.cp
// Phase AN Verification: Power Integrity (PDN), DC IR-Drop, IPC-2152 Copper Trace ΔT
// & Cascaded Power-Sequencing Auditor across all 3 Flagship Hardware Platforms (0 bytes leaked).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { auditCedaPdn } from "../src/kicad/pdnAudit.cp";

fn contains(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

fn runPdnTests(alloc: std.mem.Allocator): void! {
    // 1. Flagship #2 CapHost S76 (12V PD -> 5V/5A Buck -> 3.3V Buck)
    let s76 = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    defer s76.~init();
    let p1 = auditCedaPdn(alloc, s76.asSlice())?;
    defer p1.~init();
    expect_eq(p1.all_pass, true);
    expect_eq(p1.rails_fail, 0);
    expect_eq(p1.max_drop_pct <= 3.0, true);
    expect_eq(p1.max_trace_dt_c <= 10.0, true);
    expect_eq(p1.decoupling_ok, true);

    let md1 = p1.toMarkdown(alloc)?;
    defer md1.~init();
    expect_eq(contains(md1.asSlice(), "PDN_PASS"), true);

    let js1 = p1.toJson(alloc)?;
    defer js1.~init();
    expect_eq(contains(js1.asSlice(), "\"all_pass\":true"), true);

    // 2. Flagship #1 Voice Puck S31 & Flagship #3 CapSense P1
    let s31 = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
    defer s31.~init();
    let p2 = auditCedaPdn(alloc, s31.asSlice())?;
    defer p2.~init();
    expect_eq(p2.all_pass, true);

    let cs1 = readFileOwned(alloc, "oss/examples/capsense-p1/capsense_p1.ceda")?;
    defer cs1.~init();
    let p3 = auditCedaPdn(alloc, cs1.asSlice())?;
    defer p3.~init();
    expect_eq(p3.all_pass, true);
}

fn main() {
    test("1. PDN DC IR-Drop (<=3%), IPC-2152 Copper ΔT (<=10C) & Decoupling Audit on All 3 Flagships (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runPdnTests(alloc) catch @panic("runPdnTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
